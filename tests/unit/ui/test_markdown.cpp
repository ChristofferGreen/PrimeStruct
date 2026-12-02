#include "primec/ui/Markdown.h"
#include "primec/ui/MarkdownPatch.h"

#include "third_party/doctest.h"

#include <string>
#include <vector>

using primec::ui::markdownPreviewPage;
using primec::ui::markdownToHtml;
using primec::ui::markdownToHtmlBlocks;
using primec::ui::planBodyPatch;

TEST_SUITE_BEGIN("primestruct.ui.markdown");

TEST_CASE("headings, setext headings, paragraphs and breaks") {
  CHECK(markdownToHtml("# One\n## Two ##\n###### Six\n####### seven") ==
        "<h1>One</h1>\n<h2>Two</h2>\n<h6>Six</h6>\n<p>####### seven</p>\n");
  CHECK(markdownToHtml("Title\n=====\n\nSub\n---\n") == "<h1>Title</h1>\n<h2>Sub</h2>\n");
  CHECK(markdownToHtml("one\ntwo\n\nthree") == "<p>one\ntwo</p>\n<p>three</p>\n");
  CHECK(markdownToHtml("a  \nb") == "<p>a<br>\nb</p>\n");
  CHECK(markdownToHtml("a\\\nb") == "<p>a<br>\nb</p>\n");
  CHECK(markdownToHtml("a\r\nb") == "<p>a\nb</p>\n");
  CHECK(markdownToHtml("a\n\n---\n\n***\n\n___") == "<p>a</p>\n<hr>\n<hr>\n<hr>\n");
}

TEST_CASE("emphasis, strong, strikethrough and escapes") {
  CHECK(markdownToHtml("*a* _b_ **c** __d__") == "<p><em>a</em> <em>b</em> <strong>c</strong> <strong>d</strong></p>\n");
  CHECK(markdownToHtml("***e***") == "<p><em><strong>e</strong></em></p>\n");
  CHECK(markdownToHtml("~~gone~~ ~kept~") == "<p><del>gone</del> ~kept~</p>\n");
  CHECK(markdownToHtml("snake_case_name and 2*3*4") == "<p>snake_case_name and 2<em>3</em>4</p>\n");
  CHECK(markdownToHtml("*not a list*") == "<p><em>not a list</em></p>\n");
  CHECK(markdownToHtml("\\*not\\* a & b < c") == "<p>*not* a &amp; b &lt; c</p>\n");
  CHECK(markdownToHtml("&copy; &amp; &#35;") == "<p>&copy; &amp; &#35;</p>\n");
  CHECK(markdownToHtml("héllo *wörld* 日本語") == "<p>héllo <em>wörld</em> 日本語</p>\n");
  CHECK(markdownToHtml("**unclosed and *mixed") == "<p>**unclosed and *mixed</p>\n");
}

TEST_CASE("code spans and fenced and indented code") {
  CHECK(markdownToHtml("`a``b` and `` x`y ``") == "<p><code>a``b</code> and <code>x`y</code></p>\n");
  CHECK(markdownToHtml("`<b>&`") == "<p><code>&lt;b&gt;&amp;</code></p>\n");
  CHECK(markdownToHtml("```cpp\nint a = 1 < 2;\n```") ==
        "<pre><code class=\"language-cpp\">int a = 1 &lt; 2;\n</code></pre>\n");
  CHECK(markdownToHtml("~~~ python extra\nprint(1)\n~~~") ==
        "<pre><code class=\"language-python\">print(1)\n</code></pre>\n");
  CHECK(markdownToHtml("```\nx") == "<pre><code>x\n</code></pre>\n");
  CHECK(markdownToHtml("````\n```\nnested\n```\n````") == "<pre><code>```\nnested\n```\n</code></pre>\n");
  CHECK(markdownToHtml("    code <x>\n\n    more") == "<pre><code>code &lt;x&gt;\n\nmore\n</code></pre>\n");
}

