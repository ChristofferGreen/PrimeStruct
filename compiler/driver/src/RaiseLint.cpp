#include "primec/pipeline/RaiseLint.h"

#include "RaiseLintRules.h"
#include "primec/frontend/SourceOverrides.h"

#include <algorithm>
#include <tuple>

namespace primec {
namespace {

struct Proposal {
  size_t file = 0;
  const RaiseRule *rule = nullptr;
  RaiseCandidate candidate;
};

// The rewrites the rule proposes in each lintable file, in file and position order, without two that overlap.
std::vector<Proposal> collectProposals(const RaiseRule &rule,
                                       const std::vector<RaiseLintFile> &files,
                                       const std::vector<bool> &lintable,
                                       const std::vector<RaiseScan> &scans) {
  std::vector<Proposal> proposals;
  for (size_t fileIndex = 0; fileIndex < files.size(); ++fileIndex) {
    if (!lintable[fileIndex]) {
      continue;
    }
    std::vector<RaiseCandidate> candidates = rule.scan(scans[fileIndex]);
    std::sort(
        candidates.begin(), candidates.end(), [](const RaiseCandidate &a, const RaiseCandidate &b) {
          return std::tie(a.begin, a.end) < std::tie(b.begin, b.end);
        });
    size_t lastEnd = 0;
    for (RaiseCandidate &candidate : candidates) {
      if (candidate.begin < lastEnd) {
        continue;
      }
      lastEnd = candidate.end;
      proposals.push_back(Proposal{fileIndex, &rule, std::move(candidate)});
    }
  }
  return proposals;
}

// The texts of the files with the rewrites of proposals [first, last) applied.
std::map<std::string, std::string> applyProposals(const std::vector<RaiseLintFile> &files,
                                                  const std::vector<Proposal> &proposals,
                                                  size_t first,
                                                  size_t last) {
  std::map<std::string, std::string> overrides;
  // Back to front, so an earlier rewrite does not move the range of a later one.
  for (size_t i = last; i > first; --i) {
    const Proposal &proposal = proposals[i - 1];
    const RaiseLintFile &file = files[proposal.file];
    const std::string key = sourceOverrideKey(file.path);
    auto found = overrides.find(key);
    if (found == overrides.end()) {
      found = overrides.emplace(key, file.text).first;
    }
    found->second.replace(proposal.candidate.begin,
                          proposal.candidate.end - proposal.candidate.begin,
                          proposal.candidate.replacement);
  }
  return overrides;
}

// Marks the proposals [first, last) whose rewrite keeps the canonical form. All of them are tried at once; when that
// changes the program, the range is halved until the culprits stand alone, so a clean program costs one compile.
void verifyRange(const std::vector<RaiseLintFile> &files,
                 const std::vector<Proposal> &proposals,
                 size_t first,
                 size_t last,
                 const std::string &baseDigest,
                 RaiseComparison comparison,
                 const RaiseCanonicalizer &canonicalize,
                 int &compiles,
                 std::vector<bool> &accepted) {
  if (first >= last) {
    return;
  }
  std::string digest;
  ++compiles;
  if (canonicalize(applyProposals(files, proposals, first, last), comparison, digest) &&
      digest == baseDigest) {
    for (size_t i = first; i < last; ++i) {
      accepted[i] = true;
    }
    return;
  }
  if (last - first == 1) {
    return;
  }
  const size_t middle = first + (last - first) / 2;
  verifyRange(
      files, proposals, first, middle, baseDigest, comparison, canonicalize, compiles, accepted);
  verifyRange(
      files, proposals, middle, last, baseDigest, comparison, canonicalize, compiles, accepted);
}

RaiseFinding makeFinding(const RaiseLintFile &file, const Proposal &proposal) {
  RaiseFinding finding;
  finding.code = proposal.rule->code;
  finding.rule = proposal.rule->name;
  finding.message = proposal.candidate.message;
  finding.file = file.path;
  raiseLintPosition(file.text, proposal.candidate.begin, finding.line, finding.column);
  raiseLintPosition(file.text, proposal.candidate.end, finding.endLine, finding.endColumn);
  finding.original =
      file.text.substr(proposal.candidate.begin, proposal.candidate.end - proposal.candidate.begin);
  finding.replacement = proposal.candidate.replacement;
  return finding;
}

} // namespace

RaiseLintResult runRaiseLint(const std::vector<RaiseLintFile> &files,
                             const RaiseCanonicalizer &canonicalize,
                             const std::unordered_set<std::string> *candidateMethodNames) {
  RaiseLintResult result;
  // The digest of the program as written in each canonical form, made when the first rule that needs it has a proposal.
  std::map<RaiseComparison, std::string> baseDigests;
  const auto baseDigestFor = [&](RaiseComparison comparison, std::string &digest) {
    const auto found = baseDigests.find(comparison);
    if (found != baseDigests.end()) {
      digest = found->second;
      return true;
    }
    ++result.compiles;
    if (!canonicalize({}, comparison, digest)) {
      return false;
    }
    baseDigests.emplace(comparison, digest);
    return true;
  };
  std::string baseDigest;
  if (!baseDigestFor(RaiseComparison::Canonical, baseDigest)) {
    result.error = "the program does not compile";
    return result;
  }
  std::vector<RaiseScan> scans(files.size());
  std::vector<bool> lintable(files.size(), false);
  for (size_t i = 0; i < files.size(); ++i) {
    lintable[i] = !isRaiseLintExempt(files[i].path) && RaiseScan::make(files[i].text, scans[i]);
  }
  for (const RaiseRule &rule : raiseRules()) {
    std::vector<Proposal> proposals = collectProposals(rule, files, lintable, scans);
    if (candidateMethodNames != nullptr && std::string(rule.code) == "PSL0008") {
      std::vector<Proposal> filtered;
      filtered.reserve(proposals.size());
      for (Proposal &proposal : proposals) {
        const std::string &text = files[proposal.file].text;
        const size_t openParen = text.find('(', proposal.candidate.begin);
        if (openParen != std::string::npos && openParen < proposal.candidate.end) {
          const std::string name =
              text.substr(proposal.candidate.begin, openParen - proposal.candidate.begin);
          if (candidateMethodNames->count(name) != 0) {
            filtered.push_back(std::move(proposal));
          }
        }
      }
      proposals = std::move(filtered);
    }
    std::vector<bool> accepted(proposals.size(), false);
    std::string ruleDigest;
    if (!proposals.empty() && baseDigestFor(rule.comparison, ruleDigest)) {
      verifyRange(files,
                  proposals,
                  0,
                  proposals.size(),
                  ruleDigest,
                  rule.comparison,
                  canonicalize,
                  result.compiles,
                  accepted);
    }
    for (size_t i = 0; i < proposals.size(); ++i) {
      if (accepted[i]) {
        result.findings.push_back(makeFinding(files[proposals[i].file], proposals[i]));
      }
    }
  }
  std::sort(result.findings.begin(),
            result.findings.end(),
            [](const RaiseFinding &a, const RaiseFinding &b) {
              return std::tie(a.file, a.line, a.column, a.code) <
                     std::tie(b.file, b.line, b.column, b.code);
            });
  return result;
}

} // namespace primec
