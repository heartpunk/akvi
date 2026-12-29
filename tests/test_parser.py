"""Exercise the public parser using only synthetic input."""

import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from experiments.parse_exhaustive_trace import MemoryOp, parse_exhaustive_trace


class ParserTests(unittest.TestCase):
    def parse(self, text):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "synthetic.txt"
            path.write_text(text)
            return list(parse_exhaustive_trace(path))

    def test_multiline_state_and_instruction_boundaries(self):
        first, second = self.parse(
            "# synthetic\n\n"
            "0x10: mov %rax -> %rbx\n"
            "  REGS: rax=0xA\n"
            "        rbx=0x1\n"
            "  READ@0x20:1:0a\n"
            "  WRITE@0x21:1:0a\n"
            "0x14: nop\n"
            "  REGS: rax=0xB"
        )
        self.assertEqual((first.instr_num, first.pc, first.opcode), (1, 16, "mov"))
        self.assertEqual(first.operands, ["%rax", "%rbx"])
        self.assertEqual(first.registers, {"rax": 10, "rbx": 1})
        self.assertEqual(first.memory_ops, [
            MemoryOp(False, 32, 1, "0a"), MemoryOp(True, 33, 1, "0a")
        ])
        self.assertEqual((second.instr_num, second.pc), (2, 20))
        self.assertEqual(second.registers, {"rax": 11})
        self.assertEqual(second.operands, [])
        self.assertEqual(second.memory_ops, [])

    def test_inline_memory(self):
        instruction, = self.parse("0x1: mov | WRITE@0xff:2:00ab READ@0x10:1:01")
        self.assertEqual(instruction.disassembly, "mov")
        self.assertEqual(instruction.memory_ops, [
            MemoryOp(True, 255, 2, "00ab"), MemoryOp(False, 16, 1, "01")
        ])

    def test_no_instructions(self):
        self.assertEqual(self.parse("# synthetic\n\n"), [])
