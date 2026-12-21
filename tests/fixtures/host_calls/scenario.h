// A scripted run of the headless native UI backend, written as text so the VM test and the
// compiled program (headless_log_dump.cpp) queue the same user actions:
//
//   cmd:7;type:0: more;close:1;save:/out/file.txt;open:/in/file.txt;alert:1;quit
//
// Entries are separated by ';'. `cmd:N` is a menu command, `type:W:text` types into window
// handle W, `close:W` asks to close it, `save:path` and `open:path` answer the next save and open
// panel, `alert:N` answers the next alert, `activate:W` makes window W the active one and `quit`
// asks the app to quit, `check:H` clicks check box H and `popup:H:I` chooses item I of pop-up H, `pref:key=1` presets a boolean preference and `select:H:S:E` selects bytes S to E of text view H, `scroll:H:L` scrolls text view H so that line L is at the top, `recent:path` notes a recent file, `openfolder:path` answers the next folder panel, `fchange:H:K:path` reports a change K (1 created, 2 changed, 3 deleted) of path under watch H, `pint:key=3` and `plist:key=a,b` preset an integer and a list preference. Text may carry %XX escapes (for ';', '%' and line breaks).
// The pointer and keys (headless::pushPointerEnter and the others): `enter:H:X:Y:M`, `leave:H:X:Y:M`,
// `down:H:B:X:Y:M:C`, `up:H:B:X:Y:M:C`, `keydown:H:K:M:R` and `keyup:H:K:M`. `frame` places the first frame
// (headless::pushFirstFrame). Folder trees: `treefile:H:path` (the user chooses a file in tree H), `treeopen:H:path` and
// `treeclose:H:path`, and the disk changing while the scenario runs: `diskwrite:path:text`, `diskremove:path` and
// `diskfolder:path` (paths without ':'). Processes: `procanswer:A:S:F:OUT:ERR[:P:OUT]...` scripts the next process start (headless::pushProcessAnswer; each `P:OUT` is a later piece).
#pragma once

#include "primec/ui/NativeUiHeadless.h"

#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

inline std::string decodeScenarioText(const std::string &text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += text[i];
    }
  }
  return out;
}

// The ':'-separated integers of `text` ("3:-1:4" gives 3, -1, 4); missing ones read as 0.
inline std::vector<int64_t> scenarioNumbers(const std::string &text, size_t count) {
  std::vector<int64_t> values(count, 0);
  size_t from = 0;
  for (size_t i = 0; i < count && from <= text.size(); ++i) {
    size_t colon = text.find(':', from);
    colon = colon == std::string::npos ? text.size() : colon;
    values[i] = std::atoll(text.substr(from, colon - from).c_str());
    from = colon + 1;
  }
  return values;
}

