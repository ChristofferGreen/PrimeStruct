TEST_CASE("ir to cpp emitter writes print and argv opcodes") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("hello");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 5});
  fn.instructions.push_back({primec::IrOpcode::PrintI32, primec::PrintFlagNewline});
  fn.instructions.push_back({primec::IrOpcode::PrintString, primec::encodePrintStringImm(0, 0)});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 0});
  fn.instructions.push_back({primec::IrOpcode::PrintStringDynamic, primec::PrintFlagNewline});
  fn.instructions.push_back({primec::IrOpcode::PushArgc, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 0});
  fn.instructions.push_back({primec::IrOpcode::PrintArgvUnsafe, primec::PrintFlagStderr});
  // The argument count is printed, so the value the emitter writes for it is read.
  fn.instructions.push_back({primec::IrOpcode::PushArgc, 0});
  fn.instructions.push_back({primec::IrOpcode::PrintI32, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_emit(std::to_string(static_cast<int32_t>(5u)), 1);") != std::string::npos);
  CHECK(cpp.find("ps_emit(\"hello\", 5, 0);") != std::string::npos);
  CHECK(cpp.find("const PsString &text = ps_string(ps_strings, PsStringCount, 0u);") !=
        std::string::npos);
  CHECK(cpp.find("ps_emit(text.data, text.size, 1);") != std::string::npos);
  CHECK(cpp.find("static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(rt.argc)))") !=
        std::string::npos);
  CHECK(cpp.find("ps_print_argv(rt, 0u, 2, true);") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes string byte load opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("abc");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 1});
  fn.instructions.push_back({primec::IrOpcode::LoadStringByte, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("const PsString &text = ps_string(ps_strings, PsStringCount, 0);") !=
        std::string::npos);
  CHECK(cpp.find("const uint64_t position = 1u;") != std::string::npos);
  CHECK(cpp.find("if (position >= text.size) {") != std::string::npos);
  CHECK(cpp.find(" = static_cast<uint64_t>(static_cast<uint8_t>(text.data[position]));") !=
        std::string::npos);
}

TEST_CASE("ir to cpp emitter writes indirect local pointer opcodes") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 3});
  fn.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::AddressOfLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI32, 8});
  fn.instructions.push_back({primec::IrOpcode::StoreIndirect, 0});
  fn.instructions.push_back({primec::IrOpcode::AddressOfLocal, 0});
  fn.instructions.push_back({primec::IrOpcode::LoadIndirect, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  // The address and the stored constant stay expressions of the statement that uses them.
  CHECK(cpp.find("#define PS_R(address) ps_resolve(rt, frame, psBase, 1, (address))") !=
        std::string::npos);
  CHECK(cpp.find("*PS_R(PS_L(1)) = 8u;") != std::string::npos);
  CHECK(cpp.find("static_cast<int32_t>(*PS_R(PS_L(1)))") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file io opcodes") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/tmp/ir_to_cpp_file_io.txt");
  module.stringTable.push_back("hello");
  module.stringTable.push_back("world");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::FileWriteString, 1});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI64, 2});
  fn.instructions.push_back({primec::IrOpcode::FileWriteStringDynamic, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::FileFlush, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_open(ps_string(ps_strings, PsStringCount, 0), 1)") != std::string::npos);
  CHECK(cpp.find("ps_write_all(v0, text.data, text.size)") != std::string::npos);
  CHECK(cpp.find("ps_file_flush(v0)") != std::string::npos);
  CHECK(cpp.find("ps_file_close(v0)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file write u64 opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(42)});
  fn.instructions.push_back({primec::IrOpcode::FileWriteU64, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_write_text(v0, std::to_string(42u))") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file write i32 opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(-17)});
  fn.instructions.push_back({primec::IrOpcode::FileWriteI32, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_write_text(v0, "
                 "std::to_string(static_cast<int32_t>(UINT64_C(0xffffffffffffffef))))") !=
        std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file write i64 opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(-19)});
  fn.instructions.push_back({primec::IrOpcode::FileWriteI64, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_write_text(v0, std::to_string(ps_s64(UINT64_C(0xffffffffffffffed))))") !=
        std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file write byte opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(0x41)});
  fn.instructions.push_back({primec::IrOpcode::FileWriteByte, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_write_byte(v0, 65u)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file write newline opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::FileWriteNewline, 0});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_write_newline(v0)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file write string opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  module.stringTable.push_back("hello");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::Dup, 0});
  fn.instructions.push_back({primec::IrOpcode::FileWriteString, 1});
  fn.instructions.push_back({primec::IrOpcode::Pop, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_string(ps_strings, PsStringCount, 1)") != std::string::npos);
  CHECK(cpp.find("ps_write_all(v0, text.data, text.size);") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file open read opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenRead, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_open(ps_string(ps_strings, PsStringCount, 0), 0)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file open write opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_open(ps_string(ps_strings, PsStringCount, 0), 1)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter writes file open append opcode") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::FileOpenAppend, 0});
  fn.instructions.push_back({primec::IrOpcode::FileClose, 0});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  CHECK(cpp.find("ps_file_open(ps_string(ps_strings, PsStringCount, 0), 2)") != std::string::npos);
}

TEST_CASE("ir to cpp emitter omits file io calls when unused") {
  primec::IrToOptCppEmitter emitter;
  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction fn;
  fn.name = "/main";
  fn.instructions.push_back({primec::IrOpcode::PushI32, 3});
  fn.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(fn);

  std::string cpp;
  std::string error;
  REQUIRE(emitter.emitSource(module, cpp, error));
  CHECK(error.empty());
  const size_t bodyPos = cpp.find("uint64_t ps_f0(Rt &rt)");
  REQUIRE(bodyPos != std::string::npos);
  CHECK(cpp.find("ps_file_open(", bodyPos) == std::string::npos);
  CHECK(cpp.find("ps_write_all(", bodyPos) == std::string::npos);
}
