#include "primec/support/TextFilterPipeline.h"

#include "third_party/doctest.h"

TEST_SUITE_BEGIN("primestruct.text_filters.pipeline.rewrites");

TEST_CASE("rewrites divide operator without spaces") {
  const std::string source = "main(){ return(a/b) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("divide(a, b)") != std::string::npos);
}

TEST_CASE("does not rewrite slash paths") {
  const std::string source = "main(){ return(/std/math/sin(0.0f)) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("/std/math/sin(0.0f)") != std::string::npos);
  CHECK(output.find("divide(/std/math") == std::string::npos);
}

TEST_CASE("does not rewrite slash-method helper paths after dot") {
  const std::string source =
      "main(){ return(wrapText()./std/collections/vector/at(1i32).missing_tag()) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("./std/collections/vector/at(1i32)") != std::string::npos);
  CHECK(output.find("divide(divide(divide(std, collections), vector), at(1i32))") == std::string::npos);
}

TEST_CASE("does not rewrite slash-method helper paths after identifier receivers") {
  const std::string source =
      "main(){ return(values./vector/at(0i32).count()) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("values./vector/at(0i32).count()") != std::string::npos);
  CHECK(output.find("divide(divide(values., vector), at(0i32))") == std::string::npos);
}

TEST_CASE("does not rewrite slash paths at the start of later statements") {
  const std::string source =
      "main(){\n"
      "  /std/gpu/dispatch(/a, 1i32, 1i32, 1i32)\n"
      "  /std/gpu/dispatch(/b, 1i32, 1i32, 1i32)\n"
      "}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("/std/gpu/dispatch(/a, 1i32, 1i32, 1i32)\n  /std/gpu/dispatch(/b, 1i32, 1i32, 1i32)") !=
        std::string::npos);
  CHECK(output.find("dispatchdivide") == std::string::npos);
}

TEST_CASE("does not rewrite slash path calls with slash path arguments across later statements") {
  const std::string source =
      "main(){\n"
      "  /std/gpu/dispatch(/score_direct, 1i32, 1i32, 1i32, b0, b1, b2)\n"
      "  /std/gpu/dispatch(/forward, 1i32, 1i32, 1i32, d0, d1, d2)\n"
      "  /std/gpu/dispatch(/forward_mixed, 1i32, 1i32, 1i32, extra, f0, f1)\n"
      "}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("/std/gpu/dispatch(/score_direct, 1i32, 1i32, 1i32, b0, b1, b2)") != std::string::npos);
  CHECK(output.find("/std/gpu/dispatch(/forward, 1i32, 1i32, 1i32, d0, d1, d2)") != std::string::npos);
  CHECK(output.find("/std/gpu/dispatch(/forward_mixed, 1i32, 1i32, 1i32, extra, f0, f1)") != std::string::npos);
  CHECK(output.find("dispatchdivide") == std::string::npos);
}

TEST_CASE("rewrites plus operator without spaces") {
  const std::string source = "main(){ return(a+b) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(a, b)") != std::string::npos);
}

TEST_CASE("rewrites a field read of a brace construction as one operand") {
  const std::string source =
      "main(){ return(Pt{}.x + 1) }\nother(){ return(1 + Pt{[x] 2}.items[0]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(Pt{}.x, 1") != std::string::npos);
  CHECK(output.find(", Pt{[x] 2") != std::string::npos);
  CHECK(output.find("}.items[0") != std::string::npos);
  CHECK(output.find("}).items") == std::string::npos);
}

TEST_CASE("rewrites plus operator with spaces") {
  const std::string source = "main(){ return(a + b) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(a, b)") != std::string::npos);
}

TEST_CASE("rewrites assign operator with spaces") {
  const std::string source = "main(){ value = other }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(value, other)") != std::string::npos);
}

TEST_CASE("rewrites assignment with divide precedence") {
  const std::string source = "main(){ avg = convert<f32>(total) / convert<f32>(count) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(avg, divide(convert<f32>(total), convert<f32>(count)))") != std::string::npos);
}

TEST_CASE("rewrites multiply before plus") {
  const std::string source = "main(){ return(a + b * c) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(a, multiply(b, c))") != std::string::npos);
}

