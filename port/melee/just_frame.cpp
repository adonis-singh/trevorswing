#include "msm2/just_frame.h"

#include <cstring>

namespace msm2::justframe {
namespace {
template <class T> T rd(const uint8_t* c, size_t o) {
  T v;
  std::memcpy(&v, c + o, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* c, size_t o, T v) { std::memcpy(c + o, &v, sizeof v); }
uint8_t* ring(uint8_t* c, int b) { return c + kRing + kRingSize * size_t(b); }
// A ring's record i from its head (the address the exe forms: storage + stride x ((head + i) mod capacity)).
uint8_t* record(const uint8_t* r, uint32_t i) {
  const uint32_t at = uint16_t((uint32_t(rd<uint16_t>(r, 0)) + i) % rd<uint16_t>(r, 2));
  return rd<uint8_t*>(r, 0x10) + int32_t(at * rd<uint32_t>(r, 8));
}
// 0xfac310's push: a full ring drops its oldest record first.
uint8_t* Push(uint8_t* r) {
  uint16_t count = rd<uint16_t>(r, 4);
  const uint16_t cap = rd<uint16_t>(r, 2);
  if (count == cap && count != 0) {
    wr<uint16_t>(r, 0, uint16_t((uint32_t(rd<uint16_t>(r, 0)) + 1) % cap));
    wr<uint16_t>(r, 4, --count);
  }
  if (count == rd<uint16_t>(r, 2)) return nullptr;  // capacity 0: the exe writes through null
  uint8_t* rec = record(r, count);
  wr<uint16_t>(r, 4, uint16_t(count + 1));
  return rec;
}
}  // namespace

void Init(uint8_t* c) {
  std::memset(c + kRecords, 0, kButtons * kRingCapacity * kRecordSize);
  for (int b = 0; b < kButtons; b++) {
    uint8_t* r = ring(c, b);
    wr<uint16_t>(r, 0, 0);
    wr<uint16_t>(r, 2, kRingCapacity);
    wr<uint16_t>(r, 4, 0);
    wr<uint32_t>(r, 8, kRecordSize);
    wr<uint8_t*>(r, 0x10, c + kRecords + size_t(b) * kRingCapacity * kRecordSize);
  }
  wr<uint64_t>(c, kStart, 0);
  wr<uint32_t>(c, kFlash, 0);
  wr<uint64_t>(c, kJudged, 0);
  wr<uint32_t>(c, kButton, 0);
  wr<uint64_t>(c, kUpdated, 0);
  wr<float>(c, kTimer, -1.0f);
  wr<int32_t>(c, kImpact, -1);  // the qword store 0xffffffffbf800000 at +0x238
  c[kFromWebLine] = 0;
  c[kEnabled] = 1;
}

void Start(uint8_t* c, uint32_t move, Env& e) {
  wr<int32_t>(c, kImpact, -1);
  if (c[kFromWebLine]) {
    wr<double>(c, kStart, e.Now() - 0.25);  // .rdata 0x53c8668
  } else {
    wr<float>(c, kTimer, -1.0f);
    wr<double>(c, kStart, e.Now());
  }
  c[kEnabled] = 1;
  wr<uint32_t>(c, kMove, move);
  if (const uint8_t* m = e.Move(move)) {
    // the anim request's own flag (+0x19c) when the move came from one (+0x1b8 bit 2), else the def's WAMDamageProperties.AllowJustFrame (def +0x2cc)
    c[kEnabled] = (m[0x1b8] & 4) ? m[0x19c] : rd<const uint8_t*>(m, 0x90)[0x2cc];
  }
}

void Update(uint8_t* c, Env& e) {
  const double now = e.Now();
  c[kFromWebLine] = 0;
  wr<double>(c, kUpdated, now);
  wr<uint64_t>(c, kJudged, 0);
  wr<uint32_t>(c, kButton, 0);
  for (int b = 0; b < kButtons; b++) {
    if (!e.Pressed(b)) continue;
    uint8_t* rec = Push(ring(c, b));
    wr<double>(rec, 0, now);
    wr<int32_t>(rec, 8, 0);
  }
  const uint8_t* m = e.Move(rd<uint32_t>(c, kMove));
  const uint8_t* impact = m && c[kEnabled] && rd<int32_t>(m, 0x68) == 1 ? e.ImpactComponent() : nullptr;
  if (impact) {
    const int32_t fired = rd<int32_t>(impact, 0x1184);
    float window = 0.0f;
    if (fired > rd<int32_t>(c, kImpact)) {
      window = e.WindowTime() * 0.5f;  // .rdata 0x52f7df0
      wr<float>(c, kTimer, window);
      wr<int32_t>(c, kImpact, fired);
    }
    for (int b = 0; b < kButtons && !(0.0f > rd<float>(c, kTimer)); b++) {  // vcomiss 0, timer; ja leaves
      uint8_t* r = ring(c, b);
      const int32_t n = rd<uint16_t>(r, 4);
      if (n == 0) continue;
      const double start = rd<double>(c, kStart), consumed = now - double(e.SinceConsumed(b));
      const double after = start > consumed ? start : consumed;  // vmaxsd xmm4, start, consumed
      uint8_t* first = nullptr;
      bool missed = false;
      for (int32_t i = n - 1; i >= 0; i--) {
        if (i >= int32_t(rd<uint16_t>(r, 4))) continue;
        uint8_t* rec = record(r, uint32_t(i));
        if (!rec) continue;
        if (rd<int32_t>(rec, 8) != 0) break;
        if (!(rd<double>(rec, 0) > after)) break;  // vcomisd time, after; jbe
        if (float(now - rd<double>(rec, 0)) > window) {  // vcomiss age, window; ja: pressed too long before the impact
          wr<uint8_t*>(c, kJudged, rec);
          wr<float>(c, kTimer, -1.0f);
          wr<uint32_t>(c, kButton, uint32_t(b));
          wr<int32_t>(rec, 8, 2);
          missed = true;
          break;
        }
        if (!first) first = rec;
      }
      if (missed || !first) continue;
      wr<float>(c, kTimer, -1.0f);
      wr<uint8_t*>(c, kJudged, first);
      wr<uint32_t>(c, kButton, uint32_t(b));
      wr<int32_t>(first, 8, 1);
    }
  }
  const float timer = rd<float>(c, kTimer);
  if (!(timer >= 0.0f)) return;  // vcomiss timer, 0; jb (a NaN leaves too)
  const float scale = float(e.TimeScale());
  const float real = scale > 0.0f ? float(e.FrameDt()) / scale : 0.0f;
  wr<float>(c, kTimer, timer - real);
}

Timed Tick(const uint8_t* c, Env& e) {
  Timed t;
  const uint8_t* rec = rd<const uint8_t*>(c, kJudged);
  if (!c[kEnabled] || !rec || rd<int32_t>(rec, 8) != 1) return t;
  t.timed = true;
  const uint8_t* m = e.Move(rd<uint32_t>(c, kMove));
  if (!m) return t;
  t.oneTarget = rd<int32_t>(m, 0x68) == 1;
  if (t.oneTarget) t.impact = rd<int32_t>(c, kImpact);
  t.webStrike = t.oneTarget && ((rd<uint32_t>(m, 0xd0) >> 13) & 1) && rd<uint32_t>(c, kButton) == 0;
  return t;
}

bool AttackFailed(uint8_t* c, uint32_t move, int32_t failedType) {
  const uint32_t own = rd<uint32_t>(c, kMove);
  if (own == 0 || own != move) return false;
  if (!(uint32_t(failedType - 3) <= 2 || failedType == 0)) return false;
  c[kEnabled] = 0;
  return true;
}

}  // namespace msm2::justframe
