#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrSerializer.h"

#include "third_party/doctest.h"

#include <cstdint>
#include <string>
#include <vector>

using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.language.string_owned");

namespace {

const std::string Prelude = "import /std/text/*\n";

struct Outcome {
  bool compiled = false;
  bool ok = false;
  int exitCode = -1;
  std::string diagnostics;
};

// Runs `body` as `main` (heap_alloc effect) with the String module imported.
Outcome runBody(const std::string &body, const std::string &definitions = "") {
  ScriptEngine engine;
  const std::string source = Prelude + definitions +
                             "\n[return<int> effects(heap_alloc, io_out, io_err)]\nmain() {\n" +
                             body + "\n}\n";
  const auto script = engine.compileSource("/string_owned.prime", source);
  Outcome outcome;
  outcome.compiled = script.valid();
  if (!outcome.compiled) {
    outcome.diagnostics = script.diagnostics();
    MESSAGE(outcome.diagnostics);
    return outcome;
  }
  const auto result = script.run();
  outcome.ok = result.ok;
  outcome.exitCode = result.exitCode;
  outcome.diagnostics = result.diagnostics;
  return outcome;
}

// The exit code of `body`, or -1 (and a failed check) when it does not compile.
int exitOf(const std::string &body, const std::string &definitions = "") {
  const Outcome outcome = runBody(body, definitions);
  CHECK(outcome.compiled);
  return outcome.exitCode;
}

} // namespace

TEST_CASE("an empty String allocates nothing") {
  CHECK(exitOf("  [String] s{String{}}\n"
               "  [i32] used{s.count() + s.capacity() + /std/text/stringHeapChunks()}\n"
               "  [bool] isEmpty{s.empty()}\n"
               "  return(if(isEmpty, then() { used }, else() { 99i32 }))") == 0);
}

TEST_CASE("String.from copies text into a 32-byte block with a NUL terminator") {
  CHECK(exitOf("  [String] s{/std/text/stringFrom(\"hello\")}\n"
               "  return(s.count() * 1000i32 + s.capacity() * 10i32 + convert<i32>(s.terminator()))") ==
        5 * 1000 + 31 * 10 + 0);
  CHECK(exitOf("  [String] s{/std/text/stringFrom(\"hello\")}\n"
               "  return(if(s.equalsText(\"hello\"), then() { 1i32 }, else() { 0i32 }))") == 1);
  CHECK(exitOf("  [String] s{/std/text/stringFrom(\"hello\")}\n"
               "  return(if(s.equalsText(\"hellp\"), then() { 1i32 }, else() { 0i32 }))") == 0);
}

TEST_CASE("append grows by doubling and keeps the text") {
  const std::string grow =
      "  [String mut] s{String{}}\n"
      "  for([i32 mut] i{0i32}, i < 5000i32, i++) {\n"
      "    s.pushByte(convert<u8>(65i32 + (i - i / 26i32 * 26i32)))\n"
      "  }\n"
      "  [i32 mut] bad{0i32}\n"
      "  for([i32 mut] i{0i32}, i < 5000i32, i++) {\n"
      "    if(convert<i32>(s.byteAt(i)) != 65i32 + (i - i / 26i32 * 26i32)) {\n"
      "      bad = bad + 1i32\n"
      "    }\n"
      "  }\n"
      "  return(bad * 100000i32 + s.count() + convert<i32>(s.terminator()))";
  CHECK(exitOf(grow) == 5000);
}

TEST_CASE("insert, erase, replace and substr edit the text in place") {
  CHECK(exitOf("  [String mut] s{/std/text/stringFrom(\"hello, world\")}\n"
               "  s.insert(5i32, \"!!\")\n"
               "  [bool] a{s.equalsText(\"hello!!, world\")}\n"
               "  s.erase(5i32, 7i32)\n"
               "  [bool] b{s.equalsText(\"hello, world\")}\n"
               "  s.replace(0i32, 5i32, \"J\")\n"
               "  [bool] c{s.equalsText(\"J, world\")}\n"
               "  s.replace(0i32, 1i32, \"Goodbye\")\n"
               "  [bool] d{s.equalsText(\"Goodbye, world\")}\n"
               "  [String] part{s.substr(9i32, 14i32)}\n"
               "  [bool] e{part.equalsText(\"world\")}\n"
               "  [i32] nul{convert<i32>(s.terminator())}\n"
               "  [bool] all{a && b && c && d && e}\n"
               "  [i32] flags{if(all, then() { 7i32 }, else() { 0i32 })}\n"
               "  return(flags + nul)") == 7);
}

TEST_CASE("a copy parameter gives its own text") {
  const std::string duplicate =
      "[return</std/text/String> effects(heap_alloc)]\n"
      "duplicate([/std/text/String copy] value) {\n"
      "  return(value)\n"
      "}\n";
  CHECK(exitOf("  [String mut] a{/std/text/stringFrom(\"abc\")}\n"
               "  [String mut] b{duplicate(a)}\n"
               "  b.append(\"def\")\n"
               "  a.pushByte(convert<u8>(120i32))\n"
               "  [bool] ok{a.equalsText(\"abcx\") && b.equalsText(\"abcdef\")}\n"
               "  return(if(ok, then() { 1i32 }, else() { 0i32 }))", duplicate) == 1);
}

// A binding from another binding is a copy: the text is not shared and each String frees its own block. The type is
// the imported short name `String`, which the lowerer used to look up as a raw name and so missed the Copy helper
// (TODO-5639: both Strings then pointed at one block and the VM stopped on the second free).
TEST_CASE("a binding from another String binding owns its own text") {
  CHECK(exitOf("  [String mut] a{/std/text/stringFrom(\"abc\")}\n"
               "  [String mut] b{a}\n"
               "  b.append(\"def\")\n"
               "  a.pushByte(convert<u8>(120i32))\n"
               "  [bool] ok{a.equalsText(\"abcx\") && b.equalsText(\"abcdef\") && a.count() == 4i32 && b.count() == 6i32}\n"
               "  return(if(ok, then() { 1i32 }, else() { 0i32 }))") == 1);
}

TEST_CASE("bindings from bindings of every spelling copy and free once") {
  CHECK(exitOf("  [/std/text/String mut] a{/std/text/stringFrom(\"abc\")}\n"
               "  [String mut] b{a}\n"
               "  [/std/text/String] c{b}\n"
               "  [String] d{c}\n"
               "  b.append(\"!\")\n"
               "  [bool] ok{a.equalsText(\"abc\") && b.equalsText(\"abc!\") && c.equalsText(\"abc\") && d.equalsText(\"abc\")}\n"
               "  return(if(ok, then() { 1i32 }, else() { 0i32 }))") == 1);
}

