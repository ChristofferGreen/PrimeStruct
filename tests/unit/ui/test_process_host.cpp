#include "primec/support/ProgressBeat.h"
#include "tests/support/TestScratch.h"
#include "primec/ui/ProcessHost.h"
#include "primec/ui/ProcessProgram.h"

#include "third_party/doctest.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

// The child processes of the UI backends (ps_ui_process_start), run for real against /bin/sh and a few tools every
// POSIX system has. No test waits for a time: each wait ends when the events it needs have arrived (it beats first, so
// the watchdog ends a test that stops getting events, docs/guides/TestWatchdog.md).
TEST_SUITE_BEGIN("primestruct.ui.process_host");

namespace {

using primec::ui::ProcessEvent;
using primec::ui::ProcessHost;
using primec::ui::ProcessOptions;
using primec::ui::ProcessStream;

// What a host reports, as a test reads it.
class Collector {
public:
  primec::ui::ProcessSink sink() {
    return [this](ProcessEvent &&event) {
      std::lock_guard<std::mutex> lock(mutex_);
      events_.push_back(std::move(event));
      arrived_.notify_all();
    };
  }

  // Waits until `done` holds for the events so far (the events are passed under the lock).
  template <class Predicate> void waitUntil(const std::string &what, Predicate done) {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!done(events_)) {
      primec::emitProgressBeat("process host test: waiting for " + what);
      arrived_.wait(lock);
    }
  }

  std::vector<ProcessEvent> events() {
    std::lock_guard<std::mutex> lock(mutex_);
    return events_;
  }

  // Waits for the exit event of `process`; the output of one stream, and the exit.
  ProcessEvent waitForExit(uint64_t process) {
    waitUntil("the exit of " + std::to_string(process),
              [process](const std::vector<ProcessEvent> &events) {
                return std::any_of(
                    events.begin(), events.end(), [process](const ProcessEvent &event) {
                      return event.process == process && event.kind == ProcessEvent::Kind::Exit;
                    });
              });
    for (const ProcessEvent &event : events()) {
      if (event.process == process && event.kind == ProcessEvent::Kind::Exit) {
        return event;
      }
    }
    return {};
  }

  std::string output(uint64_t process, ProcessStream stream) {
    std::string text;
    for (const ProcessEvent &event : events()) {
      if (event.process == process && event.kind == ProcessEvent::Kind::Output &&
          event.stream == stream) {
        text += event.text;
      }
    }
    return text;
  }

  // Waits until `process` wrote at least `size` bytes to standard output.
  void waitForOutput(uint64_t process, size_t size) {
    waitUntil("output of " + std::to_string(process),
              [process, size](const std::vector<ProcessEvent> &events) {
                size_t total = 0;
                for (const ProcessEvent &event : events) {
                  if (event.process == process && event.kind == ProcessEvent::Kind::Output &&
                      event.stream == ProcessStream::Stdout) {
                    total += event.text.size();
                  }
                }
                return total >= size;
              });
  }

private:
  std::mutex mutex_;
  std::condition_variable arrived_;
  std::vector<ProcessEvent> events_;
};

ProcessOptions shell(const std::string &script) {
  ProcessOptions options;
  options.program = "/bin/sh";
  options.arguments = {"-c", script};
  return options;
}

bool started(ProcessHost &host, uint64_t id, const ProcessOptions &options) {
  std::string error;
  const bool ok = host.start(id, options, error);
  CHECK_MESSAGE(ok, error);
  return ok;
}

} // namespace

TEST_CASE("a process reports its output, its errors and its exit code, the exit last") {
  Collector collector;
  ProcessHost host(collector.sink());
  REQUIRE(started(host, 1, shell("printf out; printf err >&2; exit 3")));
  const ProcessEvent exit = collector.waitForExit(1);
  CHECK(exit.status == 3);
  CHECK_FALSE(exit.timedOut);
  CHECK(collector.output(1, ProcessStream::Stdout) == "out");
  CHECK(collector.output(1, ProcessStream::Stderr) == "err");
  CHECK(collector.events().back().kind == ProcessEvent::Kind::Exit);
}

TEST_CASE("a process that is killed by a signal reports minus the signal") {
  Collector collector;
  ProcessHost host(collector.sink());
  REQUIRE(started(host, 1, shell("kill -9 $$")));
  CHECK(collector.waitForExit(1).status == -9);
}

