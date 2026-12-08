#!/usr/bin/env python3
"""Starts the built StepByStep app once and checks core route invariants (TODO-6999).

    examples/apps/hsk1_tutor/scripts/check_hsk1_routes.py --primec PRIMEC --build-dir DIR

It builds examples/apps/hsk1_tutor/main.prime into DIR (`primec --emit=optcpp`, then `clang++ -O0` with the net and os
shims, as check_hsk1_startup.py does; a stamp of the inputs skips the build when nothing changed), starts it with
PORT=0, BIND=loopback, a scratch DATA_DIR and the shipped course, reads the port from "listening on <port>" and checks:
the pages answer 200 with HTML, /healthz says ok, an unknown path is 404, the exported state is JSON that /import takes
back and exports unchanged, a pasted state that is not one and a POST without the form field are refused with 400,
and a picture name outside the course is 404. Whatever the outcome, it stops the process it started, by its PID. A line
goes to the descriptor in PRIMESTRUCT_BEAT_FD (docs/TestWatchdog.md) before each request and before and during each
build command (hsk1_watched.py). `--binary PATH` checks a built app instead (for example the one check_hsk1_startup.py --build-dir DIR
keeps).
"""
import argparse
import http.cookiejar
import json
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import hsk1_watched  # noqa: E402
from hsk1_watched import beat, run  # noqa: E402

APP = pathlib.Path(__file__).resolve().parents[1]
ROOT = APP.parents[2]
SHIMS = [ROOT / "stdlib/std/net/native/net_shim.cpp", ROOT / "stdlib/std/os/os_posix.cpp"]


def stamp(primec):
    return hsk1_watched.stamp(ROOT, sorted(APP.glob("*.prime")) + sorted((ROOT / "stdlib").rglob("*.prime")) + SHIMS, primec)


def build(primec, build_dir):
    build_dir.mkdir(parents=True, exist_ok=True)
    binary = build_dir / "hsk1_tutor"
    stamp_file = build_dir / "app.stamp"
    wanted = stamp(primec)
    if binary.exists() and stamp_file.exists() and stamp_file.read_text() == wanted:
        print("up to date:", binary)
        return binary
    stamp_file.unlink(missing_ok=True)
    cpp = build_dir / "app.cpp"
    for command in ([primec, "--emit=optcpp", APP / "main.prime", "-o", cpp],
                    ["clang++", "-std=c++23", "-O0", "-pthread", f"-I{ROOT / 'stdlib/std/net/native'}", cpp, *SHIMS, "-o", binary]):
        if run(command).returncode != 0:
            print("FAIL: the app does not build:", command[0], file=sys.stderr)
            return None
    cpp.unlink()
    stamp_file.write_text(wanted)
    return binary


