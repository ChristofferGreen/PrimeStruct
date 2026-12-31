#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/backend/IrToOptCppShards.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"
#include "third_party/doctest.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.optexe");

namespace {

struct EnvGuard {
  std::string name;
  bool hadValue = false;
  std::string oldValue;

  EnvGuard(const std::string &varName, const char *newValue) : name(varName) {
    const char *prev = std::getenv(name.c_str());
    if (prev != nullptr) {
      hadValue = true;
      oldValue = prev;
    }
    if (newValue != nullptr) {
      setenv(name.c_str(), newValue, 1);
    } else {
      unsetenv(name.c_str());
    }
  }

  ~EnvGuard() {
    if (hadValue) {
      setenv(name.c_str(), oldValue.c_str(), 1);
    } else {
      unsetenv(name.c_str());
    }
  }
};

primec::SsaFunction makeDummySsaFunction(const std::string &name, size_t instructionCount) {
  primec::SsaFunction fn;
  fn.name = name;
  fn.returnType = primec::SsaType::I32;
  primec::SsaBlock block;
  for (size_t i = 0; i < instructionCount; ++i) {
    primec::SsaInstruction inst;
    inst.kind = primec::SsaInstructionKind::Op;
    inst.op = primec::IrOpcode::PushI32;
    block.instructions.push_back(inst);
  }
  fn.blocks.push_back(block);
  return fn;
}

std::string readTextFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

int shellExitCode(int status) {
#if defined(__unix__) || defined(__APPLE__)
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  return status;
#endif
}

struct CliRunResult {
  int exitCode = -1;
  std::string out;
  std::string err;
};

CliRunResult runShellCommand(const std::string &cmd, const std::filesystem::path &stem) {
  const std::filesystem::path outPath = stem.string() + ".stdout";
  const std::filesystem::path errPath = stem.string() + ".stderr";
  const int status =
      std::system((cmd + " > '" + outPath.string() + "' 2> '" + errPath.string() + "'").c_str());
  return {shellExitCode(status), readTextFile(outPath), readTextFile(errPath)};
}

std::filesystem::path shardScratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("optexe_sharded/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

} // namespace

TEST_CASE("optexe shard partition balances instruction counts") {
  primec::SsaModule module;
  module.entryIndex = 0;
  const std::vector<size_t> counts = {100, 10, 50, 20, 30, 10};
  for (size_t i = 0; i < counts.size(); ++i) {
    module.functions.push_back(makeDummySsaFunction("f" + std::to_string(i), counts[i]));
  }

  const auto buckets = primec::partitionFunctionsForShards(module, 3);
  REQUIRE(buckets.size() == 3);

  std::set<size_t> seen;
  size_t maxLoad = 0;
  for (const auto &bucket : buckets) {
    CHECK(!bucket.empty());
    size_t load = 0;
    for (const size_t fnIndex : bucket) {
      CHECK(seen.insert(fnIndex).second);
      load += primec::ssaFunctionInstructionCount(module.functions[fnIndex]);
    }
    maxLoad = std::max(maxLoad, load);
  }
  CHECK(seen.size() == counts.size());
  // Greedy LPT places 100 alone, 50+10+10=70, 30+20=50 => maxLoad == 100.
  CHECK(maxLoad == 100);

  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", nullptr);
    CHECK(primec::resolveOptExeShardCount(module) == 1);
  }
  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", "1");
    CHECK(primec::resolveOptExeShardCount(module) == 1);
  }
  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", "4");
    CHECK(primec::resolveOptExeShardCount(module) == 4);
  }
  {
    EnvGuard guard("PRIMESTRUCT_OPTEXE_SHARDS", "99");
    CHECK(primec::resolveOptExeShardCount(module) == counts.size());
  }
}

TEST_CASE("optexe sharded emission matches single-TU across calls, strings, and structs") {
  const std::filesystem::path srcPath = shardScratch("multi_fn.prime");
  {
    std::ofstream out(srcPath);
    out << R"(import /std/math/*

[struct]
Pair() {
  [i32] a{0}
  [i32] b{0}
}

[return<i32>]
fn_a([i32] x) {
  return(plus(multiply(x, 3), 1))
}

[return<i32>]
fn_b([i32] x) {
  return(minus(fn_a(x), 2))
}

[return<i32>]
fn_c([i32] x) {
  return(plus(fn_b(x), fn_a(plus(x, 1))))
}

[return<i32>]
fn_d([i32] x) {
  [Pair] p{Pair(x, fn_c(x))}
  return(plus(p.a, p.b))
}

[return<i32>]
fn_e([i32] x) {
  [i32 mut] acc{0}
  for([i32 mut] i{0}; less_than(i, x); assign(i, plus(i, 1))) {
    assign(acc, plus(acc, fn_d(i)))
  }
  return(acc)
}

[return<i32>]
fn_f([i32] x) {
  return(plus(fn_e(x), 7))
}

[return<i32> effects(io_out)]
main() {
  print_line("sharded-start"utf8)
  [i32] r{fn_f(5)}
  print_line(r)
  print_line("sharded-end"utf8)
  return(0)
}
)";
  }

  const std::filesystem::path primecBin = "./primec";
  for (const int optLevel : {0, 2}) {
    const std::string tag = "O" + std::to_string(optLevel);
    const std::filesystem::path singleBin = shardScratch("single_" + tag + ".bin");
    const std::filesystem::path shardBin = shardScratch("sharded_" + tag + ".bin");

    const std::string singleCmd = "PRIMESTRUCT_OPTEXE_SHARDS=1 '" + primecBin.string() +
                                  "' --emit=optexe -O" + std::to_string(optLevel) + " '" +
                                  srcPath.string() + "' -o '" + singleBin.string() + "'";
    const CliRunResult singleBuild =
        runShellCommand(singleCmd, shardScratch("build_single_" + tag));
    INFO("single build err: " << singleBuild.err);
    REQUIRE(singleBuild.exitCode == 0);

    const std::string shardCmd = "PRIMESTRUCT_OPTEXE_SHARDS=4 '" + primecBin.string() +
                                 "' --emit=optexe -O" + std::to_string(optLevel) + " '" +
                                 srcPath.string() + "' -o '" + shardBin.string() + "'";
    const CliRunResult shardBuild = runShellCommand(shardCmd, shardScratch("build_shard_" + tag));
    INFO("sharded build err: " << shardBuild.err);
    REQUIRE(shardBuild.exitCode == 0);

    const CliRunResult singleRun =
        runShellCommand("'" + singleBin.string() + "'", shardScratch("run_single_" + tag));
    const CliRunResult shardRun =
        runShellCommand("'" + shardBin.string() + "'", shardScratch("run_shard_" + tag));
    CHECK(shardRun.exitCode == singleRun.exitCode);
    CHECK(shardRun.out == singleRun.out);
    CHECK(shardRun.out.find("sharded-start\n") != std::string::npos);
    CHECK(shardRun.out.find("sharded-end\n") != std::string::npos);
  }
}

