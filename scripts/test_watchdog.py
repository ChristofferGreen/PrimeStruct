#!/usr/bin/env python3
"""Run one test command and kill it when it stops reporting progress.

Usage: test_watchdog.py --silence SECONDS --hard-cap SECONDS -- COMMAND [ARGS...]

The command runs in its own process group with a pipe on its output and a
second pipe, the beat pipe, whose write end it inherits as the descriptor
named by PRIMESTRUCT_BEAT_FD. A beat is one line of text written to that
descriptor by the test's work loop. Progress is a beat or any output on the
command's stdout or stderr. The whole process group is killed when no progress
arrived for --silence seconds, or when the command has run for --hard-cap
seconds whatever it reports. The message names the last beat. See
docs/guides/TestWatchdog.md.
"""

import argparse
import collections
import os
import select
import signal
import subprocess
import sys
import time

BEAT_ENV = "PRIMESTRUCT_BEAT_FD"
KILLED_EXIT_CODE = 124
MAX_BEAT_LINE = 4096
BEAT_HISTORY = 8
SNAPSHOT_TIMEOUT_SECONDS = 10
SNAPSHOT_MAX_PROCESSES = 30
SNAPSHOT_MAX_COMMAND = 140
# A look of the watchdog this much later (awake time) than the poll interval means the machine did not schedule it.
STALL_NOTICE_SECONDS = 10
# Wall-clock time that passed while the monotonic clock stood still is time the machine was asleep.
SLEEP_NOTICE_SECONDS = 5


class WatchResult:
    def __init__(self, exit_code, killed, last_beat, message):
        self.exit_code = exit_code
        # None, "silence" or "hard-cap".
        self.killed = killed
        self.last_beat = last_beat
        self.message = message


def _format_seconds(value):
    return "%g" % round(value, 1)


def _run_text(command):
    """Output of a short read-only command, or an empty string when it fails."""
    try:
        completed = subprocess.run(
            command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            stdin=subprocess.DEVNULL, timeout=SNAPSHOT_TIMEOUT_SECONDS)
    except (OSError, subprocess.SubprocessError):
        return ""
    return completed.stdout.decode("utf-8", "replace")


def parse_ps_duration(text):
    """Seconds of a `ps` time field (`[[dd-]hh:]mm:ss[.ff]`), or None."""
    try:
        days = 0
        if "-" in text:
            day_text, text = text.split("-", 1)
            days = int(day_text)
        total = 0.0
        for part in text.split(":"):
            total = total * 60 + float(part)
        return days * 86400 + total
    except ValueError:
        return None


def describe_cpu_share(rows):
    """One line on how much CPU a group got: `rows` are (elapsed, cpu) seconds per live process.

    A group that is stuck shows a share near zero in states S; one that is starved shows a small share in state R while
    the load average is above the core count; a runaway shows a share near one core per process.
    """
    elapsed = [e for e, _ in rows if e is not None]
    if not elapsed:
        return ""
    cpu = sum(c for _, c in rows if c is not None)
    longest = max(elapsed)
    share = cpu / longest if longest > 0 else 0.0
    return "group CPU time %.1f s over %.1f s elapsed: %.0f%% of one core" % (cpu, longest, share * 100)


def system_snapshot(pgid):
    """Describes the machine and the command's process group for a kill message.

    A test that passes alone and is killed in a gate needs more than "it was
    slow": this names what the machine was doing (load, swap, free memory) and
    which processes of the group were alive, how long, and in which state
    (R running, S sleeping, U uninterruptible wait, T stopped) with how much
    CPU time. Best effort: every part is skipped when its tool is missing.
    """
    lines = []
    try:
        load = os.getloadavg()
        lines.append("load average %.1f %.1f %.1f" % load)
    except OSError:
        pass
    swap = _run_text(["sysctl", "-n", "vm.swapusage"]).strip()
    if swap:
        lines.append("swap: " + swap)
    free = _run_text(["sysctl", "-n", "kern.memorystatus_level"]).strip()
    if free:
        lines.append("memory free level: %s%%" % free)
    table = _run_text(["ps", "-A", "-o", "pid=,ppid=,pgid=,stat=,etime=,time=,command="])
    group = []
    shares = []
    for row in table.splitlines():
        fields = row.split(None, 6)
        if len(fields) >= 6 and fields[2] == str(pgid):
            shares.append((parse_ps_duration(fields[4]), parse_ps_duration(fields[5])))
            group.append("  pid %s ppid %s state %s elapsed %s cpu %s %s" % (
                fields[0], fields[1], fields[3], fields[4], fields[5],
                (fields[6] if len(fields) > 6 else "")[:SNAPSHOT_MAX_COMMAND]))
    lines.append("process group %s: %d process(es) alive" % (pgid, len(group)))
    share_line = describe_cpu_share(shares)
    if share_line:
        lines.append(share_line)
    lines.extend(group[:SNAPSHOT_MAX_PROCESSES])
    if len(group) > SNAPSHOT_MAX_PROCESSES:
        lines.append("  ... %d more" % (len(group) - SNAPSHOT_MAX_PROCESSES))
    return "\n".join(lines)