TEST_CASE("copying a String binding in a loop leaves the string heap empty") {
  CHECK(exitOf("  [String mut] source{/std/text/stringFrom(\"a name long enough to need a heap block of its own\")}\n"
               "  [i32 mut] total{0i32}\n"
               "  for([i32 mut] i{0i32}, i < 300i32, i++) {\n"
               "    [String mut] copy{source}\n"
               "    copy.append(\"!\")\n"
               "    total = total + copy.count()\n"
               "  }\n"
               "  [bool] ok{source.count() == 50i32 && total == 300i32 * 51i32}\n"
               "  return(if(ok, then() { 1i32 }, else() { 0i32 }))") == 1);
}

TEST_CASE("reserve gives the class that holds the request and shrinkToFit gives it back") {
  CHECK(exitOf("  [String mut] s{/std/text/stringFrom(\"hi\")}\n"
               "  s.reserve(100i32)\n"
               "  [i32] big{s.capacity()}\n"
               "  s.shrinkToFit()\n"
               "  [i32] small{s.capacity()}\n"
               "  [bool] kept{s.equalsText(\"hi\")}\n"
               "  [i32] keptFlag{if(kept, then() { 1i32 }, else() { 0i32 })}\n"
               "  return(big * 1000i32 + small * 10i32 + keptFlag)") == 111 * 1000 + 31 * 10 + 1);
}

TEST_CASE("dropping Strings in a loop keeps the string heap constant") {
  const std::string churn =
      "[return<i32> effects(heap_alloc)]\n"
      "churn() {\n"
      "  [String mut] s{/std/text/stringFrom(\"a string long enough to need a heap block of its own\")}\n"
      "  s.append(\" and a little more text\")\n"
      "  return(s.count())\n"
      "}\n";
  const std::string loop =
      "  [i32 mut] chunksAfterWarmup{0i32}\n"
      "  for([i32 mut] round{0i32}, round < 400i32, round++) {\n"
      "    churn()\n"
      "    if(round == 5i32) {\n"
      "      chunksAfterWarmup = /std/text/stringHeapChunks()\n"
      "    }\n"
      "  }\n"
      "  [bool] steady{/std/text/stringHeapChunks() == chunksAfterWarmup}\n"
      "  [bool] drained{/std/text/stringHeapBytesInUse() == 0u64}\n"
      "  return(if(steady && drained, then() { 1i32 }, else() { 0i32 }))";
  CHECK(exitOf(loop, churn) == 1);
}

TEST_CASE("a String returned from a function owns its text") {
  const std::string make =
      "[return</std/text/String> effects(heap_alloc)]\n"
      "greeting([i32] times) {\n"
      "  [String mut] out{String{}}\n"
      "  for([i32 mut] i{0i32}, i < times, i++) {\n"
      "    out.append(\"hey \")\n"
      "  }\n"
      "  return(out)\n"
      "}\n";
  CHECK(exitOf("  [String] s{greeting(3i32)}\n  return(s.count())", make) == 12);
}

TEST_CASE("text over 64 KiB gets its own allocation and returns it when freed") {
  const std::string probe =
      "[return<i32> effects(heap_alloc)]\n"
      "largeWhileLive() {\n"
      "  [String mut] s{String{}}\n"
      "  s.reserve(70000i32)\n"
      "  return(/std/text/stringHeapLargeBlocks())\n"
      "}\n";
  CHECK(exitOf("  [i32] live{largeWhileLive()}\n  return(live * 10i32 + /std/text/stringHeapLargeBlocks())", probe) ==
        10);
}

TEST_CASE("the string memory limit faults, and tryReserve reports it") {
  // The 4 KiB chunk of the first reserve and the 100001 bytes of the second are over the limit together; the
  // second alone is not.
  CHECK(exitOf("  /std/text/setStringMemoryLimit(102000u64)\n"
               "  [String mut] s{String{}}\n"
               "  [bool] first{s.tryReserve(200i32)}\n"
               "  [bool] second{s.tryReserve(100000i32)}\n"
               "  return(if(first && !second, then() { 1i32 }, else() { 0i32 }))") == 1);
  CHECK(exitOf("  /std/text/setStringMemoryLimit(102000u64)\n"
               "  [String mut] s{String{}}\n"
               "  [bool] alone{s.tryReserve(100000i32)}\n"
               "  return(if(alone, then() { 1i32 }, else() { 0i32 }))") == 1);
  const Outcome faulting = runBody("  /std/text/setStringMemoryLimit(102000u64)\n"
                                   "  [String mut] a{String{}}\n"
                                   "  a.reserve(200i32)\n"
                                   "  [String mut] b{String{}}\n"
                                   "  b.reserve(100000i32)\n"
                                   "  return(0i32)");
  REQUIRE(faulting.compiled);
  CHECK((!faulting.ok || faulting.exitCode != 0));
}

TEST_CASE("out of range access faults") {
  const Outcome outcome = runBody("  [String] s{/std/text/stringFrom(\"abc\")}\n  return(convert<i32>(s.byteAt(3i32)))");
  REQUIRE(outcome.compiled);
  CHECK((!outcome.ok || outcome.exitCode != 0));
}

namespace {
const std::string MoneyStruct =
    "[struct]\nMoney() {\n  [i32] cents{0i32}\n}\n\n"
    "[return<Money>]\n/Money/opPlus([Money] self, [Money] other) {\n  return(Money{self.cents + other.cents})\n}\n\n"
    "[return<bool>]\n/Money/opLessThan([Money] self, [Money] other) {\n  return(self.cents < other.cents)\n}\n";
} // namespace

TEST_CASE("a struct with an opPlus or opLessThan member works with the operators") {
  CHECK(exitOf("  [Money] a{Money{5i32}}\n  [Money] b{Money{7i32}}\n  [Money] c{a + b}\n"
               "  return(if(a < b, then() { c.cents }, else() { 0i32 }))",
               MoneyStruct) == 12);
}

TEST_CASE("an operator on a struct without the matching member stays a numeric-operand error") {
  const Outcome outcome = runBody("  [Money] a{Money{5i32}}\n  [Money] b{Money{7i32}}\n"
                                  "  return(if(a == b, then() { 1i32 }, else() { 0i32 }))",
                                  MoneyStruct);
  CHECK_FALSE(outcome.compiled);
  CHECK(outcome.diagnostics.find("comparisons require numeric, bool, or string operands") != std::string::npos);
}

