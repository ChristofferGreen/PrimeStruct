#!/usr/bin/env python3
"""Deterministic differential source-level fuzzer for PrimeStruct.

Generates seeded PrimeStruct programs covering i32/i64/u64/f32/f64 arithmetic,
comparisons, branches, while/repeat loops, structs, and multi-function calls,
and compares exit code and stdout across:
  - VM (-O0)
  - VM (-O2)
  - Native (-O2) on supported hosts (macOS arm64 / Linux x86_64)
  - Wasm (-O2 via scripts/checks/run_wasm_node.js) when --wasm is passed

Usage:
    python3 scripts/checks/differential_source_fuzz.py --build-dir build-release \\
        [--count 40] [--seed 1] [--wasm] [--jobs 4] [--keep-dir DIR]

Exit status 0 when 0 differing and 0 crashes; 1 otherwise.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import os
import platform
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

MASK64 = (1 << 64) - 1
TIMEOUT_SECONDS = 30


class SplitMix64:
    def __init__(self, seed: int) -> None:
        self.state = seed & MASK64

    def next(self) -> int:
        self.state = (self.state + 0x9E3779B97F4A7C15) & MASK64
        z = self.state
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
        return (z ^ (z >> 31)) & MASK64

    def range(self, bound: int) -> int:
        return 0 if bound <= 0 else (self.next() % bound)

    def signed_range(self, lo: int, hi: int) -> int:
        return lo + self.range(hi - lo + 1)

    def coin(self) -> bool:
        return (self.next() & 1) != 0


def int_bin_op(rng: SplitMix64) -> str:
    return ("plus", "minus", "multiply", "divide")[rng.range(4)]


def cmp_op(rng: SplitMix64) -> str:
    return ("less_than", "greater_than", "equal", "not_equal", "less_equal", "greater_equal")[
        rng.range(6)
    ]


def float_lit(rng: SplitMix64, is_f64: bool) -> str:
    values = ("0.5", "1.0", "1.25", "1.5", "2.0", "2.5", "3.0", "4.0")
    return values[rng.range(len(values))] + ("f64" if is_f64 else "f32")


def generate_program(seed: int) -> str:
    rng = SplitMix64(seed ^ 0x517CC1B727220A95)

    p_a = rng.signed_range(1, 29)
    p_b = rng.signed_range(1, 29)
    p_c = rng.signed_range(1, 17)
    u_init = 1000 + rng.range(50000)
    u_step = 3 + rng.range(97)
    while_limit = rng.signed_range(2, 6)
    repeat_count = rng.signed_range(2, 5)
    op_i32_a = int_bin_op(rng)
    op_i32_b = int_bin_op(rng)
    op_i64 = int_bin_op(rng)
    op_u64 = int_bin_op(rng)
    cmp1 = cmp_op(rng)
    cmp2 = cmp_op(rng)
    cmp_f = cmp_op(rng)
    f32_a = float_lit(rng, False)
    f32_b = float_lit(rng, False)
    f64_a = float_lit(rng, True)
    f64_b = float_lit(rng, True)
    div_i32 = rng.signed_range(2, 7)
    div_i64 = rng.signed_range(2, 11)
    div_u64 = 2 + rng.range(11)
    flip_branch = rng.coin()

    rhs_i32_a = f"{div_i32}i32" if op_i32_a == "divide" else f"{rng.signed_range(1, 13)}i32"
    rhs_i32_b = f"{div_i32}i32" if op_i32_b == "divide" else "y"
    rhs_i64 = f"{div_i64}i64" if op_i64 == "divide" else "b"
    rhs_u64 = f"{div_u64}u64" if op_u64 == "divide" else "b"

    return f"""[struct]
Pair() {{
  [i32 mut] a{{{p_a}i32}}
  [i64 mut] b{{{p_b}i64}}
  [f64 mut] c{{{f64_a}}}
}}

[return<i32>]
mix_i32([i32] x, [i32] y) {{
  [i32 mut] acc{{{op_i32_a}(x, {rhs_i32_a})}}
  if({cmp1}(acc, y)) {{
    acc = plus(acc, {op_i32_b}(x, {rhs_i32_b}))
  }} else {{
    acc = minus(acc, {rng.signed_range(1, 9)}i32)
  }}
  return(acc)
}}

[return<i64>]
mix_i64([i64] a, [i64] b) {{
  [i64 mut] acc{{{op_i64}(a, {rhs_i64})}}
  [i32 mut] i{{0i32}}
  while(less_than(i, {while_limit}i32)) {{
    acc = plus(acc, convert<i64>(i))
    acc = plus(acc, {p_c}i64)
    i = plus(i, 1i32)
  }}
  return(acc)
}}

