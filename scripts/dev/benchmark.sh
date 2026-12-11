#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build-debug"
RUNS="${BENCH_RUNS:-5}"
BENCH_DIR="${BENCH_DIR:-}"
COMPILE_RUNS="${BENCH_COMPILE_RUNS:-}"
COMPILE_LINES="${BENCH_COMPILE_LINES:-100000}"
REPORT_JSON="${BENCH_REPORT_JSON:-}"
BASELINE_JSON="${BENCH_BASELINE_JSON:-}"
MAX_REGRESSION_RATIO="${BENCH_MAX_REGRESSION_RATIO:-1.25}"
SIZE_REGRESSION_RATIO="${BENCH_SIZE_REGRESSION_RATIO:-1.05}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --build-dir)
      BUILD_DIR="$2"
      shift 2
      ;;
    --runs)
      RUNS="$2"
      shift 2
      ;;
    --bench-dir)
      BENCH_DIR="$2"
      shift 2
      ;;
    --report-json)
      REPORT_JSON="$2"
      shift 2
      ;;
    --baseline-json)
      BASELINE_JSON="$2"
      shift 2
      ;;
    --max-regression-ratio)
      MAX_REGRESSION_RATIO="$2"
      shift 2
      ;;
    --size-regression-ratio)
      SIZE_REGRESSION_RATIO="$2"
      shift 2
      ;;
    *)
      echo "Unknown arg: $1" >&2
      exit 2
      ;;
  esac
 done