TEST_CASE("input written later reaches the child, and closing it ends a child that waits for it") {
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options;
  options.program = "/bin/cat";
  REQUIRE(started(host, 1, options));
  CHECK(host.write(1, "first\n"));
  collector.waitForOutput(1, 6);
  CHECK(collector.output(1, ProcessStream::Stdout) == "first\n");
  CHECK(host.write(1, "second\n"));
  CHECK(host.closeInput(1));
  CHECK_FALSE(host.closeInput(1));
  CHECK_FALSE(host.write(1, "late\n"));
  const ProcessEvent exit = collector.waitForExit(1);
  CHECK(exit.status == 0);
  CHECK(collector.output(1, ProcessStream::Stdout) == "first\nsecond\n");
}

TEST_CASE("a write is queued at once, however much the child reads") {
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options;
  options.program = "/bin/sh";
  options.arguments = {"-c", "cat > /dev/null"};
  REQUIRE(started(host, 1, options));
  // More than a pipe holds: the call must not wait for the child to read it.
  CHECK(host.write(1, std::string(3u << 20, 'x')));
  CHECK_FALSE(host.write(1, std::string(ProcessHost::MaxQueuedInputBytes + 1, 'x')));
  CHECK(host.closeInput(1));
  CHECK(collector.waitForExit(1).status == 0);
}

TEST_CASE("a child that runs out of time is ended and the exit says so") {
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options;
  options.program = "/bin/sleep";
  options.arguments = {"600"};
  options.timeout = std::chrono::milliseconds(50);
  REQUIRE(started(host, 1, options));
  const ProcessEvent exit = collector.waitForExit(1);
  CHECK(exit.timedOut);
  CHECK(exit.status < 0);
}

TEST_CASE("a child that ignores the termination request is killed after the grace") {
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options;
  options.program = "/bin/sleep";
  options.arguments = {"600"};
  options.timeout = std::chrono::milliseconds(1);
  // An ignored signal stays ignored in a child, so the child never sees the termination request.
  const auto previous = std::signal(SIGTERM, SIG_IGN);
  const bool ok = started(host, 1, options);
  std::signal(SIGTERM, previous);
  REQUIRE(ok);
  const ProcessEvent exit = collector.waitForExit(1);
  CHECK(exit.timedOut);
  CHECK(exit.status == -9);
}

TEST_CASE("a stopped process sends nothing after stop returns, and the host ends it") {
  Collector collector;
  {
    ProcessHost host(collector.sink());
    ProcessOptions options;
    options.program = "/bin/cat";
    REQUIRE(started(host, 1, options));
    REQUIRE(started(host, 2, shell("printf two")));
    CHECK(host.write(1, "before\n"));
    collector.waitForOutput(1, 7);
    CHECK(host.stop(1));
    CHECK(host.write(1, "after\n") == false);
    CHECK(collector.waitForExit(2).status == 0);
    CHECK_FALSE(host.stop(99));
    // Leaving this scope ends the host, which joins the stopped process's thread: its exit was dropped.
  }
  for (const ProcessEvent &event : collector.events()) {
    CHECK_FALSE((event.process == 1 && event.kind == ProcessEvent::Kind::Exit));
  }
}

TEST_CASE(
    "a program that is not there, and a folder that is not there, fail to start with a reason") {
  Collector collector;
  ProcessHost host(collector.sink());
  std::string error;
  ProcessOptions missing;
  missing.program = "/nonexistent/program";
  CHECK_FALSE(host.start(1, missing, error));
  CHECK_FALSE(error.empty());
  ProcessOptions wrongFolder = shell("true");
  wrongFolder.workingFolder = "/nonexistent/folder";
  error.clear();
  CHECK_FALSE(host.start(2, wrongFolder, error));
  CHECK_FALSE(error.empty());
  ProcessOptions none;
  error.clear();
  CHECK_FALSE(host.start(3, none, error));
  CHECK_FALSE(host.write(1, "x"));
}

TEST_CASE("a child gets the working folder and the added environment") {
  const std::filesystem::path folder = primec::testing::testScratchDir("process_host_folder");
  std::filesystem::create_directories(folder);
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options = shell("pwd; printf %s \"$PS_PROCESS_TEST\"");
  options.workingFolder = folder.string();
  options.environment = {{"PS_PROCESS_TEST", "added"}};
  REQUIRE(started(host, 1, options));
  CHECK(collector.waitForExit(1).status == 0);
  CHECK(collector.output(1, ProcessStream::Stdout) ==
        std::filesystem::canonical(folder).string() + "\nadded");
}

