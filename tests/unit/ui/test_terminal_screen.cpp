#include "primec/ui/TerminalLink.h"
#include "primec/ui/TerminalScreen.h"

#include "third_party/doctest.h"

#include <string>
#include <string_view>

using primec::ui::kTerminalStyleBold;
using primec::ui::kTerminalStyleDim;
using primec::ui::kTerminalStyleInverse;
using primec::ui::kTerminalStyleItalic;
using primec::ui::kTerminalStyleNone;
using primec::ui::kTerminalStyleUnderline;
using primec::ui::TerminalColor;
using primec::ui::TerminalCursorShape;
using primec::ui::TerminalScreen;

TEST_SUITE_BEGIN("primestruct.ui.widgets");

TEST_CASE("TerminalScreen decodes UTF-8 across chunk boundaries and handles CR/BS/TAB/deferred wrap") {
  TerminalScreen screen(6, 16, 100);
  CHECK(screen.getText().empty());

  // Split 2-byte, 3-byte, and 4-byte UTF-8 sequences byte-by-byte across feed() calls.
  const std::string utf8 = "caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x9A\x80";
  for (char byte : utf8) {
    screen.feed(std::string_view(&byte, 1));
  }
  CHECK(screen.getText() == utf8);
  // Wide CJK + emoji cells occupy 2 columns (leading width=2, trailing width=0).
  CHECK(screen.cellAt(0, 5).width == 2);
  CHECK(screen.cellAt(0, 6).width == 0);

  // Carriage return overwrite (e.g. ninja/git progress status line + macOS zsh PROMPT_SP).
  TerminalScreen wideLine(6, 32, 100);
  wideLine.feed("[1/10] Compiling a.cpp\r[10/10] Linking app   ");
  CHECK(wideLine.getText() == "[10/10] Linking app");

  // VT100 deferred wrap: macOS zsh prints '%' + (COLS - 1) spaces + '\r' + spaces + '\r' + prompt.
  TerminalScreen zshScreen(4, 10, 50);
  zshScreen.feed("%         \r          \rhost % ");
  CHECK(zshScreen.cursorRow() == 0);
  CHECK(zshScreen.cursorCol() == 7);
  CHECK(zshScreen.getText() == "host %");

  // Backspace and 8-column tab stops.
  zshScreen.clear();
  zshScreen.feed("abc\bZ\tX");
  CHECK(zshScreen.getText() == "abZ     X");
}

TEST_CASE("TerminalScreen handles CSI cursor movement, erase in line/display, and insert/delete") {
  TerminalScreen screen(5, 12, 50);
  screen.feed("1234567890\r\nabcdefghij\r\nABCDEFGHIJ");
  CHECK(screen.getText() == "1234567890\nabcdefghij\nABCDEFGHIJ");

  // Move to row 2, col 4 (1-based) and erase to end of line (CSI K).
  screen.feed("\x1b[2;4H\x1b[K");
  CHECK(screen.getText() == "1234567890\nabc\nABCDEFGHIJ");

  // Move down 1, col 6, erase from start of line to cursor inclusive (CSI 1 K).
  screen.feed("\x1b[1B\x1b[6G\x1b[1K");
  CHECK(screen.getText() == "1234567890\nabc\n      GHIJ");

  // Insert 2 chars (CSI 2 @) and delete 2 chars (CSI 2 P) on row 1.
  screen.feed("\x1b[1;3H\x1b[2@XY");
  CHECK(screen.getText() == "12XY34567890\nabc\n      GHIJ");
  screen.feed("\x1b[1;3H\x1b[2P");
  CHECK(screen.getText() == "1234567890\nabc\n      GHIJ");

  // Erase entire display (CSI 2 J) and home cursor.
  screen.feed("\x1b[2J\x1b[Hclean");
  CHECK(screen.getText() == "clean");
}

