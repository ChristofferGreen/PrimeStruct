#!/usr/bin/env python3
"""Compile the native runtime (PrimeRt.c) to arm64 machine code and write it as a C++ header.

`--emit=native` writes one executable with no link step, so the runtime its heap, text and sync routines call is
machine code the emitter copies into the executable. This script turns the C sources in
compiler/backends/native/src/runtime/ into that code: it compiles each variant of PrimeRt.c with clang for arm64
(position independent, freestanding, no floating point registers), reads the Mach-O object, and writes
compiler/backends/native/src/NativeRuntimeBlobData.h with the code words, the exported entry points and the
relocations the emitter resolves when it knows addresses (the page of the allocator state, a string of the blob, and
the library functions the runtime imports).

The header is checked in, so building PrimeStruct needs no arm64-capable compiler; the header records a digest of its
inputs, which scripts/checks/check_native_runtime_blob.py compares, so a changed source whose blob was not regenerated
fails the check. Run this script after changing PrimeRt.c, PrimeRtLayout.h or this file:

    python3 scripts/codegen/generate_native_runtime_blob.py

The output is deterministic: no timestamps, variants and symbols in a fixed order.
"""

from __future__ import annotations

import argparse
import hashlib
import subprocess
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RUNTIME_DIR = ROOT / "compiler" / "backends" / "native" / "src" / "runtime"
# The size classes of the string heap, shared with the VM (VmTextHeap::blockSizeFor).
SHARED_HEADER_DIR = ROOT / "runtime" / "vm" / "include"
OUTPUT = ROOT / "compiler" / "backends" / "native" / "src" / "NativeRuntimeBlobData.h"

# The exported entry points of each translation unit, in the order of the generated enums, and those only the variants
# with threads define.
HEAP_ENTRIES = ["rt_heap_alloc", "rt_heap_free", "rt_heap_realloc",
                "rt_thread_init", "rt_thread_start", "rt_thread_end", "rt_text_size", "rt_text_count",
                "rt_text_block", "rt_text_free", "rt_text_stat", "rt_text_limit",
                "rt_foreign_resolve", "rt_foreign_test_region", "rt_foreign_test_release",
                "rt_foreign_view", "rt_foreign_release"]
ARENA_ENTRIES = ["rt_arena_begin", "rt_arena_end", "rt_arena_alloc", "rt_arena_current"]
THREAD_ENTRIES = {"rt_thread_init", "rt_thread_start", "rt_thread_end", "rt_arena_current"}
SYNC_ENTRIES = ["rt_sync_init", "rt_task_spawned", "rt_task_finished", "rt_task_wait_done", "rt_mutex_lock",
                "rt_mutex_unlock", "rt_condition_wait", "rt_condition_notify"]
ABSENT_ENTRY = "0xFFFFFFFFu"

# The variants of the runtime: (name, source file, definitions, entry enum name, entry points).
VARIANTS = [
    ("Plain", "PrimeRt.c", ["-DPRT_STATS=0", "-DPRT_THREADED=0"], "Entry", HEAP_ENTRIES),
    ("Stats", "PrimeRt.c", ["-DPRT_STATS=1", "-DPRT_THREADED=0"], "Entry", HEAP_ENTRIES),
    ("PlainThreaded", "PrimeRt.c", ["-DPRT_STATS=0", "-DPRT_THREADED=1"], "Entry", HEAP_ENTRIES),
    ("StatsThreaded", "PrimeRt.c", ["-DPRT_STATS=1", "-DPRT_THREADED=1"], "Entry", HEAP_ENTRIES),
    ("Sync", "PrimeRtSync.c", [], "SyncEntry", SYNC_ENTRIES),
    ("ArenaPlain", "PrimeRtArena.c", ["-DPRT_STATS=0", "-DPRT_THREADED=0"], "ArenaEntry", ARENA_ENTRIES),
    ("ArenaStats", "PrimeRtArena.c", ["-DPRT_STATS=1", "-DPRT_THREADED=0"], "ArenaEntry", ARENA_ENTRIES),
    ("ArenaPlainThreaded", "PrimeRtArena.c", ["-DPRT_STATS=0", "-DPRT_THREADED=1"], "ArenaEntry", ARENA_ENTRIES),
    ("ArenaStatsThreaded", "PrimeRtArena.c", ["-DPRT_STATS=1", "-DPRT_THREADED=1"], "ArenaEntry", ARENA_ENTRIES),
]
MAX_ENTRIES = max(len(v[4]) for v in VARIANTS)

