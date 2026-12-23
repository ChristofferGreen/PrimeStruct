#!/usr/bin/env python3
"""Generate deterministic compiler-backed API docs for PrimeStruct.

Runs `primec --emit=outline` and `primec --emit=interface` on public stdlib
modules under `stdlib/std/`, parses public `primec::embed` C++ headers, and
emits Markdown under `docs/api/` plus an optional static HTML viewer bundle.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any

EXCLUDED_SUBSTRINGS = (
    "bench_non_math/",
    "collections/collections.prime",
    "collections/experimental_",
    "collections/internal_",
    "gfx/experimental.prime",
    "text/unicode_data.prime",
    "text/unicode_norm_data.prime",
)

BADGE_LEGEND = """\
| Purity Badge | Meaning |
| --- | --- |
| `pure` | Compiler-checked no effects, no mutation of arguments, no heap allocation |
| `allocates` | Performs heap allocation (`effects(heap_alloc)`) |
| `mutates_arguments` | Mutates caller-owned arguments via `mut` / `Reference<T>` |
| `touches_world` | Performs I/O, networking, filesystem, atomic, lock, channel, or FFI effects |
"""

INTERFACE_NS_RE = re.compile(r"^(\s*)\[namespace(?:\s+[^\]]*)?\]\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{$")
INTERFACE_DECL_RE = re.compile(
    r"^(\s*)\[([^\]]+)\]\s+([A-Za-z0-9_/]+)(?:<[^>]*>)?(?:\([^)]*\))?\s*\{$"
)
EMBED_HEADERS = (
    "runtime/embed/include/primec/embed/ScriptEngine.h",
    "runtime/embed/include/primec/embed/Script.h",
)


def md_escape(text: str) -> str:
    return text.replace("|", "\\|").replace("\n", " ").strip()


def resolve_primec(root: Path, primec_arg: str | None, build_dir: str) -> Path:
    if primec_arg:
        return Path(primec_arg).resolve()
    candidate = root / build_dir / "primec"
    if candidate.is_file():
        return candidate.resolve()
    fallback = Path(build_dir) / "primec"
    return fallback.resolve()


def discover_stdlib_files(root: Path) -> list[Path]:
    std_root = root / "stdlib" / "std"
    files: list[Path] = []
    for path in sorted(std_root.rglob("*.prime")):
        rel = path.relative_to(std_root).as_posix()
        if any(marker in rel for marker in EXCLUDED_SUBSTRINGS):
            continue
        files.append(path)
    return files


def module_id_for_file(root: Path, path: Path) -> str:
    rel = path.relative_to(root / "stdlib" / "std")
    return rel.parts[0] if len(rel.parts) > 1 else rel.stem


def parse_interface_members(interface_text: str) -> dict[str, dict[str, Any]]:
    """Extract struct fields, enum entries, and sum variants keyed by /path."""
    members: dict[str, dict[str, Any]] = {}
    stack: list[tuple[int, str, str]] = []  # (indent, kind, path_segment)
    in_decl: dict[str, Any] | None = None

    for raw in interface_text.splitlines():
        line = raw.rstrip()
        stripped = line.strip()
        if not stripped:
            continue
        indent = len(line) - len(line.lstrip(" "))

        if in_decl is not None:
            if stripped == "}" and indent <= in_decl["indent"]:
                members[in_decl["path"]] = {
                    "kind": in_decl["kind"],
                    "items": in_decl["items"],
                }
                in_decl = None
            elif indent == in_decl["indent"] + 2 and not stripped.startswith("[public, ") and not stripped.startswith("[private, "):
                if in_decl["kind"] == "struct":
                    m = re.match(r"^(?:\[([^\]]+)\]\s+)?([A-Za-z_][A-Za-z0-9_]*)(.*)$", stripped)
                    if m:
                        attrs, name, rest = m.group(1) or "", m.group(2), m.group(3).strip()
                        if "(" not in rest or "{" in rest:
                            detail = f"[{attrs}] {rest}".strip() if attrs else rest
                            in_decl["items"].append({"name": name, "detail": detail})
                elif in_decl["kind"] == "sum":
                    m = re.match(r"^(?:\[([^\]]+)\]\s+)?([A-Za-z_][A-Za-z0-9_]*)(?:\{\})?$", stripped)
                    if m:
                        payload = m.group(1) or ""
                        name = m.group(2)
                        in_decl["items"].append({"name": name, "detail": payload or "unit"})
                elif in_decl["kind"] == "enum":
                    m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)(?:\s*=\s*(.+))?$", stripped)
                    if m:
                        in_decl["items"].append({"name": m.group(1), "detail": (m.group(2) or "").strip()})
            continue

        if stripped == "}":
            while stack and stack[-1][0] >= indent:
                stack.pop()
            continue

        ns_match = INTERFACE_NS_RE.match(line)
        if ns_match:
            ns_indent = len(ns_match.group(1))
            while stack and stack[-1][0] >= ns_indent:
                stack.pop()
            stack.append((ns_indent, "namespace", ns_match.group(2)))
            continue

        decl_match = INTERFACE_DECL_RE.match(line)
        if decl_match:
            decl_indent = len(decl_match.group(1))
            attrs = [a.strip() for a in decl_match.group(2).split(",")]
            name = decl_match.group(3)
            decl_kind = None
            for candidate in ("struct", "sum", "enum"):
                if candidate in attrs:
                    decl_kind = candidate
                    break
            if decl_kind is not None:
                prefix = "/".join(seg for _, _, seg in stack if seg)
                if name.startswith("/"):
                    full_path = name
                elif prefix:
                    full_path = f"/{prefix}/{name}"
                else:
                    full_path = f"/{name}"
                in_decl = {
                    "indent": decl_indent,
                    "kind": decl_kind,
                    "path": full_path,
                    "items": [],
                }
    return members


def normalize_signature(defn: dict[str, Any]) -> str:
    kind = defn.get("kind", "")
    name = defn.get("path", "").rsplit("/", 1)[-1]
    tparams = defn.get("templateParameters") or []
    tpart = f"<{', '.join(tparams)}>" if tparams else ""
    sig = defn.get("signature")
    if not isinstance(sig, dict):
        if kind in ("struct", "enum", "sum"):
            return f"{kind} {name}{tpart}"
        return f"{name}{tpart}"
    params = ", ".join(sig.get("parameters") or [])
    ret = sig.get("returns")
    if kind in ("struct", "enum", "sum"):
        return f"{kind} {name}{tpart}"
    return f"{name}{tpart}({params}) -> {ret}" if ret else f"{name}{tpart}({params})"


def classify_kind(defn: dict[str, Any], members: dict[str, dict[str, Any]]) -> str:
    path = defn.get("path", "")
    raw_kind = defn.get("kind", "function")
    if path in members:
        return members[path]["kind"]
    if raw_kind in ("struct", "enum", "sum"):
        return raw_kind
    # Heuristic: definitions whose parent is a capitalized type name are methods.
    parts = [p for p in path.split("/") if p]
    if len(parts) >= 2 and parts[-2] and parts[-2][0].isupper():
        return "method"
    return raw_kind if raw_kind in ("function", "method", "alias") else "function"


def format_contract(contract: Any) -> str:
    if isinstance(contract, str):
        return contract
    if isinstance(contract, dict):
        kind = contract.get("kind") or contract.get("type") or "contract"
        expr = contract.get("expression") or contract.get("text") or contract.get("condition") or ""
        return f"{kind}({expr})" if expr else str(kind)
    return str(contract)


def run_primec(primec: Path, stdlib_dir: Path, emit_mode: str, source_file: Path) -> subprocess.CompletedProcess[str]:
    env = os.environ.copy()
    env["PRIMESTRUCT_STDLIB"] = str(stdlib_dir)
    return subprocess.run(
        [str(primec), f"--emit={emit_mode}", str(source_file)],
        capture_output=True,
        text=True,
        env=env,
        timeout=30,
    )


def parse_cpp_embed(root: Path) -> list[dict[str, Any]]:
    symbols: list[dict[str, Any]] = []
    type_re = re.compile(r"^(?:template\s*<[^>]+>\s*)?(class|struct|enum class)\s+([A-Za-z_][A-Za-z0-9_]*)\b([^;{]*)([;{])")
    member_re = re.compile(r"^  (?!\s|public:|private:|protected:|friend\b|using\b|//|return\b|if\b|else\b|for\b|while\b|exportFunctionTyped\b)([A-Za-z0-9_:<>,&*\s]+?\b[A-Za-z_][A-Za-z0-9_]*\([^;]*\))\s*(?:const)?\s*(?:;|\{)")

    for rel in EMBED_HEADERS:
        header = root / rel
        if not header.is_file():
            continue
        lines = header.read_text(encoding="utf-8").splitlines()
        in_detail = False
        detail_depth = 0
        current_type: str | None = None
        current_section = "public"
        pending_comments: list[str] = []

        for lineno, raw in enumerate(lines, 1):
            stripped = raw.strip()
            if stripped.startswith("namespace detail"):
                in_detail = True
                detail_depth = 1
                pending_comments.clear()
                continue
            if in_detail:
                detail_depth += raw.count("{") - raw.count("}")
                if detail_depth <= 0:
                    in_detail = False
                continue
            if stripped.startswith("//"):
                comment = stripped.lstrip("/").strip()
                if comment:
                    pending_comments.append(comment)
                continue
            if stripped.startswith("public:"):
                current_section = "public"
                pending_comments.clear()
                continue
            if stripped.startswith(("private:", "protected:")):
                current_section = "private"
                pending_comments.clear()
                continue
            if current_type is not None and stripped.startswith("};"):
                current_type = None
                current_section = "public"
                pending_comments.clear()
                continue

            if current_type is None:
                m = type_re.match(stripped)
                if m and m.group(4) == "{":
                    tkind, tname, rest = m.group(1), m.group(2), m.group(3).strip()
                    summary = " ".join(pending_comments)
                    pending_comments.clear()
                    entry: dict[str, Any] = {
                        "module": "cpp-embed",
                        "path": f"primec::embed::{tname}",
                        "name": tname,
                        "kind": "cpp",
                        "cppKind": tkind,
                        "signature": f"{tkind} {tname}" + (f" {rest}" if rest else ""),
                        "summary": summary,
                        "effects": [],
                        "purity": "",
                        "contracts": [],
                        "fields": [],
                        "entries": [],
                        "variants": [],
                        "methods": [],
                        "source": rel,
                        "line": lineno,
                    }
                    if tkind == "enum class":
                        body_inline = stripped.split("{", 1)[1].split("}", 1)[0] if "}" in stripped else ""
                        for item in body_inline.split(","):
                            val = item.strip()
                            if val:
                                entry["entries"].append({"name": val, "detail": ""})
                    symbols.append(entry)
                    if "}" not in stripped:
                        current_type = tname
                        current_section = "public" if tkind == "struct" else "private"
                    continue
                if stripped:
                    pending_comments.clear()
            else:
                if current_section == "public":
                    mm = member_re.match(raw)
                    if mm:
                        sig = " ".join(mm.group(1).split("{", 1)[0].split())
                        summary = " ".join(pending_comments)
                        for sym in reversed(symbols):
                            if sym["name"] == current_type:
                                sym["methods"].append({"signature": sig, "summary": summary, "line": lineno})
                                break
                        pending_comments.clear()
                        continue
                if stripped:
                    pending_comments.clear()
    return symbols


def render_module_md(module_id: str, ns_summaries: dict[str, str], symbols: list[dict[str, Any]]) -> str:
    lines: list[str] = [f"# `/std/{module_id}`", ""]
    lines.append("[← API Reference Index](../README.md)")
    lines.append("")
    summary = ns_summaries.get(f"/std/{module_id}", "")
    if summary:
        lines.extend([summary, ""])

    pure_count = sum(1 for s in symbols if s.get("purity") == "pure")
    lines.append(f"**{len(symbols)}** public symbols ({pure_count} `pure`).")
    lines.append("")

    # Table of contents / summary table.
    lines.append("## Summary")
    lines.append("")
    lines.append("| Symbol | Kind | Purity | Effects | Summary |")
    lines.append("| --- | --- | --- | --- | --- |")
    for sym in symbols:
        eff = f"`effects({', '.join(sym['effects'])})`" if sym["effects"] else "`effects(none)`"
        purity = f"`{sym['purity']}`" if sym["purity"] else ""
        doc = md_escape(sym.get("summary") or "")
        lines.append(f"| `{sym['path']}` | `{sym['kind']}` | {purity} | {eff} | {doc} |")
    lines.append("")

    sections = [
        ("Structs", [s for s in symbols if s["kind"] == "struct"]),
        ("Enums", [s for s in symbols if s["kind"] == "enum"]),
        ("Sum Types", [s for s in symbols if s["kind"] == "sum"]),
        ("Functions & Methods", [s for s in symbols if s["kind"] not in ("struct", "enum", "sum")]),
    ]

    for title, items in sections:
        if not items:
            continue
        lines.append(f"## {title}")
        lines.append("")
        for sym in items:
            lines.append(f"### `{sym['path']}`")
            lines.append("")
            badges = [f"`{sym['kind']}`"]
            if sym.get("purity"):
                badges.append(f"`{sym['purity']}`")
            if sym["effects"]:
                badges.append(f"`effects({', '.join(sym['effects'])})`")
            else:
                badges.append("`effects(none)`")
            for c in sym.get("contracts") or []:
                badges.append(f"`{c}`")
            lines.append(" · ".join(badges))
            lines.append("")
            if sym.get("signature"):
                lines.extend(["```prime", sym["signature"], "```", ""])
            if sym.get("summary"):
                lines.extend([sym["summary"], ""])
            if sym.get("fields"):
                lines.extend(["| Field | Type / Default |", "| --- | --- |"])
                for f in sym["fields"]:
                    lines.append(f"| `{md_escape(f['name'])}` | `{md_escape(f['detail'])}` |")
                lines.append("")
            if sym.get("entries"):
                lines.extend(["| Entry | Value |", "| --- | --- |"])
                for e in sym["entries"]:
                    lines.append(f"| `{md_escape(e['name'])}` | `{md_escape(e['detail'])}` |")
                lines.append("")
            if sym.get("variants"):
                lines.extend(["| Variant | Payload |", "| --- | --- |"])
                for v in sym["variants"]:
                    lines.append(f"| `{md_escape(v['name'])}` | `{md_escape(v['detail'])}` |")
                lines.append("")
            if sym.get("source"):
                rel_from_std_md = f"../../../{sym['source']}"
                line_frag = f"#L{sym['line']}" if sym.get("line") else ""
                lines.append(f"Source: [`{sym['source']}:{sym['line']}`]({rel_from_std_md}{line_frag})")
                lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def render_cpp_embed_md(symbols: list[dict[str, Any]]) -> str:
    lines: list[str] = [
        "# C++ Embedding API (`primec::embed`)",
        "",
        "[← API Reference Index](README.md)",
        "",
        "Public C++ embedding surface parsed from `runtime/embed/include/primec/embed/ScriptEngine.h` and `Script.h`.",
        "",
        "| Symbol | Kind | Summary |",
        "| --- | --- | --- |",
    ]
    for sym in symbols:
        lines.append(f"| `{sym['path']}` | `{sym['cppKind']}` | {md_escape(sym.get('summary') or '')} |")
    lines.append("")
    for sym in symbols:
        lines.extend([f"## `{sym['path']}`", ""])
        if sym.get("signature"):
            lines.extend(["```cpp", sym["signature"], "```", ""])
        if sym.get("summary"):
            lines.extend([sym["summary"], ""])
        if sym.get("entries"):
            lines.extend(["| Enumerator |", "| --- |"])
            for e in sym["entries"]:
                lines.append(f"| `{md_escape(e['name'])}` |")
            lines.append("")
        if sym.get("methods"):
            lines.extend(["| Public Member | Summary |", "| --- | --- |"])
            for m in sym["methods"]:
                lines.append(f"| `{md_escape(m['signature'])}` | {md_escape(m.get('summary') or '')} |")
            lines.append("")
        rel_from_docs = f"../../{sym['source']}"
        lines.append(f"Source: [`{sym['source']}:{sym['line']}`]({rel_from_docs}#L{sym['line']})")
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def render_index_md(module_rows: list[dict[str, Any]], cpp_count: int, skipped: list[str]) -> str:
    total_syms = sum(r["symbolCount"] for r in module_rows)
    total_pure = sum(r["pureCount"] for r in module_rows)
    lines: list[str] = [
        "# PrimeStruct API Reference",
        "",
        "Compiler-backed API documentation generated from `primec --emit=outline`, `primec --emit=interface`, and the public `primec::embed` C++ headers.",
        "",
        f"- **{len(module_rows)}** stdlib modules documented (**{total_syms}** public symbols, **{total_pure}** `pure`)",
        f"- **{cpp_count}** C++ embedding types in [cpp-embed.md](cpp-embed.md)",
        "- Scoped C++ Doxygen config: [`docs/Doxyfile`](../Doxyfile)",
        "",
        "## Standard Library Modules",
        "",
        "| Module | Public Symbols | Pure |",
        "| --- | ---: | ---: |",
    ]
    for row in module_rows:
        lines.append(f"| [`/std/{row['id']}`](std/{row['id']}.md) | {row['symbolCount']} | {row['pureCount']} |")
    lines.extend([
        "",
        "## Badge Legend",
        "",
        BADGE_LEGEND.rstrip(),
        "",
        "## Regenerating",
        "",
        "```bash",
        "python3 scripts/codegen/generate_api_docs.py --root . --build-dir build-release",
        "# Verify without writing:",
        "python3 scripts/codegen/generate_api_docs.py --root . --build-dir build-release --check",
        "# Also build the searchable static HTML viewer:",
        "python3 scripts/codegen/generate_api_docs.py --root . --build-dir build-release --html-out site",
        "```",
    ])
    if skipped:
        lines.extend([
            "",
            f"> **Note:** {len(skipped)} multi-file stdlib fragment(s) are skipped when outlining standalone.",
        ])
    lines.append("")
    return "\n".join(lines)


def collect_data(root: Path, primec: Path) -> tuple[dict[str, list[dict[str, Any]]], dict[str, str], list[dict[str, Any]], list[str]]:
    stdlib_dir = root / "stdlib"
    files = discover_stdlib_files(root)
    by_module: dict[str, dict[str, dict[str, Any]]] = defaultdict(dict)
    ns_summaries: dict[str, str] = {}
    skipped: list[str] = []

    for src in files:
        rel_src = src.relative_to(root).as_posix()
        mod_id = module_id_for_file(root, src)
        try:
            out_res = run_primec(primec, stdlib_dir, "outline", src)
            if out_res.returncode != 0:
                skipped.append(rel_src)
                continue
            iface_res = run_primec(primec, stdlib_dir, "interface", src)
            members = parse_interface_members(iface_res.stdout) if iface_res.returncode == 0 else {}
            payload = json.loads(out_res.stdout)
        except Exception:
            skipped.append(rel_src)
            continue

        for defn in payload.get("definitions") or []:
            path = defn.get("path") or ""
            if defn.get("kind") == "namespace":
                doc = (defn.get("summary") or "").strip()
                if doc and path not in ns_summaries:
                    ns_summaries[path] = doc
                continue
            if defn.get("visibility") != "public":
                continue
            source_info = defn.get("source") or {}
            if source_info.get("unit") not in (None, "primary"):
                continue
            line = source_info.get("line")
            eff_obj = defn.get("effects") or {}
            declared = eff_obj.get("declared")
            inferred = eff_obj.get("inferred") or []
            effects = sorted(set((declared if isinstance(declared, list) else []) + inferred))
            kind = classify_kind(defn, members)
            member_info = members.get(path) or {}
            items = member_info.get("items") or []
            contracts = [format_contract(c) for c in (defn.get("contracts") or [])]

            sym_key = f"{path}|{normalize_signature(defn)}"
            by_module[mod_id][sym_key] = {
                "module": mod_id,
                "path": path,
                "name": path.rsplit("/", 1)[-1],
                "kind": kind,
                "signature": normalize_signature(defn),
                "summary": (defn.get("summary") or "").strip(),
                "effects": effects,
                "purity": defn.get("purity") or "",
                "purityCause": defn.get("purityCause"),
                "contracts": contracts,
                "fields": items if kind == "struct" else [],
                "entries": items if kind == "enum" else [],
                "variants": items if kind == "sum" else [],
                "source": rel_src,
                "line": line if isinstance(line, int) and line > 0 else None,
            }

    sorted_modules: dict[str, list[dict[str, Any]]] = {}
    for mod_id in sorted(by_module):
        if by_module[mod_id]:
            sorted_modules[mod_id] = sorted(
                by_module[mod_id].values(),
                key=lambda s: (s["path"], s["signature"]),
            )
    cpp_symbols = parse_cpp_embed(root)
    return sorted_modules, ns_summaries, cpp_symbols, skipped


def write_or_check(target: Path, content: str, check: bool, diffs: list[str], root: Path) -> None:
    rel = target.relative_to(root).as_posix() if target.is_relative_to(root) else str(target)
    if check:
        if not target.is_file():
            diffs.append(f"missing: {rel}")
        elif target.read_text(encoding="utf-8") != content:
            diffs.append(f"stale: {rel}")
    else:
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content, encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--primec", type=str, default=None)
    parser.add_argument("--build-dir", type=str, default="build-release")
    parser.add_argument("--out-dir", type=str, default="docs/api")
    parser.add_argument("--html-out", type=str, default=None)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    root = args.root.resolve()
    primec = resolve_primec(root, args.primec, args.build_dir)
    if not primec.is_file():
        print(f"error: primec not found at {primec}", file=sys.stderr)
        return 1

    modules, ns_summaries, cpp_symbols, skipped = collect_data(root, primec)
    out_dir = (root / args.out_dir).resolve()
    std_out = out_dir / "std"

    module_rows: list[dict[str, Any]] = []
    expected_std_files: set[str] = set()
    diffs: list[str] = []

    for mod_id, symbols in modules.items():
        pure_count = sum(1 for s in symbols if s.get("purity") == "pure")
        module_rows.append({"id": mod_id, "symbolCount": len(symbols), "pureCount": pure_count})
        filename = f"{mod_id}.md"
        expected_std_files.add(filename)
        md = render_module_md(mod_id, ns_summaries, symbols)
        write_or_check(std_out / filename, md, args.check, diffs, root)

    if std_out.is_dir():
        for existing in sorted(std_out.glob("*.md")):
            if existing.name not in expected_std_files:
                if args.check:
                    diffs.append(f"extra: {existing.relative_to(root).as_posix()}")
                else:
                    existing.unlink()

    cpp_md = render_cpp_embed_md(cpp_symbols)
    write_or_check(out_dir / "cpp-embed.md", cpp_md, args.check, diffs, root)

    readme_md = render_index_md(module_rows, len(cpp_symbols), skipped)
    write_or_check(out_dir / "README.md", readme_md, args.check, diffs, root)

    if args.html_out and not args.check:
        html_dir = (root / args.html_out).resolve()
        html_dir.mkdir(parents=True, exist_ok=True)
        viewer_src = root / "tools" / "api_doc_viewer" / "index.html"
        shutil.copy2(viewer_src, html_dir / "index.html")
        all_symbols: list[dict[str, Any]] = []
        for mod_id in sorted(modules):
            all_symbols.extend(modules[mod_id])
        all_symbols.extend(cpp_symbols)
        index_payload = {
            "modules": module_rows,
            "cppCount": len(cpp_symbols),
            "skippedCount": len(skipped),
            "symbols": all_symbols,
        }
        (html_dir / "api_index.json").write_text(
            json.dumps(index_payload, indent=2, sort_keys=False) + "\n",
            encoding="utf-8",
        )

    total_syms = sum(r["symbolCount"] for r in module_rows)
    if args.check:
        if diffs:
            print("api docs are out of date:")
            for d in diffs:
                print(f"  {d}")
            return 1
        print(f"api docs are up to date ({len(module_rows)} modules, {total_syms} stdlib symbols, {len(cpp_symbols)} cpp symbols, {len(skipped)} skipped fragments)")
        return 0

    print(f"generated api docs: {len(module_rows)} modules, {total_syms} stdlib symbols, {len(cpp_symbols)} cpp symbols, {len(skipped)} skipped fragments")
    return 0


if __name__ == "__main__":
    sys.exit(main())