TEST_CASE("optexe metal compute runs vector upload readback_vector and batched pipeline") {
  const std::filesystem::path srcPath = shardScratch("metal_compute_pipeline.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[effects(none) return<f32>]
/scale_helper([f32] v, [f32] factor) {
  [f32 mut] acc{multiply(v, factor)}
  if (acc < 0.0f32) {
    acc = negate(acc)
  }
  return(acc)
}

[compute workgroup_size(64, 1, 1)]
/stage_kernel(
  [Buffer<f32>] input,
  [Buffer<f32>] output,
  [f32] scale,
  [f32] bias,
  [i32] count
) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  [f32] v{ /std/gpu/buffer_load(input, x) }
  /std/gpu/buffer_store(output, x, plus(/scale_helper(v, scale), bias))
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<f32> mut] vals{vector<f32>(1.0f32, 2.0f32, 3.0f32, 4.0f32)}
  [Buffer<f32>] b0{ /std/gpu/upload(vals) }
  [Buffer<f32>] b1{ /std/gpu/buffer<f32>(4i32) }
  [Buffer<f32>] b2{ /std/gpu/buffer<f32>(4i32) }
  [Buffer<f32>] b3{ /std/gpu/buffer<f32>(4i32) }
  // 3 consecutive dispatches batched before a single readback_vector:
  // s1 = v*2+1, s2 = s1*3+1, s3 = s2*1+2 -> (1,2,3,4) -> (12,18,24,30) -> sum=84
  /std/gpu/dispatch(/stage_kernel, 4i32, 1i32, 1i32, b0, b1, 2.0f32, 1.0f32, 4i32)
  /std/gpu/dispatch(/stage_kernel, 4i32, 1i32, 1i32, b1, b2, 3.0f32, 1.0f32, 4i32)
  /std/gpu/dispatch(/stage_kernel, 4i32, 1i32, 1i32, b2, b3, 1.0f32, 2.0f32, 4i32)
  [vector<f32>] out_vec{ /std/gpu/readback_vector(b3) }
  [f32] total{ plus(plus(out_vec[0i32], out_vec[1i32]), plus(out_vec[2i32], out_vec[3i32])) }
  print_line(convert<i32>(total))
  return(0i32)
}
)";
  }

  for (const int shards : {1, 2}) {
    const std::string tag = "s" + std::to_string(shards);
    const std::filesystem::path binPath = shardScratch("metal_pipeline_" + tag + ".bin");
    const std::string buildCmd = "PRIMESTRUCT_OPTEXE_SHARDS=" + std::to_string(shards) +
                                 " ./primec --emit=optexe -O2 '" + srcPath.string() +
                                 "' --entry /main -o '" + binPath.string() + "'";
    const CliRunResult buildRes = runShellCommand(buildCmd, shardScratch("build_mp_" + tag));
    INFO("build err: " << buildRes.err);
    REQUIRE(buildRes.exitCode == 0);

    const CliRunResult cpuRun =
        runShellCommand("PRIMESTRUCT_GPU=cpu PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'",
                        shardScratch("run_mp_cpu_" + tag));
    REQUIRE(cpuRun.exitCode == 0);
    CHECK(cpuRun.out == "84\n");

    const CliRunResult gpuRun = runShellCommand(
        "PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'", shardScratch("run_mp_gpu_" + tag));
    REQUIRE(gpuRun.exitCode == 0);
    CHECK(gpuRun.out == "84\n");
#if defined(__APPLE__)
    CHECK(gpuRun.err.find("metal_dispatches=3 cpu_fallbacks=0") != std::string::npos);
#endif
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_mp_vm"));
  REQUIRE(vmRun.exitCode == 0);
  CHECK(vmRun.out == "84\n");
}

TEST_CASE("optexe metal compute executes atomic_add_f32 and atomic_add_i32 across 10000 threads") {
  const std::filesystem::path srcPath = shardScratch("metal_compute_atomics.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[compute workgroup_size(64, 1, 1)]
/atomic_sum_i32([Buffer<i32>] acc, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  /std/gpu/atomic_add_i32(acc, 0i32, 1i32)
}

[compute workgroup_size(64, 1, 1)]
/atomic_sum_f32([Buffer<f32>] acc, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  /std/gpu/atomic_add_f32(acc, 0i32, 1.0f32)
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [Buffer<i32>] acc_i{ /std/gpu/buffer<i32>(1i32) }
  [Buffer<f32>] acc_f{ /std/gpu/buffer<f32>(1i32) }
  /std/gpu/dispatch(/atomic_sum_i32, 10000i32, 1i32, 1i32, acc_i, 10000i32)
  /std/gpu/dispatch(/atomic_sum_f32, 10000i32, 1i32, 1i32, acc_f, 10000i32)
  [vector<i32>] ri{ /std/gpu/readback_vector(acc_i) }
  [vector<f32>] rf{ /std/gpu/readback_vector(acc_f) }
  print_line(ri[0i32])
  print_line(convert<i32>(rf[0i32]))
  return(0i32)
}
)";
  }

  for (const int shards : {1, 2}) {
    const std::string tag = "s" + std::to_string(shards);
    const std::filesystem::path binPath = shardScratch("metal_atomics_" + tag + ".bin");
    const std::string buildCmd = "PRIMESTRUCT_OPTEXE_SHARDS=" + std::to_string(shards) +
                                 " ./primec --emit=optexe -O2 '" + srcPath.string() +
                                 "' --entry /main -o '" + binPath.string() + "'";
    const CliRunResult buildRes = runShellCommand(buildCmd, shardScratch("build_ma_" + tag));
    INFO("build err: " << buildRes.err);
    REQUIRE(buildRes.exitCode == 0);

    const CliRunResult gpuRun = runShellCommand(
        "PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'", shardScratch("run_ma_gpu_" + tag));
    REQUIRE(gpuRun.exitCode == 0);
    CHECK(gpuRun.out == "10000\n10000\n");
#if defined(__APPLE__)
    CHECK(gpuRun.err.find("metal_dispatches=2 cpu_fallbacks=0") != std::string::npos);
#endif
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_ma_vm"));
  REQUIRE(vmRun.exitCode == 0);
  CHECK(vmRun.out == "10000\n10000\n");
}