TEST_CASE("rewrites chained assignment right associative") {
  const std::string source = "main(){ a = b = c }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(a, assign(b, c))") != std::string::npos);
}

TEST_CASE("operator rewrite keeps sum unit variant before payload envelope") {
  const std::string source =
      "[sum]\n"
      "Maybe<T> {\n"
      "  none\n"
      "  [T] some\n"
      "}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("at(none, T)") == std::string::npos);
  CHECK(output.find("none\n  [T] some") != std::string::npos);
}

TEST_CASE("operator rewrite preserves type-pack template syntax") {
  const std::string source =
      "[struct]\n"
      "tuple<Ts...>() {\n"
      "  [Ts...] values\n"
      "}\n"
      "[return<Ts[Index]>]\n"
      "get<Index, Ts...>([tuple<Ts...>] values) {\n"
      "  return(pack_at<Index, values>(values))\n"
      "}\n";
  const std::string calls =
      "main(){ return(get<0, i32>(tuple<i32>{7})) }\n"
      "main(){ return(a < b) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source + calls, output, error));
  CHECK(error.empty());
  CHECK(output.find("tuple<Ts...>()") != std::string::npos);
  CHECK(output.find("[return<Ts[Index]>]") != std::string::npos);
  CHECK(output.find("get<Index, Ts...>([tuple<Ts...>] values)") != std::string::npos);
  CHECK(output.find("get<0, i32>") != std::string::npos);
  CHECK(output.find("tuple<i32>{") != std::string::npos);
  CHECK(output.find("get<0i32") == std::string::npos);
  CHECK(output.find("less_than(a, b)") != std::string::npos);
  CHECK(output.find("greater_than") == std::string::npos);
}

TEST_CASE("rewrites plus operator with float literals") {
  const std::string source = "main(){ return(1.5f+2.5f) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(1.5f, 2.5f)") != std::string::npos);
}

TEST_CASE("keeps array literal braces") {
  const std::string source = "main(){ return(array<i32>{1i32,2i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("array<i32>{1i32,2i32}") != std::string::npos);
}

TEST_CASE("rewrites array literal brackets to braces") {
  const std::string source = "main(){ return(array<i32>[1i32,2i32]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("array<i32>{1i32,2i32}") != std::string::npos);
}

TEST_CASE("array bracket literal rewrite does not consume following indexing") {
  const std::string source = "main(){ return(array<i32>[1i32,2i32][0i32]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("array<i32>{1i32,2i32}[0i32]") != std::string::npos);
}

TEST_CASE("keeps map braces as ordinary call syntax") {
  const std::string source = "main(){ return(map<i32,i32>{1i32,2i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{1i32,2i32}") != std::string::npos);
}

TEST_CASE("leaves map bracket syntax outside collection rewrites") {
  const std::string source = "main(){ return(map<i32,i32>[1i32,2i32]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>[1i32,2i32]") != std::string::npos);
  CHECK(output.find("map<i32,i32>{1i32,2i32}") == std::string::npos);
}

TEST_CASE("map bracket syntax only gets generic operator rewrites") {
  const std::string source = "main(){ return(map<i32, i32>[1i32=2i32, 3i32=4i32]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32, i32>[assign(1i32, 2i32), assign(3i32, 4i32)]") !=
        std::string::npos);
}

TEST_CASE("map brace equals uses generic assignment rewrite") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=2i32,3i32=4i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, 2i32),assign(3i32, 4i32)}") !=
        std::string::npos);
}

TEST_CASE("map brace semicolon keeps generic assignment rewrite") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=2i32; 3i32=4i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, 2i32); assign(3i32, 4i32)}") !=
        std::string::npos);
}

TEST_CASE("map brace call key uses generic assignment rewrite") {
  const std::string source = "main(){ return(map<i32,i32>{hash(1i32)=2i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(hash(1i32), 2i32)}") != std::string::npos);
}

TEST_CASE("map whitespace payload is not pair-rewritten") {
  const std::string source = "main(){ return(map<i32,i32>{1i32 2i32 3i32 4i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{1i32 2i32 3i32 4i32}") != std::string::npos);
}