TEST_CASE("a comparison after a method chain with arguments compares the chain") {
  const std::string chain =
      "[struct]\nBox() {\n  [i32] v{0i32}\n}\n\n"
      "[return<Box>]\n/Box/same([Box] self) {\n  return(self)\n}\n\n"
      "[return<i32>]\n/Box/cmp([Box] self, [Box] other) {\n  return(self.v - other.v)\n}\n";
  CHECK(exitOf("  [Box] a{Box{3i32}}\n  [Box] b{Box{3i32}}\n"
               "  return(if(a.same().cmp(b.same()) == 0i32, then() { 1i32 }, else() { 0i32 }))",
               chain) == 1);
  CHECK(exitOf("  [Box] a{Box{3i32}}\n  [Box] b{Box{5i32}}\n"
               "  return(if(a.same().cmp(b.same()) < 0i32, then() { 1i32 }, else() { 0i32 }))",
               chain) == 1);
}

TEST_CASE("a host function cannot return a string: run-time text requires String") {
  const Outcome outcome = runBody("  [string] name{host_name()}\n  return(0i32)", "[host return<string>]\nhost_name() {\n}\n");
  CHECK_FALSE(outcome.compiled);
  CHECK(outcome.diagnostics.find("run-time text requires String") != std::string::npos);
}

TEST_CASE("a string field holds static text: literals and other strings are the only sources") {
  const std::string named =
      "[struct]\nNamed() {\n  [string mut] label{\"first\"}\n}\n\n"
      "[return<int>]\nrename([string] text) {\n  [Named mut] n{Named{}}\n  n.label = text\n  return(n.label.count())\n}\n";
  CHECK(exitOf("  return(rename(\"second\"))", named) == 6);
}

namespace {
const std::string TextViews = "import /std/text/view/*\nimport /std/collections/vector/*\n";

Outcome runViews(const std::string &body, const std::string &definitions = "") {
  return runBody(body, TextViews + definitions);
}
} // namespace

TEST_CASE("a view is a loan on its owner until its last use") {
  const Outcome conflict = runViews("  [String mut] s{stringFromI32(12345i32)}\n  [StringView] v{s.view()}\n"
                                    "  s.append(\"x\")\n  return(v.count())");
  CHECK_FALSE(conflict.compiled);
  CHECK(conflict.diagnostics.find("borrowed binding: s (root: s, sink: v)") != std::string::npos);

  const Outcome viaNarrowed = runViews("  [String mut] s{stringFromI32(12345i32)}\n  [StringView] v{s.view()}\n"
                                       "  [StringView] w{v.slice(1i32, 3i32)}\n  s.clear()\n  return(w.count())");
  CHECK_FALSE(viaNarrowed.compiled);
  CHECK(viaNarrowed.diagnostics.find("borrowed binding: s") != std::string::npos);

  const Outcome assigned = runViews("  [String mut] s{stringFromI32(12345i32)}\n  [StringView] v{s.view()}\n"
                                    "  s = stringFromI32(7i32)\n  return(v.count())");
  CHECK_FALSE(assigned.compiled);
  CHECK(assigned.diagnostics.find("borrowed binding: s") != std::string::npos);
}

TEST_CASE("views may overlap, narrow, and the owner changes again after the last use") {
  CHECK(exitOf("  [String mut] s{stringFromI32(12345i32)}\n  [StringView] a{s.view()}\n  [StringView] b{s.view()}\n"
               "  [StringView] c{a.slice(1i32, 3i32)}\n  [i32] n{a.count() + b.count() + c.count()}\n"
               "  s.append(\"x\")\n  s.clear()\n  return(n)",
               TextViews) == 12);
  CHECK(exitOf("  [String mut] s{stringFromI32(12345i32)}\n  [StringView] v{s.view()}\n"
               "  [i32] n{v.count()}\n  s.append(\"xyz\")\n  return(n + s.count())",
               TextViews) == 13);
}

TEST_CASE("a view of a vector element is a loan on the vector until its last use") {
  const std::string node = "[struct]\nNode() {\n  [String] id{String{}}\n}\n";
  const std::string names =
      "  [vector<String> mut] values{vector<String>{}}\n  values.push(stringFromI32(12i32))\n"
      "  values.push(stringFromI32(345i32))\n";
  const Outcome cleared = runViews(
      names + "  [StringView] a{values[0i32].view()}\n  values.clear()\n  return(a.count())");
  CHECK_FALSE(cleared.compiled);
  CHECK(cleared.diagnostics.find("borrowed binding: values (root: values, sink: a)") !=
        std::string::npos);

  const Outcome pushed =
      runViews(names + "  [StringView] a{values[1i32].view()}\n"
                       "  values.push(stringFromI32(6i32))\n  return(a.count())");
  CHECK_FALSE(pushed.compiled);
  CHECK(pushed.diagnostics.find("borrowed binding: values (root: values, sink: a)") !=
        std::string::npos);

  const Outcome field = runViews(
      "  [vector<Node> mut] nodes{vector<Node>{}}\n  nodes.push(Node{stringFromI32(12i32)})\n"
      "  [StringView] id{nodes[0i32].id.view()}\n  nodes.clear()\n  return(id.count())",
      node);
  CHECK_FALSE(field.compiled);
  CHECK(field.diagnostics.find("borrowed binding: nodes (root: nodes, sink: id)") !=
        std::string::npos);

  // Reading other elements while the view lives, and changing the vector after its last use, are fine.
  CHECK(
      exitOf(
          names +
              "  [StringView] a{values[0i32].view()}\n  [i32] n{a.count() + values[1i32].count()}\n"
              "  values.push(stringFromI32(6i32))\n  values.clear()\n  return(n)",
          TextViews) == 5);
}

TEST_CASE("a view cannot be stored in a field, a container, or returned from a local owner") {
  const std::string holder = "[struct]\nHolder() {\n  [StringView mut] kept{textOf(\"x\")}\n}\n";
  const Outcome field = runViews("  [String] s{stringFromI32(12345i32)}\n  [StringView] v{s.view()}\n  [Holder mut] h{Holder{}}\n"
                                 "  h.kept = v\n  return(0i32)",
                                 holder);
  CHECK_FALSE(field.compiled);
  CHECK(field.diagnostics.find("slice escapes via field kept (root: s)") != std::string::npos);

  const Outcome container = runViews("  [String] s{stringFromI32(12345i32)}\n  [StringView] v{s.view()}\n"
                                     "  [vector<StringView> mut] views{vector<StringView>()}\n  views.push(v)\n  return(0i32)");
  CHECK_FALSE(container.compiled);
  CHECK(container.diagnostics.find("slice escapes via container (root: s)") != std::string::npos);

  const std::string leaking = "[return<StringView> effects(heap_alloc)]\nleak() {\n  [String] s{stringFromI32(1i32)}\n"
                              "  [StringView] v{s.view()}\n  return(v)\n}\n";
  const Outcome returned = runViews("  [StringView] v{leak()}\n  return(v.count())", leaking);
  CHECK_FALSE(returned.compiled);
  CHECK(returned.diagnostics.find("slice escapes via return (root: s)") != std::string::npos);
}