TEST_CASE("optexe metal compute supports vector<i32> upload and readback_vector") {
  const std::filesystem::path srcPath = shardScratch("metal_compute_vec_i32.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[compute workgroup_size(64, 1, 1)]
/accum_loop([Buffer<i32>] input, [Buffer<i32>] output, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  [i32] base{ /std/gpu/buffer_load(input, x) }
  [i32 mut] sum{0i32}
  [i32 mut] i{0i32}
  while (i < 4i32) {
    sum = plus(sum, plus(base, i))
    i = plus(i, 1i32)
  }
  /std/gpu/buffer_store(output, x, sum)
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<i32> mut] vals{vector<i32>(1i32, 2i32, 3i32, 4i32)}
  [Buffer<i32>] in_buf{ /std/gpu/upload(vals) }
  [Buffer<i32>] out_buf{ /std/gpu/buffer<i32>(4i32) }
  /std/gpu/dispatch(/accum_loop, 4i32, 1i32, 1i32, in_buf, out_buf, 4i32)
  [vector<i32>] res{ /std/gpu/readback_vector(out_buf) }
  // For each x: 4*base + (0+1+2+3) = 4*base + 6 -> total = 4*(1+2+3+4) + 24 = 64
  print_line(plus(plus(res[0i32], res[1i32]), plus(res[2i32], res[3i32])))
  return(0i32)
}
)";
  }

  const std::filesystem::path binPath = shardScratch("metal_vec_i32.bin");
  const CliRunResult buildRes = runShellCommand("./primec --emit=optexe -O2 '" + srcPath.string() +
                                                    "' --entry /main -o '" + binPath.string() + "'",
                                                shardScratch("build_vi32"));
  INFO("build err: " << buildRes.err);
  REQUIRE(buildRes.exitCode == 0);

  const CliRunResult gpuRun = runShellCommand("PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'",
                                              shardScratch("run_vi32_gpu"));
  REQUIRE(gpuRun.exitCode == 0);
  CHECK(gpuRun.out == "64\n");
#if defined(__APPLE__)
  CHECK(gpuRun.err.find("metal_dispatches=1 cpu_fallbacks=0") != std::string::npos);
#endif
}

TEST_CASE("optexe metal has_raytracing respects env flags and vm returns false") {
  const std::filesystem::path srcPath = shardScratch("metal_has_rt.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"([effects(gpu_dispatch, io_out) return<int>]
main() {
  if (/std/gpu/has_raytracing()) {
    print_line(1i32)
  } else {
    print_line(0i32)
  }
  return(0i32)
}
)";
  }

  const std::filesystem::path binPath = shardScratch("metal_has_rt.bin");
  const CliRunResult buildRes = runShellCommand("./primec --emit=optexe -O2 '" + srcPath.string() +
                                                    "' --entry /main -o '" + binPath.string() + "'",
                                                shardScratch("build_has_rt"));
  INFO("build err: " << buildRes.err);
  REQUIRE(buildRes.exitCode == 0);

  const CliRunResult gpuRun =
      runShellCommand("'" + binPath.string() + "'", shardScratch("run_has_rt_gpu"));
  REQUIRE(gpuRun.exitCode == 0);
#if defined(__APPLE__)
  CHECK((gpuRun.out == "1\n" || gpuRun.out == "0\n"));
  const CliRunResult disabledRun = runShellCommand(
      "PRIMESTRUCT_GPU_HWRT=0 '" + binPath.string() + "'", shardScratch("run_has_rt_off"));
  REQUIRE(disabledRun.exitCode == 0);
  CHECK(disabledRun.out == "0\n");
  const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                              shardScratch("run_has_rt_cpu"));
  REQUIRE(cpuRun.exitCode == 0);
  CHECK(cpuRun.out == "0\n");
#else
  CHECK(gpuRun.out == "0\n");
#endif

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_has_rt_vm"));
  REQUIRE(vmRun.exitCode == 0);
  CHECK(vmRun.out == "0\n");
}

