// /std/os on the VM (docs/spec/stdlib-reference.md): `primevm` and `primec --emit=vm` bind the file and environment
// host functions (runtime/vm/src/VmOsHost.cpp), so a program that makes a folder, writes a file atomically, sizes it,
// reads it back and reads the environment runs there as it does through optexe with the POSIX shim.
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.os_vm");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string primevm() {
  return (std::filesystem::path(Primec).parent_path() / "primevm").string();
}

std::filesystem::path fixtureDir(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("os_vm") / name;
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Makes <PS_OS_VM_DIR>/a/b, writes note.txt there, then prints its size, its text, the size and read code of a file
// that is not there, and the fallback of an unset variable.
const std::string FilesProgram = R"(import /std/os/*
import /std/text/*
import /std/text/view/*

[unsafe effects(heap_alloc, file_read, file_write, io_out)]
main() {
  [String] dir{envOr(stringFrom("PS_OS_VM_DIR"), stringFrom("unset"))}
  [String mut] folder{dir.view().toOwned()}
  folder.append("/a/b")
  if(makeDirectories(folder) != 0) {
    return(1)
  }
  [String mut] note{folder.view().toOwned()}
  note.append("/note.txt")
  [String] text{stringFrom("hello\nos")}
  if(writeFileAtomic(note, text.view().bytes(), false) != 0) {
    return(2)
  }
  print_line(fileSize(note))
  [String mut] back{String{}}
  if(readFile(note, back, 100) != 0) {
    return(3)
  }
  print_line(back.equalsText("hello\nos"))
  [String mut] gone{folder.view().toOwned()}
  gone.append("/gone.txt")
  print_line(fileSize(gone))
  [String mut] nothing{String{}}
  print_line(readFile(gone, nothing, 100))
  [String] fallback{envOr(stringFrom("PS_OS_VM_UNSET_VARIABLE"), stringFrom("fallback"))}
  print_line(fallback.equalsText("fallback"))
  if(removeFile(note) != 0) {
    return(4)
  }
  return(0)
}
)";

// -100 - ENOENT, as fileSize and readFile give it for a file that is not there.
const std::string MissingCode = std::to_string(-100 - ENOENT);

// print_line writes a bool as 1 or 0.
const std::string ExpectedOutput = "8\n1\n" + MissingCode + "\n" + MissingCode + "\n1\n";

void checkFilesRun(const std::string &runner, const std::string &name) {
  const std::filesystem::path dir = fixtureDir(name);
  const std::filesystem::path program = dir / "files.prime";
  std::ofstream(program, std::ios::binary) << FilesProgram;
  const std::filesystem::path out = dir / "out.txt";
  const std::filesystem::path err = dir / "err.txt";
  const int status = run("env -u PS_OS_VM_UNSET_VARIABLE PS_OS_VM_DIR=" + shellQuote(dir.string()) +
                         " " + runner + " " + shellQuote(program.string()) + " > " +
                         shellQuote(out.string()) + " 2> " + shellQuote(err.string()));
  CHECK_MESSAGE(status == 0, readFile(err));
  CHECK(readFile(out) == ExpectedOutput);
  CHECK(std::filesystem::is_directory(dir / "a" / "b"));
  CHECK_FALSE(std::filesystem::exists(dir / "a" / "b" / "note.txt"));
}
} // namespace

TEST_CASE("primevm runs the std/os file and environment functions") {
  checkFilesRun(shellQuote(primevm()), "primevm");
}

TEST_CASE("primec --emit=vm runs the std/os file and environment functions") {
  checkFilesRun(shellQuote(Primec) + " --emit=vm", "emit_vm");
}

TEST_CASE("the std/os clock stays unbound on primevm") {
  const std::filesystem::path dir = fixtureDir("clock");
  const std::filesystem::path program = dir / "clock.prime";
  std::ofstream(program, std::ios::binary) << "import /std/os/*\n"
                                              "main() {\n"
                                              "  return(convert<i32>(monotonicMs()))\n"
                                              "}\n";
  const std::filesystem::path err = dir / "err.txt";
  const int status = run(shellQuote(primevm()) + " " + shellQuote(program.string()) +
                         " > /dev/null 2> " + shellQuote(err.string()));
  CHECK(status != 0);
  CHECK_MESSAGE(readFile(err).find("unbound host function: ps_os_monotonic_ms") !=
                    std::string::npos,
                readFile(err));
}

TEST_SUITE_END();