TEST_CASE("map generic operator rewrite preserves line comments") {
  const std::string source =
      "main(){\n"
      "  return(map<i32,i32>{1i32=2i32 // map-comment a=b\n"
      "  3i32=4i32})\n"
      "}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("// map-comment a=b") != std::string::npos);
  CHECK(output.find("assign(1i32, 2i32)") != std::string::npos);
}

TEST_CASE("map generic operator rewrite preserves block comments") {
  const std::string source =
      "main(){ return(map<i32,i32>{1i32=2i32 /* map-comment a=b */ 3i32=4i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("/* map-comment a=b */") != std::string::npos);
  CHECK(output.find("assign(1i32, 2i32)") != std::string::npos);
}

TEST_CASE("filter order does not make map collection-owned") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=2i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;

  primec::TextFilterOptions operatorsFirst;
  operatorsFirst.enabledFilters = {"operators", "collections"};
  CHECK(pipeline.apply(source, output, error, operatorsFirst));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, 2i32)}") != std::string::npos);

  primec::TextFilterOptions collectionsFirst;
  collectionsFirst.enabledFilters = {"collections", "operators"};
  std::string output2;
  CHECK(pipeline.apply(source, output2, error, collectionsFirst));
  CHECK(error.empty());
  CHECK(output2.find("map<i32,i32>{assign(1i32, 2i32)}") != std::string::npos);
}

TEST_CASE("default filters use generic map assignment rewrite") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=2i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, 2i32)}") != std::string::npos);
}

TEST_CASE("map equals without commas uses generic assignment rewrite") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=2i32 3i32=4i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, 2i32) assign(3i32, 4i32)}") !=
        std::string::npos);
}

TEST_CASE("map bracket string keys only get generic rewrites") {
  const std::string source = "main(){ return(map<string, i32>[\"a\"=1i32, \"b\"=2i32]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<string, i32>[assign(\"a\"utf8, 1i32), assign(\"b\"utf8, 2i32)]") !=
        std::string::npos);
}

TEST_CASE("does not rewrite bracket collections without template list") {
  const std::string source = "main(){ return(array[1i32]) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output == source);
}

TEST_CASE("map assignment in values stays generic") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=assign(a,2i32)}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, assign(a,2i32))}") != std::string::npos);
}

TEST_CASE("map string keys use generic assignment rewrite") {
  const std::string source = "main(){ return(map<i32,i32>{\"a\"=1i32,\"b\"=2i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(\"a\"utf8, 1i32),assign(\"b\"utf8, 2i32)}") !=
        std::string::npos);
}

TEST_CASE("map generic assignment preserves nested comparisons") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=2i32==3i32,4i32=5i32>=6i32}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, equal(2i32, 3i32)),"
                    "assign(4i32, greater_equal(5i32, 6i32))}") !=
        std::string::npos);
}

TEST_CASE("map generic assignment preserves named args") {
  const std::string source =
      "main(){ return(map<i32,i32>{1i32=make_color([hue] 1i32, [value] 2i32)}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{assign(1i32, make_color([hue] 1i32, [value] 2i32))}") !=
        std::string::npos);
}

TEST_CASE("nested map syntax is not collection-pair rewritten") {
  const std::string source = "main(){ return(map<i32,i32>{1i32=map<i32,i32>{2i32=3i32}}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{1i32, map<i32,i32>{2i32, 3i32}}") == std::string::npos);
  CHECK(output.find("assign(2i32, 3i32)") != std::string::npos);
}

TEST_CASE("map whitespace-heavy assignments stay generic") {
  const std::string source =
      "main(){ return(map<i32,i32>{\n  1i32 = 2i32,\n  3i32 = 4i32\n}) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("map<i32,i32>{\n  assign(1i32, 2i32),\n  assign(3i32, 4i32)\n}") !=
        std::string::npos);
}

TEST_CASE("rewrites plus operator with call operands") {
  const std::string source = "main(){ return(foo()+bar()) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(foo(), bar())") != std::string::npos);
}

TEST_CASE("rewrites multiply with parenthesized operand") {
  const std::string source = "main(){ return((1i32+2i32)*3i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("multiply(plus(1i32, 2i32), 3i32)") != std::string::npos);
}