TEST_CASE("optexe metal hw ray tracing accel_intersect_triangles matches vm and cpu fallback") {
  const std::filesystem::path srcPath = shardScratch("metal_hw_rt.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[compute workgroup_size(32, 1, 1)]
/rt_closest([Buffer<f32>] tris,
            [Buffer<f32>] origins,
            [Buffer<f32>] outF,
            [Buffer<i32>] outI,
            [i32] triCount,
            [i32] rayCount) {
  [i32] rid{ /std/gpu/global_id_x() }
  if (rid >= rayCount) {
    return()
  }
  [i32] ob{ multiply(rid, 3i32) }
  [f32] ox{ /std/gpu/buffer_load(origins, ob) }
  [f32] oy{ /std/gpu/buffer_load(origins, plus(ob, 1i32)) }
  [f32] oz{ /std/gpu/buffer_load(origins, plus(ob, 2i32)) }
  /std/gpu/accel_intersect_triangles(
      tris, triCount,
      ox, oy, oz,
      0.0f32, 0.0f32, -1.0f32,
      0.001f32, 100.0f32,
      0i32,
      outF, ob, plus(ob, 1i32), plus(ob, 2i32),
      outI, rid)
}

[compute workgroup_size(32, 1, 1)]
/rt_any([Buffer<f32>] tris,
        [Buffer<f32>] origins,
        [Buffer<f32>] outF,
        [Buffer<i32>] outI,
        [i32] triCount,
        [i32] rayCount) {
  [i32] rid{ /std/gpu/global_id_x() }
  if (rid >= rayCount) {
    return()
  }
  [i32] ob{ multiply(rid, 3i32) }
  [f32] ox{ /std/gpu/buffer_load(origins, ob) }
  [f32] oy{ /std/gpu/buffer_load(origins, plus(ob, 1i32)) }
  [f32] oz{ /std/gpu/buffer_load(origins, plus(ob, 2i32)) }
  /std/gpu/accel_intersect_triangles(
      tris, triCount,
      ox, oy, oz,
      0.0f32, 0.0f32, -1.0f32,
      0.001f32, 100.0f32,
      1i32,
      outF, -1i32, -1i32, -1i32,
      outI, rid)
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<f32> mut] triVals{vector<f32>(
      -1.0f32, -1.0f32, -2.0f32,  1.0f32, -1.0f32, -2.0f32,  -1.0f32, 1.0f32, -2.0f32,
       1.0f32, -1.0f32, -5.0f32,  5.0f32, -1.0f32, -5.0f32,   1.0f32, 3.0f32, -5.0f32)}
  [vector<f32> mut] rayOrigins{vector<f32>(
       0.0f32,  0.0f32, 0.0f32,
      -0.5f32, -0.5f32, 0.0f32,
       2.0f32,  0.0f32, 0.0f32,
      10.0f32, 10.0f32, 0.0f32)}
  [Buffer<f32>] tris{ /std/gpu/upload(triVals) }
  [Buffer<f32>] origins{ /std/gpu/upload(rayOrigins) }
  [Buffer<f32>] outF{ /std/gpu/buffer<f32>(12i32) }
  [Buffer<i32>] outPrim{ /std/gpu/buffer<i32>(4i32) }
  [Buffer<i32>] outOcc{ /std/gpu/buffer<i32>(4i32) }
  /std/gpu/dispatch(/rt_closest, 4i32, 1i32, 1i32, tris, origins, outF, outPrim, 2i32, 4i32)
  /std/gpu/dispatch(/rt_any, 4i32, 1i32, 1i32, tris, origins, outF, outOcc, 2i32, 4i32)
  [vector<f32>] rf{ /std/gpu/readback_vector(outF) }
  [vector<i32>] rp{ /std/gpu/readback_vector(outPrim) }
  [vector<i32>] ro{ /std/gpu/readback_vector(outOcc) }
  for ([i32 mut] i{0i32}; i < 4i32; ++i) {
    [i32] b{ multiply(i, 3i32) }
    print_line(convert<i32>(multiply(rf[b], 100.0f32)))
    print_line(convert<i32>(multiply(rf[plus(b, 1i32)], 100.0f32)))
    print_line(convert<i32>(multiply(rf[plus(b, 2i32)], 100.0f32)))
    print_line(rp[i])
    print_line(ro[i])
  }
  return(0i32)
}
)";
  }

  const std::string expected = "200\n50\n50\n0\n1\n"
                               "200\n25\n25\n0\n1\n"
                               "500\n25\n25\n1\n1\n"
                               "10000\n0\n0\n-1\n0\n";

  for (const int shards : {1, 2}) {
    const std::string tag = "s" + std::to_string(shards);
    const std::filesystem::path binPath = shardScratch("metal_hw_rt_" + tag + ".bin");
    const std::string buildCmd = "PRIMESTRUCT_OPTEXE_SHARDS=" + std::to_string(shards) +
                                 " ./primec --emit=optexe -O2 '" + srcPath.string() +
                                 "' --entry /main -o '" + binPath.string() + "'";
    const CliRunResult buildRes = runShellCommand(buildCmd, shardScratch("build_hw_rt_" + tag));
    INFO("build err: " << buildRes.err);
    REQUIRE(buildRes.exitCode == 0);

    const CliRunResult gpuRun = runShellCommand(
        "PRIMESTRUCT_GPU_STATS=1 PRIMESTRUCT_GPU_DEBUG=1 '" + binPath.string() + "'",
        shardScratch("run_hw_rt_gpu_" + tag));
    INFO("gpu err: " << gpuRun.err);
    REQUIRE(gpuRun.exitCode == 0);
    CHECK(gpuRun.out == expected);
#if defined(__APPLE__)
    CHECK(gpuRun.err.find("metal_dispatches=2 cpu_fallbacks=0 hw_rt_dispatches=2") !=
          std::string::npos);
#endif

    const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                                shardScratch("run_hw_rt_cpu_" + tag));
    REQUIRE(cpuRun.exitCode == 0);
    CHECK(cpuRun.out == expected);
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_hw_rt_vm"));
  INFO("vm err: " << vmRun.err);
  REQUIRE(vmRun.exitCode == 0);
  CHECK(vmRun.out == expected);
}