TEST_CASE("TerminalScreen consumes macOS zsh OSC 7, window title OSC 0/2, and charset escapes without garbage") {
  TerminalScreen screen(6, 40, 50);

  // OSC 7 terminated by BEL (\x07) and OSC 2 terminated by ST (\x1b\\), plus ESC ( B and ESC ) 0.
  screen.feed("\x1b(B\x1b)0"
              "\x1b]7;file://MacBook-Pro.local/Users/dev/project\x07"
              "\x1b]2;zsh - /Users/dev/project\x1b\\"
              "\x1b]133;A\x07"
              "dev@mac project % echo ok\r\nok\r\n");

  CHECK(screen.workingDirectory() == "file://MacBook-Pro.local/Users/dev/project");
  CHECK(screen.title() == "zsh - /Users/dev/project");
  CHECK(screen.getText() == "dev@mac project % echo ok\nok");

  // DEC Special Graphics box drawing (ESC ( 0 ... ESC ( B).
  screen.clear();
  screen.feed("\x1b(0lqqk\x1b(B");
  CHECK(screen.getText() == "\xE2\x94\x8C\xE2\x94\x80\xE2\x94\x80\xE2\x94\x90");
}

TEST_CASE("TerminalScreen parses SGR 16-color, 256-color, 24-bit TrueColor, and text style flags") {
  TerminalScreen screen(4, 32, 50);
  screen.feed("\x1b[1;3;4;7;31;44mA"
              "\x1b[22;23;24;27;2;92;100mB"
              "\x1b[0;38;5;208;48;5;17mC"
              "\x1b[38;2;18;52;86;48;2;210;120;30mD"
              "\x1b[38:2::10:20:30mE"
              "\x1b[mF");

  CHECK(screen.getText() == "ABCDEF");

  const auto &cA = screen.cellAt(0, 0);
  CHECK(cA.flags == (kTerminalStyleBold | kTerminalStyleItalic | kTerminalStyleUnderline | kTerminalStyleInverse));
  CHECK(cA.fg == TerminalColor::indexed(1));
  CHECK(cA.bg == TerminalColor::indexed(4));

  const auto &cB = screen.cellAt(0, 1);
  CHECK(cB.flags == kTerminalStyleDim);
  CHECK(cB.fg == TerminalColor::indexed(10));
  CHECK(cB.bg == TerminalColor::indexed(8));

  const auto &cC = screen.cellAt(0, 2);
  CHECK(cC.flags == kTerminalStyleNone);
  CHECK(cC.fg == TerminalColor::indexed(208));
  CHECK(cC.bg == TerminalColor::indexed(17));

  const auto &cD = screen.cellAt(0, 3);
  CHECK(cD.fg == TerminalColor::trueColor(18, 52, 86));
  CHECK(cD.bg == TerminalColor::trueColor(210, 120, 30));

  const auto &cE = screen.cellAt(0, 4);
  CHECK(cE.fg == TerminalColor::trueColor(10, 20, 30));

  const auto &cF = screen.cellAt(0, 5);
  CHECK(cF.flags == kTerminalStyleNone);
  CHECK(cF.fg == TerminalColor::defaultColor());
  CHECK(cF.bg == TerminalColor::defaultColor());
}