TEST_CASE("rewrites plus operator with negative literal") {
  const std::string source = "main(){ return(-1i32+2i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(-1i32, 2i32)") != std::string::npos);
}

TEST_CASE("rewrites plus operator with unary minus operand") {
  const std::string source = "main(){ return(a+-b) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(a, negate(b))") != std::string::npos);
}

TEST_CASE("rewrites plus operator with leading unary minus name") {
  const std::string source = "main(){ return(-value+2i32) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(negate(value), 2i32)") != std::string::npos);
}

TEST_CASE("rewrites plus operator with string literals") {
  const std::string source = "main(){ return(\"a\"+\"b\") }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("plus(\"a\"utf8, \"b\"utf8)") != std::string::npos);
}

TEST_CASE("rewrites assignment of a brace construction") {
  const std::string source = "main(){\n"
                             "  x = Noisy{6i32}\n"
                             "  h.item = Two{[b] 7i32, [a] 6i32 + 1i32}\n"
                             "  values = vector<int>{9}\n"
                             "  then() {\n"
                             "    y = z\n"
                             "  }\n"
                             "}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(x, Noisy{6i32})") != std::string::npos);
  CHECK(output.find("assign(h.item, Two{[b] 7i32, [a] plus(6i32, 1i32)})") != std::string::npos);
  CHECK(output.find("assign(values, vector<int>{9})") != std::string::npos);
  CHECK(output.find("then() {") != std::string::npos);
  CHECK(output.find("assign(y, z)") != std::string::npos);
}

TEST_CASE("member chain after an indexed element stays one operand") {
  const std::string source =
      "main(){ sum = sum + all[i].code + all[i].name.count() }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(sum, plus(plus(sum, all[i].code), all[i].name.count()))") != std::string::npos);
  CHECK(output.find(")).count()") == std::string::npos);
}

TEST_CASE("member chain after an indexed element keeps call arguments and later operators") {
  const std::string source =
      "main(){ return(f(rows[0i32].name.view().count() * 2i32, rows[1i32].cells.at(3i32))) }\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("f(multiply(rows[0i32].name.view().count(), 2i32), rows[1i32].cells.at(3i32))") !=
        std::string::npos);
}

TEST_CASE("an assigned pick keeps arms that open on a later line") {
  const std::string source =
      "main(){\n  v = pick(get(1i32))\n  {\n    some(x) { x+1i32 }\n    none { 0i32 }\n  }\n"
      "  w = pick(get(2i32)) { some(x) { x } none { 0i32 } }\n}\n";
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply(source, output, error));
  CHECK(error.empty());
  CHECK(output.find("assign(v, pick(get(1i32))\n  {") != std::string::npos);
  CHECK(output.find("some(x) { plus(x, 1i32) }") != std::string::npos);
  CHECK(output.find("assign(w, pick(get(2i32)) {") != std::string::npos);
  CHECK(output.find("assign(v, pick(get(1i32)))") == std::string::npos);
}

namespace {
std::string rewriteOperators(const std::string &source, std::string &error) {
  primec::TextFilterPipeline pipeline;
  std::string output;
  CHECK(pipeline.apply(source, output, error));
  return output;
}
} // namespace

TEST_CASE("unary minus takes a whole call operand") {
  std::string error;
  const std::string output = rewriteOperators("main(){ return(-id(5i32)) }\n", error);
  CHECK(error.empty());
  CHECK(output.find("negate(id(5i32))") != std::string::npos);
  CHECK(output.find("negate(id)(") == std::string::npos);
}

TEST_CASE("unary minus takes index and member operands") {
  std::string error;
  const std::string output = rewriteOperators("main(){ return(-v[1i32].x + -f(a).y) }\n", error);
  CHECK(error.empty());
  CHECK(output.find("plus(negate(v[1i32].x), negate(f(a).y))") != std::string::npos);
}