TEST_CASE("optexe metal compute supports dynamic runtime buffer<T>(n)") {
  const std::filesystem::path srcPath = shardScratch("metal_dynamic_buffer.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[compute workgroup_size(64, 1, 1)]
/fill_f32([Buffer<f32>] dst, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  [f32] prev{ /std/gpu/buffer_load(dst, x) }
  /std/gpu/buffer_store(dst, x, plus(prev, convert<f32>(plus(x, 1i32))))
}

[compute workgroup_size(64, 1, 1)]
/fill_i32([Buffer<i32>] dst, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  [i32] prev{ /std/gpu/buffer_load(dst, x) }
  /std/gpu/buffer_store(dst, x, plus(prev, multiply(x, 2i32)))
}

[return<i32>]
/dyn_count([i32] a, [i32] b) {
  return(plus(multiply(a, 2i32), b))
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [i32] n{ /dyn_count(3i32, 2i32) }
  [Buffer<f32>] bf{ /std/gpu/buffer<f32>(n) }
  [Buffer<i32>] bi{ /std/gpu/buffer<i32>(n) }
  [Buffer<f32>] zf{ /std/gpu/buffer<f32>(n) }
  // Dispatch on bf and bi; leave zf untouched to verify zero-initialization on readback.
  /std/gpu/dispatch(/fill_f32, n, 1i32, 1i32, bf, n)
  /std/gpu/dispatch(/fill_i32, n, 1i32, 1i32, bi, n)
  [vector<f32>] rf{ /std/gpu/readback_vector(bf) }
  [vector<i32>] ri{ /std/gpu/readback_vector(bi) }
  [vector<f32>] rz{ /std/gpu/readback_vector(zf) }
  [f32 mut] sf{0.0f32}
  [i32 mut] si{0i32}
  [f32 mut] sz{0.0f32}
  for ([i32 mut] i{0i32}; i < n; ++i) {
    sf = plus(sf, rf[i])
    si = plus(si, ri[i])
    sz = plus(sz, rz[i])
  }
  // n = 8: sf = 1+..+8 = 36, si = 0+2+..+14 = 56, sz = 0
  print_line(convert<i32>(sf))
  print_line(si)
  print_line(convert<i32>(sz))
  return(0i32)
}
)";
  }

  const std::string expected = "36\n56\n0\n";
  for (const int shards : {1, 2}) {
    const std::string tag = "s" + std::to_string(shards);
    const std::filesystem::path binPath = shardScratch("metal_dynbuf_" + tag + ".bin");
    const std::string buildCmd = "PRIMESTRUCT_OPTEXE_SHARDS=" + std::to_string(shards) +
                                 " ./primec --emit=optexe -O2 '" + srcPath.string() +
                                 "' --entry /main -o '" + binPath.string() + "'";
    const CliRunResult buildRes = runShellCommand(buildCmd, shardScratch("build_dynbuf_" + tag));
    INFO("build err: " << buildRes.err);
    REQUIRE(buildRes.exitCode == 0);

    const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                                shardScratch("run_dynbuf_cpu_" + tag));
    INFO("cpu err: " << cpuRun.err);
    REQUIRE(cpuRun.exitCode == 0);
    CHECK(cpuRun.out == expected);

    const CliRunResult gpuRun =
        runShellCommand("PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'",
                        shardScratch("run_dynbuf_gpu_" + tag));
    INFO("gpu err: " << gpuRun.err);
    REQUIRE(gpuRun.exitCode == 0);
    CHECK(gpuRun.out == expected);
#if defined(__APPLE__)
    CHECK(gpuRun.err.find("metal_dispatches=2 cpu_fallbacks=0") != std::string::npos);
#endif
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_dynbuf_vm"));
  INFO("vm err: " << vmRun.err);
  REQUIRE(vmRun.exitCode == 0);
  CHECK(vmRun.out == expected);
}

TEST_CASE("optexe metal hw ray tracing reuses cached accelStruct across repeated readbacks") {
  const std::filesystem::path srcPath = shardScratch("metal_hw_rt_cached.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[compute workgroup_size(32, 1, 1)]
/rt_closest_cached([Buffer<f32>] tris,
                   [Buffer<f32>] origins,
                   [Buffer<f32>] outF,
                   [Buffer<i32>] outI,
                   [i32] triCount,
                   [i32] rayCount) {
  [i32] rid{ /std/gpu/global_id_x() }
  if (rid >= rayCount) {
    return()
  }
  [i32] ob{ multiply(rid, 3i32) }
  [f32] ox{ /std/gpu/buffer_load(origins, ob) }
  [f32] oy{ /std/gpu/buffer_load(origins, plus(ob, 1i32)) }
  [f32] oz{ /std/gpu/buffer_load(origins, plus(ob, 2i32)) }
  /std/gpu/accel_intersect_triangles(
      tris, triCount,
      ox, oy, oz,
      0.0f32, 0.0f32, -1.0f32,
      0.001f32, 100.0f32,
      0i32,
      outF, ob, plus(ob, 1i32), plus(ob, 2i32),
      outI, rid)
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<f32> mut] triVals{vector<f32>(
      -1.0f32, -1.0f32, -2.0f32,  1.0f32, -1.0f32, -2.0f32,  -1.0f32, 1.0f32, -2.0f32,
       1.0f32, -1.0f32, -5.0f32,  5.0f32, -1.0f32, -5.0f32,   1.0f32, 3.0f32, -5.0f32)}
  [vector<f32> mut] rayOrigins{vector<f32>(
       0.0f32,  0.0f32, 0.0f32,
       2.0f32,  0.0f32, 0.0f32)}
  [Buffer<f32>] tris{ /std/gpu/upload(triVals) }
  [Buffer<f32>] origins{ /std/gpu/upload(rayOrigins) }
  [Buffer<f32>] outF{ /std/gpu/buffer<f32>(6i32) }
  [Buffer<i32>] outPrim{ /std/gpu/buffer<i32>(2i32) }
  [i32 mut] primSum{0i32}
  [i32 mut] distSum{0i32}
  for ([i32 mut] iter{0i32}; iter < 4i32; ++iter) {
    /std/gpu/dispatch(/rt_closest_cached, 2i32, 1i32, 1i32, tris, origins, outF, outPrim, 2i32, 2i32)
    [vector<f32>] rf{ /std/gpu/readback_vector(outF) }
    [vector<i32>] rp{ /std/gpu/readback_vector(outPrim) }
    primSum = plus(primSum, plus(rp[0i32], rp[1i32]))
    distSum = plus(distSum, plus(convert<i32>(rf[0i32]), convert<i32>(rf[3i32])))
  }
  // Each iter: prim = 0 + 1 = 1, dist = 2 + 5 = 7 -> 4 iters: 4, 28
  print_line(primSum)
  print_line(distSum)
  return(0i32)
}
)";
  }

  const std::string expected = "4\n28\n";
  const std::filesystem::path binPath = shardScratch("metal_hw_rt_cached.bin");
  const CliRunResult buildRes = runShellCommand("./primec --emit=optexe -O2 '" + srcPath.string() +
                                                    "' --entry /main -o '" + binPath.string() + "'",
                                                shardScratch("build_hw_rt_cached"));
  INFO("build err: " << buildRes.err);
  REQUIRE(buildRes.exitCode == 0);

  const CliRunResult gpuRun = runShellCommand("PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'",
                                              shardScratch("run_hw_rt_cached_gpu"));
  INFO("gpu err: " << gpuRun.err);
  REQUIRE(gpuRun.exitCode == 0);
  CHECK(gpuRun.out == expected);