[return<u64>]
mix_u64([u64] a, [u64] b) {{
  [u64 mut] acc{{{op_u64}(a, {rhs_u64})}}
  repeat({repeat_count}i32) {{
    acc = plus(acc, {u_step}u64)
  }}
  if({cmp2}(acc, a)) {{
    acc = plus(acc, 7u64)
  }} else {{
    acc = plus(acc, 3u64)
  }}
  return(acc)
}}

[return<i32>]
mix_floats([f32] x, [f64] y) {{
  [f32] fx{{plus(multiply(x, {f32_b}), {f32_a})}}
  [f64] fy{{divide(plus(y, {f64_b}), 2.0f64)}}
  [i32 mut] score{{0i32}}
  if({cmp_f}(convert<f64>(fx), fy)) {{
    score = plus(convert<i32>(multiply(fx, 4.0f32)), {"11i32" if flip_branch else "5i32"})
  }} else {{
    score = plus(convert<i32>(multiply(fy, 4.0f64)), {"3i32" if flip_branch else "17i32"})
  }}
  return(score)
}}

[return<i32>]
eval_pair([Pair] p, [i32] k) {{
  [i32] s1{{mix_i32(p.a, k)}}
  [i64] s2{{mix_i64(p.b, convert<i64>(k))}}
  [u64] s3{{mix_u64({u_init}u64, convert<u64>(plus(k, 11i32)))}}
  [i32] s4{{mix_floats({f32_a}, p.c)}}
  [i32] part1{{plus(s1, s4)}}
  [i32] part2{{plus(convert<i32>(minus(s2, multiply(divide(s2, 1000i64), 1000i64))), convert<i32>(minus(s3, multiply(divide(s3, 1000u64), 1000u64))))}}
  return(plus(part1, part2))
}}

