#!/usr/bin/env python3
"""
Parse exhaustive_trace format output from DynamoRIO exhaustive_trace.so client.

Format (new with operands and registers):
# Exhaustive Trace: Instructions + Registers + Memory
0x00007ffff7fd1b80: mov    %rsp -> %rdi
  REGS: rax=0x... rbx=0x... rcx=0x... rdx=0x...
        rsi=0x... rdi=0x... rbp=0x... rsp=0x...
        r8=0x...  r9=0x...  r10=0x... r11=0x...
        r12=0x... r13=0x... r14=0x... r15=0x...
        rflags=0x... rip=0x...
  WRITE@0x00007fffffffdf30:8:00007fffffffdf38

Legacy format (old without operands):
# Exhaustive Trace - Step 3: Instructions + memory metadata + values
0x0000000000401004: mov | WRITE@0x00007fffffffc1a0:4:deadbeef
0x000000000040100c: mov | READ@0x00007fffffffc1a0:4:deadbeef
"""

import re
from pathlib import Path
from dataclasses import dataclass, field
from typing import Iterator, List, Dict, Optional


@dataclass
class MemoryOp:
    """A memory read or write operation."""
    is_write: bool  # True for WRITE, False for READ
    address: int    # Memory address (hex)
    size: int       # Size in bytes
    value: str      # Hex value (without 0x prefix)


@dataclass
class Instruction:
    """A single instruction from exhaustive_trace output."""
    instr_num: int         # Sequential instruction number (1-indexed)
    pc: int                # Program counter
    opcode: str            # Opcode name (e.g., "mov", "add")
    disassembly: str       # Full disassembly with operands (e.g., "mov %rsp -> %rdi")
    operands: List[str]    # Parsed operands (e.g., ["%rsp", "%rdi"])
    registers: Dict[str, int]  # Register state {name: value}
    memory_ops: List[MemoryOp] = field(default_factory=list)  # Memory operations


def parse_operands(disassembly: str) -> List[str]:
    """
    Parse operands from disassembly string.

    Examples:
      "mov    %rsp -> %rdi" → ["%rsp", "%rdi"]
      "add    $0x08 %rsp -> %rsp" → ["$0x08", "%rsp", "%rsp"]
      "lea    0x8(%rsp) -> %rdi" → ["0x8(%rsp)", "%rdi"]
      "nop" → []
    """
    # Remove the opcode (first word)
    parts = disassembly.split(None, 1)
    if len(parts) < 2:
        return []

    operand_str = parts[1]

    # Split on whitespace and arrows, then filter out arrows
    tokens = []
    for token in re.split(r'\s+|->|,', operand_str):
        token = token.strip()
        if token and token != '->':
            tokens.append(token)

    return tokens


def parse_registers(reg_lines: List[str]) -> Dict[str, int]:
    """
    Parse register state from REGS lines.

    Input format:
      REGS: rax=0x0000000000000001 rbx=0x0000000000000002 ...
            rsi=0x... rdi=0x... ...

    Returns dict of {register_name: value}
    """
    registers = {}

    # Pattern to match register=value pairs
    reg_pattern = re.compile(r'(\w+)=(0x[0-9a-fA-F]+)')

    for line in reg_lines:
        for match in reg_pattern.finditer(line):
            reg_name, value_str = match.groups()
            registers[reg_name] = int(value_str, 16)

    return registers