TEST_CASE("links, images and autolinks") {
  CHECK(markdownToHtml("[link](https://example.com \"t\")") ==
        "<p><a href=\"https://example.com\" title=\"t\">link</a></p>\n");
  CHECK(markdownToHtml("![alt text](pic.png)") == "<p><img src=\"pic.png\" alt=\"alt text\"></p>\n");
  CHECK(markdownToHtml("[*styled* text](docs/a.md#top)") ==
        "<p><a href=\"docs/a.md#top\"><em>styled</em> text</a></p>\n");
  CHECK(markdownToHtml("<https://x.org> and <a@b.co>") ==
        "<p><a href=\"https://x.org\">https://x.org</a> and <a href=\"mailto:a@b.co\">a@b.co</a></p>\n");
  CHECK(markdownToHtml("see https://example.com/a_b, now.") ==
        "<p>see <a href=\"https://example.com/a_b\">https://example.com/a_b</a>, now.</p>\n");
  CHECK(markdownToHtml("(https://e.com/x_(y))") == "<p>(<a href=\"https://e.com/x_(y)\">https://e.com/x_(y)</a>)</p>\n");
  CHECK(markdownToHtml("[open](https://e.com/a(b)c)") == "<p><a href=\"https://e.com/a(b)c\">open</a></p>\n");
  CHECK(markdownToHtml("[not a link] (x)") == "<p>[not a link] (x)</p>\n");
}

TEST_CASE("a preview cannot run scripts") {
  CHECK(markdownToHtml("[x](javascript:alert(1))") == "<p><a href=\"#\">x</a></p>\n");
  CHECK(markdownToHtml("[x](JaVaScRiPt:alert(1))") == "<p><a href=\"#\">x</a></p>\n");
  CHECK(markdownToHtml("[x](data:text/html;base64,AAA)") == "<p><a href=\"#\">x</a></p>\n");
  CHECK(markdownToHtml("![i](javascript:alert(1))") == "<p><img src=\"#\" alt=\"i\"></p>\n");
  CHECK(markdownToHtml("![i](data:image/png;base64,AAA)") == "<p><img src=\"data:image/png;base64,AAA\" alt=\"i\"></p>\n");
  CHECK(markdownToHtml("[m](mailto:a@b.c)") == "<p><a href=\"mailto:a@b.c\">m</a></p>\n");
  CHECK(markdownToHtml("<script>alert(1)</script>") == "<p>&lt;script&gt;alert(1)&lt;/script&gt;</p>\n");
  // A target is data: its quotes are escaped, so it cannot close the attribute.
  CHECK(markdownToHtml("[q](\"onclick=\"x)") == "<p><a href=\"&quot;onclick=&quot;x\">q</a></p>\n");
  CHECK(markdownToHtml("[t](a \"x\\\" onmouseover=\\\"y\")") ==
        "<p><a href=\"a\" title=\"x&quot; onmouseover=&quot;y\">t</a></p>\n");
}

TEST_CASE("lists: tight, loose, ordered, nested, tasks") {
  CHECK(markdownToHtml("- a\n- b") == "<ul>\n<li>a</li>\n<li>b</li>\n</ul>\n");
  CHECK(markdownToHtml("- a\n- b\n\n- c") == "<ul>\n<li><p>a</p></li>\n<li><p>b</p></li>\n<li><p>c</p></li>\n</ul>\n");
  CHECK(markdownToHtml("1. x\n2. y") == "<ol>\n<li>x</li>\n<li>y</li>\n</ol>\n");
  CHECK(markdownToHtml("3. x\n4. y") == "<ol start=\"3\">\n<li>x</li>\n<li>y</li>\n</ol>\n");
  CHECK(markdownToHtml("- a\n  - b\n    - c\n- d") ==
        "<ul>\n<li>a\n<ul>\n<li>b\n<ul>\n<li>c</li>\n</ul></li>\n</ul></li>\n<li>d</li>\n</ul>\n");
  CHECK(markdownToHtml("- [ ] todo\n- [x] done") ==
        "<ul>\n<li><input type=\"checkbox\" disabled> todo</li>\n<li><input type=\"checkbox\" disabled checked> done</li>\n</ul>\n");
  CHECK(markdownToHtml("- a\n* b") == "<ul>\n<li>a</li>\n</ul>\n<ul>\n<li>b</li>\n</ul>\n");
  CHECK(markdownToHtml("- a\ncontinued\n- b") == "<ul>\n<li>a\ncontinued</li>\n<li>b</li>\n</ul>\n");
  CHECK(markdownToHtml("para\n- item") == "<p>para</p>\n<ul>\n<li>item</li>\n</ul>\n");
  CHECK(markdownToHtml("- item\n\n  second paragraph\n- next") ==
        "<ul>\n<li><p>item</p>\n<p>second paragraph</p></li>\n<li><p>next</p></li>\n</ul>\n");
  CHECK(markdownToHtml("-\n- b") == "<ul>\n<li></li>\n<li>b</li>\n</ul>\n");
}