inline void applyHeadlessScenario(std::string_view scenario) {
  namespace headless = primec::ui::headless;
  size_t start = 0;
  while (start <= scenario.size()) {
    size_t end = scenario.find(';', start);
    if (end == std::string_view::npos) {
      end = scenario.size();
    }
    const std::string entry(scenario.substr(start, end - start));
    start = end + 1;
    if (entry.empty()) {
      continue;
    }
    const size_t colon = entry.find(':');
    const std::string key = entry.substr(0, colon);
    const std::string rest = colon == std::string::npos ? "" : entry.substr(colon + 1);
    if (key == "cmd") {
      headless::pushCommand(std::atoi(rest.c_str()));
    } else if (key == "type") {
      const size_t second = rest.find(':');
      headless::pushTypeText(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                             second == std::string::npos ? "" : decodeScenarioText(rest.substr(second + 1)));
    } else if (key == "select") {
      const size_t second = rest.find(':');
      const size_t third = second == std::string::npos ? second : rest.find(':', second + 1);
      if (third != std::string::npos) {
        headless::pushSelectText(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                                 std::atoi(rest.substr(second + 1, third - second - 1).c_str()),
                                 std::atoi(rest.substr(third + 1).c_str()));
      }
    } else if (key == "gutter") {
      const size_t second = rest.find(':');
      if (second != std::string::npos) {
        headless::pushGutterClick(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                                  std::atoi(rest.substr(second + 1).c_str()));
      }
    } else if (key == "scroll") {
      const size_t second = rest.find(':');
      if (second != std::string::npos) {
        headless::pushScrollTo(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                               std::atoi(rest.substr(second + 1).c_str()));
      }
    } else if (key == "frame") {
      headless::pushFirstFrame();
    } else if (key == "wait") {
      headless::pushWaitScript();
    } else if (key == "close") {
      headless::pushCloseWindow(static_cast<uint64_t>(std::atoll(rest.c_str())));
    } else if (key == "save") {
      headless::pushSavePanelAnswer(decodeScenarioText(rest));
    } else if (key == "open") {
      headless::pushOpenPanelAnswer(decodeScenarioText(rest));
    } else if (key == "openfolder") {
      headless::pushOpenFolderPanelAnswer(decodeScenarioText(rest));
    } else if (key == "fchange") {
      const size_t colon = rest.find(':', rest.find(':') + 1);
      const std::vector<int64_t> v = scenarioNumbers(rest.substr(0, colon), 2);
      headless::pushFolderChange(
          static_cast<uint64_t>(v[0]),
          int32_t(v[1]),
          colon == std::string::npos ? std::string() : decodeScenarioText(rest.substr(colon + 1)));
    } else if (key == "procanswer") {
      // procanswer:AFTER:STATUS:FLAGS:OUT:ERR (the texts have ':' as %3A)
      std::vector<std::string> fields;
      for (size_t from = 0;;) {
        const size_t colon = rest.find(':', from);
        fields.push_back(
            rest.substr(from, colon == std::string::npos ? std::string::npos : colon - from));
        if (colon == std::string::npos) {
          break;
        }
        from = colon + 1;
      }
      if (fields.size() < 5) {
        fields.resize(5);
      }
      headless::ProcessAnswer answer;
      answer.after = std::atoi(fields[0].c_str());
      answer.status = std::atoi(fields[1].c_str());
      answer.timedOut = (std::atoi(fields[2].c_str()) & 1) != 0;
      answer.hangs = (std::atoi(fields[2].c_str()) & 2) != 0;
      answer.output = decodeScenarioText(fields[3]);
      answer.errors = decodeScenarioText(fields[4]);
      // More stdout pieces: `:POSITION:TEXT` pairs after the errors.
      for (size_t at = 5; at + 1 < fields.size(); at += 2) {
        answer.later.emplace_back(std::atoi(fields[at].c_str()),
                                  decodeScenarioText(fields[at + 1]));
      }
      headless::pushProcessAnswer(std::move(answer));
    } else if (key == "treefile" || key == "treeopen" || key == "treeclose") {
      const size_t second = rest.find(':');
      const auto tree = static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str()));
      const std::string path =
          second == std::string::npos ? std::string() : decodeScenarioText(rest.substr(second + 1));
      if (key == "treefile") {
        headless::pushTreeFile(tree, path);
      } else {
        headless::pushTreeExpand(tree, path, key == "treeopen");
      }
    } else if (key == "dclick") {
      const size_t second = rest.find(':');
      headless::pushDisplayClick(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                                 second == std::string::npos
                                     ? std::string()
                                     : decodeScenarioText(rest.substr(second + 1)));
    } else if (key == "dresize") {
      const size_t second = rest.find(':');
      headless::pushDisplayResize(
          static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
          second == std::string::npos ? 0 : std::atoi(rest.substr(second + 1).c_str()));
    } else if (key == "diskwrite") {
      const size_t second = rest.find(':');
      headless::pushDiskWrite(decodeScenarioText(rest.substr(0, second)),
                              second == std::string::npos
                                  ? std::string()
                                  : decodeScenarioText(rest.substr(second + 1)));
    } else if (key == "diskremove") {
      headless::pushDiskRemove(decodeScenarioText(rest));
    } else if (key == "diskfolder") {
      headless::pushDiskMakeFolder(decodeScenarioText(rest));
    } else if (key == "alert") {
      headless::pushAlertAnswer(std::atoi(rest.c_str()));
    } else if (key == "pint") {
      const size_t equals = rest.rfind('=');
      headless::setIntPref(decodeScenarioText(rest.substr(0, equals)),
                           equals == std::string::npos ? 0 : std::atoi(rest.substr(equals + 1).c_str()));
    } else if (key == "plist") {
      const size_t equals = rest.rfind('=');
      std::vector<std::string> items;
      const std::string joined = equals == std::string::npos ? "" : rest.substr(equals + 1);
      for (size_t from = 0; from < joined.size();) {
        size_t comma = joined.find(',', from);
        comma = comma == std::string::npos ? joined.size() : comma;
        items.push_back(decodeScenarioText(joined.substr(from, comma - from)));
        from = comma + 1;
      }
      headless::setPrefList(decodeScenarioText(rest.substr(0, equals)), items);
    } else if (key == "recent") {
      headless::pushRecentFile(decodeScenarioText(rest));
    } else if (key == "pref") {
      const size_t equals = rest.rfind('=');
      headless::setBoolPref(decodeScenarioText(rest.substr(0, equals)),
                            equals != std::string::npos && rest.substr(equals + 1) == "1");
    } else if (key == "check") {
      headless::pushToggleCheckBox(static_cast<uint64_t>(std::atoll(rest.c_str())));
    } else if (key == "popup") {
      const size_t second = rest.find(':');
      headless::pushSelectPopupItem(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                                    second == std::string::npos ? 0 : std::atoi(rest.substr(second + 1).c_str()));
    } else if (key == "rows") {
      const size_t second = rest.find(':');
      std::vector<int32_t> rows;
      const std::string joined = second == std::string::npos ? "" : rest.substr(second + 1);
      for (size_t from = 0; from < joined.size();) {
        size_t comma = joined.find(',', from);
        comma = comma == std::string::npos ? joined.size() : comma;
        rows.push_back(std::atoi(joined.substr(from, comma - from).c_str()));
        from = comma + 1;
      }
      headless::pushSelectListRows(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())), rows);
    } else if (key == "enter" || key == "leave") {
      const std::vector<int64_t> v = scenarioNumbers(rest, 4);
      const auto widget = static_cast<uint64_t>(v[0]);
      if (key == "enter") {
        headless::pushPointerEnter(widget, int32_t(v[1]), int32_t(v[2]), int32_t(v[3]));
      } else {
        headless::pushPointerLeave(widget, int32_t(v[1]), int32_t(v[2]), int32_t(v[3]));
      }
    } else if (key == "down" || key == "up") {
      const std::vector<int64_t> v = scenarioNumbers(rest, 6);
      const auto widget = static_cast<uint64_t>(v[0]);
      if (key == "down") {
        headless::pushMouseDown(widget, int32_t(v[1]), int32_t(v[2]), int32_t(v[3]), int32_t(v[4]), int32_t(v[5]));
      } else {
        headless::pushMouseUp(widget, int32_t(v[1]), int32_t(v[2]), int32_t(v[3]), int32_t(v[4]), int32_t(v[5]));
      }
    } else if (key == "keydown") {
      const std::vector<int64_t> v = scenarioNumbers(rest, 4);
      headless::pushKeyDown(static_cast<uint64_t>(v[0]), int32_t(v[1]), int32_t(v[2]), v[3] != 0);
    } else if (key == "keyup") {
      const std::vector<int64_t> v = scenarioNumbers(rest, 3);
      headless::pushKeyUp(static_cast<uint64_t>(v[0]), int32_t(v[1]), int32_t(v[2]));
    } else if (key == "click") {
      headless::pushClickButton(static_cast<uint64_t>(std::atoll(rest.c_str())));
    } else if (key == "openfile") {
      headless::pushOpenFile(decodeScenarioText(rest));
    } else if (key == "activate") {
      headless::pushActivateWindow(static_cast<uint64_t>(std::atoll(rest.c_str())));
    } else if (key == "tabsel" || key == "tabclose") {
      const size_t second = rest.find(':');
      const auto bar = static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str()));
      const std::string tabId =
          second == std::string::npos ? std::string() : decodeScenarioText(rest.substr(second + 1));
      if (key == "tabsel") {
        headless::pushTabSelect(bar, tabId);
      } else {
        headless::pushTabCloseRequest(bar, tabId);
      }
    } else if (key == "tabctx") {
      const size_t second = rest.find(':');
      const size_t third = second == std::string::npos ? std::string::npos : rest.find(':', second + 1);
      if (second != std::string::npos && third != std::string::npos) {
        headless::pushTabContextMenu(static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
                                     decodeScenarioText(rest.substr(second + 1, third - second - 1)),
                                     decodeScenarioText(rest.substr(third + 1)));
      }
    } else if (key == "termout") {
      const size_t second = rest.find(':');
      headless::pushTerminalOutput(
          static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
          second == std::string::npos ? std::string() : decodeScenarioText(rest.substr(second + 1)));
    } else if (key == "termexit") {
      const size_t second = rest.find(':');
      headless::pushTerminalExit(
          static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
          second == std::string::npos ? 0 : std::atoi(rest.substr(second + 1).c_str()));
    } else if (key == "termlink") {
      const size_t c1 = rest.find(':');
      const size_t c2 = c1 == std::string::npos ? c1 : rest.find(':', c1 + 1);
      const size_t c3 = c2 == std::string::npos ? c2 : rest.find(':', c2 + 1);
      if (c3 != std::string::npos) {
        headless::pushTerminalLinkClick(
            static_cast<uint64_t>(std::atoll(rest.substr(0, c1).c_str())),
            decodeScenarioText(rest.substr(c3 + 1)),
            std::atoi(rest.substr(c1 + 1, c2 - c1 - 1).c_str()),
            std::atoi(rest.substr(c2 + 1, c3 - c2 - 1).c_str()));
      }
    } else if (key == "timertick") {
      headless::pushTimerTick();
    } else if (key == "listdisc") {
      const size_t second = rest.find(':');
      headless::pushRichListDisclosure(
          static_cast<uint64_t>(std::atoll(rest.substr(0, second).c_str())),
          second == std::string::npos ? std::string() : decodeScenarioText(rest.substr(second + 1)));
    } else if (key == "quit") {
      headless::pushQuit();
    }
  }
}
