#!/usr/bin/env python3
"""Measures the web servers under load: `serve` against `serveWorkers` (benchmarks/http/README.md).

    python3 benchmarks/http/run_http_benchmarks.py --build-dir build-release

Builds examples/apps/todo_web, a copy of it that calls `serve`, and benchmarks/http/bench_server.prime with
`primec --emit=optexe` and the compiled load generator benchmarks/http/http_load.c with `cc` (`--python-load` uses
scripts/dev/http_load.py instead), then runs the generator against each scenario on `serve`, 1 worker and --workers
workers, back to back, and prints a Markdown table with the load average before each scenario.

Where OpenSSL 3 is found (scripts/dev/openssl3_flags.sh) it also builds both todo_web servers with the TLS shim, makes a
throwaway certificate with the `openssl` command, and repeats the list page scenario over HTTPS (a new connection and
a full handshake per request; `--skip-https` leaves it out), with a column that compares it to plain HTTP.

Run it by hand on an otherwise idle machine. It is not a test: nothing in the gate measures time or throughput.
"""

from __future__ import annotations

import argparse
import json
import os
import shlex
import signal
import subprocess
import sys
import time
from pathlib import Path

Repo = Path(__file__).resolve().parents[2]
Shims = ["stdlib/std/net/native/net_shim.cpp", "stdlib/std/os/os_posix.cpp"]
TlsShim = "stdlib/std/net/native/tls_shim.cpp"


def openssl_flag(mode: str) -> str | None:
    """What scripts/dev/openssl3_flags.sh prints for `mode` (--include-dir, --library-dir), or None without OpenSSL 3."""
    done = subprocess.run(["sh", str(Repo / "scripts/dev/openssl3_flags.sh"), mode], capture_output=True, text=True,
                          check=False)
    return done.stdout.strip() if done.returncode == 0 else None


def build(primec: Path, source: Path, exe: Path, tls: bool = False) -> None:
    command = [str(primec), "--emit=optexe", str(source), "-o", str(exe)]
    for shim in Shims + ([TlsShim] if tls else []):
        command += ["--link-arg", str(Repo / shim)]
    if tls:
        command += shlex.split(subprocess.run(["sh", str(Repo / "scripts/dev/openssl3_flags.sh")], capture_output=True,
                                              text=True, check=True).stdout)
    print(f"building {exe.name}", file=sys.stderr)
    subprocess.run(command, check=True)


def build_generator(exe: Path) -> bool:
    """benchmarks/http/http_load.c: non-blocking sockets and poll(), a few microseconds of CPU per request. With
    OpenSSL 3 it is built to speak https:// too; the result says whether it does."""
    compiler = os.environ.get("CC", "cc")
    include, library = openssl_flag("--include-dir"), openssl_flag("--library-dir")
    command = [compiler, "-O2", "-pthread", str(Repo / "benchmarks/http/http_load.c"), "-o", str(exe)]
    if include and library:
        command += ["-DHTTP_LOAD_TLS", f"-I{include}", f"-L{library}", f"-Wl,-rpath,{library}", "-lssl", "-lcrypto"]
    print(f"building {exe.name}", file=sys.stderr)
    subprocess.run(command, check=True)
    return bool(include and library)


def make_certificate(out: Path) -> tuple[Path, Path]:
    """A throwaway self-signed ECDSA P-256 certificate for localhost, made with the `openssl` command."""
    library = openssl_flag("--library-dir")
    candidates = [Path(library).parent / "bin" / "openssl"] if library else []
    command = next((str(c) for c in candidates if c.exists()), "openssl")
    certificate, key = out / "bench.crt.pem", out / "bench.key.pem"
    subprocess.run([command, "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
                    "-keyout", str(key), "-out", str(certificate), "-days", "2", "-subj", "/CN=localhost"],
                   check=True, capture_output=True)
    return certificate, key


def serve_copy(out: Path) -> Path:
    """examples/apps/todo_web with `serve` where the example calls `serveWorkers`; everything else is the same."""
    source = (Repo / "examples/apps/todo_web/main.prime").read_text(encoding="utf-8")
    call = "  serveWorkers(withRequestLog("
    if source.count(call) < 1:
        raise SystemExit("examples/apps/todo_web/main.prime no longer calls serveWorkers(withRequestLog(...")
    copy = out / "todo_web_serve.prime"
    copy.write_text(source.replace(call, "  serve(withRequestLog("), encoding="utf-8")
    return copy


class Server:
    """A server process on a free loopback port; its stderr (the request log) goes to a file."""

    def __init__(self, exe: Path, environment: dict[str, str], log: Path) -> None:
        self.log = log
        self.errors = open(log, "wb")
        self.process = subprocess.Popen([str(exe)], env={**os.environ, **environment, "PORT": "0"},
                                        stderr=self.errors, stdout=subprocess.DEVNULL)
        self.port = 0
        deadline = time.monotonic() + 10
        while self.port == 0:
            text = log.read_text(encoding="utf-8", errors="replace")
            at = text.find("listening on ")
            if at >= 0 and "\n" in text[at:]:
                self.port = int(text[at + 13:text.index("\n", at)])
            elif self.process.poll() is not None or time.monotonic() > deadline:
                raise SystemExit(f"{exe.name} did not start: {text}")
            else:
                time.sleep(0.01)

    def stop(self) -> None:
        self.process.send_signal(signal.SIGTERM)
        code = self.process.wait()
        self.errors.close()
        if code != 0:
            raise SystemExit(f"the server exited with {code} after SIGTERM; see {self.log}")


Generator: list[str] = [sys.executable, str(Repo / "scripts/dev/http_load.py")]


