#include "primec/pipeline/RaiseLint.h"

#include "RaiseLintRules.h"
#include "primec/frontend/SourceOverrides.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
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

struct ProbeKey {
  RaiseComparison comparison = RaiseComparison::Canonical;
  std::map<std::string, std::string> overrides;

  bool operator<(const ProbeKey &other) const {
    return std::tie(comparison, overrides) < std::tie(other.comparison, other.overrides);
  }
};

class ProbeCache {
public:
  ProbeCache(const RaiseCanonicalizer &canonicalize, std::atomic<int> &compiles)
      : canonicalize_(canonicalize), compiles_(compiles) {
  }

  bool evaluate(const std::map<std::string, std::string> &overrides,
                RaiseComparison comparison,
                std::string &digest) {
    ProbeKey key{comparison, overrides};
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = entries_.find(key);
      if (found != entries_.end()) {
        if (!found->second.has_value()) {
          return false;
        }
        digest = *found->second;
        return true;
      }
    }
    compiles_.fetch_add(1, std::memory_order_relaxed);
    std::string computed;
    const bool ok = canonicalize_(key.overrides, comparison, computed);
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.emplace(std::move(key),
                     ok ? std::optional<std::string>(computed) : std::optional<std::string>());
    if (ok) {
      digest = std::move(computed);
    }
    return ok;
  }

private:
  const RaiseCanonicalizer &canonicalize_;
  std::atomic<int> &compiles_;
  std::mutex mutex_;
  std::map<ProbeKey, std::optional<std::string>> entries_;
};

struct VerifyTask {
  size_t ruleIndex = 0;
  size_t first = 0;
  size_t last = 0;
};

struct RuleVerificationState {
  std::vector<Proposal> proposals;
  std::vector<uint8_t> accepted;
  std::string ruleDigest;
  RaiseComparison comparison = RaiseComparison::Canonical;
};

// Marks the proposals [first, last) whose rewrite keeps the canonical form. All of them are tried at once; when that
// changes the program, the range is halved until the culprits stand alone, so a clean program costs one compile.
void verifyRangeSequential(const std::vector<RaiseLintFile> &files,
                           RuleVerificationState &state,
                           size_t first,
                           size_t last,
                           ProbeCache &probeCache) {
  if (first >= last) {
    return;
  }
  std::string digest;
  if (probeCache.evaluate(
          applyProposals(files, state.proposals, first, last), state.comparison, digest) &&
      digest == state.ruleDigest) {
    for (size_t i = first; i < last; ++i) {
      state.accepted[i] = 1;
    }
    return;
  }
  if (last - first == 1) {
    return;
  }
  const size_t middle = first + (last - first) / 2;
  verifyRangeSequential(files, state, first, middle, probeCache);
  verifyRangeSequential(files, state, middle, last, probeCache);
}