class Client:
    def __init__(self, port):
        self.base = f"http://127.0.0.1:{port}"
        self.opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()),
                                                  NoRedirect())

    def request(self, method, path, form=None, body=None, content_type=None):
        beat(f"request: {method} {path}")
        data = None
        headers = {"Origin": self.base, "Referer": self.base + "/"}
        if form is not None:
            data = urllib.parse.urlencode(form).encode()
            headers["Content-Type"] = "application/x-www-form-urlencoded"
        if body is not None:
            data = body.encode()
            headers["Content-Type"] = content_type
        request = urllib.request.Request(self.base + path, data=data, method=method, headers=headers)
        try:
            with self.opener.open(request, timeout=60) as response:
                return response.status, dict(response.headers), response.read().decode("utf-8", "replace")
        except urllib.error.HTTPError as error:
            return error.code, dict(error.headers), error.read().decode("utf-8", "replace")


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def check_routes(client):
    failures = []

    def expect(condition, name):
        if not condition:
            failures.append(name)

    for path in ["/", "/progress", "/words", "/characters", "/coverage", "/stories", "/groups", "/export", "/start/pinyin"]:
        status, headers, body = client.request("GET", path)
        expect(status == 200 and "text/html" in headers.get("Content-Type", "") and "<html" in body,
               f"GET {path} is an HTML page (status {status})")
    status, _, body = client.request("GET", "/healthz")
    expect(status == 200 and body.strip() == "ok", "GET /healthz says ok")
    status, _, _ = client.request("GET", "/no-such-page")
    expect(status == 404, f"an unknown path is 404 (status {status})")
    status, _, _ = client.request("GET", "/images/..%2Fcourse.json")
    expect(status == 404, f"a picture name outside the course is 404 (status {status})")
    status, headers, saved = client.request("GET", "/export.json")
    state = None
    try:
        state = json.loads(saved)
    except ValueError:
        pass
    expect(status == 200 and isinstance(state, dict) and "format" in state, f"GET /export.json is the state as JSON (status {status})")
    status, _, _ = client.request("POST", "/import", body=saved, content_type="application/json")
    expect(status in (302, 303), f"POST /import takes the exported state back (status {status})")
    status, _, again = client.request("GET", "/export.json")
    expect(status == 200 and again == saved, "export, import, export gives the same state")
    status, _, _ = client.request("POST", "/import", form={"state": "not a state"})
    expect(status == 400, f"POST /import refuses text that is no state (status {status})")
    status, _, _ = client.request("POST", "/import", form={})
    expect(status == 400, f"POST /import without its form field is refused (status {status})")
    status, _, _ = client.request("POST", "/session", form={"minutes": "10"})
    expect(status in (302, 303), f"POST /session takes 10 minutes (status {status})")
    status, _, body = client.request("GET", "/export.json")
    expect(status == 200 and json.loads(body).get("minutes") == 10, "the session length is in the state")
    return failures


def stop(process):
    """Stops the process by the PID that was started here."""
    if process.poll() is None:
        process.send_signal(signal.SIGTERM)
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--primec", default=str(ROOT / "build-release/primec"))
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--binary", help="a built app to check instead of building one (deploy/prepare.sh, check_hsk1_startup.py)")
    parser.add_argument("--timeout", type=float, default=120.0, help="seconds to wait for the server to listen")
    args = parser.parse_args()
    build_dir = pathlib.Path(args.build_dir).resolve()
    binary = pathlib.Path(args.binary).resolve() if args.binary else build(args.primec, build_dir)
    if binary is None:
        return 2
    scratch = build_dir / "run"
    shutil.rmtree(scratch, ignore_errors=True)
    scratch.mkdir(parents=True)
    log = scratch / "stderr.txt"
    env = dict(os.environ, COURSE_DIR=str(APP / "course"), DATA_DIR=str(scratch / "data"), PORT="0", BIND="loopback", WORKERS="1")
    process = None
    try:
        with open(log, "wb") as err:
            process = subprocess.Popen([str(binary)], env=env, stdout=subprocess.DEVNULL, stderr=err, cwd=scratch)
        beat(f"started pid {process.pid}")
        deadline = time.monotonic() + args.timeout
        port = None
        used, looked = 0, time.monotonic()
        while port is None:
            text = log.read_text(encoding="utf-8", errors="replace")
            found = re.search(r"listening on (\d+)", text)
            if found:
                port = int(found.group(1))
            elif process.poll() is not None or time.monotonic() > deadline:
                print(f"FAIL: the app did not start (exit code {process.poll()}); its standard error:\n{text.rstrip()}")
                return 1
            else:
                time.sleep(0.1)
                if time.monotonic() - looked >= 1:
                    looked = time.monotonic()
                    now = hsk1_watched.cpu_time(process.pid)
                    if now is not None and now > used:
                        used = now
                        beat("the app is starting")
        failures = check_routes(Client(port))
        for failure in failures:
            print("FAIL", failure)
        if failures:
            return 1
        print("PASS: the core routes answer as expected")
        return 0
    finally:
        if process is not None:
            stop(process)
        shutil.rmtree(scratch, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