TEST_CASE("output beyond what waits for the program is read only as the program takes it") {
  Collector collector;
  ProcessHost host(collector.sink());
  constexpr size_t Total = 9u << 20;
  REQUIRE(started(host, 1, shell("head -c " + std::to_string(Total) + " /dev/zero")));
  size_t taken = 0;
  while (taken < Total) {
    collector.waitUntil("more output", [&](const std::vector<ProcessEvent> &events) {
      size_t total = 0;
      for (const ProcessEvent &event : events) {
        total += event.kind == ProcessEvent::Kind::Output ? event.text.size() : 0;
      }
      return total > taken;
    });
    size_t total = 0;
    for (const ProcessEvent &event : collector.events()) {
      total += event.kind == ProcessEvent::Kind::Output ? event.text.size() : 0;
    }
    host.acknowledge(1, total - taken);
    taken = total;
  }
  CHECK(taken == Total);
  CHECK(collector.waitForExit(1).status == 0);
}

TEST_CASE(
    "a program name is looked up beside the running program or in the build tree, a path is kept") {
  CHECK(primec::ui::locateProgram("/bin/sh") == "/bin/sh");
  CHECK(primec::ui::locateProgram("").empty());
  CHECK(primec::ui::locateProgram("no-such-program-anywhere").empty());
}

TEST_CASE("a bare program name resolves via PATH with posix_spawnp") {
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options;
  options.program = "sh";
  options.arguments = {"-c", "printf path-ok"};
  REQUIRE(started(host, 1, options));
  const ProcessEvent exit = collector.waitForExit(1);
  CHECK(exit.status == 0);
  CHECK(collector.output(1, ProcessStream::Stdout) == "path-ok");
}

TEST_CASE("structured arguments preserve newlines and spaces, and envp overrides existing vars") {
  Collector collector;
  ProcessHost host(collector.sink());
  ProcessOptions options;
  options.program = "sh";
  options.arguments = {
      "-c",
      "printf '[%s]|[%s]|[%s]|[%s]' \"$1\" \"$2\" \"$GIT_TERMINAL_PROMPT\" \"$COPYFILE_DISABLE\"",
      "sh",
      "line1\nline2",
      "two words",
  };
  options.environment = {
      {"GIT_TERMINAL_PROMPT", "0"},
      {"COPYFILE_DISABLE", "1"},
  };
  REQUIRE(started(host, 1, options));
  const ProcessEvent exit = collector.waitForExit(1);
  CHECK(exit.status == 0);
  CHECK(collector.output(1, ProcessStream::Stdout) == "[line1\nline2]|[two words]|[0]|[1]");
}

TEST_CASE("pid is exposed while running and stop terminates the entire process group via killpg") {
  Collector collector;
  ProcessHost host(collector.sink());
  CHECK(host.pid(999) == 0);
  ProcessOptions options;
  options.program = "/bin/sh";
  options.arguments = {"-c", "/bin/sleep 600 & echo $!; wait"};
  REQUIRE(started(host, 1, options));
  const int32_t childPid = host.pid(1);
  CHECK(childPid > 0);
  // Wait until the shell prints the grandchild sleep PID.
  collector.waitUntil("grandchild pid line", [](const std::vector<ProcessEvent> &events) {
    std::string out;
    for (const ProcessEvent &e : events) {
      if (e.process == 1 && e.kind == ProcessEvent::Kind::Output &&
          e.stream == ProcessStream::Stdout) {
        out += e.text;
      }
    }
    return out.find('\n') != std::string::npos;
  });
  const std::string out = collector.output(1, ProcessStream::Stdout);
  const int32_t grandchildPid = std::stoi(out.substr(0, out.find('\n')));
  REQUIRE(grandchildPid > 0);
  CHECK(::kill(static_cast<pid_t>(grandchildPid), 0) == 0);

  REQUIRE(host.stop(1));
  // Wait up to 2 seconds for killpg(SIGTERM) to terminate the grandchild.
  bool grandchildGone = false;
  for (int i = 0; i < 200; ++i) {
    if (::kill(static_cast<pid_t>(grandchildPid), 0) != 0 && errno == ESRCH) {
      grandchildGone = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  CHECK(grandchildGone);
}

TEST_SUITE_END();