# The symbol of the allocator state in the data segment; every other undefined symbol is an imported function.
STATE_SYMBOL = "rt_state"

CLANG_FLAGS = [
    "-target", "arm64-apple-macos13",
    "-O2",
    "-fPIC",
    "-ffreestanding",
    "-fno-builtin",
    "-fno-stack-protector",
    "-fno-jump-tables",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
    "-fvisibility=hidden",
    "-mgeneral-regs-only",
    "-march=armv8.1-a",
    # The emitter's templates keep values in x12-x15 across a heap call, as the hand-written routines left them alone;
    # the compiler may not use them (the emitter's stubs for imported functions save them).
    "-ffixed-x12", "-ffixed-x13", "-ffixed-x14", "-ffixed-x15",
    "-Wall", "-Wextra", "-Werror",
]

# Relocation kinds of the header (RuntimeRelocKind) and the Mach-O types they come from.
KIND_BRANCH26 = 0
KIND_PAGE21 = 1
KIND_PAGEOFF12 = 2
RELOC_BRANCH26 = 2
RELOC_PAGE21 = 3
RELOC_PAGEOFF12 = 4
RELOC_ADDEND = 10

# Relocation targets (RuntimeRelocTarget).
TARGET_IMPORT = 0
TARGET_STATE = 1
TARGET_BLOB = 2


def digest() -> str:
    """The digest of everything the blob is generated from."""
    h = hashlib.sha256()
    for path in sorted(RUNTIME_DIR.iterdir()):
        if path.suffix in {".c", ".h"}:
            h.update(path.name.encode())
            h.update(path.read_bytes())
    shared = SHARED_HEADER_DIR / "primec" / "runtime" / "VmTextBlockSize.inc"
    h.update(shared.name.encode())
    h.update(shared.read_bytes())
    h.update(Path(__file__).read_bytes())
    return h.hexdigest()


def fail(message: str) -> None:
    print(f"generate_native_runtime_blob: {message}", file=sys.stderr)
    sys.exit(1)


def compile_variant(source: str, defines: list[str]) -> bytes:
    command = ["clang", *CLANG_FLAGS, "-I", str(SHARED_HEADER_DIR), *defines, "-c", str(RUNTIME_DIR / source), "-o", "-"]
    result = subprocess.run(command, capture_output=True)
    if result.returncode != 0:
        fail("clang failed:\n" + result.stderr.decode())
    return result.stdout


class Section:
    def __init__(self, name: str, addr: int, size: int, offset: int, reloff: int, nreloc: int, flags: int):
        self.name, self.addr, self.size, self.offset = name, addr, size, offset
        self.reloff, self.nreloc, self.flags = reloff, nreloc, flags

    @property
    def zerofill(self) -> bool:
        return (self.flags & 0xFF) in (1, 12, 18)  # S_ZEROFILL, S_GB_ZEROFILL, S_THREAD_LOCAL_ZEROFILL


def parse_object(data: bytes):
    magic, cputype, _sub, filetype, ncmds, _size, _flags, _reserved = struct.unpack_from("<IiiIIIII", data, 0)
    if magic != 0xFEEDFACF or cputype != 0x0100000C or filetype != 1:
        fail("not an arm64 Mach-O object file")
    sections: list[Section] = []
    symoff = nsyms = stroff = 0
    cursor = 32
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", data, cursor)
        if cmd == 0x19:  # LC_SEGMENT_64
            nsects = struct.unpack_from("<I", data, cursor + 64)[0]
            for index in range(nsects):
                base = cursor + 72 + index * 80
                name = data[base:base + 16].split(b"\0")[0].decode()
                addr, size, offset, _align, reloff, nreloc, flags = struct.unpack_from("<QQIIIII", data, base + 32)
                sections.append(Section(name, addr, size, offset, reloff, nreloc, flags))
        elif cmd == 0x2:  # LC_SYMTAB
            symoff, nsyms, stroff, _strsize = struct.unpack_from("<IIII", data, cursor + 8)
        cursor += cmdsize
    symbols = []
    for index in range(nsyms):
        strx, ntype, nsect, _desc, value = struct.unpack_from("<IBBHQ", data, symoff + index * 16)
        end = data.index(b"\0", stroff + strx)
        name = data[stroff + strx:end].decode()
        symbols.append({"name": name, "external": bool(ntype & 1), "defined": (ntype & 0xE) == 0xE,
                        "section": nsect, "value": value})
    return sections, symbols


