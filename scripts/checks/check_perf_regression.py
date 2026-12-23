#!/usr/bin/env python3
"""Automated runtime, compile-time, and ratcheted Wasm byte-size benchmark harness (TODO-8061).

Runs `benchmarks/*.prime` against a built `primec`/`primevm` directory and records:
  - Wasm `-O2` byte sizes with a ratcheted total budget (default <= 55,000 B)
  - `-O2` IR instruction counts parsed from `--opt-report`
  - wall-clock compile time (`primec --emit=wasm -O2`)
  - median wall-clock execution time across `vm`, `native`, and `optexe`

Deterministic self-tests live under `--self-test` and never run wall-clock timing checks.
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Any

SCHEMA_VERSION = "primestruct_perf_baseline_v1"
DEFAULT_MAX_WASM_TOTAL = 55000
DEFAULT_RUNS = 3

OPT_BEFORE_RE = re.compile(r"^instructions_before=(\d+)$", re.MULTILINE)
OPT_AFTER_RE = re.compile(r"^instructions_after=(\d+)$", re.MULTILINE)
OPT_LEVEL_RE = re.compile(r"^level=(\d+)$", re.MULTILINE)


def parse_opt_report(text: str) -> dict[str, int]:
    """Parse key instruction-count fields from `primec --opt-report` stderr output."""
    result: dict[str, int] = {}
    before_match = OPT_BEFORE_RE.search(text)
    after_match = OPT_AFTER_RE.search(text)
    level_match = OPT_LEVEL_RE.search(text)
    if before_match:
        result["instructions_before"] = int(before_match.group(1))
    if after_match:
        result["instructions_after"] = int(after_match.group(1))
    if level_match:
        result["level"] = int(level_match.group(1))
    return result


def validate_baseline(data: Any) -> list[str]:
    """Validate the schema and types of a baseline/report JSON document."""
    errors: list[str] = []
    if not isinstance(data, dict):
        return ["baseline root must be a JSON object"]
    if data.get("schema") != SCHEMA_VERSION:
        errors.append(f"unsupported schema {data.get('schema')!r} (expected {SCHEMA_VERSION!r})")
    max_total = data.get("max_wasm_total_bytes")
    if max_total is not None and (not isinstance(max_total, int) or isinstance(max_total, bool) or max_total < 0):
        errors.append("max_wasm_total_bytes must be a non-negative integer")
    benchmarks = data.get("benchmarks")
    if not isinstance(benchmarks, dict):
        errors.append("benchmarks must be a JSON object mapping name -> metrics")
        return errors
    for name, entry in sorted(benchmarks.items()):
        if not isinstance(name, str) or not name:
            errors.append(f"invalid benchmark name: {name!r}")
            continue
        if not isinstance(entry, dict):
            errors.append(f"benchmark {name!r} metrics must be a JSON object")
            continue
        wasm_bytes = entry.get("wasm_bytes")
        if not isinstance(wasm_bytes, int) or isinstance(wasm_bytes, bool) or wasm_bytes < 0:
            errors.append(f"benchmark {name!r} wasm_bytes must be a non-negative integer")
        for key in ("ir_instructions_before", "ir_instructions_after"):
            val = entry.get(key)
            if val is not None and (not isinstance(val, int) or isinstance(val, bool) or val < 0):
                errors.append(f"benchmark {name!r} {key} must be a non-negative integer")
        compile_sec = entry.get("compile_seconds")
        if compile_sec is not None and (
            not isinstance(compile_sec, (int, float)) or isinstance(compile_sec, bool) or compile_sec < 0.0
        ):
            errors.append(f"benchmark {name!r} compile_seconds must be a non-negative number")
        exec_map = entry.get("exec_median_seconds")
        if exec_map is not None:
            if not isinstance(exec_map, dict):
                errors.append(f"benchmark {name!r} exec_median_seconds must be a JSON object")
            else:
                for backend, sec in exec_map.items():
                    if sec is not None and (
                        not isinstance(sec, (int, float)) or isinstance(sec, bool) or sec < 0.0
                    ):
                        errors.append(
                            f"benchmark {name!r} exec_median_seconds[{backend!r}] must be a non-negative number"
                        )
    return errors


def compute_totals(benchmarks: dict[str, dict[str, Any]]) -> dict[str, int]:
    """Sum deterministic size and instruction totals across benchmarks."""
    wasm_total = sum(int(entry.get("wasm_bytes", 0)) for entry in benchmarks.values())
    ir_before_total = sum(
        int(entry["ir_instructions_before"])
        for entry in benchmarks.values()
        if entry.get("ir_instructions_before") is not None
    )
    ir_after_total = sum(
        int(entry["ir_instructions_after"])
        for entry in benchmarks.values()
        if entry.get("ir_instructions_after") is not None
    )
    return {
        "wasm_bytes": wasm_total,
        "ir_instructions_before": ir_before_total,
        "ir_instructions_after": ir_after_total,
    }


def evaluate_regressions(
    current: dict[str, Any],
    baseline: dict[str, Any] | None,
    *,
    max_wasm_total: int = DEFAULT_MAX_WASM_TOTAL,
    max_regression_pct: float | None = None,
    check_budget: bool = False,
) -> list[str]:
    """Check current metrics against ratcheted Wasm budget and optional timing regression limits."""
    failures: list[str] = []
    cur_errors = validate_baseline(current)
    if cur_errors:
        return [f"invalid current report: {err}" for err in cur_errors]
    if baseline is not None:
        base_errors = validate_baseline(baseline)
        if base_errors:
            return [f"invalid baseline: {err}" for err in base_errors]

    cur_benchmarks: dict[str, dict[str, Any]] = current["benchmarks"]
    cur_totals = compute_totals(cur_benchmarks)

    if check_budget and cur_totals["wasm_bytes"] > max_wasm_total:
        failures.append(
            f"total Wasm -O2 size {cur_totals['wasm_bytes']} B exceeds ratcheted budget {max_wasm_total} B"
        )

    if baseline is not None and max_regression_pct is not None:
        factor = 1.0 + (max_regression_pct / 100.0)
        base_benchmarks: dict[str, dict[str, Any]] = baseline["benchmarks"]
        for name, cur_entry in sorted(cur_benchmarks.items()):
            base_entry = base_benchmarks.get(name)
            if base_entry is None:
                continue
            cur_compile = cur_entry.get("compile_seconds")
            base_compile = base_entry.get("compile_seconds")
            if cur_compile is not None and base_compile is not None and base_compile > 0.0:
                allowed = base_compile * factor
                if cur_compile > allowed:
                    pct = ((cur_compile / base_compile) - 1.0) * 100.0
                    failures.append(
                        f"{name} compile_seconds regression: {cur_compile:.6f}s vs baseline "
                        f"{base_compile:.6f}s (+{pct:.1f}%, max +{max_regression_pct:.1f}%)"
                    )
            cur_exec = cur_entry.get("exec_median_seconds") or {}
            base_exec = base_entry.get("exec_median_seconds") or {}
            for backend, cur_sec in sorted(cur_exec.items()):
                base_sec = base_exec.get(backend)
                if cur_sec is not None and base_sec is not None and base_sec > 0.0:
                    allowed = base_sec * factor
                    if cur_sec > allowed:
                        pct = ((cur_sec / base_sec) - 1.0) * 100.0
                        failures.append(
                            f"{name} exec[{backend}] regression: {cur_sec:.6f}s vs baseline "
                            f"{base_sec:.6f}s (+{pct:.1f}%, max +{max_regression_pct:.1f}%)"
                        )
    return failures


def native_backend_supported() -> bool:
    system = platform.system()
    machine = platform.machine()
    if system == "Darwin" and machine in ("arm64", "aarch64"):
        return True
    if system == "Linux" and machine in ("x86_64", "amd64"):
        return True
    return False


def measure_median_seconds(cmd: list[str], runs: int) -> float | None:
    """Run a command once to warm/validate, then measure median wall-clock seconds over `runs`."""
    check = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if check.returncode != 0:
        return None
    samples: list[float] = []
    for _ in range(max(1, runs)):
        start = time.perf_counter()
        proc = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        elapsed = time.perf_counter() - start
        if proc.returncode != 0:
            return None
        samples.append(elapsed)
    return round(float(statistics.median(samples)), 6)


def collect_benchmarks(
    repo_root: Path,
    build_dir: Path,
    *,
    runs: int,
    skip_exec: bool,
    wasm_only: bool,
    max_wasm_total: int,
) -> dict[str, Any]:
    """Run `benchmarks/*.prime` and gather Wasm sizes, IR counts, compile and exec timings."""
    primec = build_dir / "primec"
    primevm = build_dir / "primevm"
    if not primec.is_file() or not os.access(primec, os.X_OK):
        raise SystemExit(f"[check_perf_regression] ERROR: primec not found: {primec}")
    run_exec = not skip_exec and not wasm_only
    if run_exec and (not primevm.is_file() or not os.access(primevm, os.X_OK)):
        raise SystemExit(f"[check_perf_regression] ERROR: primevm not found: {primevm}")

    bench_dir = repo_root / "benchmarks"
    sources = sorted(bench_dir.glob("*.prime"))
    if not sources:
        raise SystemExit(f"[check_perf_regression] ERROR: no *.prime files found in {bench_dir}")

    run_native = run_exec and native_backend_supported()
    run_optexe = False
    benchmarks: dict[str, dict[str, Any]] = {}

    with tempfile.TemporaryDirectory(prefix="primestruct_perf_") as tmp:
        tmp_dir = Path(tmp)
        if run_exec:
            probe_src = sources[0]
            probe_out = tmp_dir / "optexe_probe"
            probe = subprocess.run(
                [str(primec), "--emit=optexe", "-O2", str(probe_src), "-o", str(probe_out), "--entry", "/main"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            run_optexe = probe.returncode == 0

        for src in sources:
            name = src.stem
            wasm_out = tmp_dir / f"{name}.wasm"
            cmd = [
                str(primec),
                "--emit=wasm",
                "-O2",
                "--opt-report",
                str(src),
                "-o",
                str(wasm_out),
                "--entry",
                "/main",
            ]
            start = time.perf_counter()
            proc = subprocess.run(cmd, capture_output=True, text=True)
            compile_seconds = round(time.perf_counter() - start, 6)
            if proc.returncode != 0:
                raise SystemExit(
                    f"[check_perf_regression] ERROR: wasm -O2 compile failed for {src.name}:\n{proc.stderr.strip()}"
                )
            opt_info = parse_opt_report(proc.stderr)
            entry: dict[str, Any] = {
                "source": f"benchmarks/{src.name}",
                "wasm_bytes": int(wasm_out.stat().st_size),
                "ir_instructions_before": opt_info.get("instructions_before"),
                "ir_instructions_after": opt_info.get("instructions_after"),
                "compile_seconds": compile_seconds,
            }
            if run_exec:
                exec_times: dict[str, float | None] = {}
                vm_sec = measure_median_seconds([str(primevm), str(src), "--entry", "/main"], runs)
                if vm_sec is not None:
                    exec_times["vm"] = vm_sec
                if run_native:
                    native_out = tmp_dir / f"{name}_native"
                    nat_build = subprocess.run(
                        [str(primec), "--emit=native", "-O2", str(src), "-o", str(native_out), "--entry", "/main"],
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                    if nat_build.returncode == 0:
                        nat_sec = measure_median_seconds([str(native_out)], runs)
                        if nat_sec is not None:
                            exec_times["native"] = nat_sec
                if run_optexe:
                    optexe_out = tmp_dir / f"{name}_optexe"
                    opt_build = subprocess.run(
                        [str(primec), "--emit=optexe", "-O2", str(src), "-o", str(optexe_out), "--entry", "/main"],
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                    if opt_build.returncode == 0:
                        opt_sec = measure_median_seconds([str(optexe_out)], runs)
                        if opt_sec is not None:
                            exec_times["optexe"] = opt_sec
                entry["exec_median_seconds"] = exec_times
            benchmarks[name] = entry

    totals = compute_totals(benchmarks)
    return {
        "schema": SCHEMA_VERSION,
        "platform": {
            "system": platform.system(),
            "machine": platform.machine(),
        },
        "opt_level": "O2",
        "runs": int(runs),
        "max_wasm_total_bytes": int(max_wasm_total),
        "totals": totals,
        "benchmarks": benchmarks,
    }


def load_json(path: Path) -> dict[str, Any]:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except Exception as exc:
        raise SystemExit(f"[check_perf_regression] ERROR: failed to read {path}: {exc}") from exc


def write_json(path: Path, payload: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def print_summary(report: dict[str, Any], baseline: dict[str, Any] | None, max_wasm_total: int) -> None:
    benchmarks: dict[str, dict[str, Any]] = report["benchmarks"]
    base_benchmarks: dict[str, dict[str, Any]] = baseline["benchmarks"] if baseline else {}
    totals = report["totals"]
    print(f"PrimeStruct perf summary (schema={report['schema']}, platform={report['platform']['system']}/{report['platform']['machine']})")
    header = f"{'benchmark':<14} {'wasm(B)':>9} {'delta':>8} {'ir_before':>10} {'ir_after':>9} {'compile(s)':>11} {'vm(s)':>9} {'native(s)':>10} {'optexe(s)':>10}"
    print(header)
    print("-" * len(header))
    for name in sorted(benchmarks):
        item = benchmarks[name]
        base = base_benchmarks.get(name, {})
        wasm_b = item["wasm_bytes"]
        if "wasm_bytes" in base:
            diff = wasm_b - int(base["wasm_bytes"])
            delta = f"{diff:+d}"
        else:
            delta = "-"
        ir_b = "-" if item.get("ir_instructions_before") is None else str(item["ir_instructions_before"])
        ir_a = "-" if item.get("ir_instructions_after") is None else str(item["ir_instructions_after"])
        comp = "-" if item.get("compile_seconds") is None else f"{item['compile_seconds']:.4f}"
        exec_map = item.get("exec_median_seconds") or {}
        vm_s = "-" if exec_map.get("vm") is None else f"{exec_map['vm']:.4f}"
        nat_s = "-" if exec_map.get("native") is None else f"{exec_map['native']:.4f}"
        opt_s = "-" if exec_map.get("optexe") is None else f"{exec_map['optexe']:.4f}"
        print(f"{name:<14} {wasm_b:>9d} {delta:>8} {ir_b:>10} {ir_a:>9} {comp:>11} {vm_s:>9} {nat_s:>10} {opt_s:>10}")
    print("-" * len(header))
    base_total = baseline.get("totals", {}).get("wasm_bytes") if baseline else None
    total_delta = f"{totals['wasm_bytes'] - int(base_total):+d}" if base_total is not None else "-"
    print(
        f"{'TOTAL':<14} {totals['wasm_bytes']:>9d} {total_delta:>8} "
        f"{totals['ir_instructions_before']:>10d} {totals['ir_instructions_after']:>9d} "
        f"(budget <= {max_wasm_total} B)"
    )


def run_self_test() -> int:
    """Deterministic unit tests using synthetic data (no compiler invocation or wall-clock timing)."""
    failures: list[str] = []

    def expect(cond: bool, msg: str) -> None:
        if not cond:
            failures.append(msg)

    # 1. Opt-report parsing
    sample_report = (
        "optimization_report_v1\n"
        "level=2\n"
        "selected_passes=fold,dce\n"
        "instructions_before=420\n"
        "instructions_after=137\n"
        "round 1 fold: 420 -> 200 changed\n"
    )
    parsed = parse_opt_report(sample_report)
    expect(parsed == {"instructions_before": 420, "instructions_after": 137, "level": 2},
           f"unexpected parse_opt_report output: {parsed}")
    expect(parse_opt_report("unrelated stderr\n") == {}, "empty opt-report should yield empty dict")

    # 2. Schema validation
    base = {
        "schema": SCHEMA_VERSION,
        "platform": {"system": "Darwin", "machine": "arm64"},
        "opt_level": "O2",
        "runs": 3,
        "max_wasm_total_bytes": 55000,
        "totals": {"wasm_bytes": 52000, "ir_instructions_before": 1000, "ir_instructions_after": 400},
        "benchmarks": {
            "alpha": {
                "source": "benchmarks/alpha.prime",
                "wasm_bytes": 20000,
                "ir_instructions_before": 400,
                "ir_instructions_after": 150,
                "compile_seconds": 0.100,
                "exec_median_seconds": {"vm": 0.050, "native": 0.010, "optexe": 0.008},
            },
            "beta": {
                "source": "benchmarks/beta.prime",
                "wasm_bytes": 32000,
                "ir_instructions_before": 600,
                "ir_instructions_after": 250,
                "compile_seconds": 0.200,
                "exec_median_seconds": {"vm": 0.100, "native": 0.020, "optexe": 0.015},
            },
        },
    }
    expect(validate_baseline(base) == [], f"valid baseline failed validation: {validate_baseline(base)}")
    expect(bool(validate_baseline({"schema": "wrong", "benchmarks": {}})), "wrong schema must fail validation")
    expect(bool(validate_baseline({"schema": SCHEMA_VERSION, "benchmarks": {"x": {"wasm_bytes": -1}}})),
           "negative wasm_bytes must fail validation")
    expect(bool(validate_baseline({"schema": SCHEMA_VERSION, "benchmarks": "not-a-dict"})),
           "non-dict benchmarks must fail validation")

    # 3. Budget enforcement
    expect(evaluate_regressions(base, base, max_wasm_total=52000, check_budget=True) == [],
           "exact budget match should pass")
    over_budget = evaluate_regressions(base, base, max_wasm_total=51999, check_budget=True)
    expect(len(over_budget) == 1 and "exceeds ratcheted budget" in over_budget[0],
           f"over-budget case should fail cleanly, got: {over_budget}")

    # 4. Timing regression detection
    slower = json.loads(json.dumps(base))
    slower["benchmarks"]["alpha"]["compile_seconds"] = 0.130  # +30%
    slower["benchmarks"]["beta"]["exec_median_seconds"]["native"] = 0.025  # +25%
    expect(evaluate_regressions(slower, base, max_regression_pct=35.0) == [],
           "timing within max_regression_pct should pass")
    reg = evaluate_regressions(slower, base, max_regression_pct=20.0)
    expect(len(reg) == 2, f"expected 2 timing regressions, got: {reg}")
    expect(any("alpha compile_seconds" in msg for msg in reg), "missing compile_seconds regression")
    expect(any("beta exec[native]" in msg for msg in reg), "missing exec[native] regression")

    # 5. JSON round-trip and totals calculation
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "baseline.json"
        write_json(path, base)
        loaded = load_json(path)
        expect(loaded == base, "JSON round-trip mismatch")
        expect(compute_totals(loaded["benchmarks"]) == base["totals"], "compute_totals mismatch")

    # 6. New benchmark absent from baseline does not crash regression check
    with_new = json.loads(json.dumps(base))
    with_new["benchmarks"]["gamma"] = {"wasm_bytes": 1000, "compile_seconds": 0.05}
    expect(evaluate_regressions(with_new, base, max_wasm_total=55000, max_regression_pct=10.0, check_budget=True) == [],
           "new benchmark under total budget should pass")

    if failures:
        print("[check_perf_regression] self-test FAILED:", file=sys.stderr)
        for msg in failures:
            print(f"  - {msg}", file=sys.stderr)
        return 1
    print("[check_perf_regression] self-test passed (6 groups)")
    return 0


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="PrimeStruct performance & Wasm byte-size regression harness.")
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2],
                        help="Repository root directory.")
    parser.add_argument("--build-dir", type=Path, default=None,
                        help="CMake build directory containing primec (and primevm).")
    parser.add_argument("--runs", type=int, default=DEFAULT_RUNS,
                        help=f"Execution timing runs per backend for median (default: {DEFAULT_RUNS}).")
    parser.add_argument("--skip-exec", action="store_true",
                        help="Skip executing VM/native/optexe benchmarks.")
    parser.add_argument("--wasm-only", action="store_true",
                        help="Only compile benchmarks to Wasm -O2 (implies --skip-exec).")
    parser.add_argument("--json", action="store_true",
                        help="Emit report as JSON to stdout.")
    parser.add_argument("--baseline", type=Path, default=None,
                        help="Baseline JSON path for comparison and optional regression checking.")
    parser.add_argument("--update-baseline", type=Path, default=None,
                        help="Write collected results to this baseline JSON path.")
    parser.add_argument("--check-budget", action="store_true",
                        help="Fail if total Wasm -O2 bytes exceed --max-wasm-total.")
    parser.add_argument("--max-wasm-total", type=int, default=DEFAULT_MAX_WASM_TOTAL,
                        help=f"Ratcheted total Wasm -O2 byte budget (default: {DEFAULT_MAX_WASM_TOTAL}).")
    parser.add_argument("--max-regression-pct", type=float, default=None,
                        help="Optional max allowed timing regression percentage vs --baseline.")
    parser.add_argument("--self-test", action="store_true",
                        help="Run deterministic synthetic self-tests without compiling benchmarks.")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.self_test:
        return run_self_test()

    if args.runs < 1:
        print("[check_perf_regression] ERROR: --runs must be >= 1", file=sys.stderr)
        return 2
    if args.max_wasm_total < 0:
        print("[check_perf_regression] ERROR: --max-wasm-total must be >= 0", file=sys.stderr)
        return 2
    if args.max_regression_pct is not None and args.max_regression_pct < 0.0:
        print("[check_perf_regression] ERROR: --max-regression-pct must be >= 0", file=sys.stderr)
        return 2

    repo_root = args.repo_root.resolve()
    build_dir = (args.build_dir or (repo_root / "build-release")).resolve()

    baseline: dict[str, Any] | None = None
    if args.baseline is not None:
        baseline = load_json(args.baseline)
        base_errors = validate_baseline(baseline)
        if base_errors:
            print("[check_perf_regression] ERROR: invalid baseline:", file=sys.stderr)
            for err in base_errors:
                print(f"  - {err}", file=sys.stderr)
            return 2

    report = collect_benchmarks(
        repo_root,
        build_dir,
        runs=args.runs,
        skip_exec=args.skip_exec,
        wasm_only=args.wasm_only,
        max_wasm_total=args.max_wasm_total,
    )

    if args.update_baseline is not None:
        write_json(args.update_baseline, report)

    failures = evaluate_regressions(
        report,
        baseline,
        max_wasm_total=args.max_wasm_total,
        max_regression_pct=args.max_regression_pct,
        check_budget=args.check_budget,
    )

    if args.json:
        print(json.dumps(report, indent=2, sort_keys=True))
    else:
        print_summary(report, baseline, args.max_wasm_total)
        if args.update_baseline is not None:
            print(f"Updated baseline: {args.update_baseline}")

    if failures:
        print("[check_perf_regression] FAILED:", file=sys.stderr)
        for msg in failures:
            print(f"  - {msg}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