// `StringMap.insert` takes its key as a `StringView` parameter and copies the bytes, so a view of a String held in a
// container element may be its key.
TEST_CASE("a view may be the key a StringMap copies") {
  const std::string entries =
      "import /std/collections/*\nimport /std/text/string_map/*\n"
      "[struct]\nEntry() {\n  [String mut] item{String{}}\n}\n"
      "[i32 effects(heap_alloc)]\ndistinct([vector<Entry>] log) {\n"
      "  [StringMap<i32> mut] seen{StringMap<i32>{}}\n"
      "  for([i32 mut] n{0}; n < log.count(); ++n) {\n"
      "    [StringView] item{log[n].item.view()}\n"
      "    if(!seen.contains(item)) {\n      seen.insert(item, n)\n    }\n  }\n"
      "  return(seen.count())\n}\n";
  CHECK(exitOf("  [vector<Entry> mut] log{vector<Entry>{}}\n  log.push(Entry{stringFrom(\"a\")})\n"
               "  log.push(Entry{stringFrom(\"a\")})\n  log.push(Entry{stringFrom(\"b\")})\n"
               "  return(distinct(log))",
               "import /std/text/view/*\n" + entries) == 2);
}

// A call that hands a view to a parameter the callee stores lets the view outlive its String, so the caller is
// refused; a container's `push` of its element type stores the view too.
TEST_CASE("a view cannot be handed to a parameter the callee stores") {
  const std::string keeper =
      "[struct]\nKeeper() {\n  [vector<StringView> mut] views{vector<StringView>{}}\n\n"
      "  [mut effects(heap_alloc)]\n  insert([StringView] key, [i32] value) {\n"
      "    this.views.push(key)\n  }\n}\n";
  const Outcome stored =
      runViews("  [Keeper mut] keeper{Keeper{}}\n  [String] s{stringFromI32(12345)}\n"
               "  [StringView] v{s.view()}\n  keeper.insert(v, 1)\n  return(0)",
               keeper);
  CHECK_FALSE(stored.compiled);
  CHECK(stored.diagnostics.find("slice escapes via container (root: s)") != std::string::npos);

  const Outcome pushed =
      runViews("  [String] s{stringFromI32(12345)}\n  [StringView] v{s.view()}\n"
               "  [vector<StringView> mut] views{vector<StringView>{}}\n  views.push(v)\n"
               "  return(0)");
  CHECK_FALSE(pushed.compiled);
  CHECK(pushed.diagnostics.find("slice escapes via container (root: s)") != std::string::npos);
}

TEST_CASE("a definition may return a view of one of its parameters") {
  const std::string borrowing = "[return</std/text/view/StringView>]\nfirstHalf([/std/text/view/StringView] text) {\n"
                                "  return(text.slice(0i32, text.count() / 2i32))\n}\n";
  CHECK(exitOf("  [String] s{stringFromI32(12345i32)}\n  [StringView] half{firstHalf(s.view())}\n  return(half.count())",
               TextViews + borrowing) == 2);

  const std::string ambiguous = "[return<StringView>]\npickOne([StringView] a, [StringView] b, [bool] first) {\n"
                                "  [StringView] left{a.slice(0i32, 1i32)}\n  [StringView] right{b.slice(0i32, 1i32)}\n"
                                "  if(first) { return(left) }\n  return(right)\n}\n";
  const Outcome rejected = runViews("  return(0i32)", ambiguous);
  CHECK_FALSE(rejected.compiled);
  CHECK(rejected.diagnostics.find("returned view could borrow from more than one parameter") != std::string::npos);

  const std::string annotated = "[return</std/text/view/StringView> returns_borrow<a>]\npickOne([/std/text/view/StringView] a, [/std/text/view/StringView] b) {\n"
                                "  return(a.slice(0i32, 1i32))\n}\n";
  CHECK(exitOf("  return(pickOne(textOf(\"ab\"), textOf(\"cd\")).count())", TextViews + annotated) == 1);
}

namespace {
const std::string RequestParser =
    "import /std/text/view/*\nimport /std/collections/vector/*\n\n"
    "[struct]\nRequest() {\n  [/std/text/view/StringView] method{textOf(\"\")}\n  "
    "[/std/text/view/StringView] path{textOf(\"\")}\n}\n\n"
    "[return<Request> effects(none)]\nparseRequest([/std/text/view/StringView] line) {\n"
    "  [i32] firstSpace{line.indexOf(textOf(\" \"))}\n"
    "  [/std/text/view/StringView] rest{line.slice(firstSpace + 1i32, line.count())}\n"
    "  [i32] secondSpace{rest.indexOf(textOf(\" \"))}\n"
    "  return(Request{[method] line.slice(0i32, firstSpace), [path] rest.slice(0i32, "
    "secondSpace)})\n}\n";
}

TEST_CASE("a struct of views is a loan on the buffers its views borrow") {
  CHECK(exitOf("  [String] buffer{stringFrom(\"GET /index.html HTTP/1.1\")}\n  [Request] req{parseRequest(buffer.view())}\n"
               "  return(req.method.count() * 100i32 + req.path.count())",
               RequestParser) == 311);

  const Outcome mutated = runBody("  [String mut] buffer{stringFrom(\"GET /a HTTP/1.1\")}\n  [Request] req{parseRequest(buffer.view())}\n"
                                  "  buffer.append(\"x\")\n  return(req.path.count())",
                                  RequestParser);
  CHECK_FALSE(mutated.compiled);
  CHECK(mutated.diagnostics.find("borrowed binding: buffer (root: buffer, sink: req)") != std::string::npos);

  const std::string leaking = "[return<Request> effects(heap_alloc)]\nreadLine() {\n  [String] buffer{stringFrom(\"GET /a HTTP/1.1\")}\n"
                              "  return(parseRequest(buffer.view()))\n}\n";
  const Outcome outlived = runBody("  [Request] req{readLine()}\n  return(req.path.count())", RequestParser + leaking);
  CHECK_FALSE(outlived.compiled);
  CHECK(outlived.diagnostics.find("slice escapes via return (root: buffer)") != std::string::npos);

  const Outcome stored = runBody("  [String] buffer{stringFrom(\"GET /a HTTP/1.1\")}\n  [Request] req{parseRequest(buffer.view())}\n"
                                 "  [vector<Request> mut] all{vector<Request>()}\n  all.push(req)\n  return(0i32)",
                                 RequestParser);
  CHECK_FALSE(stored.compiled);
  CHECK(stored.diagnostics.find("slice escapes via container (root: buffer)") != std::string::npos);

  const Outcome outer = runBody("  [Request mut] kept{Request{}}\n  if(true) {\n    [String] inner{stringFrom(\"GET /a HTTP/1.1\")}\n"
                                "    kept = parseRequest(inner.view())\n  }\n  return(kept.path.count())",
                                RequestParser);
  CHECK_FALSE(outer.compiled);
  CHECK(outer.diagnostics.find("slice escapes via outer binding kept (root: inner)") != std::string::npos);
}