TEST_CASE("prefix operators nested in a call argument are rewritten") {
  std::string error;
  const std::string output = rewriteOperators(
      "main(){ print_line(!(id(!true))) print_line(-id(-id(2i32))) print_line(!f(-x)) }\n", error);
  CHECK(error.empty());
  CHECK(output.find("print_line(not(id(not(true))))") != std::string::npos);
  CHECK(output.find("print_line(negate(id(negate(id(2i32)))))") != std::string::npos);
  CHECK(output.find("print_line(not(f(negate(x))))") != std::string::npos);
  CHECK(output.find('!') == std::string::npos);
}

TEST_CASE("postfix question binds tighter than binary operators") {
  std::string error;
  const std::string output =
      rewriteOperators("main(){ a = x? + 1i32\n b = 1i32 + x?\n c = x? * 3i32 }\n", error);
  CHECK(error.empty());
  CHECK(output.find("assign(a, plus(x?, 1i32))") != std::string::npos);
  CHECK(output.find("assign(b, plus(1i32, x?))") != std::string::npos);
  CHECK(output.find("assign(c, multiply(x?, 3i32))") != std::string::npos);
}

TEST_CASE("postfix question keeps member chains and prefix operands") {
  std::string error;
  const std::string output =
      rewriteOperators("main(){ a = f()?.field + 1i32\n b = -f()?\n c = !g()? }\n", error);
  CHECK(error.empty());
  CHECK(output.find("assign(a, plus(f()?.field, 1i32))") != std::string::npos);
  CHECK(output.find("assign(b, negate(f()?))") != std::string::npos);
  CHECK(output.find("assign(c, not(g()?))") != std::string::npos);
}

TEST_CASE("prefix operators without an operand are left for the parser") {
  std::string error;
  const std::string output = rewriteOperators("main(){ return(f(!) + g(-)) }\n", error);
  CHECK(error.empty());
  CHECK(output.find("f(!)") != std::string::npos);
  CHECK(output.find("g(-)") != std::string::npos);
}

TEST_CASE("rewrites postfix member and index chains after parenthesized expressions") {
  std::string error;
  const std::string memberOut = rewriteOperators("main(){ return((a + b).x + 1i32) }\n", error);
  CHECK(error.empty());
  CHECK(memberOut.find("plus((plus(a, b)).x, 1i32)") != std::string::npos);
  CHECK(memberOut.find(".plus(x") == std::string::npos);

  const std::string methodOut = rewriteOperators("main(){ return((a + b).f(y) + 1i32) }\n", error);
  CHECK(error.empty());
  CHECK(methodOut.find("plus((plus(a, b)).f(y), 1i32)") != std::string::npos);

  const std::string indexOut =
      rewriteOperators("main(){ return((a + b)[0i32].x + 1i32) }\n", error);
  CHECK(error.empty());
  CHECK(indexOut.find("plus((plus(a, b))[0i32].x, 1i32)") != std::string::npos);

  const std::string tryOut = rewriteOperators("main(){ return((a + b)? + 1i32) }\n", error);
  CHECK(error.empty());
  CHECK(tryOut.find("plus((plus(a, b))?, 1i32)") != std::string::npos);
}

TEST_CASE("reports error from unterminated subexpression instead of swallowing it") {
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK_FALSE(pipeline.apply("main(){ a + (b }\n", output, error));
  CHECK(error.find("unterminated parenthesis") != std::string::npos);

  error.clear();
  CHECK_FALSE(pipeline.apply("main(){ x = (a + b }\n", output, error));
  CHECK(error.find("unterminated parenthesis") != std::string::npos);

  error.clear();
  CHECK_FALSE(pipeline.apply("main(){ x = foo(a, b }\n", output, error));
  CHECK(error.find("unterminated call arguments") != std::string::npos);

  error.clear();
  CHECK_FALSE(pipeline.apply("main(){ x = arr[0i32 }\n", output, error));
  CHECK(error.find("unterminated index expression") != std::string::npos);

  error.clear();
  CHECK_FALSE(pipeline.apply("main(){ x = Box{1i32\n", output, error));
  CHECK(error.find("unterminated brace construction") != std::string::npos);
}

