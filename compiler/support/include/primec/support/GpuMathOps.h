#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace primec {

enum class GpuMathOp : uint32_t {
  Sqrt = 0,
  Rsqrt,
  Sin,
  Cos,
  Tan,
  Asin,
  Acos,
  Atan,
  Exp,
  Exp2,
  Log,
  Log2,
  Floor,
  Ceil,
  Round,
  Trunc,
  Fract,
  Abs,
  Pow,
  Atan2,
  Min,
  Max,
  Clamp,
  Fma,
  Count,
};

struct GpuMathOpInfo {
  GpuMathOp op;
  std::string_view name;
  std::string_view stdPath;
  std::string_view irName;
  std::string_view mslName;
  uint8_t arity;
};

inline constexpr std::array<GpuMathOpInfo, static_cast<size_t>(GpuMathOp::Count)> kGpuMathOps = {{
    {GpuMathOp::Sqrt, "sqrt", "/std/gpu/sqrt", "/__ps_gpu_math_sqrt", "metal::sqrt", 1},
    {GpuMathOp::Rsqrt, "rsqrt", "/std/gpu/rsqrt", "/__ps_gpu_math_rsqrt", "metal::rsqrt", 1},
    {GpuMathOp::Sin, "sin", "/std/gpu/sin", "/__ps_gpu_math_sin", "metal::sin", 1},
    {GpuMathOp::Cos, "cos", "/std/gpu/cos", "/__ps_gpu_math_cos", "metal::cos", 1},
    {GpuMathOp::Tan, "tan", "/std/gpu/tan", "/__ps_gpu_math_tan", "metal::tan", 1},
    {GpuMathOp::Asin, "asin", "/std/gpu/asin", "/__ps_gpu_math_asin", "metal::asin", 1},
    {GpuMathOp::Acos, "acos", "/std/gpu/acos", "/__ps_gpu_math_acos", "metal::acos", 1},
    {GpuMathOp::Atan, "atan", "/std/gpu/atan", "/__ps_gpu_math_atan", "metal::atan", 1},
    {GpuMathOp::Exp, "exp", "/std/gpu/exp", "/__ps_gpu_math_exp", "metal::exp", 1},
    {GpuMathOp::Exp2, "exp2", "/std/gpu/exp2", "/__ps_gpu_math_exp2", "metal::exp2", 1},
    {GpuMathOp::Log, "log", "/std/gpu/log", "/__ps_gpu_math_log", "metal::log", 1},
    {GpuMathOp::Log2, "log2", "/std/gpu/log2", "/__ps_gpu_math_log2", "metal::log2", 1},
    {GpuMathOp::Floor, "floor", "/std/gpu/floor", "/__ps_gpu_math_floor", "metal::floor", 1},
    {GpuMathOp::Ceil, "ceil", "/std/gpu/ceil", "/__ps_gpu_math_ceil", "metal::ceil", 1},
    {GpuMathOp::Round, "round", "/std/gpu/round", "/__ps_gpu_math_round", "metal::round", 1},
    {GpuMathOp::Trunc, "trunc", "/std/gpu/trunc", "/__ps_gpu_math_trunc", "metal::trunc", 1},
    {GpuMathOp::Fract, "fract", "/std/gpu/fract", "/__ps_gpu_math_fract", "metal::fract", 1},
    {GpuMathOp::Abs, "abs", "/std/gpu/abs", "/__ps_gpu_math_abs", "metal::abs", 1},
    {GpuMathOp::Pow, "pow", "/std/gpu/pow", "/__ps_gpu_math_pow", "metal::pow", 2},
    {GpuMathOp::Atan2, "atan2", "/std/gpu/atan2", "/__ps_gpu_math_atan2", "metal::atan2", 2},
    {GpuMathOp::Min, "min", "/std/gpu/min", "/__ps_gpu_math_min", "metal::min", 2},
    {GpuMathOp::Max, "max", "/std/gpu/max", "/__ps_gpu_math_max", "metal::max", 2},
    {GpuMathOp::Clamp, "clamp", "/std/gpu/clamp", "/__ps_gpu_math_clamp", "metal::clamp", 3},
    {GpuMathOp::Fma, "fma", "/std/gpu/fma", "/__ps_gpu_math_fma", "metal::fma", 3},
}};

inline constexpr const GpuMathOpInfo &gpuMathOpInfo(GpuMathOp op) {
  return kGpuMathOps[static_cast<size_t>(op)];
}

inline constexpr std::optional<GpuMathOpInfo> lookupGpuMathOpByName(std::string_view name) {
  for (const GpuMathOpInfo &info : kGpuMathOps) {
    if (info.name == name) {
      return info;
    }
  }
  return std::nullopt;
}

inline constexpr std::optional<GpuMathOpInfo> lookupGpuMathOpByIrName(std::string_view irName) {
  if (irName.rfind("/__ps_gpu_math_", 0) != 0) {
    return std::nullopt;
  }
  for (const GpuMathOpInfo &info : kGpuMathOps) {
    if (info.irName == irName) {
      return info;
    }
  }
  return std::nullopt;
}

inline constexpr bool isGpuMathIrName(std::string_view irName) {
  return lookupGpuMathOpByIrName(irName).has_value();
}

inline constexpr bool isSynthesizedGpuHelperName(std::string_view name) {
  return name.rfind("/__ps_gpu_", 0) == 0;
}

// Matches a `/std/gpu/<op>` or `std/gpu/<op>` call spelling (or `<op>` with `/std/gpu` namespace).
inline constexpr std::optional<GpuMathOpInfo>
matchGpuMathCallName(std::string_view name, std::string_view namespacePrefix = {}) {
  std::string_view normalized = name;
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.remove_prefix(1);
  }
  if (normalized.rfind("std/gpu/", 0) == 0) {
    normalized.remove_prefix(8);
    if (normalized.find('/') != std::string_view::npos) {
      return std::nullopt;
    }
    return lookupGpuMathOpByName(normalized);
  }
  if (normalized.find('/') == std::string_view::npos && !namespacePrefix.empty()) {
    std::string_view ns = namespacePrefix;
    if (!ns.empty() && ns.front() == '/') {
      ns.remove_prefix(1);
    }
    if (!ns.empty() && ns.back() == '/') {
      ns.remove_suffix(1);
    }
    if (ns == "std/gpu") {
      return lookupGpuMathOpByName(normalized);
    }
  }
  return std::nullopt;
}

} // namespace primec
