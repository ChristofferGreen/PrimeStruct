#pragma once

// Decides when a script run that shows no sign of life is stopped (docs/guides/TestWatchdog.md): the run's progress counter
// (ps_script_progress) is looked at again and again, and the run is silent for as long as the counter has not moved.
// A run that compiles for a long time but keeps advancing is never silent for the limit; one that sleeps for ever and
// prints nothing is. The clock is the caller's, so a test advances it by hand.

#include <chrono>
#include <cstdint>

namespace primec::ui {

class ScriptSilenceGuard {
public:
  using Clock = std::chrono::steady_clock;

  explicit ScriptSilenceGuard(std::chrono::milliseconds limit) : limit_(limit) {
  }

  // Records that the counter was `progress` at `now`. Returns true when the counter has not moved for the limit.
  bool silent(uint64_t progress, Clock::time_point now) {
    if (!started_ || progress != last_) {
      started_ = true;
      last_ = progress;
      since_ = now;
      return false;
    }
    return now - since_ >= limit_;
  }

private:
  std::chrono::milliseconds limit_;
  bool started_ = false;
  uint64_t last_ = 0;
  Clock::time_point since_{};
};

} // namespace primec::ui
