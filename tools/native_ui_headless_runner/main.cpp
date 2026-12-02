// Runs a PrimeStruct program against the headless native UI backend.
//
//   native_ui_headless_runner program.prime [--command N] [--type TEXT]
//       [--close-window HANDLE] [--quit] [--open-answer PATH] [--open-folder-answer PATH]
//       [--save-answer PATH] [--alert BUTTON] [--click HANDLE] [--log]
//       [--enter H:X:Y:M] [--leave H:X:Y:M] [--down H:B:X:Y:M:C] [--up H:B:X:Y:M:C]
//       [--keydown H:K:M:R] [--keyup H:K:M] [--fchange WATCH:KIND:PATH]
//       [--treefile TREE:PATH] [--treeopen TREE:PATH] [--treeclose TREE:PATH]
//       [--diskwrite PATH:TEXT] [--diskremove PATH] [--diskfolder PATH]
//
// The pointer and key options take the fields of the scenario entries of the same names
// (tests/fixtures/host_calls/scenario.h, primec/ui/NativeUiHeadless.h): `--down 4:0:5:6:0:1` presses
// the primary button at (5, 6) on widget 4, `--keydown 2:-3:0:0` presses Escape in widget 2.
//
// Scripted user actions are replayed in the order given. The program's exit
// code becomes the runner's; --log prints every recorded ABI call afterwards.

#include "primec/embed/ScriptEngine.h"
#include "primec/ui/NativeUiBindings.h"
#include "primec/ui/NativeUiHeadless.h"

#include "tests/fixtures/host_calls/scenario.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

namespace headless = primec::ui::headless;

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fputs("usage: native_ui_headless_runner program.prime [actions] [--log]\n", stderr);
    return 64;
  }
  headless::reset();
  bool printLog = false;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    const bool hasValue = i + 1 < argc;
    if (arg == "--command" && hasValue) {
      headless::pushCommand(std::atoi(argv[++i]));
    } else if (arg == "--type" && hasValue) {
      headless::pushTypeText(0, argv[++i]);
    } else if (arg == "--close-window" && hasValue) {
      headless::pushCloseWindow(static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10)));
    } else if (arg == "--click" && hasValue) {
      headless::pushClickButton(static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10)));
    } else if ((arg == "--enter" || arg == "--leave" || arg == "--down" || arg == "--up" ||
                arg == "--keydown" || arg == "--keyup" || arg == "--fchange" ||
                arg == "--treefile" || arg == "--treeopen" || arg == "--treeclose" ||
                arg == "--diskwrite" || arg == "--diskremove" || arg == "--diskfolder") &&
               hasValue) {
      applyHeadlessScenario(arg.substr(2) + ":" + argv[++i]);
    } else if (arg == "--quit") {
      headless::pushQuit();
    } else if (arg == "--open-answer" && hasValue) {
      headless::pushOpenPanelAnswer(argv[++i]);
    } else if (arg == "--open-folder-answer" && hasValue) {
      headless::pushOpenFolderPanelAnswer(argv[++i]);
    } else if (arg == "--save-answer" && hasValue) {
      headless::pushSavePanelAnswer(argv[++i]);
    } else if (arg == "--alert" && hasValue) {
      headless::pushAlertAnswer(std::atoi(argv[++i]));
    } else if (arg == "--log") {
      printLog = true;
    } else if (arg == "--watchdog" && hasValue) {
      // Debugging aid for programs that loop forever: after N seconds print the
      // tail of the call log and exit 124.
      const int seconds = std::atoi(argv[++i]);
      std::thread([seconds] {
        std::this_thread::sleep_for(std::chrono::seconds(seconds));
        const auto &log = headless::callLog();
        const size_t head = std::min<size_t>(log.size(), 70);
        for (size_t k = 0; k < head; ++k) {
          std::puts(log[k].c_str());
        }
        if (log.size() > head) {
          std::puts("...");
          for (size_t k = std::max(head, log.size() - 12); k < log.size(); ++k) {
            std::puts(log[k].c_str());
          }
        }
        std::fflush(stdout);
        std::_Exit(124);
      }).detach();
    } else {
      std::fprintf(stderr, "unknown or incomplete option: %s\n", arg.c_str());
      return 64;
    }
  }

  primec::embed::ScriptEngine engine;
  primec::ui::bindNativeUi(engine);
  const auto script = engine.compileFile(argv[1]);
  if (!script.valid()) {
    std::fputs(script.diagnostics().c_str(), stderr);
    return 2;
  }
  const auto result = script.run();
  if (printLog) {
    for (const auto &line : headless::callLog()) {
      std::puts(line.c_str());
    }
  }
  if (!result.ok) {
    std::fputs(result.diagnostics.c_str(), stderr);
    return 3;
  }
  return result.exitCode;
}
