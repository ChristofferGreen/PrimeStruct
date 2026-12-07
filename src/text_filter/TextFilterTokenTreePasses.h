#pragma once

#include <string>
#include <vector>

#include "primec/frontend/TokenTree.h"
#include "primec/support/TextFilterPipeline.h"

namespace primec::text_filter_detail {

bool hasUnterminatedBlockComment(const std::vector<TokenTreeNode> &nodes);
bool isImportDirectiveAt(const std::vector<TokenTreeNode> &nodes, std::size_t index);
std::size_t findImportDirectiveEnd(const std::vector<TokenTreeNode> &nodes, std::size_t index);
std::size_t skipCommentNodes(const std::vector<TokenTreeNode> &nodes, std::size_t index);

bool applyCollectionsNodes(std::vector<TokenTreeNode> &nodes, std::string &error);

bool applyImplicitLiteralsNodes(std::vector<TokenTreeNode> &nodes,
                                bool enableImplicitUtf8,
                                bool enableImplicitI32,
                                std::string &error);

bool applyUnaryOperatorsNodes(std::vector<TokenTreeNode> &nodes,
                              std::string &error);

bool applyOperatorsNodes(std::vector<TokenTreeNode> &nodes,
                         std::string &error,
                         bool allowTopLevelUnclosed = true);

bool applyAppendOperatorsNodes(std::vector<TokenTreeNode> &nodes,
                               std::string &error);

// Applies `filters` per envelope; consumes `input` (its groups are left without children).
bool applyPerEnvelopeNodes(std::vector<TokenTreeNode> &input,
                           std::vector<TokenTreeNode> &output,
                           std::string &error,
                           const std::vector<std::string> &filters,
                           const std::vector<TextTransformRule> &rules,
                           bool suppressLeadingOverride,
                           const std::string &baseNamespacePrefix,
                           const std::string &baseDefinitionPrefix,
                           const std::vector<std::string> &baseFilters);

} // namespace primec::text_filter_detail
