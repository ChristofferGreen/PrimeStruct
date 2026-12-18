"""Beats, watched commands and stamped builds for the compiled StepByStep checks (check_hsk1_native.py,
check_hsk1_routes.py).

A line goes to the descriptor in PRIMESTRUCT_BEAT_FD (docs/TestWatchdog.md) before each command and, while the command
runs, whenever its process used more CPU time since the last look (once a second at most), as SystemProcessRunner does
for the clang++ step of primec: a clang++ compile of the app's C++ is one silent unit that a loaded gate can stretch past
the silence limit, and a child that stopped working gets no beat, so the watchdog still catches it. The CPU time of the
command's descendants counts too (TODO-7026): clang++ is a driver that compiles in a `clang -cc1` child, and while only
the driver was measured a loaded gate saw no beat for 180 s in the middle of the app's compile.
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


def child_pids(pid):
    """The pids of the children of process pid (empty when they cannot be read)."""
    if sys.platform == "darwin":
        global _libproc
        if _libproc is None:
            _libproc = ctypes.CDLL(ctypes.util.find_library("proc") or "/usr/lib/libproc.dylib")
        buffer = (ctypes.c_int * 1024)()
        count = _libproc.proc_listchildpids(ctypes.c_int(pid), buffer, ctypes.sizeof(buffer))
        return [child for child in buffer[:max(count, 0)] if child > 0]
    children = []
    for task in pathlib.Path(f"/proc/{pid}/task").glob("*/children"):
        try:
            children += [int(child) for child in task.read_text().split()]
        except (OSError, ValueError):
            pass
    return children


def tree_cpu_times(pid):
    """The CPU time (cpu_time) of process pid and of each of its descendants that can be read, by pid."""
    times, pending = {}, [pid]
    while pending and len(times) < 256:
        current = pending.pop()
        used = cpu_time(current)
        if used is not None:
            times[current] = used
        pending += child_pids(current)
    return times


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
        last = tree_cpu_times(process.pid)
        while True:
            try:
                out, err = process.communicate(timeout=1)
                break
            except subprocess.TimeoutExpired:
                used = tree_cpu_times(process.pid)
                if any(time > last.get(pid, 0) for pid, time in used.items()):
                    beat(pathlib.Path(command[0]).name + " is running")
                last = used
    return subprocess.CompletedProcess(command, process.returncode, out, err)


def stamp(root, paths, primec):
    """A digest of the files and of the primec binary's bytes; a build is skipped while it is unchanged (a relinked but
    identical primec keeps it)."""
    digest = hashlib.sha256()
    for path in paths:
        digest.update(str(path.relative_to(root)).encode())
        digest.update(path.read_bytes())
    digest.update(pathlib.Path(primec).read_bytes())
    return digest.hexdigest()


def build_program(primec, source, binary, clang_args, wanted):
    """Builds source (a .prime file) into binary: `primec --emit=optcpp`, then `clang++ -O0` with clang_args (-I
    folders and extra .cpp files), beating as run() does. wanted is the stamp of every input (stamp()); while
    <binary>.stamp holds it, nothing runs. Otherwise primec runs, and clang++ only when its command, the C++ and the
    files of clang_args differ from those the binary was built from (<binary>.cpp.sha256): a primec change that leaves
    this program's C++ alone costs the primec step only. True when binary is built."""
    binary = pathlib.Path(binary)
    stamp_file = binary.with_name(binary.name + ".stamp")
    cpp_file = binary.with_name(binary.name + ".cpp")
    cpp_stamp = binary.with_name(binary.name + ".cpp.sha256")
    if binary.exists() and stamp_file.exists() and stamp_file.read_text() == wanted:
        print("up to date:", binary)
        return True
    stamp_file.unlink(missing_ok=True)
    if run([primec, "--emit=optcpp", source, "-o", cpp_file]).returncode != 0:
        print(f"FAIL: primec cannot compile {source}", file=sys.stderr)
        return False
    compile_command = ["clang++", "-std=c++23", "-O0", "-pthread", *map(str, clang_args), str(cpp_file), "-o", str(binary)]
    digest = hashlib.sha256(" ".join(compile_command).encode())
    inputs = [cpp_file]
    for arg in map(str, clang_args):
        if arg.startswith("-I"):
            inputs += sorted(path for path in pathlib.Path(arg[2:]).iterdir() if path.is_file())
        elif not arg.startswith("-"):
            inputs.append(pathlib.Path(arg))
    for path in inputs:
        digest.update(path.read_bytes())
    cpp_digest = digest.hexdigest()
    if binary.exists() and cpp_stamp.exists() and cpp_stamp.read_text() == cpp_digest:
        print("C++ unchanged, clang++ skipped:", binary)
    else:
        cpp_stamp.unlink(missing_ok=True)
        if run(compile_command).returncode != 0:
            print(f"FAIL: clang++ cannot compile {cpp_file}", file=sys.stderr)
            return False
        cpp_stamp.write_text(cpp_digest)
    cpp_file.unlink()
    stamp_file.write_text(wanted)
    return True