void verifyRulesParallel(const std::vector<RaiseLintFile> &files,
                         std::vector<RuleVerificationState> &ruleStates,
                         ProbeCache &probeCache,
                         unsigned maxWorkers) {
  std::mutex queueMutex;
  std::condition_variable queueCv;
  std::deque<VerifyTask> queue;
  size_t activeTasks = 0;
  bool done = false;

  const size_t workerCount = std::max<size_t>(1, std::min<size_t>(maxWorkers, 16));
  for (size_t ruleIndex = 0; ruleIndex < ruleStates.size(); ++ruleIndex) {
    const size_t count = ruleStates[ruleIndex].proposals.size();
    if (count == 0 || ruleStates[ruleIndex].ruleDigest.empty()) {
      continue;
    }
    // Pre-split large rules into per-worker chunks so all workers start busy immediately.
    if (count >= workerCount * 4 && workerCount > 1) {
      size_t begin = 0;
      for (size_t w = 0; w < workerCount; ++w) {
        const size_t end = (w + 1 == workerCount) ? count : (count * (w + 1)) / workerCount;
        if (end > begin) {
          queue.push_back(VerifyTask{ruleIndex, begin, end});
          begin = end;
        }
      }
    } else {
      queue.push_back(VerifyTask{ruleIndex, 0, count});
    }
  }
  if (queue.empty()) {
    return;
  }
  auto worker = [&]() {
    while (true) {
      VerifyTask task;
      {
        std::unique_lock<std::mutex> lock(queueMutex);
        queueCv.wait(lock, [&]() { return done || !queue.empty(); });
        if (done && queue.empty()) {
          return;
        }
        task = queue.front();
        queue.pop_front();
        ++activeTasks;
      }

      RuleVerificationState &state = ruleStates[task.ruleIndex];
      std::string digest;
      const bool matched =
          probeCache.evaluate(applyProposals(files, state.proposals, task.first, task.last),
                              state.comparison,
                              digest) &&
          digest == state.ruleDigest;
      if (matched) {
        for (size_t i = task.first; i < task.last; ++i) {
          state.accepted[i] = 1;
        }
      }

      {
        std::lock_guard<std::mutex> lock(queueMutex);
        const size_t span = task.last - task.first;
        if (!matched && span > 1) {
          // Fan out across idle workers on large ranges to reduce sequential search depth.
          const size_t splitWays = std::min<size_t>(span, std::max<size_t>(2, workerCount));
          const size_t ways = span >= splitWays * 2 ? splitWays : 2;
          size_t begin = task.first;
          for (size_t w = 0; w < ways; ++w) {
            const size_t end = (w + 1 == ways) ? task.last : task.first + (span * (w + 1)) / ways;
            if (end > begin) {
              queue.push_back(VerifyTask{task.ruleIndex, begin, end});
              begin = end;
            }
          }
        }
        --activeTasks;
        if (queue.empty() && activeTasks == 0) {
          done = true;
          queueCv.notify_all();
          return;
        }
      }
      queueCv.notify_all();
    }
  };

  std::vector<std::thread> threads;
  threads.reserve(workerCount - 1);
  for (size_t i = 1; i < workerCount; ++i) {
    threads.emplace_back(worker);
  }
  worker();
  for (std::thread &thread : threads) {
    thread.join();
  }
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
                             const std::unordered_set<std::string> *candidateMethodNames,
                             unsigned maxWorkers) {
  RaiseLintResult result;
  std::atomic<int> compiles{0};
  ProbeCache probeCache(canonicalize, compiles);
  // The digest of the program as written in each canonical form, made when the first rule that needs it has a proposal.
  std::map<RaiseComparison, std::string> baseDigests;
  const auto baseDigestFor = [&](RaiseComparison comparison, std::string &digest) {
    const auto found = baseDigests.find(comparison);
    if (found != baseDigests.end()) {
      digest = found->second;
      return true;
    }
    if (!probeCache.evaluate({}, comparison, digest)) {
      return false;
    }
    baseDigests.emplace(comparison, digest);
    return true;
  };
  std::string baseDigest;
  if (!baseDigestFor(RaiseComparison::Canonical, baseDigest)) {
    result.compiles = compiles.load(std::memory_order_relaxed);
    result.error = "the program does not compile";
    return result;
  }
  std::vector<RaiseScan> scans(files.size());
  std::vector<bool> lintable(files.size(), false);
  for (size_t i = 0; i < files.size(); ++i) {
    lintable[i] = !isRaiseLintExempt(files[i].path) && RaiseScan::make(files[i].text, scans[i]);
  }
  const std::vector<RaiseRule> &rules = raiseRules();
  std::vector<RuleVerificationState> ruleStates;
  ruleStates.reserve(rules.size());
  for (const RaiseRule &rule : rules) {
    RuleVerificationState state;
    state.comparison = rule.comparison;
    state.proposals = collectProposals(rule, files, lintable, scans);
    if (candidateMethodNames != nullptr && std::string(rule.code) == "PSL0008") {
      std::vector<Proposal> filtered;
      filtered.reserve(state.proposals.size());
      for (Proposal &proposal : state.proposals) {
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
      state.proposals = std::move(filtered);
    }
    state.accepted.assign(state.proposals.size(), 0);
    if (!state.proposals.empty()) {
      baseDigestFor(rule.comparison, state.ruleDigest);
    }
    ruleStates.push_back(std::move(state));
  }
  if (maxWorkers > 1) {
    verifyRulesParallel(files, ruleStates, probeCache, maxWorkers);
  } else {
    for (RuleVerificationState &state : ruleStates) {
      if (!state.proposals.empty() && !state.ruleDigest.empty()) {
        verifyRangeSequential(files, state, 0, state.proposals.size(), probeCache);
      }
    }
  }
  for (const RuleVerificationState &state : ruleStates) {
    for (size_t i = 0; i < state.proposals.size(); ++i) {
      if (state.accepted[i] != 0) {
        result.findings.push_back(makeFinding(files[state.proposals[i].file], state.proposals[i]));
      }
    }
  }
  result.compiles = compiles.load(std::memory_order_relaxed);
  std::sort(result.findings.begin(),
            result.findings.end(),
            [](const RaiseFinding &a, const RaiseFinding &b) {
              return std::tie(a.file, a.line, a.column, a.code) <
                     std::tie(b.file, b.line, b.column, b.code);
            });
  return result;
}

} // namespace primec
