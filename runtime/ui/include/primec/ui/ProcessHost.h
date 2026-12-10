#pragma once

// Child processes for a UI backend (ps_ui_process_start in runtime/ui/include/primec/ui/NativeUi.h). A process runs in its own
// child with pipes on its standard input, output and error; one I/O thread per process reads the output and writes the
// input, so the caller never waits on the child: a child that hangs, dies or prints without end costs the caller a
// thread and a bounded amount of memory, nothing more. The same host serves a program that runs once (a compiler pass
// whose output is read at its end) and a long-lived one that is talked to (a debug adapter): output arrives as events
// as it is read, and input can be written at any time.
//
// Nothing here runs until `ProcessHost::start`; a backend creates no host before its program starts a process.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace primec::ui {

struct ProcessOptions {
  // The program to run: a path (see locateProgram in runtime/ui/include/primec/ui/ProcessProgram.h for a bare name).
  std::string program;
  // The arguments after the program's name.
  std::vector<std::string> arguments;
  // The child's working folder; empty keeps the caller's.
  std::string workingFolder;
  // Variables added to (or replacing those of) the caller's environment.
  std::vector<std::pair<std::string, std::string>> environment;
  // Ends a child that still runs after this long (a termination request, then a kill); zero means no limit.
  std::chrono::milliseconds timeout{0};
};

enum class ProcessStream : int32_t { Stdout = 1, Stderr = 2 };

struct ProcessEvent {
  enum class Kind { Output, Exit } kind = Kind::Output;
  uint64_t process = 0;
  // Output: the stream and what it wrote (a piece, which may end inside a line or a UTF-8 character).
  ProcessStream stream = ProcessStream::Stdout;
  std::string text;
  // Exit: the exit code (0 or more) or minus the signal number that ended the process, and whether the timeout did.
  int32_t status = 0;
  bool timedOut = false;
};

// Receives the events of every process of a host, on the processes' I/O threads, in order for one process (output of
// both streams as it was read, then the exit event last). It must return quickly, may not call back into the host, and
// is not called for a process after `stop` returned.
using ProcessSink = std::function<void(ProcessEvent &&event)>;

class ProcessHost {
public:
  // The most output of one process that waits for the caller (`acknowledge` lowers it); beyond it the process is not
  // read, so a full pipe makes the child wait. The most input that waits for the child (`write` fails beyond it).
  static constexpr size_t MaxUndeliveredBytes = 4u << 20;
  static constexpr size_t MaxQueuedInputBytes = 4u << 20;
  // How long a child gets to end after a termination request before it is killed.
  static constexpr std::chrono::milliseconds TerminationGrace{1000};

  explicit ProcessHost(ProcessSink sink);
  // Kills every child that still runs and joins the threads; no event is delivered during it.
  ~ProcessHost();
  ProcessHost(const ProcessHost &) = delete;
  ProcessHost &operator=(const ProcessHost &) = delete;

  // Starts `options.program` as the process `id` (the caller's number, unused by any process of this host). False, with
  // `error` set, when the program cannot be started (not found, not executable, no such working folder, no pipes).
  bool start(uint64_t id, const ProcessOptions &options, std::string &error);
  // Queues `text` for the child's standard input and returns at once. False for an unknown, ended, stopped or input-closed
  // process, or when more than MaxQueuedInputBytes wait.
  bool write(uint64_t id, std::string_view text);
  // Closes the child's standard input after what was written. False for an unknown, ended or stopped process, or an
  // input that is closed already.
  bool closeInput(uint64_t id);
  // Ends the process (terminated, killed after the grace) and drops its events: no event of it reaches the sink once
  // this returns. Does not wait for the child. False for an unknown process.
  bool stop(uint64_t id);
  // The OS process id of a running process, or 0 for an unknown or ended process.
  int32_t pid(uint64_t id);
  // The caller took `bytes` of output events of the process: it may be read again if it was waiting for that.
  void acknowledge(uint64_t id, size_t bytes);

  // One process's state (an implementation detail; public for the thread that runs it).
  struct Process;

private:
  // Joins the threads of processes that ended and forgets them.
  void reap();

  ProcessSink sink_;
  std::mutex mutex_;
  std::map<uint64_t, std::shared_ptr<Process>> processes_;
};

} // namespace primec::ui