def build_blob(data: bytes, entry_names: list[str], threaded: bool):
    sections, symbols = parse_object(data)
    content = [s for s in sections if not s.zerofill]
    if any(s.zerofill and s.size for s in sections):
        fail("the runtime may not define writable data: the state lives in the data segment (rt_state)")
    if not content or content[0].name != "__text" or content[0].addr != 0:
        fail("the first section must be __text at address 0")
    end = max(s.addr + s.size for s in content)
    blob = bytearray(end)
    for section in content:
        blob[section.addr:section.addr + section.size] = data[section.offset:section.offset + section.size]
    if end % 4:
        blob.extend(b"\0" * (4 - end % 4))

    entries = {}
    for symbol in symbols:
        if symbol["defined"] and symbol["external"]:
            name = symbol["name"][1:]
            if name in entry_names:
                entries[name] = symbol["value"]
    for name in entry_names:
        if (name not in THREAD_ENTRIES or threaded) and name not in entries:
            fail(f"missing entry point {name}")

    imports: list[str] = []
    relocs = []  # (blob byte offset, kind, target, value)
    for section in content:
        pending_addend = None
        for index in range(section.nreloc):
            address, info = struct.unpack_from("<iI", data, section.reloff + index * 8)
            symbolnum = info & 0xFFFFFF
            pcrel = (info >> 24) & 1
            extern = (info >> 27) & 1
            rtype = (info >> 28) & 0xF
            if rtype == RELOC_ADDEND:
                value = symbolnum - (1 << 24) if symbolnum & 0x800000 else symbolnum
                pending_addend = (address, value)
                continue
            addend = 0
            if pending_addend is not None:
                if pending_addend[0] != address:
                    fail("an addend relocation does not belong to the next relocation")
                addend = pending_addend[1]
                pending_addend = None
            if not extern:
                fail("local section relocations are not supported")
            symbol = symbols[symbolnum]
            site = section.addr + address
            if rtype == RELOC_BRANCH26:
                if symbol["defined"]:
                    delta = (symbol["value"] + addend - site) // 4
                    word = struct.unpack_from("<I", blob, site)[0]
                    if abs(delta) >= 1 << 25:
                        fail("branch out of range")
                    struct.pack_into("<I", blob, site, (word & 0xFC000000) | (delta & 0x3FFFFFF))
                    continue
                name = symbol["name"][1:]
                if name not in imports:
                    imports.append(name)
                relocs.append((site, KIND_BRANCH26, TARGET_IMPORT, imports.index(name)))
            elif rtype in (RELOC_PAGE21, RELOC_PAGEOFF12):
                kind = KIND_PAGE21 if rtype == RELOC_PAGE21 else KIND_PAGEOFF12
                if symbol["defined"]:
                    relocs.append((site, kind, TARGET_BLOB, symbol["value"] + addend))
                elif symbol["name"] == "_" + STATE_SYMBOL:
                    relocs.append((site, kind, TARGET_STATE, addend))
                else:
                    fail(f"data access to {symbol['name']}: only {STATE_SYMBOL} may be read or written")
            else:
                fail(f"unsupported relocation type {rtype}")
        if pending_addend is not None:
            fail("a dangling addend relocation")
    relocs.sort()
    return bytes(blob), entries, imports, relocs