TEST_CASE("block quotes and tables") {
  CHECK(markdownToHtml("> quote\n> more") == "<blockquote>\n<p>quote\nmore</p>\n</blockquote>\n");
  CHECK(markdownToHtml("> # Head\n> - item") == "<blockquote>\n<h1>Head</h1>\n<ul>\n<li>item</li>\n</ul>\n</blockquote>\n");
  CHECK(markdownToHtml("> a\nlazy") == "<blockquote>\n<p>a\nlazy</p>\n</blockquote>\n");
  CHECK(markdownToHtml("> outer\n> > inner") ==
        "<blockquote>\n<p>outer</p>\n<blockquote>\n<p>inner</p>\n</blockquote>\n</blockquote>\n");
  CHECK(markdownToHtml("| a | b |\n|:--|--:|\n| 1 | 2 |") ==
        "<table>\n<thead>\n<tr><th style=\"text-align:left\">a</th><th style=\"text-align:right\">b</th></tr>\n</thead>\n"
        "<tbody>\n<tr><td style=\"text-align:left\">1</td><td style=\"text-align:right\">2</td></tr>\n</tbody>\n</table>\n");
  CHECK(markdownToHtml("| a | b |\n|---|---|\n| 1 |\n| 2 | 3 | 4 |") ==
        "<table>\n<thead>\n<tr><th>a</th><th>b</th></tr>\n</thead>\n<tbody>\n<tr><td>1</td><td></td></tr>\n"
        "<tr><td>2</td><td>3</td></tr>\n</tbody>\n</table>\n");
  CHECK(markdownToHtml("a | b\nc | d") == "<p>a | b\nc | d</p>\n");
  // As in GitHub's tables, a pipe splits a cell even inside a code span unless it is escaped.
  CHECK(markdownToHtml("x | y\n--|--\n`a|b` | *c*") ==
        "<table>\n<thead>\n<tr><th>x</th><th>y</th></tr>\n</thead>\n<tbody>\n<tr><td>`a</td><td>b`</td></tr>\n</tbody>\n</table>\n");
  CHECK(markdownToHtml("x | y\n--|--\n`a\\|b` | *c*") ==
        "<table>\n<thead>\n<tr><th>x</th><th>y</th></tr>\n</thead>\n<tbody>\n<tr><td><code>a|b</code></td><td><em>c</em></td></tr>\n</tbody>\n</table>\n");
}

TEST_CASE("the preview page wraps the body and follows the system appearance") {
  const std::string page = markdownPreviewPage("# Hi");
  CHECK(page.find("<!DOCTYPE html>") == 0);
  CHECK(page.find("<h1 data-line=\"0\">Hi</h1>") != std::string::npos);
  CHECK(page.find("color-scheme: light dark") != std::string::npos);
  CHECK(page.find("prefers-color-scheme: dark") != std::string::npos);
  CHECK(page.find("</html>") != std::string::npos);
}

TEST_CASE("blocks carry the source line they start on when asked") {
  // Without the flag the HTML is plain.
  CHECK(markdownToHtml("# T\n\ntext") == "<h1>T</h1>\n<p>text</p>\n");
  CHECK(markdownToHtml("# T\n\ntext", true) == "<h1 data-line=\"0\">T</h1>\n<p data-line=\"2\">text</p>\n");
  // Code, tables, rules and setext headings.
  CHECK(markdownToHtml("a\n\n```\nx\ny\n```\n\n---\n\nSub\n---", true) ==
        "<p data-line=\"0\">a</p>\n<pre data-line=\"2\"><code>x\ny\n</code></pre>\n<hr data-line=\"7\">\n"
        "<h2 data-line=\"9\">Sub</h2>\n");
  CHECK(markdownToHtml("p\n\n| a |\n|---|\n| 1 |", true).find("<table data-line=\"2\">") != std::string::npos);
  // Lists: the list and every item, nested items by their own line; a quote's blocks by theirs.
  CHECK(markdownToHtml("intro\n\n- one\n- two\n  - deep\n- three", true) ==
        "<p data-line=\"0\">intro</p>\n<ul data-line=\"2\">\n<li data-line=\"2\">one</li>\n"
        "<li data-line=\"3\">two\n<ul data-line=\"4\">\n<li data-line=\"4\">deep</li>\n</ul></li>\n"
        "<li data-line=\"5\">three</li>\n</ul>\n");
  CHECK(markdownToHtml("> q1\n>\n> q2\n\nafter", true) ==
        "<blockquote data-line=\"0\">\n<p data-line=\"0\">q1</p>\n<p data-line=\"2\">q2</p>\n</blockquote>\n"
        "<p data-line=\"4\">after</p>\n");
  // Windows line endings count once.
  CHECK(markdownToHtml("a\r\n\r\nb", true) == "<p data-line=\"0\">a</p>\n<p data-line=\"2\">b</p>\n");
}