# The script changes directory while it runs, so every path the caller gave relative to the
# caller's directory becomes absolute here, before anything else uses it.
absolute_path() {
  case "$1" in
    "") printf '%s' "" ;;
    /*) printf '%s' "$1" ;;
    *) printf '%s/%s' "$PWD" "${1#./}" ;;
  esac
}
BUILD_DIR="$(absolute_path "$BUILD_DIR")"
BENCH_DIR="$(absolute_path "$BENCH_DIR")"
REPORT_JSON="$(absolute_path "$REPORT_JSON")"
BASELINE_JSON="$(absolute_path "$BASELINE_JSON")"

if [[ -z "$BENCH_DIR" ]]; then
  BENCH_DIR="$BUILD_DIR/benchmarks"
fi
if [[ -z "$COMPILE_RUNS" ]]; then
  COMPILE_RUNS="$RUNS"
fi
if [[ -n "$BASELINE_JSON" && -z "$REPORT_JSON" ]]; then
  REPORT_JSON="$BENCH_DIR/benchmark_report.json"
fi

PRIMEC_BIN="$BUILD_DIR/primec"
if [[ ! -x "$PRIMEC_BIN" ]]; then
  echo "[benchmark.sh] ERROR: primec not found: $PRIMEC_BIN" >&2
  exit 2
fi

PRIMEVM_BIN="$(cd "$BUILD_DIR" && pwd)/primevm"
if [[ ! -x "$PRIMEVM_BIN" ]]; then
  echo "[benchmark.sh] ERROR: primevm not found: $PRIMEVM_BIN" >&2
  exit 2
fi

RUN_NATIVE=0
machine="$(uname -m)"
if [[ "$(uname -s)" == "Darwin" ]]; then
  if [[ "$machine" == "arm64" || "$machine" == "aarch64" ]]; then
    RUN_NATIVE=1
  fi
elif [[ "$(uname -s)" == "Linux" ]]; then
  if [[ "$machine" == "x86_64" || "$machine" == "amd64" ]]; then
    RUN_NATIVE=1
  fi
fi

CC="${CC:-cc}"
CXX="${CXX:-c++}"
RUSTC="${RUSTC:-rustc}"
PYTHON="${PYTHON:-python3}"

if ! command -v "$CC" >/dev/null 2>&1; then
  echo "[benchmark.sh] ERROR: C compiler not found: $CC" >&2
  exit 2
fi
if ! command -v "$CXX" >/dev/null 2>&1; then
  echo "[benchmark.sh] ERROR: C++ compiler not found: $CXX" >&2
  exit 2
fi
if ! command -v "$RUSTC" >/dev/null 2>&1; then
  echo "[benchmark.sh] ERROR: Rust compiler not found: $RUSTC" >&2
  exit 2
fi
if ! command -v "$PYTHON" >/dev/null 2>&1; then
  echo "[benchmark.sh] ERROR: Python not found: $PYTHON" >&2
  exit 2
fi

mkdir -p "$BENCH_DIR"

# optexe compiles generated C++ with the host compiler; skip its rows when that
# fails (no compiler primec can find) instead of failing the benchmark run.
RUN_OPTEXE=0
if "$PRIMEC_BIN" --emit=optexe "$ROOT_DIR/benchmarks/aggregate.prime" -o "$BENCH_DIR/optexe_probe" \
    --entry /main >/dev/null 2>&1; then
  RUN_OPTEXE=1
fi

COMPILE_C_SRC="$BENCH_DIR/compile_speed.c"
COMPILE_CPP_SRC="$BENCH_DIR/compile_speed.cpp"
COMPILE_RS_SRC="$BENCH_DIR/compile_speed.rs"
COMPILE_SRC="$BENCH_DIR/compile_speed.prime"
COMPILE_C_EXE="$BENCH_DIR/compile_speed_c"
COMPILE_CPP_EXE="$BENCH_DIR/compile_speed_cpp"
COMPILE_RS_EXE="$BENCH_DIR/compile_speed_rust"
COMPILE_CPP="$BENCH_DIR/compile_speed_primestruct.cpp"
COMPILE_NATIVE="$BENCH_DIR/compile_speed_primestruct_native"

C_SRC="$ROOT_DIR/benchmarks/aggregate.c"
CPP_SRC="$ROOT_DIR/benchmarks/aggregate.cpp"
RS_SRC="$ROOT_DIR/benchmarks/aggregate.rs"
PRIME_SRC="$ROOT_DIR/benchmarks/aggregate.prime"
C_JSON_SRC="$ROOT_DIR/benchmarks/json_scan.c"
CPP_JSON_SRC="$ROOT_DIR/benchmarks/json_scan.cpp"
RS_JSON_SRC="$ROOT_DIR/benchmarks/json_scan.rs"
PRIME_JSON_SRC="$ROOT_DIR/benchmarks/json_scan.prime"
C_JSON_PARSE_SRC="$ROOT_DIR/benchmarks/json_parse.c"
CPP_JSON_PARSE_SRC="$ROOT_DIR/benchmarks/json_parse.cpp"
RS_JSON_PARSE_SRC="$ROOT_DIR/benchmarks/json_parse.rs"
PRIME_JSON_PARSE_SRC="$ROOT_DIR/benchmarks/json_parse.prime"

C_EXE="$BENCH_DIR/aggregate_c"
CPP_EXE="$BENCH_DIR/aggregate_cpp"
RS_EXE="$BENCH_DIR/aggregate_rust"
PRIME_CPP="$BENCH_DIR/aggregate_primestruct.cpp"
PRIME_CPP_EXE="$BENCH_DIR/aggregate_primestruct_cpp"
PRIME_NATIVE_EXE="$BENCH_DIR/aggregate_primestruct_native"
PRIME_OPTEXE_EXE="$BENCH_DIR/aggregate_primestruct_optexe"
C_JSON_EXE="$BENCH_DIR/json_scan_c"
CPP_JSON_EXE="$BENCH_DIR/json_scan_cpp"
RS_JSON_EXE="$BENCH_DIR/json_scan_rust"
PRIME_JSON_CPP="$BENCH_DIR/json_scan_primestruct.cpp"
PRIME_JSON_CPP_EXE="$BENCH_DIR/json_scan_primestruct_cpp"
PRIME_JSON_NATIVE_EXE="$BENCH_DIR/json_scan_primestruct_native"
PRIME_JSON_OPTEXE_EXE="$BENCH_DIR/json_scan_primestruct_optexe"
C_JSON_PARSE_EXE="$BENCH_DIR/json_parse_c"
CPP_JSON_PARSE_EXE="$BENCH_DIR/json_parse_cpp"
RS_JSON_PARSE_EXE="$BENCH_DIR/json_parse_rust"
PRIME_JSON_PARSE_CPP="$BENCH_DIR/json_parse_primestruct.cpp"
PRIME_JSON_PARSE_CPP_EXE="$BENCH_DIR/json_parse_primestruct_cpp"
PRIME_JSON_PARSE_NATIVE_EXE="$BENCH_DIR/json_parse_primestruct_native"
PRIME_JSON_PARSE_OPTEXE_EXE="$BENCH_DIR/json_parse_primestruct_optexe"

"$PYTHON" - "$COMPILE_C_SRC" "$COMPILE_CPP_SRC" "$COMPILE_RS_SRC" \
  "$COMPILE_SRC" "$COMPILE_LINES" <<'PY'
import sys

paths = {
    "c": sys.argv[1],
    "cpp": sys.argv[2],
    "rs": sys.argv[3],
    "prime": sys.argv[4],
}
target_lines = int(sys.argv[5])

def emit_file(path: str, header: list[str], func_lines: list[str], footer: list[str]) -> None:
    lines = header[:]
    reserve = len(footer)
    remaining = target_lines - len(lines) - reserve
    if remaining < 0:
        raise SystemExit(f"compile benchmark requires at least {reserve + 1} lines")

    block = len(func_lines)
    num_funcs = remaining // block
    extra = remaining % block

    for i in range(num_funcs):
        for line in func_lines:
            lines.append(line.replace("{i}", str(i)))

    for _ in range(extra):
        lines.append("")

    lines.extend(footer)

    if len(lines) != target_lines:
        raise SystemExit(f"generated {len(lines)} lines, expected {target_lines}")

    with open(path, "w", newline="\n") as handle:
        handle.write("\n".join(lines))
        handle.write("\n")

emit_file(
    paths["c"],
    ["#include <stdint.h>", ""],
    [
        "static int32_t noop{i}(int32_t x) {",
        "  int32_t y = x + 1;",
        "  return y;",
        "}",
    ],
    [
        "int main(void) {",
        "  return 0;",
        "}",
    ],
)

emit_file(
    paths["cpp"],
    ["#include <cstdint>", ""],
    [
        "static int32_t noop{i}(int32_t x) {",
        "  int32_t y = x + 1;",
        "  return y;",
        "}",
    ],
    [
        "int main() {",
        "  return 0;",
        "}",
    ],
)

emit_file(
    paths["rs"],
    [],
    [
        "fn noop{i}(x: i32) -> i32 {",
        "  let y = x + 1;",
        "  y",
        "}",
    ],
    [
        "fn main() {",
        "}",
    ],
)

emit_file(
    paths["prime"],
    ["namespace bench {"],
    [
        "[void]",
        "noop{i}() {",
        "  return()",
        "}",
    ],
    [
        "[i32]",
        "main() {",
        "  return(0)",
        "}",
        "}",
    ],
)
PY

"$CC" -O3 -DNDEBUG -std=c11 "$C_SRC" -o "$C_EXE"
"$CXX" -O3 -DNDEBUG -std=c++23 "$CPP_SRC" -o "$CPP_EXE"
"$RUSTC" -O "$RS_SRC" -o "$RS_EXE"
"$PRIMEC_BIN" --emit=cpp "$PRIME_SRC" -o "$PRIME_CPP" --entry /main
"$CXX" -O3 -DNDEBUG -std=c++23 "$PRIME_CPP" -o "$PRIME_CPP_EXE"
if [[ $RUN_NATIVE -eq 1 ]]; then
  "$PRIMEC_BIN" --emit=native "$PRIME_SRC" -o "$PRIME_NATIVE_EXE" --entry /main
fi
if [[ $RUN_OPTEXE -eq 1 ]]; then
  "$PRIMEC_BIN" --emit=optexe "$PRIME_SRC" -o "$PRIME_OPTEXE_EXE" --entry /main
fi
"$CC" -O3 -DNDEBUG -std=c11 "$C_JSON_SRC" -o "$C_JSON_EXE"
"$CXX" -O3 -DNDEBUG -std=c++23 "$CPP_JSON_SRC" -o "$CPP_JSON_EXE"
"$RUSTC" -O "$RS_JSON_SRC" -o "$RS_JSON_EXE"
"$PRIMEC_BIN" --emit=cpp "$PRIME_JSON_SRC" -o "$PRIME_JSON_CPP" --entry /main
"$CXX" -O3 -DNDEBUG -std=c++23 "$PRIME_JSON_CPP" -o "$PRIME_JSON_CPP_EXE"
if [[ $RUN_NATIVE -eq 1 ]]; then
  "$PRIMEC_BIN" --emit=native "$PRIME_JSON_SRC" -o "$PRIME_JSON_NATIVE_EXE" --entry /main
fi
if [[ $RUN_OPTEXE -eq 1 ]]; then
  "$PRIMEC_BIN" --emit=optexe "$PRIME_JSON_SRC" -o "$PRIME_JSON_OPTEXE_EXE" --entry /main
fi
"$CC" -O3 -DNDEBUG -std=c11 "$C_JSON_PARSE_SRC" -o "$C_JSON_PARSE_EXE"
"$CXX" -O3 -DNDEBUG -std=c++23 "$CPP_JSON_PARSE_SRC" -o "$CPP_JSON_PARSE_EXE"
"$RUSTC" -O "$RS_JSON_PARSE_SRC" -o "$RS_JSON_PARSE_EXE"
"$PRIMEC_BIN" --emit=cpp "$PRIME_JSON_PARSE_SRC" -o "$PRIME_JSON_PARSE_CPP" --entry /main
"$CXX" -O3 -DNDEBUG -std=c++23 "$PRIME_JSON_PARSE_CPP" -o "$PRIME_JSON_PARSE_CPP_EXE"
if [[ $RUN_NATIVE -eq 1 ]]; then
  "$PRIMEC_BIN" --emit=native "$PRIME_JSON_PARSE_SRC" -o "$PRIME_JSON_PARSE_NATIVE_EXE" --entry /main
fi
if [[ $RUN_OPTEXE -eq 1 ]]; then
  "$PRIMEC_BIN" --emit=optexe "$PRIME_JSON_PARSE_SRC" -o "$PRIME_JSON_PARSE_OPTEXE_EXE" --entry /main
fi
# Calls (recursive fib) and floating point (an alternating series): the code the native register
# allocator still hands to its templates.
for name in call_fib float_series struct_copy; do
  "$CC" -O3 -DNDEBUG -std=c11 "$ROOT_DIR/benchmarks/$name.c" -o "$BENCH_DIR/${name}_c"
  "$CXX" -O3 -DNDEBUG -std=c++23 "$ROOT_DIR/benchmarks/$name.cpp" -o "$BENCH_DIR/${name}_cpp"
  "$RUSTC" -O "$ROOT_DIR/benchmarks/$name.rs" -o "$BENCH_DIR/${name}_rust"
  "$PRIMEC_BIN" --emit=cpp "$ROOT_DIR/benchmarks/$name.prime" -o "$BENCH_DIR/${name}_primestruct.cpp" \
    --entry /main
  "$CXX" -O3 -DNDEBUG -std=c++23 "$BENCH_DIR/${name}_primestruct.cpp" \
    -o "$BENCH_DIR/${name}_primestruct_cpp"
  if [[ $RUN_NATIVE -eq 1 ]]; then
    "$PRIMEC_BIN" --emit=native "$ROOT_DIR/benchmarks/$name.prime" \
      -o "$BENCH_DIR/${name}_primestruct_native" --entry /main
  fi
  if [[ $RUN_OPTEXE -eq 1 ]]; then
    "$PRIMEC_BIN" --emit=optexe "$ROOT_DIR/benchmarks/$name.prime" \
      -o "$BENCH_DIR/${name}_primestruct_optexe" --entry /main
  fi
done

# Startup of bytecode programs: `primec --emit=ir` of a small, a medium, the large editor app and the PNG reader.
# The size of the file and the time `primevm` takes to load and start it are recorded (benchmarks/startup/).
STARTUP_SMALL_SRC="$ROOT_DIR/benchmarks/startup/small.prime"
STARTUP_MEDIUM_SRC="$ROOT_DIR/examples/native_ui/hello_button.prime"
STARTUP_LARGE_SRC="$ROOT_DIR/examples/apps/text_editor/main.prime"
STARTUP_PNG_SRC="$ROOT_DIR/benchmarks/startup/png.prime"
for startup in small medium large png; do
  case "$startup" in
    small) startup_src="$STARTUP_SMALL_SRC" ;;
    medium) startup_src="$STARTUP_MEDIUM_SRC" ;;
    large) startup_src="$STARTUP_LARGE_SRC" ;;
    png) startup_src="$STARTUP_PNG_SRC" ;;
  esac
  "$PRIMEC_BIN" --emit=ir "$startup_src" -o "$BENCH_DIR/startup_$startup.psir"
done

(
  cd "$BENCH_DIR"
  "$PYTHON" - "$RUNS" "$RUN_NATIVE" "$COMPILE_RUNS" "$COMPILE_LINES" "$COMPILE_SRC" \
    "$COMPILE_C_SRC" "$COMPILE_CPP_SRC" "$COMPILE_RS_SRC" \
    "$CC" "$CXX" "$RUSTC" "$PRIMEC_BIN" \
    "$COMPILE_C_EXE" "$COMPILE_CPP_EXE" "$COMPILE_RS_EXE" \
    "$COMPILE_CPP" "$COMPILE_NATIVE" "$REPORT_JSON" "$PRIMEVM_BIN" "$ROOT_DIR/benchmarks" "$RUN_OPTEXE" <<'PY'
import subprocess
import sys
import time
import json
import platform
from pathlib import Path

runs = int(sys.argv[1])
run_native = int(sys.argv[2]) != 0
compile_runs = int(sys.argv[3])
compile_lines = int(sys.argv[4])
compile_src = sys.argv[5]
compile_c_src = sys.argv[6]
compile_cpp_src = sys.argv[7]
compile_rs_src = sys.argv[8]
cc = sys.argv[9]
cxx = sys.argv[10]
rustc = sys.argv[11]
primec_bin = sys.argv[12]
compile_c_exe = sys.argv[13]
compile_cpp_exe = sys.argv[14]
compile_rs_exe = sys.argv[15]
compile_cpp = sys.argv[16]
compile_native = sys.argv[17]
report_json = sys.argv[18]
primevm_bin = sys.argv[19]
bench_source_dir = sys.argv[20]
run_optexe = int(sys.argv[21]) != 0

def primestruct_entries(name: str):
    # A path runs an executable; a list is a command (the VM runs the source).
    entries = [
        ("primestruct_cpp", f"./{name}_primestruct_cpp"),
        ("primestruct_vm", [primevm_bin, f"{bench_source_dir}/{name}.prime", "--entry", "/main"]),
    ]
    if run_native:
        entries.append(("primestruct_native", f"./{name}_primestruct_native"))
    if run_optexe:
        entries.append(("primestruct_optexe", f"./{name}_primestruct_optexe"))
    return entries

benchmarks = [
    ("aggregate", [
        ("c", "./aggregate_c"),
        ("cpp", "./aggregate_cpp"),
        ("rust", "./aggregate_rust"),
    ] + primestruct_entries("aggregate")),
    ("json_scan", [
        ("c", "./json_scan_c"),
        ("cpp", "./json_scan_cpp"),
        ("rust", "./json_scan_rust"),
    ] + primestruct_entries("json_scan")),
    ("json_parse", [
        ("c", "./json_parse_c"),
        ("cpp", "./json_parse_cpp"),
        ("rust", "./json_parse_rust"),
    ] + primestruct_entries("json_parse")),
] + [
    (name, [
        ("c", f"./{name}_c"),
        ("cpp", f"./{name}_cpp"),
        ("rust", f"./{name}_rust"),
    ] + primestruct_entries(name))
    for name in ("call_fib", "float_series", "struct_copy")
]

print("Benchmark runs:", runs)
if not run_native:
    print("Note: PrimeStruct native backend not available; skipping.")
print("Compile benchmark lines:", compile_lines)
print("Compile benchmark runs:", compile_runs)

runtime_results = []
compile_results = []

def run_entry(benchmark_name: str, label: str, target, ok_codes=(0,)) -> None:
    command = list(target) if isinstance(target, list) else [target]
    artifact = command[1] if isinstance(target, list) else command[0]
    print(f"\n== {label} ==")
    check = subprocess.run(command, capture_output=True, text=True)
    if check.returncode not in ok_codes:
        print(f"{command} exited {check.returncode}: {check.stderr.strip()}")
        sys.exit(1)
    output = check.stdout.strip()
    if output:
        print("output:", output)
    times = []
    for _ in range(runs):
        start = time.perf_counter()
        subprocess.run(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        times.append(time.perf_counter() - start)
    mean = sum(times) / len(times)
    median = sorted(times)[len(times) // 2]
    print(f"mean:   {mean:.6f}s")
    print(f"median: {median:.6f}s")
    runtime_results.append({
        "benchmark": benchmark_name,
        "entry": label,
        "mean_seconds": mean,
        "median_seconds": median,
        "output": output,
        "artifact_size_bytes": Path(artifact).stat().st_size,
    })

def run_compile_entry(label: str, cmd: list[str], outputs: list[str]) -> None:
    print(f"\n== {label} ==")
    check = subprocess.run(cmd, capture_output=True, text=True)
    if check.returncode != 0:
        print("compile failed")
        if check.stdout:
            print("stdout:", check.stdout.strip())
        if check.stderr:
            print("stderr:", check.stderr.strip())
        check.check_returncode()
    times = []
    for _ in range(compile_runs):
        for out in outputs:
            try:
                Path(out).unlink()
            except FileNotFoundError:
                pass
        start = time.perf_counter()
        subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        times.append(time.perf_counter() - start)
    mean = sum(times) / len(times)
    median = sorted(times)[len(times) // 2]
    print(f"mean:   {mean:.6f}s")
    print(f"median: {median:.6f}s")
    artifact_size = 0
    for out in outputs:
        out_path = Path(out)
        if out_path.exists():
            artifact_size += out_path.stat().st_size
    compile_results.append({
        "benchmark": "compile_speed",
        "entry": label,
        "mean_seconds": mean,
        "median_seconds": median,
        "artifact_size_bytes": artifact_size,
    })

for bench, entries in benchmarks:
    print(f"\n=== {bench} ===")
    for label, exe in entries:
        run_entry(bench, label, exe)

# `primevm file.psir` loads, validates and starts the bytecode. The UI programs stop at their first host call
# (`unbound host function: ps_ui_init`, exit code 3) because primevm binds no UI backend, so no window opens.
print("\n=== startup (bytecode) ===")
for label, size_name, ok_codes in (("bytecode_small", "small", (0,)),
                                   ("bytecode_medium", "medium", (3,)),
                                   ("bytecode_large", "large", (3,)),
                                   ("bytecode_png", "png", (0,))):
    run_entry("startup", label, [primevm_bin, f"startup_{size_name}.psir"], ok_codes)

compile_entries = [
    ("c", [
        cc,
        "-O3",
        "-DNDEBUG",
        "-std=c11",
        compile_c_src,
        "-o",
        compile_c_exe,
    ], [compile_c_exe]),
    ("cpp", [
        cxx,
        "-O3",
        "-DNDEBUG",
        "-std=c++23",
        compile_cpp_src,
        "-o",
        compile_cpp_exe,
    ], [compile_cpp_exe]),
    ("rust", [
        rustc,
        "-O",
        compile_rs_src,
        "-o",
        compile_rs_exe,
    ], [compile_rs_exe]),
    ("primestruct_cpp", [
        primec_bin,
        "--emit=cpp",
        compile_src,
        "-o",
        compile_cpp,
        "--entry",
        "/bench/main",
    ], [compile_cpp]),
]
if run_native:
    compile_entries.append((
        "primestruct_native",
        [
            primec_bin,
            "--emit=native",
            compile_src,
            "-o",
            compile_native,
            "--entry",
            "/bench/main",
        ],
        [compile_native],
    ))

print("\n=== compile_speed ===")
for label, cmd, outputs in compile_entries:
    run_compile_entry(label, cmd, outputs)

if report_json:
    report_payload = {
        "schema": "primestruct_benchmark_report_v1",
        "platform": {
            "system": platform.system(),
            "machine": platform.machine(),
        },
        "runs": runs,
        "compile_runs": compile_runs,
        "compile_lines": compile_lines,
        "runtime_results": runtime_results,
        "compile_results": compile_results,
    }
    report_path = Path(report_json)
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report_payload, indent=2, sort_keys=True) + "\n", encoding="utf-8")
PY
)

if [[ -n "$BASELINE_JSON" ]]; then
  "$PYTHON" "$ROOT_DIR/scripts/checks/check_benchmark_report.py" \
    --baseline "$BASELINE_JSON" \
    --report "$REPORT_JSON" \
    --max-regression-ratio "$MAX_REGRESSION_RATIO" \
    --size-regression-ratio "$SIZE_REGRESSION_RATIO"
fi
