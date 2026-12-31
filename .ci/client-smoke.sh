#!/usr/bin/env bash
# Exercise only a fixed, single-threaded x86-64 program, without libc or a loader.
set -euo pipefail
umask 077
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cc -nostdlib -static -no-pie -x assembler -o "$work/probe" - <<'ASM'
.data
value: .byte 0
.text
.global _start
_start:
    nop
begin_probe:
    movb $42, value(%rip)
    movzbl value(%rip), %edi
end_probe:
    sub $42, %edi
    mov $60, %eax
    syscall
ASM

drrun=$DYNAMORIO_DIR/bin64/drrun
clients=$PWD/clients
cd "$work"
symbol() { nm probe | awk -v name="$1" '$3 == name {print "0x" $1; found=1} END {exit !found}'; }
begin=$(symbol begin_probe)
end=$(symbol end_probe)
for client in exhaustive_trace exhaustive_window; do
    echo "Testing $client"
    timeout 10 env -i HOME="$work" TM_WINDOW_BEGIN="$begin" TM_WINDOW_END="$end" \
        "$drrun" -c "$clients/lib$client.so" -o "$work/$client.log" -- "$work/probe"
    grep -q "^$begin:" "$client.log"
    if [[ $client == exhaustive_window ]]; then
        test "$(grep -c '^0x' "$client.log")" = 2
    else
        grep -q "^$end:" "$client.log"
    fi
done

# memval_complete names its log after the only thread. Reserve that exact
# path before exec and clean it up even if the client fails to load.
echo "Testing memval_complete"
# shellcheck disable=SC2016 # The child reserves its own PID-based log.
timeout 10 bash -c '
    set -eC
    log=/tmp/memval_complete.$$.log
    : > "$log"
    echo "$log" > memval-path
    exec env -i HOME="$PWD" "$1" -c "$2" -- "$PWD/probe"
' bash "$drrun" "$clients/libmemval_complete.so" || {
    if [[ -f memval-path ]]; then rm -f -- "$(cat memval-path)"; fi
    exit 1
}
mv -- "$(cat memval-path)" memval.log
grep -Eq ': W .* +1 2a$' memval.log
grep -Eq ': R .* +1 2a$' memval.log
