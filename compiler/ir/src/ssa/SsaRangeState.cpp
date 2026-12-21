#include "SsaRangeState.h"

#include <algorithm>

namespace primec::ssa_range {
namespace {

// The difference of two int64 values lies in [-(2^64 - 1), 2^64 - 1]: a bound outside that says nothing, or nothing can
// satisfy it.
const Wide DiffSpan = (static_cast<Wide>(1) << 64) - 1;

} // namespace

std::pair<Atom, Wide> State::normalize(Atom atom) const {
  if (const std::optional<int64_t> value = constant(atom)) {
    return {ZeroAtom, static_cast<Wide>(*value)};
  }
  return {atom, 0};
}

std::optional<int64_t> State::constant(Atom atom) const {
  if (atom == ZeroAtom) {
    return 0;
  }
  return consts_ == nullptr ? std::nullopt : consts_->get(atom);
}

bool State::addDiff(Atom x, Atom y, Wide c) {
  if (bottom) {
    return false;
  }
  const auto [baseX, offsetX] = normalize(x);
  const auto [baseY, offsetY] = normalize(y);
  const Wide bound = c - offsetX + offsetY;
  if (baseX == baseY) {
    if (bound < 0) {
      bottom = true;
      return false;
    }
    return true;
  }
  return insert(baseX, baseY, bound);
}

bool State::addUpper(Atom x, Wide hi) {
  return addDiff(x, ZeroAtom, hi);
}

bool State::addLower(Atom x, Wide lo) {
  return addDiff(ZeroAtom, x, -lo);
}

bool State::addEqual(Atom x, Atom y) {
  return addDiff(x, y, 0) && addDiff(y, x, 0);
}

bool State::addNotEqual(Atom x, Wide c) {
  if (bottom) {
    return false;
  }
  const auto [base, offset] = normalize(x);
  const Wide target = c - offset;
  if (base == ZeroAtom) {
    if (target == 0) {
      bottom = true;
      return false;
    }
    return true;
  }
  if (target < WideInt64Min || target > WideInt64Max) {
    return true;
  }
  const Wide low = lower(base);
  const Wide high = upper(base);
  if (low == target && high == target) {
    bottom = true;
    return false;
  }
  if (low == target && !addLower(base, target + 1)) {
    return false;
  }
  if (high == target && !addUpper(base, target - 1)) {
    return false;
  }
  notEqual.insert({base, static_cast<int64_t>(target)});
  return true;
}

// Stores x - y <= c (both atoms are not constants, and differ), then closes the matrix through the new edge.
bool State::insert(Atom x, Atom y, Wide c) {
  if (!store(x, y, c)) {
    return !bottom;
  }
  std::vector<std::pair<Atom, Wide>> before;
  std::vector<std::pair<Atom, Wide>> after;
  for (const auto &[key, bound] : diff) {
    if (key.second == x && key.first != y) {
      before.push_back({key.first, bound});
    }
    if (key.first == y && key.second != x) {
      after.push_back({key.second, bound});
    }
  }
  before.push_back({x, 0});
  after.push_back({y, 0});
  const Wide through = diff[{x, y}];
  for (const auto &[from, head] : before) {
    for (const auto &[to, tail] : after) {
      if (from == x && to == y) {
        continue;
      }
      const Wide sum = head + through + tail;
      if (from == to) {
        if (sum < 0) {
          bottom = true;
          return false;
        }
        continue;
      }
      store(from, to, sum);
      if (bottom) {
        return false;
      }
    }
  }
  return true;
}

// Stores one bound when it is new information; returns true when the matrix changed.
bool State::store(Atom x, Atom y, Wide c) {
  if (y == ZeroAtom ? c >= WideInt64Max : (x == ZeroAtom ? c > WideInt64Max : c >= DiffSpan)) {
    return false;
  }
  if (y == ZeroAtom ? c < WideInt64Min : (x == ZeroAtom ? c < -WideInt64Max : c < -DiffSpan)) {
    bottom = true;
    return false;
  }
  const auto existing = diff.find({x, y});
  if (existing != diff.end() && existing->second <= c) {
    return false;
  }
  const auto reverse = diff.find({y, x});
  if (reverse != diff.end() && reverse->second + c < 0) {
    bottom = true;
    return false;
  }
  if (existing == diff.end() && diff.size() >= MaxConstraints) {
    return false;
  }
  diff[{x, y}] = c;
  return true;
}

void State::forgetAtom(Atom atom) {
  for (auto it = diff.begin(); it != diff.end();) {
    it = (it->first.first == atom || it->first.second == atom) ? diff.erase(it) : std::next(it);
  }
  for (auto it = notEqual.begin(); it != notEqual.end();) {
    it = it->first == atom ? notEqual.erase(it) : std::next(it);
  }
  for (auto it = locals.begin(); it != locals.end();) {
    it = it->second == atom ? locals.erase(it) : std::next(it);
  }
  for (auto it = cells.begin(); it != cells.end();) {
    it = (it->first.first == atom || it->second == atom) ? cells.erase(it) : std::next(it);
  }
}

Wide State::storedUpper(Atom atom) const {
  if (const std::optional<int64_t> value = constant(atom)) {
    return *value;
  }
  const auto found = diff.find({atom, ZeroAtom});
  return found == diff.end() ? WideInt64Max : found->second;
}

Wide State::storedLower(Atom atom) const {
  if (const std::optional<int64_t> value = constant(atom)) {
    return *value;
  }
  const auto found = diff.find({ZeroAtom, atom});
  return found == diff.end() ? WideInt64Min : -found->second;
}

Wide State::upper(Atom atom) const {
  if (const std::optional<int64_t> value = constant(atom)) {
    return *value;
  }
  Wide best = storedUpper(atom);
  for (auto it = diff.lower_bound({atom, ZeroAtom + 1});
       it != diff.end() && it->first.first == atom;
       ++it) {
    best = std::min(best, it->second + storedUpper(it->first.second));
  }
  best = std::min(best, WideInt64Max);
  while (best > WideInt64Min && notEqual.count({atom, static_cast<int64_t>(best)}) != 0) {
    --best;
  }
  return best;
}

Wide State::lower(Atom atom) const {
  if (const std::optional<int64_t> value = constant(atom)) {
    return *value;
  }
  Wide best = storedLower(atom);
  for (const auto &[key, bound] : diff) {
    if (key.second == atom && key.first != ZeroAtom) {
      best = std::max(best, storedLower(key.first) - bound);
    }
  }
  best = std::max(best, WideInt64Min);
  while (best < WideInt64Max && notEqual.count({atom, static_cast<int64_t>(best)}) != 0) {
    ++best;
  }
  return best;
}

bool State::isNonZero(Atom atom) const {
  if (const std::optional<int64_t> value = constant(atom)) {
    return *value != 0;
  }
  return lower(atom) > 0 || upper(atom) < 0 || notEqual.count({atom, 0}) != 0;
}

bool State::provesDiff(Atom x, Atom y, Wide c) const {
  if (bottom) {
    return true;
  }
  const auto [baseX, offsetX] = normalize(x);
  const auto [baseY, offsetY] = normalize(y);
  const Wide bound = c - offsetX + offsetY;
  if (baseX == baseY) {
    return bound >= 0;
  }
  return impliedDiff(*this, baseX, baseY) <= bound;
}

bool State::operator==(const State &other) const {
  return bottom == other.bottom && diff == other.diff && notEqual == other.notEqual &&
         locals == other.locals && cells == other.cells;
}

Wide impliedDiff(const State &state, Atom x, Atom y) {
  Wide best = state.upper(x) - state.lower(y);
  const auto found = state.diff.find({x, y});
  if (found != state.diff.end()) {
    best = std::min(best, found->second);
  }
  return best;
}

State joinStates(const State &first, const State &second) {
  if (first.bottom) {
    return second;
  }
  if (second.bottom) {
    return first;
  }
  State result(first);
  result.locals.clear();
  result.diff.clear();
  std::set<std::pair<Atom, Atom>> keys;
  for (const auto &entry : first.diff) {
    keys.insert(entry.first);
  }
  for (const auto &entry : second.diff) {
    keys.insert(entry.first);
  }
  for (const auto &key : keys) {
    if (result.diff.size() >= MaxConstraints) {
      break;
    }
    const Wide bound = std::max(impliedDiff(first, key.first, key.second),
                                impliedDiff(second, key.first, key.second));
    const bool informative =
        key.second == ZeroAtom ? bound < WideInt64Max
                               : (key.first == ZeroAtom ? bound <= WideInt64Max : bound < DiffSpan);
    if (informative) {
      result.diff[key] = bound;
    }
  }
  result.notEqual.clear();
  for (const auto &entry : first.notEqual) {
    if (second.notEqual.count(entry) != 0) {
      result.notEqual.insert(entry);
    }
  }
  result.cells.clear();
  for (const auto &[key, atom] : first.cells) {
    const auto found = second.cells.find(key);
    if (found != second.cells.end() && found->second == atom) {
      result.cells[key] = atom;
    }
  }
  return result;
}

State widenStates(const State &previous, const State &joined) {
  State result(joined);
  for (auto it = result.diff.begin(); it != result.diff.end();) {
    const auto old = previous.diff.find(it->first);
    it = (old != previous.diff.end() && old->second == it->second) ? std::next(it)
                                                                   : result.diff.erase(it);
  }
  for (auto it = result.notEqual.begin(); it != result.notEqual.end();) {
    it = previous.notEqual.count(*it) != 0 ? std::next(it) : result.notEqual.erase(it);
  }
  return result;
}

} // namespace primec::ssa_range