TEST_CASE("TerminalScreen supports DEC modes, alternate screen ?1049h/?1049l, scrollback ring, and resize") {
  TerminalScreen screen(3, 20, 4);
  CHECK(screen.cursorVisible());
  CHECK_FALSE(screen.bracketedPaste());
  CHECK_FALSE(screen.appCursorKeys());
  CHECK_FALSE(screen.alternateScreen());

  // Push 6 lines into a 3-row screen -> 3 in scrollback + 3 visible; then 2 more lines -> capped at maxScrollback=4.
  screen.feed("line1\r\nline2\r\nline3\r\nline4\r\nline5\r\nline6");
  CHECK(screen.scrollbackSize() == 3);
  CHECK(screen.getText() == "line1\nline2\nline3\nline4\nline5\nline6");

  screen.feed("\r\nline7\r\nprompt> ");
  CHECK(screen.scrollbackSize() == 4);
  CHECK(screen.getText() == "line2\nline3\nline4\nline5\nline6\nline7\nprompt>");

  // Enter alternate screen (?1049h) + bracketed paste (?2004h) + DECCKM (?1h) + hide cursor (?25l).
  screen.feed("\x1b[?1049h\x1b[?2004h\x1b[?1h\x1b[?25lVIM BUFFER");
  CHECK(screen.alternateScreen());
  CHECK(screen.bracketedPaste());
  CHECK(screen.appCursorKeys());
  CHECK_FALSE(screen.cursorVisible());
  CHECK(screen.scrollbackSize() == 0);
  CHECK(screen.getText() == "VIM BUFFER");

  // Leave alternate screen -> primary buffer, scrollback, and cursor position restored!
  screen.feed("\x1b[?25h\x1b[?1l\x1b[?2004l\x1b[?1049l");
  CHECK_FALSE(screen.alternateScreen());
  CHECK_FALSE(screen.bracketedPaste());
  CHECK_FALSE(screen.appCursorKeys());
  CHECK(screen.cursorVisible());
  CHECK(screen.scrollbackSize() == 4);
  CHECK(screen.getText() == "line2\nline3\nline4\nline5\nline6\nline7\nprompt>");

  // Selection extraction across scrollback + visible lines.
  CHECK(screen.getSelectionText(5, 0, 6, 6) == "line7\nprompt>");

  // Resize smaller pushes top visible lines to scrollback while keeping prompt line visible.
  screen.resize(2, 16);
  CHECK(screen.rows() == 2);
  CHECK(screen.cols() == 16);
  CHECK(screen.cursorRow() == 1);
  CHECK(screen.getText() == "line3\nline4\nline5\nline6\nline7\nprompt>");

  // clear(true) preserves active prompt line at row 0 while clearing scrollback.
  screen.clear(true);
  CHECK(screen.scrollbackSize() == 0);
  CHECK(screen.cursorRow() == 0);
  CHECK(screen.getText() == "prompt>");

  // clear(false) wipes everything.
  screen.clear(false);
  CHECK(screen.getText().empty());
}

