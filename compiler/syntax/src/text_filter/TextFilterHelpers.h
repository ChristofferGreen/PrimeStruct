#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "primec/frontend/TokenTree.h"
#include "primec/support/TextFilterPipeline.h"

namespace primec::text_filter {

bool tokensAdjacent(const Token &left, const Token &right);
bool looksLikeTemplateList(const std::vector<TokenTreeNode> &nodes,
                           std::size_t index,
                           std::size_t *closeIndexOut = nullptr);
bool looksLikeTemplateListClose(const std::vector<TokenTreeNode> &nodes, std::size_t closeIndex);
std::vector<TokenTreeNode> stripOuterParenGroup(std::vector<TokenTreeNode> nodes);
// `afterNext` is the token after `nextToken`: a number followed by `..` (a range bound) is still a whole number.
bool maybeAppendI32(Token &token,
                    const Token *nextToken = nullptr,
                    const Token *afterNext = nullptr);
bool maybeAppendUtf8(Token &token);
std::string maybeAppendI32(const std::string &token);
std::string maybeAppendUtf8(const std::string &token);

} // namespace primec::text_filter