TEST_CASE("text made in a string arena is rejected where it would outlive the arena") {
  const Outcome returned = runViews("  return(0i32)",
                                    "[return<String> effects(heap_alloc)]\nleak() {\n  [StringArena] arena{beginStringArena()}\n"
                                    "  [String] made{stringFromI32(7i32)}\n  return(made)\n}\n");
  CHECK_FALSE(returned.compiled);
  CHECK(returned.diagnostics.find("string escapes its arena via return (arena: arena)") != std::string::npos);

  const Outcome outer = runViews("  [String mut] kept{String{}}\n  if(true) {\n    [StringArena] arena{beginStringArena()}\n"
                                 "    [String] made{stringFromI32(7i32)}\n    kept = made\n  }\n  return(kept.count())");
  CHECK_FALSE(outer.compiled);
  CHECK(outer.diagnostics.find("string escapes its arena via outer binding kept (arena: arena)") != std::string::npos);

  const Outcome container = runViews("  [vector<String> mut] all{vector<String>()}\n"
                                     "  if(true) {\n    [StringArena] arena{beginStringArena()}\n"
                                     "    [String] made{stringFromI32(7i32)}\n    all.push(made)\n  }\n  return(0i32)");
  CHECK_FALSE(container.compiled);
  CHECK(container.diagnostics.find("string escapes its arena via container all (arena: arena)") != std::string::npos);
}

TEST_CASE("text that outlives its arena through a call faults when it is released") {
  const Outcome outlived = runViews("  [String] after{leak()}\n  return(after.count())",
                                    "[return<String> effects(heap_alloc)]\npassThrough([String] text) {\n  return(text.view().toOwned())\n}\n\n"
                                    "[return<String> effects(heap_alloc)]\nleak() {\n  [StringArena] arena{beginStringArena()}\n"
                                    "  [String] made{stringFromI32(777i32)}\n  return(passThrough(made))\n}\n");
  REQUIRE(outlived.compiled);
  CHECK_FALSE(outlived.ok);
  CHECK(outlived.diagnostics.find("invalid string heap free address") != std::string::npos);
}

TEST_CASE("a named String pushed into a vector is moved into it and keeps its text") {
  CHECK(exitOf("  [vector<String> mut] parts{vector<String>()}\n"
               "  for([i32 mut] k{0i32}, k < 4i32, k++) {\n"
               "    [String mut] part{stringFromI32(1000i32 + k)}\n    part.append(\"/s\")\n    parts.push(part)\n  }\n"
               "  [i32 mut] total{0i32}\n"
               "  for([i32 mut] k{0i32}, k < 4i32, k++) {\n    total = total + parts[k].count() * 100i32 + convert<i32>(parts[k].byteAt(3i32))\n  }\n"
               "  return(total - 2400i32)",
               "import /std/collections/vector/*\n") == (48 + 49 + 50 + 51));
}

TEST_CASE("the result of a returns_borrow call is a loan on the named argument only") {
  const std::string pick = "[return</std/text/view/StringView> returns_borrow<a>]\npickFirst([/std/text/view/StringView] a, [/std/text/view/StringView] b) {\n"
                           "  return(a.slice(0i32, 1i32))\n}\n";
  // `first` borrows `left`, not `right`: changing `right` is fine, changing `left` is not.
  const Outcome ok = runViews("  [String mut] left{stringFromI32(12i32)}\n  [String mut] right{stringFromI32(34i32)}\n"
                              "  [StringView] first{pickFirst(left.view(), right.view())}\n  right.append(\"x\")\n  return(first.count())",
                              pick);
  REQUIRE_MESSAGE(ok.compiled, ok.diagnostics);
  CHECK(ok.exitCode == 1);
  const Outcome bad = runViews("  [String mut] left{stringFromI32(12i32)}\n  [String mut] right{stringFromI32(34i32)}\n"
                               "  [StringView] first{pickFirst(left.view(), right.view())}\n  left.append(\"x\")\n  return(first.count())",
                               pick);
  CHECK_FALSE(bad.compiled);
  CHECK(bad.diagnostics.find("borrowed binding: left (root: left, sink: first)") != std::string::npos);
}

TEST_CASE("an imported struct type can be written with its bare name in parameters, returns, fields and locals") {
  const std::string parser = "import /std/text/view/*\n\n"
                             "[struct]\nRequest() {\n  [StringView] method{textOf(\"\")}\n  "
                             "[StringView] path{textOf(\"\")}\n}\n\n"
                             "[return<Request> effects(none)]\nparseRequest([StringView] line) {\n"
                             "  [i32] firstSpace{line.indexOf(textOf(\" \"))}\n"
                             "  [StringView] rest{line.slice(firstSpace + 1i32, line.count())}\n"
                             "  [i32] secondSpace{rest.indexOf(textOf(\" \"))}\n"
                             "  return(Request{[method] line.slice(0i32, firstSpace), [path] "
                             "rest.slice(0i32, secondSpace)})\n}\n\n"
                             "[return<StringView>]\nfirstWord([StringView] text) {\n  "
                             "return(text.slice(0i32, text.indexOf(textOf(\" \"))))\n}\n";
  CHECK(exitOf("  [String] buffer{stringFrom(\"GET /index.html HTTP/1.1\")}\n  [Request] req{parseRequest(buffer.view())}\n"
               "  [StringView] word{firstWord(buffer.view())}\n  return(req.method.count() * 100i32 + req.path.count() + word.count())",
               parser) == (300 + 11 + 3));
}

TEST_CASE("a member path with a specialization suffix does not resolve through its struct's first member") {
  // Inserting into a StringMap<i32> infers the type of `less_than` calls inside the specialized collections; a
  // candidate path stripped of everything after `__t` named the bare struct, whose first specialization answered.
  CHECK(exitOf("  [StringMap<i32> mut] m{StringMap<i32>{}}\n  [String mut] key{stringWithCapacity(0i32)}\n"
               "  key.append(\"a\")\n  m.insert(key.view(), 3i32)\n  key.append(\"b\")\n  m.insert(key.view(), 4i32)\n"
               "  return(m.count() * 10i32 + m.getOr(key.view(), 0i32))",
               "import /std/text/string_map/*\n") == 24);
}

