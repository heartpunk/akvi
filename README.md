# AKVI

Experiments in generalizing independent concrete execution traces using trusted
bitvector operations. The Python experiments cover ADDI and store effects,
branch predicates, and copied-byte dependencies. TinyMemory's canonical VM
semantics are a separate project; this snapshot is not a Lean port.

## What is included

This source snapshot contains the analysis scripts, small workload drivers,
the trace parser, and the `exhaustive_trace`, `exhaustive_window`, and
`memval_complete` DynamoRIO clients. On x86-64 Linux the development shell
pins DynamoRIO 11.91.20722; point CMake at its package configuration to build
the retained clients.

The analysis scripts still expect local training and held-out trace files. No
captures are shipped: register and memory traces, address/symbol maps, learned
candidates, and generated reports were intentionally omitted. The archived CI
and internal workflow notes are not part of this snapshot. The historical
`fulltrace` and `instrace_complete` clients and their build targets are omitted
pending confirmation of their redistribution terms.

The source is based on archived AKVI main `8e93546`. The GPL version 3 text
and DynamoRIO notices come from the archived licensing change `a7b6659`.
Original project material is licensed under GPL-3.0-only; the portions of
`memval_complete.c` derived from DynamoRIO retain their notices and terms.
See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
