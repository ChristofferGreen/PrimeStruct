#!/usr/bin/env python3
"""Starts the built StepByStep app once and checks core route invariants (TODO-6999).

    examples/apps/hsk1_tutor/scripts/check_hsk1_routes.py --primec PRIMEC --build-dir DIR

It builds examples/apps/hsk1_tutor/main.prime into DIR (`primec --emit=optcpp`, then `clang++ -O0` with the net and os
shims, as check_hsk1_startup.py does; hsk1_watched.build_program: a stamp of the inputs skips the build when nothing
changed, and clang++ is skipped when primec changed but the C++ did not), starts it with
PORT=0, BIND=loopback, a scratch DATA_DIR and the shipped course, reads the port from "listening on <port>" and checks:
the pages answer 200 with HTML, /healthz says ok, an unknown path is 404, the exported state is JSON that /import takes
back and exports unchanged, a pasted state that is not one and a POST without the form field are refused with 400,
and a picture name outside the course is 404; a HEAD on /, /words and /static/app.js is the GET's status and headers
with no body, and a HEAD on /, /progress and /tutor leaves the exported state as it was; POST /sync/new shows the
link's QR code, which /export does not. After SIGTERM the app exits
0 and the learner's state file holds the last save, readable by the owner only. Whatever the outcome, it stops the process it started, by its PID. A line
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
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import hsk1_watched  # noqa: E402
from hsk1_watched import beat  # noqa: E402

APP = pathlib.Path(__file__).resolve().parents[1]
ROOT = APP.parents[2]
NET = ROOT / "stdlib/std/net/native"
SHIMS = [NET / "net_shim.cpp", ROOT / "stdlib/std/os/os_posix.cpp"]


def stamp(primec):
    shims = sorted(path for path in NET.iterdir() if path.is_file()) + SHIMS[1:]
    return hsk1_watched.stamp(ROOT, sorted(APP.glob("*.prime")) + sorted((ROOT / "stdlib").rglob("*.prime")) + shims, primec)


def build(primec, build_dir):
    build_dir.mkdir(parents=True, exist_ok=True)
    binary = build_dir / "hsk1_tutor"
    built = hsk1_watched.build_program(primec, APP / "main.prime", binary, [f"-I{NET}", *SHIMS], stamp(primec))
    if not built:
        print("FAIL: the app does not build", file=sys.stderr)
    return binary if built else None


class Client:
    def __init__(self, port):
        self.port = port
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

    def raw_head(self, path):
        """Every byte the server sends for a HEAD of `path` on a connection it closes afterwards."""
        beat(f"request: raw HEAD {path}")
        with socket.create_connection(("127.0.0.1", self.port), timeout=60) as connection:
            connection.sendall(f"HEAD {path} HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n".encode())
            received = b""
            while True:
                chunk = connection.recv(65536)
                if not chunk:
                    return received
                received += chunk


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
    for path in ["/", "/words", "/static/app.js"]:
        status, got, _ = client.request("GET", path)
        head_status, head, head_body = client.request("HEAD", path)
        differ = sorted(name for name in set(got) | set(head) if name != "Date" and got.get(name) != head.get(name))
        expect(head_status == status == 200 and not differ and head_body == "",
               f"HEAD {path} is the GET status and headers without a body (status {head_status}, differing {differ})")
    head_bytes = client.raw_head("/static/app.js")
    expect(head_bytes.startswith(b"HTTP/1.1 200") and head_bytes.endswith(b"\r\n\r\n") and head_bytes.count(b"\r\n\r\n") == 1,
           "the answer to HEAD /static/app.js ends with its head")
    status, _, body = client.request("POST", "/sync/new", form={})
    expect(status == 200 and body.count('<svg class="qr"') == 1 and 'class="synclink"' in body,
           f"POST /sync/new shows the sync link and its QR code (status {status})")
    status, _, body = client.request("GET", "/export")
    expect(status == 200 and '<svg class="qr"' not in body, "the QR code is shown only on the page that makes the code")
    status, _, before = client.request("GET", "/export.json")
    for path in ["/", "/progress", "/tutor"]:
        client.request("HEAD", path)
    status, _, after = client.request("GET", "/export.json")
    expect(status == 200 and after == before, "a HEAD on /, /progress and /tutor changes no learner state")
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
        # The saves are written by the app's writer task, which writes what is queued before the app exits.
        stop(process)
        if process.returncode != 0:
            failures.append(f"the app exits 0 on SIGTERM (exit code {process.returncode})")
        saved = sorted((scratch / "data").glob("*.json"))
        state = json.loads(saved[0].read_text(encoding="utf-8")) if len(saved) == 1 else {}
        if state.get("minutes") != 10 or (saved[0].stat().st_mode & 0o077) != 0:
            failures.append(f"the learner's state file is written on exit, readable by the owner only, with the last save ({saved})")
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