TEST_CASE("a mut method and a struct parameter work as real calls and write the receiver back") {
  const std::string counter =
      "[struct]\nCounter() {\n  [i32 mut] total{0i32}\n  [i32 mut] hits{0i32}\n\n"
      "  [mut return<void>]\n  bump([i32] delta) {\n    this.total = this.total + delta\n    this.hits = this.hits + 1i32\n  }\n\n"
      "  [mut return<i32>]\n  bumpTwice([i32] delta) {\n    this.bump(delta)\n    this.bump(delta)\n    return(this.total)\n  }\n\n"
      "  [mut return<i32>]\n  absorb([Counter] other) {\n    this.total = this.total + other.total\n"
      "    this.hits = this.hits + other.hits\n    return(this.total)\n  }\n}\n";
  CHECK(exitOf("  [Counter mut] a{Counter{}}\n  [Counter mut] b{Counter{}}\n  a.bump(3i32)\n  a.bump(4i32)\n  b.bump(10i32)\n"
               "  b.absorb(a)\n  [i32] last{b.absorb(a)}\n  [i32] twice{a.bumpTwice(1i32)}\n"
               "  return(b.total * 1000i32 + b.hits * 100i32 + last + twice * 0i32 + a.hits)",
               counter) == (24 * 1000 + 5 * 100 + 24 + 4));
}

TEST_CASE("a SharedString is shared by copying, counted, and freed with its last owner") {
  const std::string imports = "import /std/text/view/*\nimport /std/text/shared/*\n";
  CHECK(exitOf("  [String] owner{stringFrom(\"hello\")}\n  [SharedString] a{sharedFrom(owner.view())}\n  [i32] one{a.owners()}\n"
               "  [SharedString] b{a}\n  [i32] two{a.owners()}\n  [i32 mut] inner{0i32}\n"
               "  if(one == 1i32) {\n    [SharedString] c{b}\n    inner = a.owners()\n  }\n"
               "  [i32] back{a.owners()}\n  [bool] same{b.view().equals(owner.view())}\n"
               "  return(one * 1000i32 + two * 100i32 + inner * 10i32 + back + if(same, then() { 10000i32 }, else() { 0i32 }))",
               imports) == 11232);
  CHECK(exitOf("  [SharedString] kept{sharedFrom(textOf(\"kept\"))}\n  [i32 mut] total{0i32}\n"
               "  for([i32 mut] i{0i32}, i < 500i32, i++) {\n    [SharedString] copy{kept}\n    total = total + copy.count()\n  }\n"
               "  return(total + kept.owners() * 10000i32)",
               imports) == 2000 + 10000);
  CHECK(exitOf("  [SharedString] empty{SharedString{}}\n  [SharedString] other{empty}\n  return(empty.count() + empty.owners() + other.owners())",
               imports) == 0);
}
// TODO-5671: a method after `v[i].field` applies to that field, so an unknown one is reported for the field and not
// for the whole rewritten assignment.
TEST_CASE("an unknown method after an indexed element's field names that method") {
  const Outcome missing = runBody("  [vector<Named> mut] all{vector<Named>()}\n"
                                  "  all.push(Named{[code] 1i32, [name] stringFrom(\"abc\")})\n"
                                  "  [i32 mut] sum{0i32}\n"
                                  "  sum = sum + all[0i32].code + all[0i32].name.missingThing()\n"
                                  "  return(sum)",
                                  "import /std/collections/*\n\n[struct]\nNamed {\n  [i32] code\n  [String] name\n}\n");
  CHECK_FALSE(missing.compiled);
  CHECK(missing.diagnostics.find("unknown call target: missingThing") != std::string::npos);
  CHECK(missing.diagnostics.find("receiver=Call:assign") == std::string::npos);
}
// TODO-5672: a call whose result cannot hold a borrow lends nothing, so a request loop can sum or count into an
// outer binding while the request borrows a block-local buffer.
const std::string ScoredRequest =
    "import /std/text/view/*\n\n"
    "[struct]\nReq {\n  [StringView] method\n  [StringView] target\n}\n\n"
    "[return<i32>]\nscore([Req] req) {\n  return(req.method.count() + req.target.count())\n}\n\n"
    "[return<bool>]\nis_get([Req] req) {\n  return(req.method.count() == 3i32)\n}\n\n"
    "[return<i32>]\nmeasure([StringView] v) {\n  return(v.count())\n}\n\n"
    "[return<StringView>]\nfirst_word([StringView] v) {\n  return(v.slice(0i32, 3i32))\n}\n";

TEST_CASE("scalar call results over borrowed views assign to outer bindings") {
  CHECK(exitOf("  [i32 mut] total{0i32}\n  [bool mut] sawGet{false}\n"
               "  [mut] weigh{[]([Req] req, [StringView] extra) { return(req.target.count() + extra.count()) }}\n"
               "  [i32 mut] i{0i32}\n"
               "  while(i < 2i32) {\n"
               "    [String] buffer{stringFrom(\"GET /x\")}\n"
               "    [Req] req{Req{[method] buffer.view().slice(0i32, 3i32), [target] buffer.view().slice(4i32, 6i32)}}\n"
               "    total = total + score(req)\n"
               "    total = total + measure(buffer.view())\n"
               "    total = total + weigh(req, buffer.view())\n"
               "    sawGet = is_get(req)\n"
               "    i = i + 1i32\n"
               "  }\n"
               "  return(if(sawGet, then() { total }, else() { 0i32 }))",
               ScoredRequest) == 38);
}

TEST_CASE("a view-returning call over a block-local buffer still cannot reach an outer binding") {
  const Outcome escaped = runBody("  [String] keep{stringFrom(\"abc\")}\n  [StringView mut] last{keep.view()}\n"
                                  "  [i32 mut] i{0i32}\n"
                                  "  while(i < 2i32) {\n"
                                  "    [String] buffer{stringFrom(\"GET /x\")}\n"
                                  "    last = first_word(buffer.view())\n"
                                  "    i = i + 1i32\n"
                                  "  }\n"
                                  "  return(last.count())",
                                  ScoredRequest);
  CHECK_FALSE(escaped.compiled);
  CHECK(escaped.diagnostics.find("slice escapes via outer binding last (root: buffer)") != std::string::npos);
}
// TODO-5674: `==` on views resolves to /std/text/view/StringView/opEqual whether an operand is a parameter, a local
// made from a String parameter, or a method call on one.
TEST_CASE("view equality resolves to StringView opEqual next to a String parameter") {
  const std::string defs =
      "import /std/text/view/*\n\n"
      "[return<bool> effects(heap_alloc)]\nsame_field([String] owned, [StringView] wanted) {\n"
      "  [StringView] mine{owned.view()}\n  return(mine == wanted)\n}\n\n"
      "[return<bool> effects(heap_alloc)]\nsame_inline([String] owned, [StringView] wanted) {\n"
      "  return(owned.view() == wanted)\n}\n";
  CHECK(exitOf("  [String] a{stringFrom(\"host\")}\n  [String] b{stringFrom(\"hosts\")}\n"
               "  [i32] first{if(same_field(a, a.view()), then() { 1i32 }, else() { 0i32 })}\n"
               "  [i32] second{if(same_inline(a, b.view()), then() { 10i32 }, else() { 0i32 })}\n"
               "  return(first + second)",
               defs) == 1);
}