TEST_CASE("TerminalScreen replies to TUI queries and tracks sync output, DECSCUSR, mouse, and focus modes") {
  TerminalScreen screen(24, 80, 100);
  CHECK(screen.takePendingResponses().empty());
  CHECK(screen.cursorShape() == TerminalCursorShape::Block);
  CHECK_FALSE(screen.synchronizedOutput());
  CHECK_FALSE(screen.mouseTrackingActive());
  CHECK_FALSE(screen.sgrMouseMode());
  CHECK(screen.alternateScrollMode());
  CHECK_FALSE(screen.focusReporting());

  // Cursor Position Report (CSI 6 n), DECXCPR (CSI ? 6 n), and Status Report (CSI 5 n).
  screen.feed("\x1b[12;35H\x1b[6n\x1b[?6n\x1b[5n");
  CHECK(screen.takePendingResponses() == "\x1b[12;35R\x1b[?12;35R\x1b[0n");
  CHECK(screen.takePendingResponses().empty());

  // Primary DA1 (CSI c & CSI 0 c), crossterm keyboard probe (CSI ? u CSI c), and Secondary DA2 (CSI > c & CSI > 0 c).
  screen.feed("\x1b[c\x1b[0c\x1b[?u\x1b[c\x1b[>c\x1b[>0c");
  CHECK(screen.takePendingResponses() ==
        "\x1b[?62;22c\x1b[?62;22c\x1b[?62;22c\x1b[>1;10;0c\x1b[>1;10;0c");

  // OSC 10;? and OSC 11;? foreground/background queries terminated with BEL (\x07) and ST (\x1b\\).
  screen.feed("\x1b]10;?\x07\x1b]11;?\x07\x1b]10;?\x1b\\\x1b]11;?\x1b\\");
  CHECK(screen.takePendingResponses() ==
        std::string("\x1b]10;rgb:e5e5/e9e9/f0f0\x07"
                    "\x1b]11;rgb:1414/1616/1b1b\x07"
                    "\x1b]10;rgb:e5e5/e9e9/f0f0\x1b\\"
                    "\x1b]11;rgb:1414/1616/1b1b\x1b\\"));

  // Synchronized output (?2026h / ?2026l).
  screen.feed("\x1b[?2026h");
  CHECK(screen.synchronizedOutput());
  screen.feed("\x1b[Hframe");
  CHECK(screen.synchronizedOutput());
  screen.feed("\x1b[?2026l");
  CHECK_FALSE(screen.synchronizedOutput());
  CHECK(screen.getText() == "frame");

  // DECSCUSR cursor shape (CSI <Ps> SP q).
  screen.feed("\x1b[6 q");
  CHECK(screen.cursorShape() == TerminalCursorShape::Bar);
  screen.feed("\x1b[5 q");
  CHECK(screen.cursorShape() == TerminalCursorShape::Bar);
  screen.feed("\x1b[3 q");
  CHECK(screen.cursorShape() == TerminalCursorShape::Underline);
  screen.feed("\x1b[4 q");
  CHECK(screen.cursorShape() == TerminalCursorShape::Underline);
  screen.feed("\x1b[2 q");
  CHECK(screen.cursorShape() == TerminalCursorShape::Block);
  screen.feed("\x1b[6 q\x1b[ q");
  CHECK(screen.cursorShape() == TerminalCursorShape::Block);

  // DEC mouse (?1000, ?1002, ?1003, ?1006, ?1007) and focus (?1004) modes.
  screen.feed("\x1b[?1000;1002;1006;1004h\x1b[?1007l");
  CHECK(screen.mouseTrackingNormal());
  CHECK(screen.mouseTrackingButton());
  CHECK_FALSE(screen.mouseTrackingAny());
  CHECK(screen.mouseTrackingActive());
  CHECK(screen.sgrMouseMode());
  CHECK(screen.focusReporting());
  CHECK_FALSE(screen.alternateScrollMode());

  screen.feed("\x1b[?1003h\x1b[?1000;1002l");
  CHECK(screen.mouseTrackingAny());
  CHECK(screen.mouseTrackingActive());

  screen.feed("\x1b[?1003;1006;1004l\x1b[?1007h");
  CHECK_FALSE(screen.mouseTrackingActive());
  CHECK_FALSE(screen.sgrMouseMode());
  CHECK_FALSE(screen.focusReporting());
  CHECK(screen.alternateScrollMode());

  // reset() clears pending responses and restores default TUI modes.
  screen.feed("\x1b[?1000;1006;2026h\x1b[6 q\x1b[5n");
  screen.reset();
  CHECK(screen.takePendingResponses().empty());
  CHECK_FALSE(screen.synchronizedOutput());
  CHECK(screen.cursorShape() == TerminalCursorShape::Block);
  CHECK_FALSE(screen.mouseTrackingActive());
  CHECK_FALSE(screen.sgrMouseMode());
  CHECK(screen.alternateScrollMode());
}

