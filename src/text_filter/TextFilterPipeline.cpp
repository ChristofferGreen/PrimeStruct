#include "primec/support/TextFilterPipeline.h"

#include "TextFilterHelpers.h"
#include "TextFilterPipelineInternal.h"

#include <algorithm>
#include <utility>

namespace primec {

namespace {

// Removes every `text_filter::ImplicitSuffixMarker` from `result`, in step with its origins; `implicitLiteralEnds`, when set,
// receives the offset in the cleaned text where each marker stood.
void stripImplicitMarkers(Text &result, std::vector<std::uint32_t> *implicitLiteralEnds) {
  const std::string &raw = result;
  if (raw.find(text_filter::ImplicitSuffixMarker) == std::string::npos) {
    return;
  }
  if (!result.tracking()) {
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (char c : raw) {
      if (c != text_filter::ImplicitSuffixMarker) {
        cleaned.push_back(c);
      } else if (implicitLiteralEnds != nullptr) {
        implicitLiteralEnds->push_back(static_cast<std::uint32_t>(cleaned.size()));
      }
    }
    result = Text(std::move(cleaned));
    return;
  }
  Text cleaned;
  cleaned.reserve(result.size());
  for (size_t i = 0; i < result.size(); ++i) {
    if (raw[i] == text_filter::ImplicitSuffixMarker) {
      if (implicitLiteralEnds != nullptr) {
        implicitLiteralEnds->push_back(static_cast<std::uint32_t>(cleaned.size()));
      }
      continue;
    }
    cleaned.pushCopy(result, i);
  }
  result.swap(cleaned);
}

// Filters `input`; `origins`, when set, receives the source offset of every output byte, and `implicitLiteralEnds`
// where the implicit `i32` suffixes ended.
bool applyTracked(const std::string &input,
                  std::string &output,
                  std::vector<std::uint32_t> *origins,
                  std::vector<std::uint32_t> *implicitLiteralEnds,
                  std::string &error,
                  const TextFilterOptions &options) {
  error.clear();
  if (implicitLiteralEnds != nullptr) {
    implicitLiteralEnds->clear();
  }
  if (options.hasFilter("implicit-i32") &&
      input.find(text_filter::ImplicitSuffixMarker) != std::string::npos) {
    error = "source contains the reserved control character 0x01";
    output = input;
    return false;
  }
  Text result;
  if (options.enabledFilters.empty() && options.rules.empty() && !options.allowEnvelopeTransforms) {
    result = Text::fromSource(input, origins != nullptr);
  } else {
    const Text source = Text::fromSource(input, origins != nullptr);
    if (!applyPerEnvelope(source,
                          result,
                          error,
                          options.enabledFilters,
                          options.rules,
                          false,
                          "",
                          "",
                          options.enabledFilters)) {
      output = input;
      return false;
    }
  }
  if (options.hasFilter("implicit-i32")) {
    stripImplicitMarkers(result, implicitLiteralEnds);
  }
  if (origins != nullptr) {
    origins->resize(result.size());
    for (size_t i = 0; i < result.size(); ++i) {
      (*origins)[i] = result.originAt(i);
    }
  }
  output = std::move(static_cast<std::string &>(result));
  return true;
}

} // namespace

bool TextFilterPipeline::apply(const std::string &input,
                               std::string &output,
                               std::string &error,
                               const TextFilterOptions &options) const {
  return applyTracked(input, output, nullptr, nullptr, error, options);
}

bool TextFilterPipeline::applyWithOrigins(const std::string &input,
                                          std::string &output,
                                          std::vector<std::uint32_t> &origins,
                                          std::string &error,
                                          const TextFilterOptions &options) const {
  return applyTracked(input, output, &origins, nullptr, error, options);
}

bool TextFilterPipeline::applyWithImplicitLiterals(const std::string &input,
                                                   std::string &output,
                                                   std::vector<std::uint32_t> &implicitLiteralEnds,
                                                   std::string &error,
                                                   const TextFilterOptions &options) const {
  return applyTracked(input, output, nullptr, &implicitLiteralEnds, error, options);
}

} // namespace primec