TEST_CASE("view equality against a String operand is still rejected") {
  const Outcome mixed = runBody("  [String] a{stringFrom(\"host\")}\n  return(if(mixed(a, a.view()), then() { 1i32 }, else() { 0i32 }))",
                                "import /std/text/view/*\n\n"
                                "[return<bool> effects(heap_alloc)]\nmixed([String] owned, [StringView] wanted) {\n"
                                "  [StringView] mine{owned.view()}\n  return(mine == owned)\n}\n");
  CHECK_FALSE(mixed.compiled);
  CHECK(mixed.diagnostics.find("comparisons require numeric, bool, or string operands") != std::string::npos);
}

// TODO-5668: `count` through a struct field reads the vector record's count; a field that is no collection keeps its
// diagnostic.
TEST_CASE("count through a non-collection struct field is rejected") {
  const Outcome scalar = runBody("  [KeepN mut] k{KeepN{[seen] 5i32}}\n  return(k.seen.count())",
                                 "[struct]\nKeepN {\n  [i32 mut] seen\n}\n");
  CHECK_FALSE(scalar.compiled);
  CHECK(scalar.diagnostics.find("unknown method: /i32/count") != std::string::npos);
}

// TODO-5675: a struct field can be a vector of structs; an element's unknown field is still reported.
TEST_CASE("an unknown field of a vector-of-structs field element is rejected") {
  const Outcome missing = runBody("  [Table mut] t{Table{[rows] vector<Named>()}}\n"
                                  "  t.rows.push(Named{[code] 3i32, [name] stringFrom(\"abc\")})\n"
                                  "  return(t.rows[0i32].missing)",
                                  "import /std/collections/*\n\n[struct]\nNamed {\n  [i32] code\n  [String] name\n}\n\n"
                                  "[struct]\nTable {\n  [vector<Named> mut] rows\n}\n");
  CHECK_FALSE(missing.compiled);
  CHECK(missing.diagnostics.find("unknown field: missing") != std::string::npos);
}

// Inside a struct method, `this.field` and `this.method()` passed straight to a struct parameter keep
// their struct type (the `this` Reference binding resolves to its target struct).
TEST_CASE("this fields and method results pass to struct parameters") {
  const std::string defs =
      "import /std/text/*\nimport /std/text/view/*\n\n"
      "[return<i32>]\nname_length([StringView] v) {\n  return(v.count())\n}\n\n"
      "[struct]\nHolder() {\n"
      "  [String mut] head{String{}}\n  [StringView mut] line{StringView{}}\n\n"
      "  [return<StringView>]\n  pick() {\n    return(this.line)\n  }\n\n"
      "  [mut return<i32> effects(heap_alloc)]\n  grow([StringView] name) {\n"
      "    appendView(this.head, name)\n    return(this.head.count())\n  }\n\n"
      "  [return<i32>]\n  measure() {\n    return(name_length(this.pick()) + "
      "name_length(this.line))\n  }\n}\n";
  CHECK(exitOf("  [Holder mut] h{Holder{}}\n  [i32] grown{h.grow(textOf(\"abc\"))}\n  return(grown + h.measure())", defs) == 3);
}

// A `string` field read through an indexed vector element binds as `string`, at the root and in a
// namespace, including for an element that holds a Function.
TEST_CASE("string field of an indexed vector element binds as string") {
  const std::string defs =
      "import /std/collections/*\n\n"
      "[struct]\nPlain() {\n  [string] label{\"x\"}\n  [i32] n{4i32}\n}\n\n"
      "[struct]\nPlainBox() {\n  [vector<Plain> mut] items{vector<Plain>()}\n\n"
      "  [return<i32> effects(heap_alloc)]\n  run() {\n    this.items.push(Plain{})\n"
      "    [string] s{this.items[0i32].label}\n    return(this.items[0i32].n)\n  }\n}\n\n"
      "namespace lib {\n  [struct]\n  Entry() {\n    [string] label{\"x\"}\n    [Function<i32, "
      "i32> mut] handler\n  }\n\n"
      "  [struct]\n  Table() {\n    [vector<Entry> mut] entries{vector<Entry>()}\n\n"
      "    [mut effects(heap_alloc)]\n    add([Function<i32, i32> move] handler) {\n"
      "      this.entries.push(Entry{[label] \"tag\", [handler] handler})\n    }\n\n"
      "    [mut return<i32> effects(heap_alloc)]\n    call_first() {\n"
      "      [string] s{this.entries[0i32].label}\n      "
      "return(this.entries[0i32].handler(2i32))\n    }\n  }\n}\n";
  CHECK(exitOf("  [PlainBox mut] p{PlainBox{}}\n  [/lib/Table mut] t{/lib/Table{}}\n"
               "  t.add(Function<i32, i32>{[]([i32] x) { return(x + 7i32) }})\n"
               "  return(p.run() + t.call_first() + t.call_first())",
               defs) == 22);
}

// The /std/json Writer puts commas and colons where they belong, nests objects and arrays, and escapes quotes,
// backslashes and control bytes in strings.
TEST_CASE("the json writer builds nested documents with escaped strings") {
  CHECK(exitOf("  [Writer mut] w{Writer{}}\n"
               "  w.beginObject()\n  w.key(textOf(\"name\"))\n"
               "  [String mut] raw{String{}}\n  raw.append(\"a\\\"b\\\\c\\nd\")\n  raw.pushByte(1u8)\n"
               "  w.stringValue(raw.view())\n"
               "  w.key(textOf(\"n\"))\n  w.i64Value(-42i64)\n  w.key(textOf(\"list\"))\n  w.beginArray()\n"
               "  w.boolValue(true)\n  w.nullValue()\n  w.beginObject()\n  w.endObject()\n  w.i64Value(7i64)\n"
               "  w.endArray()\n  w.endObject()\n"
               "  return(if(w.out.equalsText(\"{\\\"name\\\":\\\"a\\\\\\\"b\\\\\\\\c\\\\nd\\\\u0001\\\",\\\"n\\\":-42,"
               "\\\"list\\\":[true,null,{},7]}\"), then() { 0i32 }, else() { 1i32 }))",
               "import /std/json/*\nimport /std/text/*\nimport /std/text/view/*\n") == 0);
}