def words_text(blob: bytes) -> list[str]:
    words = struct.unpack("<" + "I" * (len(blob) // 4), blob)
    lines = []
    for start in range(0, len(words), 100):
        lines.append("    " + ", ".join(f"0x{w:08X}u" for w in words[start:start + 100]) + ",")
    return lines


def render(variants) -> str:
    out = []
    out.append("// Generated by scripts/codegen/generate_native_runtime_blob.py from runtime/PrimeRt*.c; do not edit.")
    out.append("// The machine code of the native runtime (arm64) the emitter copies into an executable.")
    out.append("")
    out.append("#pragma once")
    out.append("")
    out.append("#include <array>")
    out.append("#include <cstddef>")
    out.append("#include <cstdint>")
    out.append("")
    out.append("namespace primec::native_runtime {")
    out.append("")
    out.append("// clang-format off")
    out.append(f'inline constexpr char SourceDigest[] = "{digest()}";')
    out.append("")
    for enum, names in (("Entry", HEAP_ENTRIES), ("SyncEntry", SYNC_ENTRIES), ("ArenaEntry", ARENA_ENTRIES)):
        out.append(f"enum class {enum} : uint8_t {{")
        for name in names:
            out.append("  " + "".join(part.capitalize() for part in name.split("_")[1:]) + ",")
        out.append("};")
    out.append(f"inline constexpr size_t EntryCount = {MAX_ENTRIES}; // the most entry points of a variant")
    out.append(f"inline constexpr uint32_t AbsentEntry = {ABSENT_ENTRY};")
    out.append("")
    out.append("enum class RelocKind : uint8_t { Branch26, Page21, PageOff12 };")
    out.append("enum class RelocTarget : uint8_t { Import, State, Blob };")
    out.append("")
    out.append("// A word of the blob the emitter patches once addresses are known: a branch to an imported function")
    out.append("// (`value` indexes the variant's imports), or the page / page offset of the allocator state (`value` is")
    out.append("// the addend) or of a byte of the blob (`value` is its offset).")
    out.append("struct Reloc {")
    out.append("  uint32_t word;")
    out.append("  RelocKind kind;")
    out.append("  RelocTarget target;")
    out.append("  int32_t value;")
    out.append("};")
    out.append("")
    out.append("struct Variant {")
    out.append("  const uint32_t *words;")
    out.append("  size_t wordCount;")
    out.append("  std::array<uint32_t, EntryCount> entries; // word index of each entry point (AbsentEntry: the variant has none)")
    out.append("  const Reloc *relocs;")
    out.append("  size_t relocCount;")
    out.append("  const char *const *imports;")
    out.append("  size_t importCount;")
    out.append("};")
    for name, blob, entries, imports, relocs, entry_names in variants:
        out.append("")
        out.append(f"inline constexpr uint32_t {name}Words[] = {{")
        out.extend(words_text(blob))
        out.append("};")
        out.append(f"inline constexpr Reloc {name}Relocs[] = {{")
        if not relocs:
            out.append("    {0, RelocKind::Branch26, RelocTarget::Import, 0},")
        kinds = ["Branch26", "Page21", "PageOff12"]
        targets = ["Import", "State", "Blob"]
        for site, kind, target, value in relocs:
            out.append(f"    {{{site // 4}, RelocKind::{kinds[kind]}, RelocTarget::{targets[target]}, {value}}},")
        out.append("};")
        out.append(f"inline constexpr const char *{name}Imports[] = {{")
        for symbol in imports:
            out.append(f'    "{symbol}",')
        if not imports:
            out.append("    nullptr,")
        out.append("};")
        words = [str(entries[e] // 4) if e in entries else ABSENT_ENTRY for e in entry_names]
        entry_words = ", ".join(words + [ABSENT_ENTRY] * (MAX_ENTRIES - len(words)))
        out.append(f"inline constexpr Variant {name}Variant = {{{name}Words, {len(blob) // 4}, {{{entry_words}}}, "
                   f"{name}Relocs, {len(relocs)}, {name}Imports, {len(imports)}}};")
    out.append("// clang-format on")
    out.append("")
    out.append("} // namespace primec::native_runtime")
    out.append("")
    return "\n".join(out)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=Path, default=OUTPUT)
    args = parser.parse_args()
    results = []
    for name, source, defines, _enum, entry_names in VARIANTS:
        blob, entries, imports, relocs = build_blob(compile_variant(source, defines), entry_names,
                                                    "-DPRT_THREADED=1" in defines)
        results.append((name, blob, entries, imports, relocs, entry_names))
    args.output.write_text(render(results))


if __name__ == "__main__":
    main()
