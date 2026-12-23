#pragma once

#include <string>
#include <vector>

namespace primec {

// Parses `--default-effects`: comma-separated effect names, plus `default` and `none`.
std::vector<std::string> parseDefaultEffects(const std::string &text);

// Parses `--allow-effects`: comma-separated known effect names; an empty list or `none` allows nothing.
bool parseAllowEffects(const std::string &text, std::vector<std::string> &out, std::string &error);

// Parses `--allow-import`: comma-separated slash paths, each optionally ending in `/*`; an empty list or `none`
// allows no stdlib import.
bool parseAllowImport(const std::string &text, std::vector<std::string> &out, std::string &error);

} // namespace primec