#if defined(__APPLE__)
  CHECK(gpuRun.err.find("metal_dispatches=4 cpu_fallbacks=0 hw_rt_dispatches=4") !=
        std::string::npos);
#endif

  const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                              shardScratch("run_hw_rt_cached_cpu"));
  REQUIRE(cpuRun.exitCode == 0);
  CHECK(cpuRun.out == expected);
}

TEST_CASE("optexe metal compute superblock scoping preserves parity on heavy multi-branch kernel") {
  const std::filesystem::path srcPath = shardScratch("metal_compute_superblock_heavy.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[return<f32>]
/mix_step([f32] a, [f32] b, [f32] c) {
  [f32] t0{ plus(multiply(a, b), c) }
  [f32] t1{ minus(multiply(t0, 0.75f32), multiply(a, 0.25f32)) }
  [f32] t2{ plus(multiply(t1, t1), multiply(b, c)) }
  [f32] t3{ minus(t2, multiply(t0, 0.5f32)) }
  [f32] t4{ plus(multiply(t3, 0.25f32), multiply(t1, 0.5f32)) }
  [f32] t5{ plus(multiply(t4, 0.5f32), multiply(t2, 0.125f32)) }
  [f32] t6{ minus(multiply(t5, 1.25f32), multiply(t3, 0.25f32)) }
  [f32] t7{ plus(multiply(t6, 0.5f32), t4) }
  return(t7)
}

[compute workgroup_size(64, 1, 1)]
/heavy_branch_kernel([Buffer<f32>] input, [Buffer<f32>] output, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  [f32 mut] acc{ /std/gpu/buffer_load(input, x) }
  [f32 mut] alt{ plus(acc, 1.5f32) }
  [i32 mut] i{0i32}
  while (i < 6i32) {
    [f32] fi{ convert<f32>(i) }
    if (i < 2i32) {
      [f32] s0{ /mix_step(acc, alt, fi) }
      [f32] s1{ /mix_step(s0, acc, 0.25f32) }
      [f32] s2{ /mix_step(s1, alt, 0.5f32) }
      acc = multiply(s2, 0.25f32)
      alt = plus(alt, 0.125f32)
    } else {
      if (i < 4i32) {
        [f32] p0{ /mix_step(alt, acc, 0.75f32) }
        [f32] p1{ /mix_step(p0, fi, 0.125f32) }
        acc = plus(acc, multiply(p1, 0.125f32))
        alt = minus(alt, 0.25f32)
      } else {
        [f32] q0{ /mix_step(acc, fi, alt) }
        [f32] q1{ /mix_step(q0, alt, 0.375f32) }
        acc = plus(multiply(acc, 0.5f32), multiply(q1, 0.25f32))
        alt = plus(alt, multiply(fi, 0.0625f32))
      }
    }
    i = plus(i, 1i32)
  }
  [i32 mut] j{0i32}
  while (j < 3i32) {
    [f32] fj{ convert<f32>(j) }
    [f32] r0{ /mix_step(acc, alt, fj) }
    acc = plus(multiply(acc, 0.5f32), multiply(r0, 0.125f32))
    j = plus(j, 1i32)
  }
  /std/gpu/buffer_store(output, x, plus(acc, alt))
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<f32> mut] vals{vector<f32>(0.25f32, 0.5f32, 0.75f32, 1.0f32)}
  [Buffer<f32>] in_buf{ /std/gpu/upload(vals) }
  [Buffer<f32>] out_buf{ /std/gpu/buffer<f32>(4i32) }
  /std/gpu/dispatch(/heavy_branch_kernel, 4i32, 1i32, 1i32, in_buf, out_buf, 4i32)
  [vector<f32>] res{ /std/gpu/readback_vector(out_buf) }
  print_line(convert<i32>(multiply(res[0i32], 1000.0f32)))
  print_line(convert<i32>(multiply(res[1i32], 1000.0f32)))
  print_line(convert<i32>(multiply(res[2i32], 1000.0f32)))
  print_line(convert<i32>(multiply(res[3i32], 1000.0f32)))
  return(0i32)
}
)";
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_sb_vm"));
  REQUIRE(vmRun.exitCode == 0);
  REQUIRE(!vmRun.out.empty());

  for (const int shards : {1, 2}) {
    const std::string tag = "s" + std::to_string(shards);
    const std::filesystem::path binPath = shardScratch("metal_sb_heavy_" + tag + ".bin");
    const std::string buildCmd =
        "PRIMESTRUCT_GPU_DEBUG=1 PRIMESTRUCT_OPTEXE_SHARDS=" + std::to_string(shards) +
        " ./primec --emit=optexe -O2 '" + srcPath.string() + "' --entry /main -o '" +
        binPath.string() + "'";
    const CliRunResult buildRes = runShellCommand(buildCmd, shardScratch("build_sb_" + tag));
    INFO("build err: " << buildRes.err);
    REQUIRE(buildRes.exitCode == 0);

    const CliRunResult gpuRun = runShellCommand(
        "PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'", shardScratch("run_sb_gpu_" + tag));
    INFO("gpu err: " << gpuRun.err);
    REQUIRE(gpuRun.exitCode == 0);
    CHECK(gpuRun.out == vmRun.out);
#if defined(__APPLE__)
    CHECK(gpuRun.err.find("metal_dispatches=1 cpu_fallbacks=0") != std::string::npos);
#endif

    const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                                shardScratch("run_sb_cpu_" + tag));
    REQUIRE(cpuRun.exitCode == 0);
    CHECK(cpuRun.out == vmRun.out);
  }
}

