#!/usr/bin/env python3
"""Check the IR opcode tables against `enum class IrOpcode` in Ir.h (TODO-5361, TODO-5922).

compiler/ir/include/primec/ir/IrOpcodeTable.h has one row per opcode; compiler/ir/include/primec/ir/IrOperandTable.h has one row per
opcode saying what its immediate operand names (so the IR linker knows how to rewrite it). Fails when an
enumerator has no row in either table, a row has no enumerator, the rows are not in enum order, or an operand row
is `Unclassified`.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path


def enum_opcodes(ir_header: str) -> list[str]:
    match = re.search(r"enum class IrOpcode : uint8_t \{(.*?)\n\};", ir_header, re.S)
    if not match:
        raise ValueError("enum class IrOpcode not found")
    return re.findall(r"^\s+(\w+)(?: = \d+)?,", match.group(1), re.M)


def table_opcodes(table_header: str) -> list[str]:
    return re.findall(r"^\s+X\((\w+), \w+, \w+, \w+, [01], [01], [01]\)", table_header, re.M)


def operand_rows(operand_header: str) -> list[tuple[str, str]]:
    return re.findall(r"^\s+X\((\w+), (\w+)\)", operand_header, re.M)


def check_operand_classes(rows: list[tuple[str, str]]) -> list[str]:
    return [
        f"IrOpcode::{name} has no operand class (Unclassified) in IrOperandTable.h"
        for name, operand_class in rows
        if operand_class == "Unclassified"
    ]


def check(enum_names: list[str], table_names: list[str]) -> list[str]:
    problems = []
    for name in enum_names:
        if name not in table_names:
            problems.append(f"IrOpcode::{name} has no row in IrOpcodeTable.h")
    for name in table_names:
        if name not in enum_names:
            problems.append(f"table row {name} has no IrOpcode enumerator")
    if not problems and enum_names != table_names:
        problems.append("table rows are not in IrOpcode enum order")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    root = parser.parse_args().root.resolve()
    enum_names = enum_opcodes((root / "compiler/ir/include/primec/ir/Ir.h").read_text(encoding="utf-8"))
    problems = check(
        enum_names,
        table_opcodes((root / "compiler/ir/include/primec/ir/IrOpcodeTable.h").read_text(encoding="utf-8")),
    )
    rows = operand_rows((root / "compiler/ir/include/primec/ir/IrOperandTable.h").read_text(encoding="utf-8"))
    problems += [f"operand table: {p}" for p in check(enum_names, [name for name, _ in rows])]
    problems += check_operand_classes(rows)
    if problems:
        print("IR opcode table check failed:")
        for problem in problems:
            print(f"  {problem}")
        return 1
    print("IR opcode table check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