[return<int> effects(io_out)]
main() {{
  [Pair mut] p{{Pair{{}}}}
  p.a = plus(p.a, {rng.signed_range(1, 15)}i32)
  p.b = plus(p.b, {rng.signed_range(1, 19)}i64)
  p.c = plus(p.c, {f64_b})
  [i32 mut] total{{eval_pair(p, {p_c}i32)}}
  if(less_than(total, 0i32)) {{
    total = minus(0i32, total)
  }}
  print_line(total)
  return(minus(total, multiply(divide(total, 125i32), 125i32)))
}}
"""


def scratch_env(work_dir: Path) -> dict[str, str]:
    env = dict(os.environ)
    env["TMPDIR"] = str(work_dir)
    return env


def run_cmd(cmd: list[str], cwd: Path, env: dict[str, str]) -> tuple[int, str, str]:
    try:
        completed = subprocess.run(
            cmd,
            cwd=cwd,
            capture_output=True,
            timeout=TIMEOUT_SECONDS,
            env=env,
        )
    except subprocess.TimeoutExpired:
        return (-999, "", "timeout")
    return (
        completed.returncode,
        completed.stdout.decode("utf-8", errors="replace"),
        completed.stderr.decode("utf-8", errors="replace"),
    )


def native_supported() -> bool:
    machine = platform.machine().lower()
    system = platform.system().lower()
    return (system == "darwin" and machine in ("arm64", "aarch64")) or (
        system == "linux" and machine in ("x86_64", "amd64")
    )


def check_seed(
    seed: int,
    build_dir: Path,
    work_dir: Path,
    root: Path,
    use_native: bool,
    use_wasm: bool,
    node_bin: str | None,
) -> tuple[int, str, str]:
    src_path = work_dir / f"seed_{seed}.prime"
    src_path.write_text(generate_program(seed), encoding="utf-8")
    env = scratch_env(work_dir)

    vm0 = run_cmd([str(build_dir / "primevm"), str(src_path), "--entry", "/main", "-O0"], build_dir, env)
    if vm0[0] < 0 or vm0[0] > 125 or not vm0[1]:
        return (seed, "crash", f"VM -O0 failed (exit={vm0[0]}): {vm0[2].strip()}")

    vm2 = run_cmd([str(build_dir / "primevm"), str(src_path), "--entry", "/main", "-O2"], build_dir, env)
    if vm2[0] < 0:
        return (seed, "crash", f"VM -O2 crashed/timed out (exit={vm2[0]}): {vm2[2].strip()}")
    if (vm2[0], vm2[1]) != (vm0[0], vm0[1]):
        return (seed, "diff", f"VM -O2 differs from VM -O0: {(vm0[0], vm0[1])!r} -> {(vm2[0], vm2[1])!r}")

    if use_native:
        native_bin = work_dir / f"seed_{seed}.native"
        nat_c = run_cmd(
            [str(build_dir / "primec"), str(src_path), "--emit=native", "-O2", "--entry", "/main", "-o", str(native_bin)],
            build_dir,
            env,
        )
        if nat_c[0] != 0:
            return (seed, "crash", f"native -O2 compile failed (exit={nat_c[0]}): {nat_c[2].strip()}")
        nat_r = run_cmd([str(native_bin)], build_dir, env)
        native_bin.unlink(missing_ok=True)
        if nat_r[0] < 0:
            return (seed, "crash", f"native -O2 crashed/timed out (exit={nat_r[0]}): {nat_r[2].strip()}")
        if (nat_r[0], nat_r[1]) != (vm0[0], vm0[1]):
            return (seed, "diff", f"native -O2 differs from VM -O0: {(vm0[0], vm0[1])!r} -> {(nat_r[0], nat_r[1])!r}")

    if use_wasm and node_bin is not None:
        wasm_path = work_dir / f"seed_{seed}.wasm"
        wasm_c = run_cmd(
            [str(build_dir / "primec"), str(src_path), "--emit=wasm", "-O2", "--entry", "/main", "-o", str(wasm_path)],
            build_dir,
            env,
        )
        if wasm_c[0] != 0:
            return (seed, "crash", f"wasm -O2 compile failed (exit={wasm_c[0]}): {wasm_c[2].strip()}")
        wasm_r = run_cmd([node_bin, str(root / "scripts" / "checks" / "run_wasm_node.js"), str(wasm_path)], build_dir, env)
        wasm_path.unlink(missing_ok=True)
        if wasm_r[0] < 0:
            return (seed, "crash", f"wasm -O2 crashed/timed out (exit={wasm_r[0]}): {wasm_r[2].strip()}")
        if (wasm_r[0], wasm_r[1]) != (vm0[0], vm0[1]):
            return (seed, "diff", f"wasm -O2 differs from VM -O0: {(vm0[0], vm0[1])!r} -> {(wasm_r[0], wasm_r[1])!r}")

    return (seed, "ok", "")


def main() -> int:
    parser = argparse.ArgumentParser(description="Deterministic differential source-level PrimeStruct fuzzer")
    parser.add_argument("--build-dir", type=Path, default=Path("build-release"))
    parser.add_argument("--count", type=int, default=40)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--wasm", action="store_true", help="Also compare wasm -O2 via node")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--keep-dir", type=Path, default=None)
    args = parser.parse_args()

    root = Path(__file__).resolve().parents[2]
    build_dir = args.build_dir.resolve()
    if not (build_dir / "primec").is_file() or not (build_dir / "primevm").is_file():
        print(f"error: missing primec/primevm in {build_dir}", file=sys.stderr)
        return 2

    node_bin = shutil.which("node") if args.wasm else None
    if args.wasm and node_bin is None:
        print("warning: --wasm requested but node was not found on PATH; skipping wasm", file=sys.stderr)

    use_native = native_supported()
    use_wasm = args.wasm and node_bin is not None

    if args.keep_dir is not None:
        work_dir = args.keep_dir.resolve()
        work_dir.mkdir(parents=True, exist_ok=True)
        cleanup = False
    else:
        work_dir = Path(tempfile.mkdtemp(prefix="primestruct-source-fuzz-"))
        cleanup = True

    seeds = [args.seed + i for i in range(max(0, args.count))]
    matched = 0
    differing = 0
    crashes = 0
    problems: list[str] = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futures = [
            pool.submit(check_seed, s, build_dir, work_dir, root, use_native, use_wasm, node_bin)
            for s in seeds
        ]
        for fut in concurrent.futures.as_completed(futures):
            seed, status, detail = fut.result()
            if status == "ok":
                matched += 1
            elif status == "diff":
                differing += 1
                problems.append(f"seed {seed}: DIFF: {detail}")
            else:
                crashes += 1
                problems.append(f"seed {seed}: CRASH: {detail}")

    if cleanup and not problems:
        shutil.rmtree(work_dir, ignore_errors=True)

    backends = ["vm-O0", "vm-O2"]
    if use_native:
        backends.append("native-O2")
    if use_wasm:
        backends.append("wasm-O2")

    print(
        f"differential_source_fuzz: tested={len(seeds)} matched={matched} "
        f"differing={differing} crashes={crashes} seed_start={args.seed} "
        f"backends={','.join(backends)}"
    )
    if problems:
        for line in sorted(problems):
            print(f"  {line}")
        print(f"sources kept in: {work_dir}")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