TEST_CASE("optexe metal compute structures 1-sided ifs, diamonds, early return, and loop bodies") {
  const std::filesystem::path srcPath = shardScratch("metal_compute_structured_cf.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[return<f32>]
/range_sqrt_like([f32] x) {
  [f32 mut] v{x}
  [f32 mut] scale{1.0f32}
  // 8 consecutive 1-sided if triangles (mirrors gwf_sqrt range scaling).
  if (v > 64.0f32) { v = multiply(v, 0.25f32) scale = multiply(scale, 2.0f32) }
  if (v > 32.0f32) { v = multiply(v, 0.25f32) scale = multiply(scale, 2.0f32) }
  if (v > 16.0f32) { v = multiply(v, 0.25f32) scale = multiply(scale, 2.0f32) }
  if (v > 8.0f32)  { v = multiply(v, 0.25f32) scale = multiply(scale, 2.0f32) }
  if (v > 4.0f32)  { v = multiply(v, 0.25f32) scale = multiply(scale, 2.0f32) }
  if (v < 0.0625f32) { v = multiply(v, 4.0f32) scale = multiply(scale, 0.5f32) }
  if (v < 0.125f32)  { v = multiply(v, 4.0f32) scale = multiply(scale, 0.5f32) }
  if (v < 0.25f32)   { v = multiply(v, 4.0f32) scale = multiply(scale, 0.5f32) }
  [f32 mut] g{multiply(0.5f32, plus(v, 1.0f32))}
  g = multiply(0.5f32, plus(g, divide(v, g)))
  g = multiply(0.5f32, plus(g, divide(v, g)))
  return(multiply(g, scale))
}

[compute workgroup_size(64, 1, 1)]
/structured_cf_kernel([Buffer<f32>] input, [Buffer<f32>] output, [i32] count) {
  [i32] x{ /std/gpu/global_id_x() }
  if (x >= count) {
    return()
  }
  [f32 mut] acc{ /std/gpu/buffer_load(input, x) }
  [f32 mut] bonus{0.0f32}
  if (acc < 0.0f32) {
    acc = negate(acc)
    bonus = 1.0f32
  } else {
    if (acc > 20.0f32) {
      acc = multiply(acc, 0.5f32)
      bonus = 2.0f32
    } else {
      acc = plus(acc, 0.5f32)
      bonus = 0.5f32
    }
  }
  [i32 mut] i{0i32}
  while (i < 4i32) {
    [f32] fi{ convert<f32>(i) }
    if (i < 2i32) {
      acc = plus(acc, /range_sqrt_like(plus(acc, fi)))
    } else {
      acc = plus(acc, multiply(/range_sqrt_like(plus(acc, bonus)), 0.5f32))
    }
    i = plus(i, 1i32)
  }
  /std/gpu/buffer_store(output, x, plus(acc, bonus))
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<f32> mut] vals{vector<f32>(0.05f32, -3.5f32, 9.0f32, 40.0f32, 0.2f32, 100.0f32)}
  [Buffer<f32>] in_buf{ /std/gpu/upload(vals) }
  [Buffer<f32>] out_buf{ /std/gpu/buffer<f32>(6i32) }
  /std/gpu/dispatch(/structured_cf_kernel, 6i32, 1i32, 1i32, in_buf, out_buf, 6i32)
  [vector<f32>] res{ /std/gpu/readback_vector(out_buf) }
  for ([i32 mut] i{0i32}; i < 6i32; ++i) {
    print_line(convert<i32>(multiply(res[i], 100.0f32)))
  }
  return(0i32)
}
)";
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_scf_vm"));
  INFO("vm err: " << vmRun.err);
  REQUIRE(vmRun.exitCode == 0);
  REQUIRE(!vmRun.out.empty());

  for (const int shards : {1, 2}) {
    const std::string tag = "s" + std::to_string(shards);
    const std::filesystem::path binPath = shardScratch("metal_scf_" + tag + ".bin");
    const std::string buildCmd =
        "PRIMESTRUCT_GPU_DEBUG=1 PRIMESTRUCT_OPTEXE_SHARDS=" + std::to_string(shards) +
        " ./primec --emit=optexe -O2 '" + srcPath.string() + "' --entry /main -o '" +
        binPath.string() + "'";
    const CliRunResult buildRes = runShellCommand(buildCmd, shardScratch("build_scf_" + tag));
    INFO("build err: " << buildRes.err);
    REQUIRE(buildRes.exitCode == 0);
#if defined(__APPLE__)
    CHECK(buildRes.err.find("fn_locals=") != std::string::npos);
    CHECK(buildRes.err.find("fn_bp=") != std::string::npos);
#endif

    const CliRunResult gpuRun = runShellCommand(
        "PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'", shardScratch("run_scf_gpu_" + tag));
    INFO("gpu err: " << gpuRun.err);
    REQUIRE(gpuRun.exitCode == 0);
    CHECK(gpuRun.out == vmRun.out);
#if defined(__APPLE__)
    CHECK(gpuRun.err.find("metal_dispatches=1 cpu_fallbacks=0") != std::string::npos);
#endif

    const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                                shardScratch("run_scf_cpu_" + tag));
    REQUIRE(cpuRun.exitCode == 0);
    CHECK(cpuRun.out == vmRun.out);
  }
}