TEST_CASE("odd and hostile input does not crash") {
  CHECK(markdownToHtml("").empty());
  CHECK(markdownToHtml("\n\n   \n").empty());
  CHECK_FALSE(markdownToHtml("[[[[[").empty());
  CHECK_FALSE(markdownToHtml("![[](").empty());
  CHECK_FALSE(markdownToHtml(std::string(3000, '*')).empty());
  std::string nested;
  for (int i = 0; i < 400; ++i) {
    nested += "> ";
  }
  CHECK_FALSE(markdownToHtml(nested + "deep").empty());
  std::string lists;
  for (int i = 0; i < 200; ++i) {
    lists += std::string(static_cast<size_t>(i % 4) * 2, ' ') + "- item\n";
  }
  CHECK_FALSE(markdownToHtml(lists).empty());
  CHECK_FALSE(markdownToHtml(std::string(2000, '[') + std::string(2000, ']') + "(x)").empty());
  CHECK_FALSE(markdownToHtml(std::string("a\0b", 3)).empty());
}

TEST_CASE("the body's top-level blocks join to the whole body") {
  const std::string text =
      "# Title\n\nA paragraph\nover two lines.\n\n- one\n- two\n  - nested\n\n> quoted\n> text\n\n"
      "```\ncode\n\nmore\n```\n\n| a | b |\n|---|---|\n| 1 | 2 |\n\n---\n";
  const std::vector<std::string> blocks = markdownToHtmlBlocks(text);
  CHECK(blocks.size() == 7);
  std::string joined;
  for (const std::string &block : blocks) {
    joined += block;
  }
  CHECK(joined == markdownToHtml(text, true));
  CHECK(markdownToHtmlBlocks("").empty());
}

TEST_CASE("an edit patches only the blocks it changed") {
  const auto blocks = [](const std::string &text) { return markdownToHtmlBlocks(text); };
  const std::vector<std::string> before = blocks("# A\n\nfirst\n\nsecond\n\nthird\n");
  CHECK(planBodyPatch(before, before).empty());

  // A word of the second block changes: one block goes, one comes, the rest stays where it is.
  const primec::ui::BodyPatch edited =
      planBodyPatch(before, blocks("# A\n\nfirst\n\nsecond!\n\nthird\n"));
  CHECK(edited.keepFront == 2);
  CHECK(edited.removeCount == 1);
  CHECK(edited.insert.size() == 1);
  CHECK(edited.keepBack == 1);
  CHECK(edited.lineShift == 0);

  // A line inserted in the first block moves every later block down by one line: they stay, shifted.
  const primec::ui::BodyPatch grown =
      planBodyPatch(before, blocks("# A\n\nfirst\nand more\n\nsecond\n\nthird\n"));
  CHECK(grown.keepFront == 1);
  CHECK(grown.removeCount == 1);
  CHECK(grown.insert.size() == 1);
  CHECK(grown.keepBack == 2);
  CHECK(grown.lineShift == 1);

  // A block appended at the end; and a text cleared away.
  const primec::ui::BodyPatch appended =
      planBodyPatch(before, blocks("# A\n\nfirst\n\nsecond\n\nthird\n\nfourth\n"));
  CHECK(appended.keepFront == 4);
  CHECK(appended.removeCount == 0);
  CHECK(appended.insert.size() == 1);
  const primec::ui::BodyPatch cleared = planBodyPatch(before, blocks(""));
  CHECK(cleared.removeCount == before.size());
  CHECK(cleared.insert.empty());
}