TEST_CASE("pipeline keeps operators around embedded lambda and rejects unclosed outer calls") {
  primec::TextFilterPipeline pipeline;
  primec::TextFilterOptions options;
  options.enabledFilters.clear();
  std::string output;
  std::string error;

  const std::string validSource = R"(
[operators]
main() {
  a = apply(1i32 + 2i32, []([i32] value){ return(value+3i32) }, 4i32 + 5i32)
}
)";
  CHECK(pipeline.apply(validSource, output, error, options));
  CHECK(error.empty());
  CHECK(output.find("plus(1i32, 2i32)") != std::string::npos);
  CHECK(output.find("value+3i32") != std::string::npos);
  CHECK(output.find("plus(4i32, 5i32)") != std::string::npos);

  const std::string brokenSource = R"(
[operators]
main() {
  x = (1i32 + 2i32
  return([]([i32] value){ return(value+3i32) })
}
)";
  error.clear();
  CHECK_FALSE(pipeline.apply(brokenSource, output, error, options));
  CHECK(error.find("unterminated parenthesis") != std::string::npos);

  const std::string signatureParseErrorSource = "[return<int>]\nmain( {\n  return(1i32)\n}\n";
  error.clear();
  CHECK(pipeline.apply(signatureParseErrorSource, output, error));
  CHECK(error.empty());
}

namespace {
std::string rewriteOperators(const std::string &body) {
  primec::TextFilterPipeline pipeline;
  std::string output;
  std::string error;
  CHECK(pipeline.apply("main(){ " + body + " }\n", output, error));
  CHECK(error.empty());
  return output;
}
} // namespace

TEST_CASE("rewrites bitwise operators with C++ precedence") {
  CHECK(rewriteOperators("return(a & b)").find("bit_and(a, b)") != std::string::npos);
  CHECK(rewriteOperators("return(a|b)").find("bit_or(a, b)") != std::string::npos);
  CHECK(rewriteOperators("return(a ^ b)").find("bit_xor(a, b)") != std::string::npos);
  CHECK(rewriteOperators("return(~a)").find("bit_not(a)") != std::string::npos);
  CHECK(rewriteOperators("return(~0)").find("bit_not(0)") != std::string::npos);
  CHECK(rewriteOperators("return(a << b)").find("shl(a, b)") != std::string::npos);
  CHECK(rewriteOperators("return(a>>b)").find("shr(a, b)") != std::string::npos);
  CHECK(rewriteOperators("return(a | b ^ c & d)").find("bit_or(a, bit_xor(b, bit_and(c, d)))") !=
        std::string::npos);
  CHECK(rewriteOperators("return(a + b << c - d)").find("shl(plus(a, b), minus(c, d))") !=
        std::string::npos);
  CHECK(rewriteOperators("return(a << b < c)").find("less_than(shl(a, b), c)") !=
        std::string::npos);
  CHECK(rewriteOperators("return(a & b == c)").find("bit_and(a, equal(b, c))") !=
        std::string::npos);
  CHECK(rewriteOperators("return((a & b) != 0 && c | d > e)")
            .find("and(not_equal(bit_and(a, b), 0), bit_or(c, greater_than(d, e)))") !=
        std::string::npos);
  CHECK(rewriteOperators("x = a >> 1 >> 2").find("assign(x, shr(shr(a, 1), 2))") !=
        std::string::npos);
  // `< 40 >` between `<<` and `>>` is not a template argument list.
  CHECK(rewriteOperators("return(big << 40 >> 3)").find("shr(shl(big, 40), 3)") !=
        std::string::npos);
}

TEST_CASE("bitwise operator rewrite keeps templates, logic and location") {
  const std::string nested =
      rewriteOperators("[vector<vector<i32>>] v{vector<vector<i32>>()} return(v)");
  CHECK(nested.find("vector<vector<i32>>") != std::string::npos);
  CHECK(nested.find("shr(") == std::string::npos);
  CHECK(rewriteOperators("return(a && b || c)").find("or(and(a, b), c)") != std::string::npos);
  CHECK(rewriteOperators("return(&value)").find("location(value)") != std::string::npos);
  const std::string mapped =
      rewriteOperators("[map<i32, vector<i32>>] m{map<i32, vector<i32>>()} return(m)");
  CHECK(mapped.find("map<i32, vector<i32>>") != std::string::npos);
  CHECK(mapped.find("shr(") == std::string::npos);
}

TEST_SUITE_END();
