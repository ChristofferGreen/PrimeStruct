// /std/inspector (docs/architecture/VmInspectorPlan.md, docs/spec/stdlib-reference.md): the debug-session client and the description of a
// stopped program. The frames the client reads are real answers of `primevm --debug-dap` on a small program
// (tests/fixtures/inspector/seg_*.frames, one JSON message per line, made by the capture script described in docs/roadmap/todo_log.md), the states
// are the goldens of tests/fixtures/vm_snapshot/. One small program runs on `primevm` per scenario and prints what the
// cases check; run with PRIMESTRUCT_UPDATE_INSPECTOR_GOLDENS set to rewrite the descriptions under
// tests/fixtures/inspector/ and read the diff. No window is opened: a description is text.
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.backend.inspector");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string Fixtures = std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/";

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

std::vector<std::string> linesOf(const std::string &text) {
  std::vector<std::string> lines;
  std::istringstream stream(text);
  for (std::string line; std::getline(stream, line);) {
    lines.push_back(line);
  }
  return lines;
}

// The scenarios, chosen by PS_INSPECTOR_SCENARIO; the fixtures folder is PS_INSPECTOR_FIXTURES and the jobs file of the
// `describe` scenario PS_INSPECTOR_JOBS (one `snapshot|selected` per line). Each prints what the cases read.
const std::string Program = R"(import /std/collections/*
import /std/inspector/*
import /std/os/*
import /std/text/*
import /std/text/view/*

[String effects(heap_alloc)]
framed([StringView] body) {
  [String mut] out{String{}}
  out.append("Content-Length: ")
  out.appendI64(convert<i64>(body.count()))
  out.append("\r\n\r\n")
  appendView(out, body)
  return(out)
}

[String effects(file_read, io_out, heap_alloc)]
read_file([StringView] path) {
  [String mut] text{String{}}
  if(readTextInto(path, text) != 0) {
    print_line("cannot read")
  }
  return(text)
}

// Gives every line of the frames file to the client as a frame, `piece` bytes at a time.
[effects(file_read, io_out, heap_alloc)]
feed_frames([DebugClient mut] client, [StringView] path, [i32] piece) {
  [String] text{read_file(path)}
  [i32 mut] line{0}
  while(line < text.view().lineCount()) {
    [String] frame{framed(text.view().lineAt(line))}
    [i32 mut] at{0}
    while(at < frame.count()) {
      [i32] stop{at + piece}
      if(stop > frame.count()) {
        client.feed(frame.view().slice(at, frame.count()))
      } else {
        client.feed(frame.view().slice(at, stop))
      }
      at = at + piece
    }
    line = line + 1
  }
}

[effects(io_out, heap_alloc)]
report([DebugClient mut] client) {
  print("phase=")
  print_line(client.phase)
  print("reason=")
  print_line(client.reason.view())
  print("stops=")
  print_line(client.stops)
  print("exit=")
  print_line(client.exitCode)
  [StateReader mut] reader{StateReader{}}
  reader.load(client.snapshot.view())
  print("line=")
  if(reader.valid()) {
    print_line(reader.topLine())
  } else {
    print_line(-1)
  }
}

[effects(io_out, heap_alloc)]
sent([DebugClient mut] client) {
  [String] queued{client.takeOutput()}
  print("sent=")
  print_line(queued.view().replaceAll(textOf("\r\n"), textOf("<crlf>")).view())
}

[effects(io_out, file_read, heap_alloc)]
main() {
  [String] folder{envOr(stringFrom("PS_INSPECTOR_FIXTURES"), stringFrom(""))}
  [String] scenario{envOr(stringFrom("PS_INSPECTOR_SCENARIO"), stringFrom(""))}
  [String mut] start{String{}}
  start.appendString(folder)
  start.append("/seg_start.frames")
  [String mut] step{String{}}
  step.appendString(folder)
  step.append("/seg_step1.frames")
  [String mut] finish{String{}}
  finish.appendString(folder)
  finish.append("/seg_exit.frames")
  [DebugClient mut] client{DebugClient{}}
  if(scenario.equalsText("requests")) {
    client.begin()
    sent(client)
    [vector<i32> mut] lines{vector<i32>()}
    lines.push(4)
    lines.push(9)
    client.setBreakpoints("/project/main.prime", lines)
    sent(client)
    client.finish()
    sent(client)
    report(client)
  }
  if(scenario.equalsText("session") || scenario.equalsText("session_bytes")) {
    [i32 mut] piece{100000}
    if(scenario.equalsText("session_bytes")) {
      piece = 7
    }
    [vector<i32> mut] lines{vector<i32>()}
    lines.push(24)
    client.setBreakpoints("/project/main.prime", lines)
    client.begin()
    sent(client)
    feed_frames(client, start.view(), piece)
    report(client)
    sent(client)
    client.stepLine()
    sent(client)
    feed_frames(client, step.view(), piece)
    report(client)
    sent(client)
    client.resume()
    sent(client)
    feed_frames(client, finish.view(), piece)
    report(client)
    sent(client)
  }
  if(scenario.equalsText("two_files")) {
    [vector<i32> mut] first{vector<i32>()}
    first.push(3)
    client.setBreakpoints("/p/a.prime", first)
    [vector<i32> mut] second{vector<i32>()}
    second.push(5)
    second.push(6)
    client.setBreakpoints("/p/b.prime", second)
    [vector<i32> mut] again{vector<i32>()}
    again.push(7)
    client.setBreakpoints("/p/a.prime", again)
    [vector<i32> mut] none{vector<i32>()}
    client.setBreakpoints("/p/c.prime", none)
    client.begin()
    sent(client)
    feed_frames(client, start.view(), 100000)
    report(client)
    sent(client)
    client.clearBreakpoints()
    client.begin()
    sent(client)
    feed_frames(client, start.view(), 100000)
    sent(client)
  }
  if(scenario.equalsText("failure")) {
    client.begin()
    sent(client)
    client.feed("noise before a frame")
    client.feedErrors("primevm: error: bad program\nsecond line")
    client.processEnded(1, false)
    report(client)
    client.begin()
    client.processEnded(-11, false)
    report(client)
    client.begin()
    client.processEnded(0, true)
    report(client)
  }
  if(scenario.equalsText("describe")) {
    [String] jobs{read_file(envOr(stringFrom("PS_INSPECTOR_JOBS"), stringFrom("")).view())}
    [i32 mut] job{0}
    while(job < jobs.view().lineCount()) {
      [StringView] spec{jobs.view().lineAt(job)}
      [i32] bar{spec.indexOfByte(124u8)}
      [String] snapshot{read_file(spec.slice(0, bar))}
      [ControlState mut] controls{ControlState{}}
      controls.continueRun = true
      controls.step = true
      controls.stop = true
      print_line(describe_inspector(snapshot.view(), "Stopped at the start of the program", false, controls,
                                    spec.slice(bar + 1, spec.count()), 960).view())
      job = job + 1
    }
  }
  return(0)
}
)";

struct Run {
  int status;
  std::string output;
  std::string error;
};

Run runScenario(const std::string &scenario, const std::string &jobs = "") {
  const std::filesystem::path dir = primec::testing::testScratchDir("inspector");
  std::filesystem::create_directories(dir);
  const std::filesystem::path program = dir / "inspector_program.prime";
  std::ofstream(program, std::ios::binary) << Program;
  const std::filesystem::path jobsFile = dir / (scenario + "_jobs.txt");
  std::ofstream(jobsFile, std::ios::binary) << jobs;
  const std::filesystem::path out = dir / (scenario + "_out.txt");
  const std::filesystem::path err = dir / (scenario + "_err.txt");
  const std::string primevm = (std::filesystem::path(Primec).parent_path() / "primevm").string();
  const std::string command = "env PS_INSPECTOR_SCENARIO=" + scenario +
                              " PS_INSPECTOR_FIXTURES=" + shellQuote(Fixtures + "inspector") +
                              " PS_INSPECTOR_JOBS=" + shellQuote(jobsFile.string()) + " " +
                              shellQuote(primevm) + " " + shellQuote(program.string()) + " > " +
                              shellQuote(out.string()) + " 2> " + shellQuote(err.string());
  const int raw = std::system(command.c_str());
  return Run{WIFEXITED(raw) ? WEXITSTATUS(raw) : -1, readFile(out), readFile(err)};
}

std::string frame(const std::string &body) {
  return "Content-Length: " + std::to_string(body.size()) + "<crlf><crlf>" + body;
}

// Compares with the golden; with PRIMESTRUCT_UPDATE_INSPECTOR_GOLDENS set it writes the golden instead.
void checkGolden(const std::string &actual, const std::string &goldenName) {
  const std::string golden = Fixtures + "inspector/" + goldenName;
  if (std::getenv("PRIMESTRUCT_UPDATE_INSPECTOR_GOLDENS") != nullptr) {
    std::ofstream(golden, std::ios::binary) << actual;
    return;
  }
  CHECK_MESSAGE(actual == readFile(golden),
                goldenName << " differs from the description printed by /std/inspector");
}

// The requests the client sends for the entry of a session.
const std::string InitializeFrame = frame(
    R"({"seq":1,"type":"request","command":"initialize","arguments":{"adapterID":"primestruct","linesStartAt1":true}})");
const std::string LaunchFrame =
    frame(R"({"seq":2,"type":"request","command":"launch","arguments":{}})");
} // namespace

TEST_CASE(
    "the client starts a session with initialize and launch, sets breakpoints and disconnects") {
  const Run run = runScenario("requests");
  CHECK_MESSAGE(run.status == 0, run.error);
  const std::vector<std::string> lines = linesOf(run.output);
  REQUIRE(lines.size() >= 7);
  CHECK(lines[0] == "sent=" + InitializeFrame + LaunchFrame);
  // A session that has not stopped yet queues the breakpoints at once: one request with the file and the lines.
  CHECK(
      lines[1] ==
      "sent=" +
          frame(
              R"({"seq":3,"type":"request","command":"setBreakpoints","arguments":{"source":{"path":)"
              R"("/project/main.prime"},"breakpoints":[{"line":4},{"line":9}]}})"));
  CHECK(lines[2] ==
        "sent=" + frame(R"({"seq":4,"type":"request","command":"disconnect","arguments":{}})"));
  CHECK(lines[3] == "phase=0");
}

TEST_CASE("a session starts with the breakpoints of every file, one request per file") {
  const Run run = runScenario("two_files");
  CHECK_MESSAGE(run.status == 0, run.error);
  const std::string &out = run.output;
  const size_t first =
      out.find("\"path\":\"/p/b.prime\"},\"breakpoints\":[{\"line\":5},{\"line\":6}]");
  const size_t second = out.find("\"path\":\"/p/a.prime\"},\"breakpoints\":[{\"line\":7}]");
  // Setting a file again replaces its lines only; the files go in the order they were first set (b, then a, which a replaced
  // in place of nothing: it was dropped and set again).
  CHECK(first != std::string::npos);
  CHECK(second != std::string::npos);
  CHECK(first < second);
  CHECK(out.find("{\"line\":3}") == std::string::npos);
  // A file with no line sends nothing, and a client cleared of its breakpoints sends none at `initialized`.
  CHECK(out.find("/p/c.prime") == std::string::npos);
  size_t requests = 0;
  for (size_t at = out.find("\"command\":\"setBreakpoints\""); at != std::string::npos;
       at = out.find("\"command\":\"setBreakpoints\"", at + 1)) {
    ++requests;
  }
  CHECK(requests == 2);
}

TEST_CASE("a session reads a stop, steps to the next line and ends with the program") {
  const Run run = runScenario("session");
  CHECK_MESSAGE(run.status == 0, run.error);
  const std::vector<std::string> lines = linesOf(run.output);
  REQUIRE(lines.size() >= 19);
  CHECK(lines[0] == "sent=" + InitializeFrame + LaunchFrame);
  // The first stop is the entry: the client answers `initialized` with the breakpoints and configurationDone, and each
  // stop with a snapshot request; the state is the one of line 21.
  CHECK(lines[1] == "phase=2");
  CHECK(lines[2] == "reason=Stopped at the start of the program");
  CHECK(lines[3] == "stops=2");
  CHECK(lines[5] == "line=21");
  CHECK(lines[6].find("\"command\":\"setBreakpoints\"") != std::string::npos);
  CHECK(lines[6].find("\"breakpoints\":[{\"line\":24}]") != std::string::npos);
  CHECK(lines[6].find("\"command\":\"configurationDone\"") != std::string::npos);
  CHECK(lines[6].find("\"command\":\"primestruct/snapshot\"") != std::string::npos);
  // A step goes to the next source line: the first VM step stays on line 21, so the client asks again, and only the
  // settled state is published (one more stop).
  CHECK(lines[7].find("\"command\":\"next\"") != std::string::npos);
  CHECK(lines[8] == "phase=2");
  CHECK(lines[9] == "reason=Stopped after a step");
  CHECK(lines[10] == "stops=3");
  CHECK(lines[12] == "line=22");
  // A step sent twice (the first stop was on the same line): the second `next` and two snapshot requests.
  const std::string again = lines[13];
  CHECK(again.find("\"command\":\"next\"") != std::string::npos);
  CHECK(again.find("\"command\":\"primestruct/snapshot\"") != std::string::npos);
  CHECK(lines[14].find("\"command\":\"continue\"") != std::string::npos);
  CHECK(lines[15] == "phase=4");
  CHECK(lines[16] == "reason=The program ended with code 11");
  CHECK(lines[18] == "exit=11");
}

TEST_CASE("frames that arrive a few bytes at a time are read like whole ones") {
  const Run whole = runScenario("session");
  const Run parts = runScenario("session_bytes");
  CHECK_MESSAGE(parts.status == 0, parts.error);
  CHECK(!whole.output.empty());
  CHECK(parts.output == whole.output);
}

TEST_CASE("a program that crashes, fails to start or runs out of time ends the session in words") {
  const Run run = runScenario("failure");
  CHECK_MESSAGE(run.status == 0, run.error);
  const std::vector<std::string> lines = linesOf(run.output);
  REQUIRE(lines.size() >= 16);
  // What the adapter wrote to its standard error is the reason (its first line).
  CHECK(lines[1] == "phase=5");
  CHECK(lines[2] == "reason=primevm: error: bad program");
  // No words from the adapter: the status says it.
  CHECK(lines[7] == "reason=The program ended unexpectedly (status -11)");
  CHECK(lines[12] == "reason=The program ran out of time");
}

TEST_CASE("the description of a stopped program matches the goldens on the VM") {
  const std::string snapshots = Fixtures + "vm_snapshot/";
  const Run run = runScenario("describe",
                              snapshots + "compiled_structs.snapshot.json|\n" + snapshots +
                                  "compiled_structs.snapshot.json|o:0:seg\n" + snapshots +
                                  "compiled_structs.snapshot.json|s:/Segment\n" + snapshots +
                                  "compiled_structs.snapshot.json|f:0\n" + snapshots +
                                  "owners.snapshot.json|n\n" + snapshots +
                                  "compiled_collections.snapshot.json|\n");
  CHECK_MESSAGE(run.status == 0, run.error);
  const std::vector<std::string> lines = linesOf(run.output);
  REQUIRE(lines.size() == 6);
  checkGolden(lines[0] + "\n", "compiled_structs_tree.display.json");
  checkGolden(lines[1] + "\n", "compiled_structs_object.display.json");
  checkGolden(lines[2] + "\n", "compiled_structs_table.display.json");
  checkGolden(lines[3] + "\n", "compiled_structs_frame.display.json");
  checkGolden(lines[4] + "\n", "owners_no_owner.display.json");
  checkGolden(lines[5] + "\n", "compiled_collections_tree.display.json");
  // The tree names the struct and its objects, and the object's pane shows the field values value first.
  CHECK(lines[0].find("\"text\":\"Segment\"") != std::string::npos);
  CHECK(lines[0].find("\"id\":\"dbg-sel:o:0:seg\"") != std::string::npos);
  CHECK(lines[1].find("\"text\":\"2.5\"") != std::string::npos);
  CHECK(lines[1].find("\"text\":\"start\"") != std::string::npos);
}

TEST_CASE("the same state and selection always give the same bytes") {
  const std::string snapshot = Fixtures + "vm_snapshot/compiled_structs.snapshot.json";
  const Run first = runScenario("describe", snapshot + "|o:0:seg\n");
  const Run second = runScenario("describe", snapshot + "|o:0:seg\n");
  CHECK(!first.output.empty());
  CHECK(first.output == second.output);
}

TEST_CASE("a description of text that is no snapshot has the controls and no state") {
  const Run run = runScenario("describe", Fixtures + "outline/shapes.outline.json|\n");
  CHECK_MESSAGE(run.status == 0, run.error);
  CHECK(run.output.find("\"id\":\"dbg-continue\"") != std::string::npos);
  CHECK(run.output.find("Call stack") == std::string::npos);
}
