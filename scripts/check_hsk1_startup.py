#!/usr/bin/env python3
"""Starts the built StepByStep app once on a course and passes only when it prints "listening on".

check_hsk1_course.py mirrors the course rules of the app (course_validate_*.prime), but the app itself is the authority:
it refuses to start on any problem. Run this after examples/apps/hsk1_tutor/deploy/prepare.sh and before every deploy.

  scripts/check_hsk1_startup.py [--course DIR] [--app-dir DIR] [--build-dir DIR] [--timeout SECONDS]

It compiles <app-dir>/app.cpp (default: deploy/src) with clang++ -O0 into the build dir (default: a scratch folder that is
removed afterwards; a given build dir keeps the binary and reuses it while app.cpp is unchanged), runs it with
COURSE_DIR=<course> (default: deploy/course), a scratch DATA_DIR, PORT=0 and BIND=loopback, and waits for the line
"listening on" on standard error. Whatever the outcome, it stops the process it started, by its PID.
"""
import argparse
import os
import pathlib
import shutil
import signal
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
DEPLOY = HERE.parent / "examples" / "apps" / "hsk1_tutor" / "deploy"


def build(src, binary):
    if binary.exists() and binary.stat().st_mtime >= max(p.stat().st_mtime for p in src.glob("*")):
        return True
    sources = [src / "app.cpp", src / "net_shim.cpp", src / "os_posix.cpp"]
    command = ["nice", "clang++", "-std=c++23", "-O0", "-pthread", f"-I{src}", *map(str, sources), "-o", str(binary)]
    print("building:", " ".join(command))
    return subprocess.run(command).returncode == 0


def stop(process):
    """Stops the process by the PID that was started here."""
    if process.poll() is None:
        process.send_signal(signal.SIGTERM)
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--course", default=str(DEPLOY / "course"))
    parser.add_argument("--app-dir", default=str(DEPLOY / "src"))
    parser.add_argument("--build-dir")
    parser.add_argument("--timeout", type=float, default=300.0)
    args = parser.parse_args()
    src = pathlib.Path(args.app_dir).resolve()
    if not (src / "app.cpp").exists():
        print(f"{src / 'app.cpp'} is missing: run examples/apps/hsk1_tutor/deploy/prepare.sh first", file=sys.stderr)
        return 2
    scratch = pathlib.Path(tempfile.mkdtemp(prefix="hsk1_startup_"))
    build_dir = pathlib.Path(args.build_dir).resolve() if args.build_dir else scratch
    build_dir.mkdir(parents=True, exist_ok=True)
    process = None
    try:
        binary = build_dir / "hsk1_tutor"
        if not build(src, binary):
            print("FAIL: app.cpp does not compile", file=sys.stderr)
            return 2
        data = scratch / "data"
        log = scratch / "stderr.txt"
        env = dict(os.environ, COURSE_DIR=str(pathlib.Path(args.course).resolve()), DATA_DIR=str(data), PORT="0", BIND="loopback", WORKERS="1")
        with open(log, "wb") as err:
            process = subprocess.Popen([str(binary)], env=env, stdout=subprocess.DEVNULL, stderr=err, cwd=scratch)
        print(f"started pid {process.pid} on COURSE_DIR={args.course}")
        began = time.monotonic()
        deadline = began + args.timeout
        verdict = None
        while verdict is None:
            text = log.read_text(encoding="utf-8", errors="replace")
            if "listening on" in text:
                verdict = True
            elif process.poll() is not None:
                verdict = False
            elif time.monotonic() > deadline:
                text += f"\n(no \"listening on\" within {args.timeout:g} s; the process is still running)"
                verdict = False
            else:
                time.sleep(0.1)
        if verdict:
            print(f"PASS: the app printed \"listening on\" after {time.monotonic() - began:.1f} s")
            return 0
        code = process.poll()
        print(f"FAIL: the app did not start on this course (exit code {code}); its standard error:")
        print(text.rstrip())
        return 1
    finally:
        if process is not None:
            stop(process)
        shutil.rmtree(scratch, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