class Watchdog:
    """Runs a command and decides from beats and output when to kill it.

    `clock` returns seconds and is read only by this object; tests inject a
    clock they advance themselves. `on_beat(line)` runs after a beat is
    recorded, `on_output(data)` after output is forwarded.
    """

    def __init__(self, command, silence, hard_cap, clock=time.monotonic,
                 poll_interval=0.5, out=None, err=None, stdin=None,
                 env=None, pass_fds=(), on_beat=None, on_output=None,
                 snapshot=system_snapshot, wall_clock=time.time):
        self.command = list(command)
        self.silence = silence
        self.hard_cap = hard_cap
        self.clock = clock
        self.poll_interval = poll_interval
        self.out = out if out is not None else sys.stdout.buffer
        self.err = err if err is not None else sys.stderr
        self.stdin = stdin
        self.env = dict(os.environ if env is None else env)
        self.pass_fds = tuple(pass_fds)
        self.on_beat = on_beat
        self.on_output = on_output
        self.snapshot = snapshot
        self.wall_clock = wall_clock
        self.pid = None
        self.start_mono = None
        self.start_wall = None
        # Time the machine was asleep (wall clock ahead of the monotonic clock) and the longest stretch the watchdog
        # itself was not scheduled while awake, both since the command started.
        self.slept = 0.0
        self.longest_gap = 0.0

    def kill_group(self):
        if self.pid is None:
            return
        try:
            os.killpg(self.pid, signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            pass

    def run(self):
        beat_read, beat_write = os.pipe()
        os.set_inheritable(beat_write, True)
        env = dict(self.env)
        env[BEAT_ENV] = str(beat_write)
        try:
            proc = subprocess.Popen(
                self.command, stdin=self.stdin, stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT, env=env, start_new_session=True,
                pass_fds=(beat_write,) + self.pass_fds)
        finally:
            os.close(beat_write)
        self.pid = proc.pid
        try:
            return self._watch(proc, beat_read)
        finally:
            self.kill_group()
            proc.stdout.close()
            os.close(beat_read)
            proc.wait()

    def clock_report(self):
        """Wall time against awake (monotonic) time since the start, for a message; empty before the start.

        CTest's TIMEOUT runs on a clock that includes the time the machine was asleep, and the monotonic clock of this
        watchdog (macOS `mach_absolute_time`) does not: when the machine slept during a gate, CTest times every running
        entry out at wake although none was slow, and no watchdog clock can see the cap reached.
        """
        if self.start_mono is None:
            return ""
        wall = self.wall_clock() - self.start_wall
        awake = self.clock() - self.start_mono
        text = ("clocks since start: %s s wall, %s s awake (monotonic); asleep %s s; the watchdog itself was not "
                "scheduled for up to %s s at a time"
                % (_format_seconds(wall), _format_seconds(awake), _format_seconds(max(self.slept, wall - awake)),
                   _format_seconds(self.longest_gap)))
        return text

    def _note_clocks(self, last_mono, last_wall):
        """Compares the two clocks over one poll and reports sleep at once; returns the new readings."""
        mono = self.clock()
        wall = self.wall_clock()
        asleep = (wall - last_wall) - (mono - last_mono)
        if asleep > SLEEP_NOTICE_SECONDS:
            self.slept += asleep
            self.err.write("test_watchdog: the machine slept for about %s s (the wall clock ran ahead of the monotonic "
                           "clock); CTest's TIMEOUT counts that time and this watchdog does not, so a CTest timeout "
                           "that follows is the sleep, not this test\n" % _format_seconds(asleep))
            self.err.flush()
        gap = mono - last_mono
        if gap - self.poll_interval > STALL_NOTICE_SECONDS and gap > self.longest_gap:
            self.longest_gap = gap
        return mono, wall

    def _watch(self, proc, beat_read):
        start = self.clock()
        self.start_mono = start
        self.start_wall = self.wall_clock()
        last_mono, last_wall = start, self.start_wall
        last_progress = start
        last_beat = None
        last_beat_at = None
        beat_count = 0
        recent = collections.deque(maxlen=BEAT_HISTORY)
        pending = b""
        out_fd = proc.stdout.fileno()
        open_fds = {beat_read, out_fd}
        killed = None
        message = ""

        def pump(timeout):
            nonlocal last_progress, last_beat, last_beat_at, pending, beat_count
            if not open_fds:
                if timeout:
                    time.sleep(min(timeout, 0.01))
                return False
            ready, _, _ = select.select(sorted(open_fds), [], [], timeout)
            for fd in ready:
                data = os.read(fd, 65536)
                if not data:
                    open_fds.discard(fd)
                    continue
                now = self.clock()
                last_progress = now
                if fd == beat_read:
                    pending += data
                    while b"\n" in pending:
                        line, pending = pending.split(b"\n", 1)
                        last_beat = line[:MAX_BEAT_LINE].decode("utf-8", "replace")
                        last_beat_at = now - start
                        beat_count += 1
                        recent.append((last_beat_at, last_beat))
                        if self.on_beat:
                            self.on_beat(last_beat)
                    if len(pending) > MAX_BEAT_LINE:
                        pending = b""
                else:
                    self.out.write(data)
                    self.out.flush()
                    if self.on_output:
                        self.on_output(data)
            return bool(ready)

        while True:
            pump(self.poll_interval)
            last_mono, last_wall = self._note_clocks(last_mono, last_wall)
            if proc.poll() is not None:
                break
            now = self.clock()
            if now - start > self.hard_cap:
                killed = "hard-cap"
                message = ("test_watchdog: killed at the hard cap of %s s; %s"
                           % (_format_seconds(self.hard_cap),
                              self._describe_last(last_beat, last_beat_at)))
                break
            if now - last_progress > self.silence:
                killed = "silence"
                message = ("test_watchdog: killed after %s s without a beat "
                           "or output (limit %s s); %s"
                           % (_format_seconds(now - last_progress),
                              _format_seconds(self.silence),
                              self._describe_last(last_beat, last_beat_at)))
                break
        if killed:
            # Describe the group before it dies: the state of its processes is
            # what names the cause of a stall.
            message += "\n" + self._describe_history(recent, beat_count, self.clock() - start)
            self._note_clocks(last_mono, last_wall)
            report = self.clock_report()
            if report:
                message += "\n" + report
            if self.snapshot:
                message += "\n" + self.snapshot(self.pid)
            self.kill_group()
            proc.wait()
            self.err.write(message + "\n")
            self.err.flush()
        else:
            # The command ended on its own: forward what it left in the
            # pipes, then stop anything it left running in its group.
            self.kill_group()
            while pump(0):
                pass
        code = proc.wait()
        if killed:
            code = KILLED_EXIT_CODE
        elif code < 0:
            # Ended by a signal the watchdog did not send (the kernel's memory killer, a full disk, another worker):
            # CTest would report only "Failed" with no output, so name the signal here.
            message = self._describe_signal(-code, last_beat, last_beat_at, self.clock() - start)
            self.err.write(message + "\n")
            self.err.flush()
            code = 128 - code
        return WatchResult(code, killed, last_beat, message)

    def _describe_signal(self, signum, last_beat, last_beat_at, elapsed):
        try:
            name = signal.Signals(signum).name
        except ValueError:
            name = "signal %d" % signum
        message = ("test_watchdog: the command was ended by %s (%d) after %s s, not by this watchdog; %s"
                   % (name, signum, _format_seconds(elapsed), self._describe_last(last_beat, last_beat_at)))
        report = self.clock_report()
        if report:
            message += "\n" + report
        return message

    @staticmethod
    def _describe_history(recent, beat_count, elapsed):
        lines = ["test_watchdog: %d beat(s) in %s s; the last %d:" % (
            beat_count, _format_seconds(elapsed), len(recent))]
        for at, line in recent:
            lines.append("  %s s: %s" % (_format_seconds(at), line))
        return "\n".join(lines)

    @staticmethod
    def _describe_last(last_beat, last_beat_at):
        if last_beat is None:
            return "no beat was ever received"
        return "last beat: \"%s\" at %s s after start" % (
            last_beat, _format_seconds(last_beat_at))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--silence", type=float, required=True,
                        help="kill after this many seconds without a beat or output")
    parser.add_argument("--hard-cap", type=float, required=True,
                        help="kill after this many seconds whatever the beats say")
    parser.add_argument("--poll-interval", type=float, default=0.5)
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    command = args.command
    if command and command[0] == "--":
        command = command[1:]
    if not command:
        parser.error("a command is required after --")
    watchdog = Watchdog(command, args.silence, args.hard_cap,
                        poll_interval=args.poll_interval)

    def on_term(signum, frame):
        # CTest ends a wrapped entry at its TIMEOUT with this signal: say where the entry was and what the clocks read.
        report = watchdog.clock_report()
        if report:
            sys.stderr.write("test_watchdog: ended by signal %d from its parent (CTest TIMEOUT) before a watchdog "
                             "limit was reached; %s\n" % (signum, report))
            sys.stderr.flush()
        watchdog.kill_group()
        sys.exit(128 + signum)

    signal.signal(signal.SIGTERM, on_term)
    signal.signal(signal.SIGINT, on_term)
    try:
        return watchdog.run().exit_code
    except FileNotFoundError as error:
        sys.stderr.write("test_watchdog: %s\n" % error)
        return 127


if __name__ == "__main__":
    sys.exit(main())