TEST_CASE("optexe metal hw math intrinsics emit metal::* and match cpu fallback and vm") {
  const std::filesystem::path srcPath = shardScratch("metal_hw_math.prime");
  {
    std::ofstream out(srcPath, std::ios::binary);
    out << R"(import /std/collections/*

[effects(none) return<f32>]
/shared_hw_math([f32] x, [f32] y) {
  [f32] a{ plus(/std/gpu/sqrt(x), /std/gpu/rsqrt(x)) }
  [f32] b{ plus(/std/gpu/sin(y), /std/gpu/cos(y)) }
  [f32] c{ plus(/std/gpu/tan(0.25f32), /std/gpu/asin(0.5f32)) }
  [f32] d{ plus(/std/gpu/acos(0.5f32), /std/gpu/atan(1.0f32)) }
  [f32] e{ plus(/std/gpu/exp(0.5f32), /std/gpu/exp2(2.0f32)) }
  [f32] f{ plus(/std/gpu/log(2.0f32), /std/gpu/log2(8.0f32)) }
  [f32] g{ plus(/std/gpu/pow(2.0f32, 3.0f32), /std/gpu/atan2(1.0f32, 1.0f32)) }
  [f32] h{ plus(/std/gpu/floor(1.9f32), /std/gpu/ceil(1.1f32)) }
  [f32] i{ plus(/std/gpu/round(1.5f32), /std/gpu/round(-1.5f32)) }
  [f32] j{ plus(/std/gpu/trunc(-2.7f32), /std/gpu/fract(2.75f32)) }
  [f32] k{ plus(/std/gpu/abs(-3.0f32), /std/gpu/min(2.0f32, 5.0f32)) }
  [f32] l{ plus(/std/gpu/max(2.0f32, 5.0f32), /std/gpu/clamp(9.0f32, 0.0f32, 4.0f32)) }
  [f32] m{ /std/gpu/fma(2.0f32, 3.0f32, 1.5f32) }
  return(plus(plus(plus(a, b), plus(c, d)),
              plus(plus(plus(e, f), plus(g, h)),
                   plus(plus(i, j), plus(plus(k, l), m)))))
}

[compute workgroup_size(32, 1, 1)]
/hw_math_kernel([Buffer<f32>] inX, [Buffer<f32>] inY, [Buffer<f32>] outBuf, [i32] count) {
  [i32] gid{ /std/gpu/global_id_x() }
  if (gid >= count) {
    return()
  }
  [f32] x{ /std/gpu/buffer_load(inX, gid) }
  [f32] y{ /std/gpu/buffer_load(inY, gid) }
  [f32] r{ plus(/shared_hw_math(x, y), /std/gpu/sqrt(x)) }
  /std/gpu/buffer_store(outBuf, gid, r)
}

[effects(gpu_dispatch, heap_alloc, io_out) return<int>]
main() {
  [vector<f32>] xs{ vector<f32>(4.0f32, 9.0f32, 16.0f32) }
  [vector<f32>] ys{ vector<f32>(0.5f32, 1.0f32, 1.5f32) }
  [Buffer<f32>] bx{ /std/gpu/upload(xs) }
  [Buffer<f32>] by{ /std/gpu/upload(ys) }
  [Buffer<f32>] bo{ /std/gpu/buffer<f32>(3i32) }
  /std/gpu/dispatch(/hw_math_kernel, 3i32, 1i32, 1i32, bx, by, bo, 3i32)
  [vector<f32>] res{ /std/gpu/readback_vector(bo) }
  for ([i32 mut] i{0i32}; i < 3i32; ++i) {
    [f32] host{ plus(/shared_hw_math(xs[i], ys[i]), /std/gpu/sqrt(xs[i])) }
    print_line(convert<i32>(multiply(res[i], 1000.0f32)))
    print_line(convert<i32>(multiply(host, 1000.0f32)))
  }
  return(0i32)
}
)";
  }

  const CliRunResult vmRun = runShellCommand(
      "./primec --emit=vm '" + srcPath.string() + "' --entry /main", shardScratch("run_hwm_vm"));
  INFO("vm err: " << vmRun.err);
  REQUIRE(vmRun.exitCode == 0);
  CHECK(vmRun.out == "49845\n49845\n51703\n51703\n53307\n53307\n");

#if defined(__APPLE__)
  const std::filesystem::path cppPath = shardScratch("metal_hw_math.cpp");
  const CliRunResult cppRes = runShellCommand("./primec --emit=optcpp -O2 '" + srcPath.string() +
                                                  "' --entry /main -o '" + cppPath.string() + "'",
                                              shardScratch("emit_hwm_cpp"));
  INFO("optcpp err: " << cppRes.err);
  REQUIRE(cppRes.exitCode == 0);
  std::ifstream cppIn(cppPath);
  const std::string cppText((std::istreambuf_iterator<char>(cppIn)),
                            std::istreambuf_iterator<char>());
  const char *expectedMsl[] = {
      "metal::sqrt(",  "metal::rsqrt(", "metal::sin(",   "metal::cos(",  "metal::tan(",
      "metal::asin(",  "metal::acos(",  "metal::atan(",  "metal::exp(",  "metal::exp2(",
      "metal::log(",   "metal::log2(",  "metal::floor(", "metal::ceil(", "metal::round(",
      "metal::trunc(", "metal::fract(", "metal::abs(",   "metal::pow(",  "metal::atan2(",
      "metal::min(",   "metal::max(",   "metal::clamp(", "metal::fma(",
  };
  for (const char *sym : expectedMsl) {
    INFO("missing MSL intrinsic: " << sym);
    CHECK(cppText.find(sym) != std::string::npos);
  }
#endif

  const std::filesystem::path binPath = shardScratch("metal_hw_math.bin");
  const CliRunResult buildRes = runShellCommand("./primec --emit=optexe -O2 '" + srcPath.string() +
                                                    "' --entry /main -o '" + binPath.string() + "'",
                                                shardScratch("build_hwm"));
  INFO("build err: " << buildRes.err);
  REQUIRE(buildRes.exitCode == 0);

  const CliRunResult gpuRun = runShellCommand("PRIMESTRUCT_GPU_STATS=1 '" + binPath.string() + "'",
                                              shardScratch("run_hwm_gpu"));
  INFO("gpu err: " << gpuRun.err);
  REQUIRE(gpuRun.exitCode == 0);
  CHECK(gpuRun.out == vmRun.out);
#if defined(__APPLE__)
  CHECK(gpuRun.err.find("metal_dispatches=1 cpu_fallbacks=0") != std::string::npos);
#endif

  const CliRunResult cpuRun = runShellCommand("PRIMESTRUCT_GPU=cpu '" + binPath.string() + "'",
                                              shardScratch("run_hwm_cpu"));
  REQUIRE(cpuRun.exitCode == 0);
  CHECK(cpuRun.out == vmRun.out);
}

TEST_SUITE_END();
