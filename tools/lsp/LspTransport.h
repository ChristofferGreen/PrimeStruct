#pragma once

#include <istream>
#include <ostream>
#include <string>
#include <string_view>

namespace primec::lsp {

bool readLspMessage(std::istream &in, std::string &payload, std::string &error, bool &eof);
void writeLspMessage(std::ostream &out, const std::string &payload);
std::string frameLspMessage(std::string_view payload);

std::string fileUriToPath(std::string_view uri);
std::string pathToFileUri(std::string_view path);

} // namespace primec::lsp