def load(port: int, path: str, *options: str, scheme: str = "http") -> dict:
    command = [*Generator, f"{scheme}://127.0.0.1:{port}{path}", "--json"]
    done = subprocess.run(command + list(options), capture_output=True, text=True, check=False)
    if done.returncode != 0:
        raise SystemExit(f"http_load failed ({done.returncode}): {done.stderr}")
    return json.loads(done.stdout)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build-dir", type=Path, default=Repo / "build-release")
    parser.add_argument("--seconds", type=float, default=10.0, help="how long each run lasts (default 10)")
    parser.add_argument("--connections", type=int, default=16, help="concurrent clients (default 16)")
    parser.add_argument("--workers", type=int, default=4, help="the larger worker count (default 4)")
    parser.add_argument("--items", type=int, default=200, help="todos on the list page (default 200)")
    parser.add_argument("--python-load", action="store_true", help="use scripts/dev/http_load.py, not http_load.c")
    parser.add_argument("--skip-build", action="store_true", help="use the programs of an earlier run")
    parser.add_argument("--skip-https", action="store_true", help="leave out the HTTPS scenario")
    options = parser.parse_args()
    build_dir = options.build_dir.resolve()
    out = build_dir / "benchmarks" / "http"
    out.mkdir(parents=True, exist_ok=True)
    generator = out / "http_load"
    todo, todo_serve, bench = out / "todo_web", out / "todo_web_serve", out / "bench_server"
    generator_speaks_tls = False
    if not options.python_load:
        generator_speaks_tls = build_generator(generator)
    https = not options.skip_https and not options.python_load and generator_speaks_tls
    if not options.skip_https and not https:
        print("no HTTPS scenario: it needs OpenSSL 3 (scripts/dev/openssl3_flags.sh) and the compiled load generator",
              file=sys.stderr)
    todo_tls, todo_serve_tls = out / "todo_web_tls", out / "todo_web_serve_tls"
    if not options.skip_build:
        primec = build_dir / "primec"
        build(primec, Repo / "examples/apps/todo_web/main.prime", todo)
        build(primec, serve_copy(out), todo_serve)
        build(primec, Repo / "benchmarks/http/bench_server.prime", bench)
        if https:
            build(primec, Repo / "examples/apps/todo_web/main.prime", todo_tls, tls=True)
            build(primec, serve_copy(out), todo_serve_tls, tls=True)
    certificate, key = make_certificate(out) if https else (None, None)

    if not options.python_load:
        Generator[:] = [str(generator)]
    workers = str(options.workers)
    servers = [
        ("serve", todo_serve, {"SERVER": "serve"}),
        ("1 worker", todo, {"SERVER": "workers", "WORKERS": "1"}),
        (f"{workers} workers", todo, {"SERVER": "workers", "WORKERS": workers}),
    ]
    scenarios = [
        (f"list page, {options.items} items (todo_web GET /)", True, "/", []),
        ("32 KB form, small handler (POST /form)", False, "/form", ["--form-bytes", "32768"]),
        ("about 1 ms of work in the handler (GET /work)", False, "/work", []),
    ]
    run_options = ["--connections", str(options.connections), "--seconds", str(options.seconds)]
    print(f"{os.cpu_count()} processors, {options.connections} connections, {options.seconds:g} s per run\n")
    print("| Scenario | Load average before | Server | Requests/s | p50 ms | p99 ms | Against `serve` |")
    print("| --- | --- | --- | ---: | ---: | ---: | ---: |")
    plain_rates: dict[str, float] = {}
    for title, is_todo, path, extra in scenarios:
        before = "%.2f %.2f %.2f" % os.getloadavg()
        baseline = 0.0
        for name, todo_exe, environment in servers:
            server = Server(todo_exe if is_todo else bench, {**environment, "BIND": "loopback"},
                            out / "server.log")
            try:
                if is_todo:
                    load(server.port, "/todos", "--body", "title=buy+more+milk+on+the+way+home",
                         "--connections", "1", "--requests", str(options.items))
                result = load(server.port, path, *extra, *run_options)
            finally:
                server.stop()
            rate = result["requests_per_second"]
            baseline = rate if name == "serve" else baseline
            if is_todo:
                plain_rates[name] = rate
            ratio = "1.00x" if name == "serve" else "%.2fx" % (rate / baseline)
            print(f"| {title} | {before} | {name} | {rate:.0f} | {result['p50_ms']:.2f} | {result['p99_ms']:.2f} "
                  f"| {ratio} |", flush=True)
    if https:
        print("\nOver HTTPS: the list page again, a new connection and a full TLS handshake (ECDSA P-256) per request.\n")
        print("| Scenario | Load average before | Server | Requests/s | p50 ms | p99 ms | Against `serve` | Against plain HTTP |")
        print("| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |")
        before = "%.2f %.2f %.2f" % os.getloadavg()
        secure = {"TLS_CERT_FILE": str(certificate), "TLS_KEY_FILE": str(key)}
        baseline = 0.0
        for name, plain_exe, environment in servers:
            exe = todo_serve_tls if name == "serve" else todo_tls
            server = Server(exe, {**environment, **secure, "BIND": "loopback"}, out / "server.log")
            try:
                load(server.port, "/todos", "--body", "title=buy+more+milk+on+the+way+home", "--connections", "1",
                     "--requests", str(options.items), scheme="https")
                result = load(server.port, "/", *run_options, scheme="https")
            finally:
                server.stop()
            rate = result["requests_per_second"]
            baseline = rate if name == "serve" else baseline
            ratio = "1.00x" if name == "serve" else "%.2fx" % (rate / baseline)
            print(f"| list page over HTTPS, {options.items} items | {before} | {name} | {rate:.0f} "
                  f"| {result['p50_ms']:.2f} | {result['p99_ms']:.2f} | {ratio} | {rate / plain_rates[name]:.2f}x |",
                  flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
