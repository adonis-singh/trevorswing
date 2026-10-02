#include "msm2/wwise_random.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace msm2::wwise {

namespace {

constexpr uint32_t kDefaultWeight = 50000;

uint32_t Weight(const RanSeqCntr& c, uint16_t i) { return c.playlist[i].second; }
uint16_t Length(const RanSeqCntr& c) { return uint16_t(c.playlist.size()); }

void Avoid(RandomInfo& r, uint16_t i) {
  r.avoid.push_back(i);
  r.blocked[i] = true;
}

// 0x4de5700: a normal-mode pick joins the avoid list; the oldest leaves it beyond min(avoid count, length - 1).
void UpdateNormal(const RanSeqCntr& c, RandomInfo& r, uint16_t i) {
  if (c.avoidRepeat == 0) return;
  --r.remainingItems;
  Avoid(r, i);
  r.remainingWeight -= Weight(c, i);
  if (r.avoid.size() > std::min<uint16_t>(c.avoidRepeat, Length(c) - 1)) {
    const uint16_t first = r.avoid.front();
    r.blocked[first] = false;
    r.remainingWeight += Weight(c, first);
    ++r.remainingItems;
    r.avoid.erase(r.avoid.begin());
  }
}

// 0x4de48b0: a shuffle pick is played for the cycle and joins the avoid list (at least one entry).
void UpdateShuffle(const RanSeqCntr& c, RandomInfo& r, uint16_t i) {
  const uint16_t keep = c.avoidRepeat ? c.avoidRepeat : 1;
  r.remainingWeight -= Weight(c, i);
  --r.counter;
  --r.remainingItems;
  r.played[i] = true;
  Avoid(r, i);
  if (r.avoid.size() > std::min<uint16_t>(keep, Length(c) - 1)) {
    const uint16_t first = r.avoid.front();
    r.avoid.erase(r.avoid.begin());
    r.blocked[first] = false;
    if (!r.played[first]) {
      r.remainingWeight += Weight(c, first);
      ++r.remainingItems;
    }
  }
}

}  // namespace

uint32_t AkRandom::Next() {
  seed = seed * 0x5851F42D4C957F2Dull + 1;
  return uint32_t(seed >> 33);
}

int32_t RandomI(AkRandom& rng, int32_t min, int32_t max) {
  const int32_t range = max - min;
  if (range == 0) return min;
  return min + int32_t(double(int32_t(rng.Next())) * (1.0 / 2147483647.0) * double(range) + 0.5);
}

float RandomF(AkRandom& rng, float min, float max) {
  const float range = max - min;
  if (range == 0) return min;
  return float(double(int32_t(rng.Next())) * (1.0 / 2147483647.0) * double(range)) + min;
}

bool Chance(AkRandom& rng, float percent) {
  if (percent == 0) return false;
  return !(double(int32_t(rng.Next())) * (100.0 / 2147483647.0) > double(percent));
}

RanSeqCntr::RanSeqCntr(const Node& n)
    : avoidRepeat(n.ranSeq.avoidRepeat),
      sequence(n.ranSeq.mode == 1),
      shuffle(n.ranSeq.randomMode == 1),
      usingWeight(false),
      restartBackward(n.ranSeq.bits & 4),
      continuous(n.ranSeq.bits & 8),
      global(n.ranSeq.bits & 16) {
  for (const auto& [child, weight] : n.ranSeq.playlist) {
    if (!sequence && std::any_of(playlist.begin(), playlist.end(), [&](const auto& p) { return p.first == child; })) {
      std::fprintf(stderr, "msm2 wwise: random container %u lists child %u twice\n", n.id, child);
      std::abort();
    }
    playlist.emplace_back(child, uint32_t(weight));
    usingWeight |= uint32_t(weight) != kDefaultWeight;
  }
}

RandomInfo::RandomInfo(const RanSeqCntr& c)
    : totalWeight(Length(c) * kDefaultWeight),
      remainingWeight(totalWeight),
      remainingItems(Length(c)),
      counter(Length(c)),
      played(Length(c)),
      blocked(Length(c)) {
  if (!c.usingWeight) return;
  totalWeight = 0;
  for (const auto& p : c.playlist) totalWeight += p.second;
  remainingWeight = totalWeight;
}

uint16_t SelectRandomly(const RanSeqCntr& c, RandomInfo& r, AkRandom& rng, LoopState* loop, bool& ok) {
  ok = true;
  if (r.counter == 0) {
    if (loop) {
      if (!(loop->flags & 1) || (!(loop->flags & 2) && --loop->count == 0)) {
        ok = false;
        return 0;
      }
    }
    r.counter = Length(c);
    std::fill(r.played.begin(), r.played.end(), false);
    r.remainingItems = Length(c);
    if (c.shuffle) {
      r.remainingWeight = r.totalWeight;
      for (const uint16_t i : r.avoid) r.remainingWeight -= Weight(c, i);
    }
    r.remainingItems -= uint16_t(r.avoid.size());
  }
  const auto open = [&](uint16_t i) {
    if (c.shuffle) return !r.played[i] && !r.blocked[i];
    return c.avoidRepeat == 0 || !r.blocked[i];
  };
  const int32_t target = c.usingWeight ? int32_t(rng.Next() % r.remainingWeight) : int32_t(rng.Next() % r.remainingItems);
  int32_t sum = -1;
  uint16_t i = 0;
  while (sum < target) {
    if (open(i)) sum += c.usingWeight ? int32_t(Weight(c, i)) : 1;
    ++i;
  }
  --i;
  if (c.shuffle) {
    UpdateShuffle(c, r, i);
    return i;
  }
  if (!r.played[i]) {
    r.played[i] = true;
    --r.counter;
  }
  UpdateNormal(c, r, i);
  return i;
}

uint16_t SelectStep(const RanSeqCntr& c, RandomInfo* r, SequenceInfo* s, AkRandom& rng) {
  if (Length(c) == 1) return 0;
  if (!c.sequence) {
    bool ok;
    return SelectRandomly(c, *r, rng, nullptr, ok);
  }
  if (s->forward) {
    if (s->index + 1 == Length(c)) {
      if (c.restartBackward) {
        --s->index;
        s->forward = false;
      } else {
        s->index = 0;
      }
    } else {
      ++s->index;
    }
  } else if (s->index == 0) {
    s->forward = true;
    s->index = 1;
  } else {
    --s->index;
  }
  return uint16_t(s->index);
}

}  // namespace msm2::wwise
