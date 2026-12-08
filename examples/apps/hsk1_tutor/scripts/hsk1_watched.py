"""Beats, watched commands and build stamps for the compiled StepByStep checks (check_hsk1_native.py,
check_hsk1_routes.py).

A line goes to the descriptor in PRIMESTRUCT_BEAT_FD (docs/TestWatchdog.md) before each command and, while the command
runs, whenever its process used more CPU time since the last look (once a second at most), as SystemProcessRunner does
for the clang++ step of primec: a clang++ compile of the app's C++ is one silent unit that a loaded gate can stretch past
the silence limit, and a child that stopped working gets no beat, so the watchdog still catches it.
"""
import ctypes
import ctypes.util
import hashlib
import os
import pathlib
import subprocess
import sys

_libproc = None


class _RusageInfoV0(ctypes.Structure):
    _fields_ = [("uuid", ctypes.c_uint8 * 16), ("user_time", ctypes.c_uint64), ("system_time", ctypes.c_uint64),
                ("pkg_idle_wkups", ctypes.c_uint64), ("interrupt_wkups", ctypes.c_uint64),
                ("pageins", ctypes.c_uint64), ("wired_size", ctypes.c_uint64), ("resident_size", ctypes.c_uint64),
                ("phys_footprint", ctypes.c_uint64), ("proc_start_abstime", ctypes.c_uint64),
                ("proc_exit_abstime", ctypes.c_uint64)]


def cpu_time(pid):
    """The CPU time process pid used so far, in a unit that only grows, or None when it cannot be read."""
    global _libproc
    if sys.platform == "darwin":
        if _libproc is None:
            _libproc = ctypes.CDLL(ctypes.util.find_library("proc") or "/usr/lib/libproc.dylib")
        info = _RusageInfoV0()
        if _libproc.proc_pid_rusage(ctypes.c_int(pid), ctypes.c_int(0), ctypes.byref(info)) != 0:
            return None
        return info.user_time + info.system_time
    try:
        fields = pathlib.Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
        return int(fields[11]) + int(fields[12])
    except (OSError, IndexError, ValueError):
        return None


def beat(text):
    fd = os.environ.get("PRIMESTRUCT_BEAT_FD")
    if fd:
        try:
            os.write(int(fd), (text[:200] + "\n").encode())
        except OSError:
            pass


def run(command, capture=False, env=None, cwd=None):
    """Runs command to its end like subprocess.run (text output kept when capture), beating as described above."""
    command = list(map(str, command))
    beat("command: " + " ".join(command)[:180])
    pipe = subprocess.PIPE if capture else None
    with subprocess.Popen(command, stdout=pipe, stderr=pipe, text=True, env=env, cwd=cwd) as process:
        last = cpu_time(process.pid) or 0
        while True:
            try:
                out, err = process.communicate(timeout=1)
                break
            except subprocess.TimeoutExpired:
                used = cpu_time(process.pid)
                if used is not None and used > last:
                    last = used
                    beat(pathlib.Path(command[0]).name + " is running")
    return subprocess.CompletedProcess(command, process.returncode, out, err)


def stamp(root, paths, primec):
    """A digest of the files and of the primec binary's size and time; a build is skipped while it is unchanged."""
    digest = hashlib.sha256()
    for path in paths:
        digest.update(str(path.relative_to(root)).encode())
        digest.update(path.read_bytes())
    info = pathlib.Path(primec).stat()
    digest.update(f"{info.st_size}:{info.st_mtime_ns}".encode())
    return digest.hexdigest()