def parse_exhaustive_trace(trace_file: Path) -> Iterator[Instruction]:
    """
    Parse an exhaustive_trace file (new or legacy format).

    Yields Instruction objects for each instruction in the trace.

    New format:
      0x00007ffff7fd1b80: mov    %rsp -> %rdi
        REGS: rax=0x... rbx=0x...
              ...
        WRITE@0x...

    Legacy format:
      0x0000000000401004: mov | WRITE@0x...
    """
    # Match instruction lines (with or without operands)
    # New: "0x00007ffff7fd1b80: mov    %rsp -> %rdi"
    # Old: "0x0000000000401004: mov | WRITE@..."
    instr_pattern = re.compile(r'^(0x[0-9a-fA-F]+):\s+(.+)$')

    # Match register lines
    reg_line_pattern = re.compile(r'^\s+REGS:')
    reg_continuation_pattern = re.compile(r'^\s+[a-z0-9]+=')

    # Match memory operations
    mem_op_pattern = re.compile(r'(READ|WRITE)@(0x[0-9a-fA-F]+):(\d+):([0-9a-fA-F]+)')

    instr_num = 1
    current_instr = None
    pending_reg_lines = []

    with open(trace_file, 'r') as f:
        for line in f:
            line = line.rstrip('\n')

            # Skip comments
            if line.startswith('#'):
                continue

            # Skip empty lines
            if not line.strip():
                continue

            # Check if it's an instruction line
            match = instr_pattern.match(line)
            if match and not line.startswith('  '):
                # Yield previous instruction if we have one
                if current_instr is not None:
                    if pending_reg_lines:
                        current_instr.registers = parse_registers(pending_reg_lines)
                    yield current_instr
                    instr_num += 1

                # Parse new instruction
                pc_str, disasm_and_ops = match.groups()
                pc = int(pc_str, 16)

                # Check for legacy format with " | " separator
                if ' | ' in disasm_and_ops:
                    # Legacy format: "mov | WRITE@..."
                    parts = disasm_and_ops.split(' | ', 1)
                    disassembly = parts[0].strip()
                    opcode = disassembly.split()[0] if disassembly else ""
                    operands = []

                    # Parse inline memory operations
                    memory_ops = []
                    if len(parts) > 1:
                        for mem_match in mem_op_pattern.finditer(parts[1]):
                            op_type, addr_str, size_str, value = mem_match.groups()
                            memory_ops.append(MemoryOp(
                                is_write=(op_type == 'WRITE'),
                                address=int(addr_str, 16),
                                size=int(size_str),
                                value=value
                            ))
                else:
                    # New format: full disassembly
                    disassembly = disasm_and_ops.strip()
                    opcode = disassembly.split()[0] if disassembly else ""
                    operands = parse_operands(disassembly)
                    memory_ops = []

                current_instr = Instruction(
                    instr_num=instr_num,
                    pc=pc,
                    opcode=opcode,
                    disassembly=disassembly,
                    operands=operands,
                    registers={},
                    memory_ops=memory_ops
                )
                pending_reg_lines = []

            elif reg_line_pattern.match(line) or reg_continuation_pattern.match(line):
                # Register state line
                pending_reg_lines.append(line)

            elif line.startswith('  '):
                # Indented line - could be memory op or register continuation
                # Check for memory operations
                for mem_match in mem_op_pattern.finditer(line):
                    op_type, addr_str, size_str, value = mem_match.groups()
                    if current_instr is not None:
                        current_instr.memory_ops.append(MemoryOp(
                            is_write=(op_type == 'WRITE'),
                            address=int(addr_str, 16),
                            size=int(size_str),
                            value=value
                        ))

                # If we have pending register lines and this looks like registers, add it
                if reg_continuation_pattern.match(line):
                    pending_reg_lines.append(line)
                elif pending_reg_lines and current_instr is not None:
                    # We've moved past register lines, parse them now
                    current_instr.registers = parse_registers(pending_reg_lines)
                    pending_reg_lines = []

    # Yield final instruction
    if current_instr is not None:
        # Parse any pending register lines
        if pending_reg_lines:
            current_instr.registers = parse_registers(pending_reg_lines)
        yield current_instr


if __name__ == "__main__":
    import sys

    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <trace.log>")
        sys.exit(1)

    trace_file = Path(sys.argv[1])

    print(f"Parsing {trace_file}")
    count = 0
    for instr in parse_exhaustive_trace(trace_file):
        if count < 10:
            print(f"  {instr.instr_num}: 0x{instr.pc:016x} {instr.disassembly}")
            if instr.operands:
                print(f"    Operands: {instr.operands}")
            if instr.registers:
                print(f"    Registers: {len(instr.registers)} values")
            for mem_op in instr.memory_ops:
                op_type = "WRITE" if mem_op.is_write else "READ"
                print(f"    {op_type}@0x{mem_op.address:x}:{mem_op.size}:{mem_op.value}")
        count += 1

    print(f"\nTotal instructions: {count}")