TEST_CASE("extractTerminalFileLink parses compiler, git diff, #L, Python, and paren file links while rejecting URLs") {
  using primec::ui::extractTerminalFileLink;
  using primec::ui::formatTerminalFileLinkPayload;

  // Clang / GCC diagnostic `<path>:<line>:<col>:`
  {
    const std::string_view diag =
        "  model/fornjot/model/src/ffe_rast.cpp:142:18: error: undeclared identifier";
    const auto link = extractTerminalFileLink(diag, static_cast<int>(diag.find("ffe_rast")));
    REQUIRE(link.has_value());
    CHECK(link->path == "model/fornjot/model/src/ffe_rast.cpp");
    CHECK(link->line == 142);
    CHECK(link->col == 18);
    CHECK(diag.substr(static_cast<size_t>(link->startCol),
                      static_cast<size_t>(link->endCol - link->startCol)) ==
          "model/fornjot/model/src/ffe_rast.cpp:142:18");
    CHECK(formatTerminalFileLinkPayload(*link) ==
          std::string("model/fornjot/model/src/ffe_rast.cpp\x1F" "142\x1F" "18"));

    // Clicking on the line/col numbers or trailing ':' also resolves the same link.
    const auto atCol = extractTerminalFileLink(diag, static_cast<int>(diag.find("18")));
    REQUIRE(atCol.has_value());
    CHECK(*atCol == *link);
  }

  // Git diff `a/` and `b/` prefixes + `<path>:<line>`
  {
    const std::string_view diffLine = "--- a/data/graphs.py:88";
    const auto link = extractTerminalFileLink(diffLine, static_cast<int>(diffLine.find("graphs")));
    REQUIRE(link.has_value());
    CHECK(link->path == "data/graphs.py");
    CHECK(link->line == 88);
    CHECK(link->col == 0);
    CHECK(formatTerminalFileLinkPayload(*link) == std::string("data/graphs.py\x1F" "88\x1F" "0"));

    const std::string_view diffHeader = "diff --git a/README.txt b/README.txt";
    const auto bLink = extractTerminalFileLink(diffHeader, static_cast<int>(diffHeader.rfind("README")));
    REQUIRE(bLink.has_value());
    CHECK(bLink->path == "README.txt");
    CHECK(bLink->line == 0);
    CHECK(bLink->col == 0);
    CHECK(formatTerminalFileLinkPayload(*bLink) == std::string("README.txt\x1F" "0\x1F" "0"));
  }

  // Markdown / GitHub `#L<line>` and `#L<line>-L<end>`
  {
    const std::string_view mdRange = "See foo/bar.prime#L12-L20 for details.";
    const auto link = extractTerminalFileLink(mdRange, static_cast<int>(mdRange.find("bar.prime")));
    REQUIRE(link.has_value());
    CHECK(link->path == "foo/bar.prime");
    CHECK(link->line == 12);
    CHECK(link->col == 0);

    const std::string_view mdSingle = "data/graphs.py#L88";
    const auto single = extractTerminalFileLink(mdSingle, 5);
    REQUIRE(single.has_value());
    CHECK(single->path == "data/graphs.py");
    CHECK(single->line == 88);
    CHECK(single->col == 0);
  }

  // Python tracebacks (`"tests/test_x.py", line 42` and `"tests/test_x.py", line`) and parens `(data/graphs.py:15)`
  {
    const std::string_view pyLine = "  File \"tests/test_x.py\", line 42, in test_case";
    const auto pyWithNum = extractTerminalFileLink(pyLine, static_cast<int>(pyLine.find("test_x")));
    REQUIRE(pyWithNum.has_value());
    CHECK(pyWithNum->path == "tests/test_x.py");
    CHECK(pyWithNum->line == 42);
    CHECK(pyWithNum->col == 0);

    const std::string_view pyNoNum = "  File \"tests/test_x.py\", line";
    const auto pyBare = extractTerminalFileLink(pyNoNum, static_cast<int>(pyNoNum.find("test_x")));
    REQUIRE(pyBare.has_value());
    CHECK(pyBare->path == "tests/test_x.py");
    CHECK(pyBare->line == 0);
    CHECK(pyBare->col == 0);

    const std::string_view parenWrapped = "at helper (data/graphs.py:15)";
    const auto wrapped = extractTerminalFileLink(parenWrapped, static_cast<int>(parenWrapped.find("graphs")));
    REQUIRE(wrapped.has_value());
    CHECK(wrapped->path == "data/graphs.py");
    CHECK(wrapped->line == 15);
    CHECK(wrapped->col == 0);
    CHECK(parenWrapped.substr(static_cast<size_t>(wrapped->startCol),
                              static_cast<size_t>(wrapped->endCol - wrapped->startCol)) ==
          "data/graphs.py:15");
  }

  // `<path>(<line>)` and `<path>(<line>,<col>)`, `file://`, and known extensionless basenames
  {
    const std::string_view tsDiag = "src/view.ts(31,7): error TS2322";
    const auto onPath = extractTerminalFileLink(tsDiag, 4);
    const auto onParen = extractTerminalFileLink(tsDiag, static_cast<int>(tsDiag.find("31")));
    REQUIRE(onPath.has_value());
    REQUIRE(onParen.has_value());
    CHECK(*onPath == *onParen);
    CHECK(onPath->path == "src/view.ts");
    CHECK(onPath->line == 31);
    CHECK(onPath->col == 7);

    const std::string_view fileUrl = "file:///Users/dev/pvs/Makefile:19";
    const auto mk = extractTerminalFileLink(fileUrl, static_cast<int>(fileUrl.find("Makefile")));
    REQUIRE(mk.has_value());
    CHECK(mk->path == "/Users/dev/pvs/Makefile");
    CHECK(mk->line == 19);

    const std::string_view bareKnown = "run ./duct or Makefile or CMakeLists.txt";
    const auto bareMk = extractTerminalFileLink(bareKnown, static_cast<int>(bareKnown.find("Makefile")));
    REQUIRE(bareMk.has_value());
    CHECK(bareMk->path == "Makefile");
  }

  // Non-links rejected: http/https URLs, plain words, timestamps, IPs, whitespace
  {
    const std::string_view url = "fetch https://arm.com:443/foo/bar.py:12 now";
    CHECK_FALSE(extractTerminalFileLink(url, static_cast<int>(url.find("https"))).has_value());
    CHECK_FALSE(extractTerminalFileLink(url, static_cast<int>(url.find("arm.com"))).has_value());
    CHECK_FALSE(extractTerminalFileLink(url, static_cast<int>(url.find("bar.py"))).has_value());
    CHECK_FALSE(extractTerminalFileLink("http://localhost:8080/index.html", 8).has_value());
    CHECK_FALSE(extractTerminalFileLink("23:03:04 INFO build complete in 3.14s", 1).has_value());
    CHECK_FALSE(extractTerminalFileLink("23:03:04 INFO build complete in 3.14s", 33).has_value());
    CHECK_FALSE(extractTerminalFileLink("listening on 127.0.0.1:8080", 16).has_value());
    CHECK_FALSE(extractTerminalFileLink("   src/foo.cpp:10   ", 1).has_value());
  }

  // TerminalLine grid extraction with wide UTF-8 prefix cells preserves exact cell startCol/endCol.
  {
    TerminalScreen screen(4, 60, 16);
    screen.feed("\xF0\x9F\x9A\x80 \x1b[36msrc/ffe_rast.cpp:142:18:\x1b[0m failed");
    // Rocket emoji takes cells [0, 2), space is cell 2, 'src/ffe_rast.cpp:142:18' occupies cells [3, 26).
    const auto cellLink = extractTerminalFileLink(screen.visualLine(0), 7);
    REQUIRE(cellLink.has_value());
    CHECK(cellLink->path == "src/ffe_rast.cpp");
    CHECK(cellLink->line == 142);
    CHECK(cellLink->col == 18);
    CHECK(cellLink->startCol == 3);
    CHECK(cellLink->endCol == 26);
    CHECK_FALSE(extractTerminalFileLink(screen.visualLine(0), 2).has_value());
  }
}

TEST_SUITE_END();