// A struct that defines `Destroy` and no `Copy` is move-only: copying it from a place is a compile error, moving it
// (explicitly, from a temporary, by return, or by borrowing) is not.
TEST_CASE("move-only structs move but do not copy") {
  const std::string defs =
      "[struct]\nHandle() {\n  [i32 mut] fd{7i32}\n  Destroy() {\n  }\n}\n\n"
      "[struct]\nHolder() {\n  [Handle mut] h{Handle{}}\n}\n\n"
      "[return<i32>]\nlook([Handle] h) {\n  return(h.fd)\n}\n\n"
      "[return<i32>]\nown([Handle move] h) {\n  return(h.fd)\n}\n\n"
      "[return<i32>]\nkeep([Handle copy] h) {\n  return(h.fd)\n}\n\n"
      "[return<Handle>]\nmake() {\n  [Handle] a{Handle{}}\n  return(a)\n}\n";
  CHECK(exitOf("  [Handle] a{Handle{}}\n  [i32] seen{look(a)}\n  [Handle] b{make()}\n  [Handle] c{move(a)}\n"
               "  [Holder] holder{Holder{[h] make()}}\n  [Handle mut] d{Handle{}}\n  d = make()\n"
               "  [i32] owned{own(move(b))}\n  [i32] kept{keep(move(c))}\n"
               "  return(seen + owned + kept + holder.h.fd + d.fd)",
               defs) == 35);
  const auto rejected = [&](const std::string &body) {
    const Outcome outcome = runBody(body, defs);
    CHECK_FALSE(outcome.compiled);
    CHECK(outcome.diagnostics.find("move-only type /Handle cannot be copied") != std::string::npos);
  };
  rejected("  [Handle] a{Handle{}}\n  [Handle] b{a}\n  return(0i32)");
  rejected("  [Handle] a{Handle{}}\n  [Handle mut] b{Handle{}}\n  b = a\n  return(0i32)");
  rejected("  [Handle] a{Handle{}}\n  return(keep(a))");
}

// `append` of a literal is one bulk move from the literal's bytes, not a store per byte: every length
// of text, across the growth of the block, ends up where a byte loop put it.
TEST_CASE("appending literals of every length keeps the bytes in order") {
  CHECK(
      exitOf(
          "  [String mut] s{String{}}\n"
          "  s.append(\"\")\n"
          "  s.append(\"a\")\n"
          "  s.append(\"hello world, this is a longer chunk of text that grows the block past its "
          "first size\")\n"
          "  s.append(\"\")\n"
          "  s.append(\"tail\")\n"
          "  [bool] ok{s.count() == 89i32 && s.byteAt(0i32) == 97u8 && s.byteAt(1i32) == 104u8 && "
          "s.byteAt(85i32) == 116u8 && s.byteAt(88i32) == 108u8 && s.equalsText(\"ahello world, "
          "this is a longer chunk "
          "of text that grows the block past its first sizetail\")}\n"
          "  return(if(ok, then() { 1i32 }, else() { 0i32 }))") == 1);
  CHECK(exitOf("  [String mut] s{String{}}\n"
               "  [i32 mut] total{0i32}\n"
               "  for([i32 mut] i{0i32}, i < 300i32, i++) {\n"
               "    s.append(\"0123456789\")\n"
               "    s.append(\"x\")\n"
               "  }\n"
               "  for([i32 mut] i{0i32}, i < s.count(), i++) {\n"
               "    total = total + convert<i32>(s.byteAt(i))\n"
               "  }\n"
               "  return(if(s.count() == 3300i32 && total == 300i32 * (525i32 + 120i32), then() { "
               "1i32 }, "
               "else() { 0i32 }))") == 1);
}

// The structural claim: nothing in a program that appends a literal steps through the module string table byte by
// byte (`append` is inlined into `main`), and it makes the two bulk host calls (the literal's address and the move).
TEST_CASE("String append has no per-byte loop over its literal") {
  ScriptEngine engine;
  const auto script = engine.compileSource(
      "/string_append_ir.prime",
      Prelude + "[return<int> effects(heap_alloc, io_out, io_err)]\nmain() {\n  [String mut] "
                "s{String{}}\n  s.append(\"abc\")\n"
                "  return(s.count())\n}\n");
  REQUIRE(script.valid());
  std::vector<uint8_t> bytes;
  std::string error;
  REQUIRE_MESSAGE(script.saveBytecode(bytes, error), error);
  primec::IrModule module;
  REQUIRE_MESSAGE(primec::deserializeIr(bytes, module, error), error);
  size_t hostCalls = 0;
  for (const primec::IrFunction &function : module.functions) {
    for (const primec::IrInstruction &instruction : function.instructions) {
      CHECK(instruction.op != primec::IrOpcode::LoadStringByteDynamic);
      hostCalls += instruction.op == primec::IrOpcode::CallHost ? 1u : 0u;
    }
  }
  CHECK(hostCalls >= 2);
}

namespace {
const std::string MakeResultString =
    "import /std/result/*\n[return<Result<String, i32>> effects(heap_alloc)]\n"
    "make() {\n  return(ok<String, i32>(/std/text/stringFrom(\"abc\")))\n}\n";
} // namespace

TEST_CASE("a view of a pick-bound String cannot reach an outer binding") {
  const Outcome escaped = runViews("  [StringView mut] outer{\"x\"}\n  [auto] made{make()}\n"
                                  "  pick(made) {\n    ok(s) {\n      assign(outer, s.view())\n    }\n"
                                  "    error(err) {\n      return(8i32)\n    }\n  }\n"
                                  "  return(outer.count())",
                                  MakeResultString);
  CHECK_FALSE(escaped.compiled);
  CHECK(escaped.diagnostics.find("slice escapes via outer binding outer (root: s)") != std::string::npos);
}

TEST_CASE("a view of a pick-bound String used inside its arm still compiles") {
  const Outcome inside = runViews("  [auto] made{make()}\n  pick(made) {\n    ok(s) {\n      [StringView] v{s.view()}\n"
               "      return(v.count())\n    }\n    error(err) {\n      return(8i32)\n    }\n  }\n  return(9i32)",
               MakeResultString);
  CHECK(inside.compiled);
  CHECK(inside.exitCode == 3);
}
