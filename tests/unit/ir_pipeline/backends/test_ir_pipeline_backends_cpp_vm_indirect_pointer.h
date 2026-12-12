
TEST_CASE("cpp-ir backend writes indirect local pointer paths") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(3)});
  function.instructions.push_back({primec::IrOpcode::StoreLocal, 0});
  function.instructions.push_back({primec::IrOpcode::AddressOfLocal, 0});
  function.instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(8)});
  function.instructions.push_back({primec::IrOpcode::StoreIndirect, 0});
  function.instructions.push_back({primec::IrOpcode::AddressOfLocal, 0});
  function.instructions.push_back({primec::IrOpcode::LoadIndirect, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_pointer.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_pointer.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  // The address and the stored constant stay expressions of the statement that uses them.
  CHECK(source.find("#define PS_R(address) ps_resolve(rt, frame, psBase, 1, (address))") !=
        std::string::npos);
  CHECK(source.find("*PS_R(PS_L(1)) = 8u;") != std::string::npos);
  CHECK(source.find("static_cast<int32_t>(*PS_R(PS_L(1)))") != std::string::npos);
}

TEST_CASE("cpp-ir backend rejects dup and pop stack underflows via cfg verification") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path outputPath =
      irBackendScratchDir() / "ir_backend_registry_dup_pop_underflow.cpp";
  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_dup_pop_underflow.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  CHECK_FALSE(backend->emit(module, options, result, error));
  CHECK(error.find("ir-to-cpp failed:") != std::string::npos);
  CHECK(error.find("inconsistent or underflowing operand stack") != std::string::npos);
}

TEST_CASE("cpp-ir backend rejects arithmetic and io stack underflows via cfg verification") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  for (const primec::IrOpcode op : {primec::IrOpcode::AddI32,
                                    primec::IrOpcode::DivI64,
                                    primec::IrOpcode::NegI32,
                                    primec::IrOpcode::PrintI32,
                                    primec::IrOpcode::FileClose,
                                    primec::IrOpcode::ReturnI32}) {
    CAPTURE(static_cast<int>(op));
    primec::IrModule module;
    module.entryIndex = 0;
    primec::IrFunction function;
    function.name = "/main";
    function.instructions.push_back({op, 0});
    function.instructions.push_back({primec::IrOpcode::ReturnVoid, 0});
    module.functions.push_back(function);

    const std::filesystem::path outputPath =
        irBackendScratchDir() / "ir_backend_registry_stack_underflow_guards.cpp";
    primec::IrBackendEmitOptions options;
    options.outputPath = outputPath.string();
    options.inputPath = "cpp_ir_backend_stack_underflow_guards.prime";
    primec::IrBackendEmitResult result;
    std::string error;
    CHECK_FALSE(backend->emit(module, options, result, error));
    CHECK(error.find("ir-to-cpp failed:") != std::string::npos);
    CHECK(error.find("inconsistent or underflowing operand stack") != std::string::npos);
  }
}

TEST_CASE("cpp-ir backend writes file io paths") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/tmp/ir_backend_registry_file_io.txt");
  module.stringTable.push_back("hello");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::FileWriteString, 1});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::FileFlush, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_io.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_io.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  CHECK(source.find("ps_file_open(ps_string(ps_strings, PsStringCount, 0), 1)") !=
        std::string::npos);
  CHECK(source.find("ps_write_all(v0, text.data, text.size)") != std::string::npos);
  CHECK(source.find("ps_file_flush(v0)") != std::string::npos);
  CHECK(source.find("ps_file_close(v0)") != std::string::npos);
}

TEST_CASE("cpp-ir backend writes file write u64 path") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(123)});
  function.instructions.push_back({primec::IrOpcode::FileWriteU64, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_write_u64.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_write_u64.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  CHECK(source.find("ps_file_write_text(v0, std::to_string(123u))") != std::string::npos);
}

TEST_CASE("cpp-ir backend writes file write i32 path") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(-17)});
  function.instructions.push_back({primec::IrOpcode::FileWriteI32, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_write_i32.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_write_i32.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  CHECK(source.find("ps_file_write_text(v0, "
                    "std::to_string(static_cast<int32_t>(UINT64_C(0xffffffffffffffef))))") !=
        std::string::npos);
}

TEST_CASE("cpp-ir backend writes file write i64 path") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::PushI64, static_cast<uint64_t>(-19)});
  function.instructions.push_back({primec::IrOpcode::FileWriteI64, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_write_i64.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_write_i64.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  CHECK(
      source.find("ps_file_write_text(v0, std::to_string(ps_s64(UINT64_C(0xffffffffffffffed))))") !=
      std::string::npos);
}

TEST_CASE("cpp-ir backend writes file write byte path") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::PushI32, static_cast<uint64_t>(0x41)});
  function.instructions.push_back({primec::IrOpcode::FileWriteByte, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_write_byte.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_write_byte.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  CHECK(source.find("ps_file_write_byte(v0, 65u)") != std::string::npos);
}

TEST_CASE("cpp-ir backend writes file write newline path") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::FileWriteNewline, 0});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_write_newline.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_write_newline.prime";
  primec::IrBackendEmitResult result;
  std::string error;
  REQUIRE(backend->emit(module, options, result, error));
  CHECK(error.empty());
  CHECK(result.exitCode == 0);

  const std::string source = readTextFile(outputPath);
  CHECK(source.find("ps_file_write_newline(v0)") != std::string::npos);
}

TEST_CASE("cpp-ir backend writes file write string path") {
  const primec::IrBackend *backend = primec::findIrBackend("cpp-ir");
  REQUIRE(backend != nullptr);
  CHECK(backend->requiresOutputPath());

  primec::IrModule module;
  module.entryIndex = 0;
  module.stringTable.push_back("/dev/null");
  module.stringTable.push_back("hello");
  primec::IrFunction function;
  function.name = "/main";
  function.instructions.push_back({primec::IrOpcode::FileOpenWrite, 0});
  function.instructions.push_back({primec::IrOpcode::Dup, 0});
  function.instructions.push_back({primec::IrOpcode::FileWriteString, 1});
  function.instructions.push_back({primec::IrOpcode::Pop, 0});
  function.instructions.push_back({primec::IrOpcode::FileClose, 0});
  function.instructions.push_back({primec::IrOpcode::ReturnI32, 0});
  module.functions.push_back(function);

  const std::filesystem::path dir = irBackendScratchDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  CHECK_FALSE(static_cast<bool>(ec));
  const std::filesystem::path outputPath = dir / "ir_backend_registry_file_write_string.cpp";
  std::filesystem::remove(outputPath, ec);

  primec::IrBackendEmitOptions options;
  options.outputPath = outputPath.string();
  options.inputPath = "cpp_ir_backend_file_write_string.prime";
  primec::IrBackendEmitResult result;
  std::string error;
