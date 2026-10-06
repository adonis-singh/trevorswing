// WAM::WAMGraphAttackPicker (msm2/wam_picker.h, docs/re/wam-picker.md): the update 0xfcb280, the query 0xfc7740 / 0xfc7b30
// with the follow-up 0xfc8c70, the validation 0xfc6100 and the result 0xfc68a0, the move start 0xfca200 and their helpers.
#include <cstring>
#include <stdexcept>
#include <string>

#include "msm2/wam_picker.h"

namespace msm2::wam {

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

float MaxSS(float a, float b) { return a > b ? a : b; }  // vmaxss a, b

[[noreturn]] void NotPorted(const std::string& what) { throw std::logic_error("wam picker: " + what + " is not ported"); }

uint8_t* Bytes(WamPicker& p) { return reinterpret_cast<uint8_t*>(&p); }
const uint8_t* Bytes(const WamPicker& p) { return reinterpret_cast<const uint8_t*>(&p); }

// Slot fields by index (+0x100 + 0x38 i; the buffered index can be any int, as in MSM2).
size_t SlotOff(int32_t i, size_t field) { return size_t(int64_t(0x100) + int64_t(i) * 0x38 + int64_t(field)); }
uint32_t SlotAction(const WamPicker& p, int32_t i) { return Get<uint32_t>(Bytes(p), SlotOff(i, 0)); }
double SlotTaken(const WamPicker& p, int32_t i) { return Get<double>(Bytes(p), SlotOff(i, 8)); }
void SetSlotTaken(WamPicker& p, int32_t i, double t) { Put<double>(Bytes(p), SlotOff(i, 8), t); }
double SlotDown(const WamPicker& p, int32_t i) { return Get<double>(Bytes(p), SlotOff(i, 0x10)); }
int32_t SlotLinked(const WamPicker& p, int32_t i) { return Get<int32_t>(Bytes(p), SlotOff(i, 0x24)); }
uint8_t SlotFlags(const WamPicker& p, int32_t i) { return Bytes(p)[SlotOff(i, 0x30)]; }

// 0xfbe850 / 0xfbfb40 / 0xfbfb60 / 0xfbfb30 / 0xfbfb70: the aim record a target record takes without a target (0x18
// bytes: direction, +0xc, +0x10, flags +0x14). Bytes +0x14 bits 4..7 and +0x15..+0x17 are the original's stack
// leftovers (0 here).
struct AimRecord {
  uint8_t b[0x18] = {};
};

// The aim record of the hero (0xfcb280 / 0xfc7b30): the block's direction when the stick is in, else the hero's forward.
AimRecord HeroAim(const WamPicker& p, const uint8_t* block, WamPickerEngine& e) {
  AimRecord r;
  Vec3 d;
  if (Get<float>(block, 0x10) > 1e-4f) {
    d = Get<Vec3>(block, 4);
  } else if (const uint8_t* m = e.HeroMatrix()) {
    const float l = Get<float>(m, 0x78);
    const float s = l > 0.0f ? 1.0f / l : 0.0f;
    d = Vec3{s * Get<float>(m, 0x20), s * Get<float>(m, 0x24), s * Get<float>(m, 0x28)};
  } else {
    d = Vec3{0.0f, 0.0f, 1.0f};
  }
  Put<Vec3>(r.b, 0, d);
  r.b[0x14] |= 1;
  if (p.aimF4 >= 0.0f) {
    r.b[0x14] |= 2;
    Put<float>(r.b, 0xc, p.aimF4);
  }
  if (p.aimF8 >= 0.0f) {
    r.b[0x14] |= 4;
    Put<float>(r.b, 0x10, p.aimF8);
  }
  r.b[0x14] = uint8_t((r.b[0x14] & 0xf7) | ((p.flags >> 6 & 1) << 3));
  return r;
}

// The query block's direction: the aim (+0x8c) with flag 2, else the stick while it is in.
Vec3 BlockDirection(const WamPicker& p) {
  if (p.flags & 4) return p.aim;
  if (!(0.0f >= p.stickAmount)) return p.stick;
  return Vec3{0.0f, 0.0f, 0.0f};
}

// The buffered action taken (0xfc6450 with window 0, inlined in 0xfcb280).
void TakeBuffered(WamPicker& p, double now) {
  if (float(now - p.bufferedAt) >= 0.0f) p.isBuffered = 0;
  if (p.buffered >= 0) SetSlotTaken(p, p.buffered, now);
}

void Restore(WamPicker& p) {
  std::memcpy(Bytes(p) + 0x310, Bytes(p) + 0x328, 0x18);
  Bytes(p)[0x338] = 0;
}

// The StartSelection output's entry handle (0xfcc260's bind).
uint32_t StartHandle(Instance& in) {
  const Graph& g = in.graph();
  constexpr uint32_t kStart = Crc32Name("WAMStartSelectionNodeDef");
  for (const GraphNode& n : g.nodes)
    if (n.cls == kStart)
      for (uint32_t k = 0; k < n.plugCount; ++k)
        if (g.plugs[n.firstPlug + k].output && g.plugs[n.firstPlug + k].defOff + 8 == 0x30)
          return in.HandleOfPlug(n.firstPlug + k);
  return 0;
}

// 0xfccb10 / 0xfccb80 (fire the action node's KillingBlow +0x2c / NextAction +0x28, run): the instance runs from that
// signal (Run's start signal stands for it).
void RunFrom(Instance& in, uint8_t* node, size_t slot, Context& ctx, Candidates& out) {
  const uint32_t h = Get<uint32_t>(node, slot);
  if (!h) return;  // nothing fires; the queue is empty
  struct Restore {
    Instance& in;
    uint32_t start;
    ~Restore() { in.SetStart(start); }
  } restore{in, StartHandle(in)};
  in.SetStart(h);
  in.Run(ctx, out);
}

uint64_t NodeGraph(const uint8_t* node) { return Get<Instance*>(node, 8)->graph().id; }

void InitContext(Context& ctx) { std::memset(ctx.b, 0, sizeof ctx.b); }

}  // namespace

// ---- Small words ---------------------------------------------------------------------------------------------------

bool LockOnClosed(const WamPicker& p, float t) { return p.lock.move == 0 || t > p.lock.to; }

bool InLockOn(const WamPicker& p, int32_t kind, float t) {
  if (p.lock.move == 0) return false;
  const float lo = kind == 5 ? 0.0f : p.lock.from;
  return t >= lo && !(t > p.lock.to);
}

void ClearBuffered(WamPicker& p, float window, double now) {
  if (!p.isBuffered) return;
  if (float(now - p.bufferedAt) >= window) p.isBuffered = 0;
  if (!(window < 0.0f || window > 0.0f) && p.buffered >= 0) SetSlotTaken(p, p.buffered, now);
}

uint8_t ButtonKind(WamPicker&, int32_t kind, WamPickerEngine& e) {
  switch (kind) {
    case 1: return 2;
    case 2: return 3;
    case 3: return 8;
    case 4: return 6;
    case 5: return 7;
    case 7: return 0xe;
    case 8: return 0xf;
    default: break;
  }
  if (e.UserState(0x1000)) return 4;
  if (e.UserState(0x600)) return 5;
  return e.UserState(4) ? 1 : 0;
}

void BufferAction(WamPicker& p, int32_t k, WamPickerEngine& e) {
  std::memcpy(Bytes(p) + 0x328, Bytes(p) + 0x310, 0x18);
  const float t = e.AnimTime();
  p.lockWindow = InLockOn(p, k, t);
  p.buffered = k;
  p.isBuffered = 1;
  p.bufferedAt = e.now;
  p.kind = k == 7 ? 3 : k == 8 ? 6 : k;
  p.forced = 1;
}

bool ComboWindow(WamPicker& p, WamPickerEngine& e) {
  const WamMove* cur = MoveOf(e.System(), p.move);
  if (!cur || p.buffered <= 0 || !(SlotFlags(p, p.buffered) & 1) || cur->def[0x1f1] == 0 ||
      SlotAction(p, p.lastKind) != SlotAction(p, p.buffered))
    return false;
  const uint8_t* c = e.HeroComponentAe905c0();
  if (!c || Get<int32_t>(c, 0x1164) >= 2) return false;
  return e.ActorClock() - p.startClock < double(e.holdLimit + 0.1f);
}

void TargetRecord(uint8_t* tp, uint32_t target, uint32_t flags, const uint8_t* aim, int32_t gameMode, uint8_t off) {
  if (target == 0) return;
  if ((gameMode == 3 || gameMode == 4) && off != 0) return;
  uint8_t* rec = nullptr;
  for (uint32_t i = 0; i < 8; ++i) {
    uint8_t* r = tp + 0x50 + 0x1b0 * i;
    if (Get<uint32_t>(r, 0) == target) {
      rec = r;
      break;
    }
    if (Get<uint32_t>(r, 0) == 0 && !rec) rec = r;
  }
  if (!rec) return;
  if (Get<uint32_t>(rec, 0) == 0) {
    std::memset(rec, 0, 0x10);
    Put<uint64_t>(rec, 0x198, 0);
    rec[0x1ac] &= 0xf0;
    std::memset(rec + 0x1a0, 0, 0xc);
    Put<uint32_t>(rec, 0, target);
  }
  Put<uint32_t>(rec, 4, Get<uint32_t>(rec, 4) | flags);
  if (aim) {
    std::memcpy(rec + 0x198, aim, 0x18);
    return;
  }
  Put<uint64_t>(rec, 0x198, 0);
  rec[0x1ac] &= 0xf0;
  std::memset(rec + 0x1a0, 0, 0xc);
}

bool MoveFilterMatch(const WamMove& m, const state::WamMoveFilter& f, const uint64_t* tags) {
  if (f.name != 0 && f.name != Get<uint32_t>(m.def, 0x34)) return false;
  if (f.tagCount == 0) return true;
  const uint64_t x = m.selector & tags[0];
  switch (f.mode) {
    case 0: return x != 0;
    case 1: return x == tags[0];
    case 2: return x == 0;
    case 3: return x != tags[0];
    default: return false;
  }
}

// ---- 0xfcb280 ----------------------------------------------------------------------------------------------------

void PickerUpdate(WamPicker& p, WamPickerEngine& e) {
  e.TargetPickerUpdate();
  input::ButtonCache& btn = e.Buttons();
  uint8_t* lockC = e.LockComponent();
  p.stickAmount = e.StickAmount();
  p.stick = e.StickDirection();
  e.StickAdjust(&p.stick, &p.stickAmount);
  const float rate = float(e.rate);
  const float step = rate > 0.0f ? float(e.dt) / rate : 0.0f;
  const double now = e.now;
  uint32_t out = 0;  // the target pick's out word (the window float before it)
  if (p.isBuffered) {
    const float elapsed = float(now - p.bufferedAt);
    const uint32_t ka = SlotAction(p, p.kind);
    const float hold = ka == 0 ? 1e30f : input::ButtonHoldTime(btn, ka, now);
    float w = e.InputWindow();
    if (const WamMove* m = MoveOf(e.System(), p.move); m && m->kind != p.kind) w = MaxSS(w, 0.4f);
    if (p.lockWindow || p.kind == 6) w = MaxSS(w, 0.6f);
    const float window = (SlotFlags(p, p.buffered) & 1) ? 0.0f : w;
    std::memcpy(&out, &window, 4);
    if (elapsed >= hold || elapsed > window) p.isBuffered = 0;
    if (SlotTaken(p, p.buffered) >= p.bufferedAt) p.isBuffered = 0;
  }
  if (lockC) e.LockComponentUpdate(lockC);
  const float lockT = p.lock.move != 0 ? e.AnimTime() : 0.0f;
  uint32_t mask = 0, bit = 2;
  for (int32_t i = 1; i < 9; ++i, bit = bit << 1 | bit >> 31) {
    state::WamSlot& s = p.slot[i];
    const uint8_t f0 = s.flags;
    const bool none = s.action == 0 && s.input == 0;
    if (!none && s.input != 0) s.action = e.InputAction(s.input);
    s.flags = uint8_t(((s.flags >> 1 ^ s.flags) & 2) ^ s.flags);
    uint8_t add = 0;
    if (!(s.flags & 2) && !none && input::ButtonPressed(btn, s.action, 0.0f, false, false, now)) add = 2;
    s.flags |= add;
    add = 0;
    if (!(s.flags & 2) && (s.flags & 1) && !none &&
        input::ButtonHeld(btn, s.action, 0.0f, 0.0f, (f0 & 1) != 0, false, now))
      add = 2;
    s.flags |= add;
    const uint8_t f = s.flags;
    if (f & 2) {
      if (f0 & 2) {
        s.held = double(step) + s.held;
        if (f & 4) s.down = now;
      } else if (none || (f & 4)) {
        s.down = now;
        s.held = double(step);
      } else {
        s.down = input::ButtonDownTime(btn, s.action);
        s.held = double(input::ButtonHoldFor(btn, s.action, 0.0f, false, now));
      }
    }
    const double held = s.held;
    s.flags = f & 0xfb;
    const bool latched = f >> 1 & 1, holdSlot = f & 1;
    bool fire;
    if (!latched || (holdSlot && !(held >= double(e.holdLimit))))
      fire = false;
    else
      fire = !(s.taken >= s.down);
    if (!holdSlot && !none && fire && held >= double(input::ButtonHoldTime(btn, s.action, now))) fire = false;
    if (s.action != 0 && (fire || input::ButtonPendingHeld(btn, s.action))) mask |= bit;
    s.fired = fire;
    if (!fire) continue;
    bool inWindow = false;
    if (p.lock.move != 0) {
      const float lo = i == 5 ? 0.0f : p.lock.from;
      inWindow = lockT >= lo && !(lockT > p.lock.to);
    }
    const bool closed = LockOnClosed(p, lockT);
    if (inWindow) {
      p.lockWindow = 1;
    } else if (closed || (s.flags & 1)) {
      p.lockWindow = 0;
    } else {
      if (i == 5) {
        p.lockWindow = 0;
        p.buffered = 5;
        p.bufferedAt = now;
        p.isBuffered = 1;
        p.forced = 0;
        p.kind = 5;
      }
      s.fired = 0;
      continue;
    }
    p.buffered = i;
    p.isBuffered = 1;
    p.forced = 0;
    p.bufferedAt = now;
    p.kind = i == 7 ? 3 : i == 8 ? 6 : i;
    s.fired = 0;
  }
  if (p.isBuffered && p.kind == 4 && e.AbilityLocked(0x2f) && p.isBuffered) TakeBuffered(p, now);
  if (p.isBuffered && p.kind == 5 && e.AbilityLocked(10) && p.isBuffered) TakeBuffered(p, now);
  if (input::ButtonPressed(btn, 0x9d43c80f, 0.0f, false, false, now) && p.isBuffered) TakeBuffered(p, now);
  if (p.isBuffered && p.kind == 6 && !(e.UserFba430() && e.UserFba480()) && p.isBuffered) TakeBuffered(p, now);
  if (mask != 0 || (lockC && Get<int32_t>(lockC, 0x4c) == 2)) {
    uint8_t* tp = e.TargetPickerComponent();
    auto targets = [&](int32_t kind, uint32_t flags) {
      uint8_t block[0x50] = {};
      const Vec3 d = BlockDirection(p);
      Put<Vec3>(block, 4, d);
      Put<float>(block, 0x10, p.stickAmount);
      Put<int32_t>(block, 0x14, kind);
      e.TargetPick(&p, &out, block + 4, nullptr, nullptr, block, nullptr, 0);
      if (out != 0) {
        TargetRecord(tp, out, flags, nullptr, e.gameMode, e.recordsOff);
      } else if (p.flags & 0x20) {
        const AimRecord r = HeroAim(p, block, e);
        TargetRecord(tp, e.HeroHandle(), flags, r.b, e.gameMode, e.recordsOff);
      } else {
        return false;
      }
      return true;
    };
    if ((mask & 2) || (p.isBuffered && p.kind == 1)) {
      targets(1, 3);
      e.TargetPickerPost();
    }
    if ((mask & 0x140) || (p.isBuffered && p.kind == 6)) targets(6, 2);
  }
  if ((input::ButtonHeld(btn, 0x2221b6d3, 0.0f, -1.0f, true, false, now) || (lockC && Get<int32_t>(lockC, 0x4c) == 2)) &&
      e.TraversalMode() == 1) {
    hunter::Hunter* h = e.SwingHunter();
    const Vec3 pos = e.HeroPosition();
    hunter::AimPoint(*h, pos, 1.0f, -1.0f, e.HunterEngine());
  }
  const bool held = input::ButtonHeld(btn, 0x83646ce7, 0.0f, -1.0f, true, false, now);
  p.flags = uint8_t((p.flags & 0xf7) | uint8_t(held) << 3);
}

// ---- 0xfc6100 / 0xfc68a0 ------------------------------------------------------------------------------------------

bool ValidMove(WamPicker& p, const Context& ctx, uint32_t h, WamPickerEngine& e) {
  const WamMove* m = MoveOf(e.System(), h);
  if (!m || (m->flags & 8)) return false;
  if ((ctx.at<uint32_t>(0x30) & 0x100) && !(m->selector >> 10 & 1)) return false;
  if (p.filterCount != 0) {
    bool required = false, allowed = false;
    for (int32_t i = 0; i < 8 && !allowed; ++i) {
      const state::WamMoveFilter& f = p.filter[i];
      if (!f.active) continue;
      if (MoveFilterMatch(*m, f, &f.tags)) {
        if (f.allow == 0) return false;
        allowed = true;
      } else if (f.allow) {
        required = true;
      }
    }
    if (!allowed && required) return false;
  }
  if ((m->selector >> 11 & 1) && !(ctx.b[0x6c] & 3)) {
    hunter::Hunter* hu = e.SwingHunter();
    if (!hunter::HasResult(*hu, 0) && !e.SwingAttachPoint(e.HeroPosition())) return false;
  }
  const bool react = m->variety ? m->variety[0x30] != 0 : m->def[0x140] != 0;
  if (react) {
    const uint64_t a = e.ActorOf(m->targetCount < 1 ? 0 : m->targets[0]);
    if (!m->variety) return false;
    if (!e.DriverCheck(a, Get<uint32_t>(m->variety, 0x24))) return false;
  }
  if (m->def[0x1d0] == 0) return true;
  const uint64_t a = e.ActorOf(m->targetCount < 1 ? 0 : m->targets[0]);
  if (!a) return false;
  return e.TargetReachable(h, a);
}

void FillResult(WamPicker& p, WamQuery& q, WamPickerEngine& e) {
  WamSystem& s = e.System();
  const WamMove* qm = MoveOf(s, q.move);
  q.time = -1.0f;
  const WamMove* cur = MoveOf(s, p.move);
  if (cur) {
    if (p.isBuffered && 0 < p.buffered && (SlotFlags(p, p.buffered) & 1)) {
      if (ComboWindow(p, e)) {
        q.time = 0.0f;
        q.flags |= 1;
        q.tag = p.resultTag;
      }
      if (!(p.flags & 1)) q.tag = p.resultTag;
    }
    // ucomiss against -1: NaN counts as -1 (no time yet).
    auto unset = [](float x) { return !(x < -1.0f || x > -1.0f); };
    float x = q.time;
    if (unset(x) && p.isBuffered && p.lockWindow) {
      x = p.lock.time;
      q.time = x;
    }
    float x2 = x;
    bool shift;
    if (unset(x) && p.window.start[1] >= 0.0f) {
      x2 = p.window.start[1];
      q.time = x2;
      shift = true;
    } else if (unset(x) && p.window.end >= 0.0f) {
      x2 = p.window.end;
      q.time = x2;
      shift = true;
    } else {
      shift = !unset(x2);
    }
    float r = x2;
    if (shift) {
      const float d = Get<float>(qm->def, 0x1a0);
      if (d < 0.0f || d > 0.0f) {
        r = MaxSS(d + x2, 0.0f);
        q.time = r;
      }
    }
    if (qm->kind == 5 && !(0.0f > p.window.start[0])) {
      const uint8_t* c = e.HeroComponentAe905c0();
      r = p.window.start[0];
      if (c) {
        const float v = Get<int32_t>(c, 0x1150) == 0 ? Get<float>(c, 0x1178) : Get<float>(c, 0x1078);
        if (Get<int32_t>(c, 0x1164) >= 1 && v >= 0.0f) r = MaxSS(v + 0.1f, p.window.start[0]);
      }
      q.time = r;
    }
    if (r >= 0.0f && Get<uint32_t>(cur->def, 0x34) == Get<uint32_t>(qm->def, 0x34))
      q.time = MaxSS(Get<float>(cur->def, 0x1f8), 0.0f) + r;
    if (!(0.0 >= p.comboTime) && qm->kind == 1 && qm->targetCount == 0 && qm->def[0x451] == 0 &&
        !(e.gameTime - p.comboTime > double(e.ComboResetTime()))) {
      q.time = p.window.end;
      ClearBuffered(p, 0.0f, e.now);
    }
  }
  const uint8_t* hs = Get<const uint8_t*>(qm->def, 0x258);
  if (hs && Get<uint32_t>(Get<const uint8_t*>(qm->def, 0x260), 8) == 0xad6cf965u && q.targetCount == 1 &&
      q.targets[0] != 0) {
    const uint8_t* tp = e.TargetPickerComponent();
    for (uint32_t i = 0; i < 8; ++i) {
      const uint8_t* rec = tp + 0x50 + 0x1b0 * i;
      if (Get<uint32_t>(rec, 0) == q.targets[0]) {
        std::memcpy(q.record, rec + 0xa0, 0x68);
        break;
      }
    }
  }
}

// ---- 0xfc9600 ----------------------------------------------------------------------------------------------------

void GraphIds(WamPicker&, Context& ctx, const uint8_t* block, WamPickerEngine& e) {
  ctx.at<uint64_t>(0xf0) = e.GraphManager();
  auto add = [&](size_t list, size_t count, int64_t g) {
    const int32_t n = ctx.at<int32_t>(count);
    if (n >= 4) return;
    ctx.at<int64_t>(list + 8 * size_t(n)) = g;
    ctx.at<int32_t>(count) = n + 1;
  };
  const uint8_t* user = ctx.at<const uint8_t*>(0x10);
  if (const int64_t* g = Get<const int64_t*>(block, 0x40)) {
    add(0xf8, 0x118, *g);
  } else if (const int64_t g = Get<int64_t>(user, 0xc8); g < 0) {
    add(0xf8, 0x118, g);
  }
  if (const int64_t g = Get<int64_t>(user, 0xd0); g < 0) add(0x11c, 0x13c, g);
  const uint8_t* tc = ctx.at<const uint8_t*>(0x80);
  if (const int64_t g = tc ? int64_t(e.TargetGraph(tc)) : 0; g < 0) add(0x11c, 0x13c, g);
  if (e.Comp60HasGraph(ctx.at<uint32_t>(0x70)))
    if (const int64_t g = int64_t(e.Comp60Graph()); g < 0) add(0x11c, 0x13c, g);
  if (const int64_t g = int64_t(e.UserGraph()); g < 0) add(0x11c, 0x13c, g);
}

// ---- 0xfc6f40 ----------------------------------------------------------------------------------------------------

uint32_t FollowUps(WamPicker&, Context& ctx, const uint8_t*, uint32_t h, WamPickerEngine& e) {
  if (WamMove* m = MoveOf(e.System(), h)) {
    ctx.at<WamMove*>(0x140) = m;
    if (ctx.at<int32_t>(0x13c) > 0) NotPorted("0xfc6f40's follow-up graphs (context +0x11c; 0xfbe030 / 0xfbe120)");
  }
  return h;
}

// ---- 0xfc7b30 ----------------------------------------------------------------------------------------------------

namespace {

// The KillingBlow pass (0xfc7b30 / 0xfc8c70): a one-target move whose action has KillingBlow connected runs it.
uint32_t KillingBlow(Context& ctx, const uint8_t* block, uint32_t h, WamPickerEngine& e) {
  WamSystem& s = e.System();
  wam::Candidates kb{};
  const WamMove* m = MoveOf(s, h);
  if (!m || !m->node || m->targetCount != 1 || !(m->node[0xe0] & 8)) return h;
  uint8_t* node = m->node;
  if (e.UserKillingBlow(h, ctx.at<uint64_t>(0x78)))
    if (Instance* in = e.GraphInstance(NodeGraph(node))) {
      ctx.at<int32_t>(0x20) = 2;
      RunFrom(*in, node, 0x2c, ctx, kb);
    }
  if (kb.count > 0) {
    const uint32_t h2 = MoveAlloc(s, e);
    if (!h2) throw std::logic_error("wam picker: the move pool is exhausted (0xfda130 returned 0; MSM2 crashes)");
    BuildMove(*MoveOf(s, h2), kb, block, ctx, e);
    return h2;
  }
  return h;
}

}  // namespace

bool PickerPick(WamPicker& p, WamQuery& q, int32_t kind, int32_t button, uint64_t a5, uint32_t flags,
                const uint64_t* graph, WamPickerEngine& e) {
  if (!p.isBuffered) return false;
  WamSystem& s = e.System();
  int32_t b = button;
  if (kind == 0 && button == 0 && e.HeroZipLaunching()) {
    kind = 4;
    b = ButtonKind(p, kind, e);
  } else if (button == 0) {
    b = ButtonKind(p, kind, e);
  }
  // The query block (0x50): target, direction, stick amount, kind, button, the asked button, the button kind, the
  // target pick's answers +0x24 / +0x28 / +0x30, flags +0x2c, the graph override +0x40, the lock-on flag +0x48. Bytes
  // +0x29..+0x2b, +0x3c..+0x3f and +0x49..+0x4f are the original's stack leftovers (0 here).
  uint8_t block[0x50] = {};
  Put<int32_t>(block, 0x14, p.isBuffered ? p.kind : -1);
  Put<uint32_t>(block, 0x2c, flags);
  const Vec3 d = BlockDirection(p);
  Put<Vec3>(block, 4, d);
  Put<float>(block, 0x10, p.stickAmount);
  Put<int32_t>(block, 0x18, kind);
  Put<int32_t>(block, 0x1c, button);
  Put<int32_t>(block, 0x20, b);
  uint32_t out = 0;
  const uint32_t target = *e.TargetPick(&p, &out, block + 4, reinterpret_cast<uint32_t*>(block + 0x24), block + 0x28,
                                        block, reinterpret_cast<uint64_t*>(block + 0x30), a5);
  Put<uint32_t>(block, 0, target);
  Put<const uint64_t*>(block, 0x40, graph);
  block[0x48] = (p.lockWindow || (p.flags & 2)) ? 1 : 0;
  int32_t k = kind;
  if (kind == 0) {
    if (target != 0) {
      if (block[0x28] == 2) k = 6;
    } else if (p.flags & 8) {
      if (const Vec3* v = e.HeroMotion()) {
        auto zero = [](float x) { return !(x < 0.0f || x > 0.0f); };
        if (!zero(v->x) || !zero(v->y) || !zero(v->z)) k = 6;
      }
    }
  }
  Put<int32_t>(block, 0x18, k);
  if (target == 0) {
    if (int8_t(flags) < 0) return false;
    if ((flags & 2) && p.isBuffered && p.kind == 1) return false;
    if (k == 1) return false;
    if (p.isBuffered && p.lockWindow) {
      if (const WamMove* m = MoveOf(s, p.move)) {
        if (!(e.AnimTime() >= p.lock.time)) {
          const uint64_t actor = e.ActorOf(p.target);
          if (!actor) {
            if (m->kind == p.kind) return false;
          } else {
            const Vec3 hp = e.HeroPosition();
            float ap[3];
            e.ActorPosition(actor, ap);
            const Vec3 n = Norm(Vec3{ap[0] - hp.x, ap[1] - hp.y, ap[2] - hp.z});
            if (Get<float>(block, 0xc) * n.z + Get<float>(block, 4) * n.x > e.facingLimit) return false;
          }
        }
      }
    }
  }
  if (!(flags >> 11 & 1) && (p.kind == 6 || p.kind == 1)) {
    if (target != 0) {
      TargetRecord(e.TargetPickerComponent(), target, 3, nullptr, e.gameMode, e.recordsOff);
    } else if (p.flags & 0x20) {
      uint8_t* tp = e.TargetPickerComponent();
      const AimRecord r = HeroAim(p, block, e);
      TargetRecord(tp, e.HeroHandle(), 3, r.b, e.gameMode, e.recordsOff);
    }
  }
  Context ctx;
  InitContext(ctx);
  e.UserContext(&p, ctx.b, block);
  e.TargetContext(&p, ctx.b + 0x70, block);
  GraphIds(p, ctx, block, e);
  if ((ctx.at<uint32_t>(0x30) & 0x100) && (ctx.at<uint32_t>(0xbc) & 0x200000)) return false;
  wam::Candidates c{};
  if (!CollectCandidates(p, c, ctx, block, e)) return false;
  uint32_t h = MoveAlloc(s, e);
  if (!h) throw std::logic_error("wam picker: the move pool is exhausted (0xfda130 returned 0; MSM2 crashes)");
  BuildMove(*MoveOf(s, h), c, block, ctx, e);
  h = FollowUps(p, ctx, block, h, e);
  h = KillingBlow(ctx, block, h, e);
  if (!ValidMove(p, ctx, h, e)) return false;
  const WamMove* m = MoveOf(s, h);
  if (!m) return false;
  q.move = h;
  const int32_t n = m->targetCount < 2 ? m->targetCount : 2;
  q.targetCount = n;
  for (int32_t i = 0; i < n; ++i) q.targets[i] = m->targets[i];
  q.aim = Get<uint32_t>(block, 0x24);
  FillResult(p, q, e);
  return true;
}

// ---- 0xfc8c70 ----------------------------------------------------------------------------------------------------

uint32_t NextMove(WamPicker& p, uint32_t h, WamPickerEngine& e) {
  WamSystem& s = e.System();
  const WamMove* m = MoveOf(s, h);
  if (!m || !m->node || !(m->node[0xe0] & 4)) return 0;
  uint8_t* node = m->node;
  uint8_t block[0x50];
  std::memcpy(block, m->query, 0x50);
  if (m->def[0x450]) {
    if (Get<int32_t>(block, 0x1c) == 0) Put<int32_t>(block, 0x20, ButtonKind(p, Get<int32_t>(block, 0x18), e));
    Put<Vec3>(block, 4, BlockDirection(p));
    Put<float>(block, 0x10, p.stickAmount);
    if (!(m->cbFn && e.MoveTargetCallback(*m, block))) {
      uint32_t out = 0;
      const uint32_t t = *e.TargetPick(&p, &out, block + 4, reinterpret_cast<uint32_t*>(block + 0x24), block + 0x28,
                                       block, reinterpret_cast<uint64_t*>(block + 0x30), 0);
      Put<uint32_t>(block, 0, t);
    }
  }
  block[0x48] = (p.flags & 2) ? 1 : InLockOn(p, m->kind, e.AnimTime()) ? 1 : 0;
  Context ctx;
  InitContext(ctx);
  e.UserContext(&p, ctx.b, block);
  e.TargetContext(&p, ctx.b + 0x70, block);
  GraphIds(p, ctx, block, e);
  wam::Candidates c{};
  if (Instance* in = e.GraphInstance(NodeGraph(node))) {
    ctx.at<int32_t>(0x20) = 3;
    RunFrom(*in, node, 0x28, ctx, c);
  }
  if (c.count <= 0) return 0;
  uint32_t h2 = MoveAlloc(s, e);
  if (!h2) throw std::logic_error("wam picker: the move pool is exhausted (0xfda130 returned 0; MSM2 crashes)");
  BuildMove(*MoveOf(s, h2), c, block, ctx, e);
  h2 = FollowUps(p, ctx, block, h2, e);
  h2 = KillingBlow(ctx, block, h2, e);
  if (WamMove* m2 = MoveOf(s, h2)) m2->flags |= 2;
  return ValidMove(p, ctx, h2, e) ? h2 : 0;
}

// ---- 0xfc7740 ----------------------------------------------------------------------------------------------------

bool PickerQuery(WamPicker& p, WamQuery& q, int32_t kind, int32_t button, uint64_t a5, uint32_t flags,
                 const uint64_t* graph, WamPickerEngine& e) {
  WamSystem& s = e.System();
  flags |= p.queryFlags;
  const uint32_t mk = flags & 0x70;
  if (mk != 0) {
    BufferAction(p, mk == 0x10 ? 1 : mk == 0x20 ? 4 : mk == 0x40 ? 6 : 0, e);
    const bool r = PickerPick(p, q, kind, button, a5, flags, graph, e);
    Restore(p);
    return r;
  }
  if (!(flags >> 10 & 1) && p.move != 0) {
    if (const WamMove* last = MoveOf(s, p.lastMove)) {
      BufferAction(p, last->kind, e);
      const uint32_t next = NextMove(p, p.lastMove, e);
      if (const WamMove* nm = MoveOf(s, next)) {
        q.move = next;
        const int32_t n = nm->targetCount < 2 ? nm->targetCount : 2;
        q.targetCount = n;
        for (int32_t i = 0; i < n; ++i) q.targets[i] = nm->targets[i];
        q.aim = Get<uint32_t>(nm->query, 0x24);
        FillResult(p, q, e);
        Restore(p);
        return true;
      }
      Restore(p);
    }
  }
  bool r = PickerPick(p, q, kind, button, a5, flags, graph, e);
  if (r || !p.isBuffered || !(SlotFlags(p, p.buffered) & 1)) return r;
  const int32_t linked = SlotLinked(p, p.buffered);
  if (!(SlotTaken(p, linked) < SlotDown(p, p.buffered))) return r;
  WamQuery q2;
  std::memcpy(&q2, &q, sizeof q2);
  q2.move = 0;
  const int32_t n = q.targetCount < 2 ? q.targetCount : 2;
  q2.targets[0] = q2.targets[1] = 0;
  q2.targetCount = n;
  for (int32_t i = 0; i < n; ++i) q2.targets[i] = q.targets[i];
  BufferAction(p, linked, e);
  const bool r2 = PickerPick(p, q2, kind, button, a5, flags, graph, e);
  Restore(p);
  if (!r2) return r;
  const int32_t n2 = q2.targetCount < 2 ? q2.targetCount : 2;
  q.move = q2.move;
  q.tag = q2.tag;
  q.time = q2.time;
  q.targetCount = n2;
  for (int32_t i = 0; i < n2; ++i) q.targets[i] = q2.targets[i];
  std::memcpy(reinterpret_cast<uint8_t*>(&q) + 0x18, reinterpret_cast<const uint8_t*>(&q2) + 0x18, 0x70);
  return true;
}

// ---- 0xfca200 and its lock-on ---------------------------------------------------------------------------------------

void LockOnEntry(state::WamLockOn* lock, WamPicker& p, uint32_t h, uint32_t anim, WamPickerEngine& e) {
  if (!lock) return;
  (void)p;
  lock->move = 0;
  const uint32_t a = anim == 0 ? e.CurrentAnim() : e.AcquireAnim(anim);
  const uint64_t asset = e.AnimAsset(a);
  if (!asset) return;
  e.AnimConfigBegin(asset);
  const float f1 = e.AnimConfigFloat(0xa94d2cc3);
  const float f2 = e.AnimConfigFloat(0x162be276);
  const float f3 = e.AnimConfigFloat(0x7eff416);
  const float f4 = e.AnimConfigFloat(0x3bff28c9);
  const float early = f4 < 0.0f ? 1e30f : f4;
  float lo = f1;
  if (!(f1 >= 0.0f)) {
    if (!(f2 >= 0.0f) && !(f3 >= 0.0f)) {
      if (anim != 0) e.ReleaseAnim(a);
      return;
    }
    bool combo = false;
    if (const WamMove* m = MoveOf(e.System(), h))
      combo = ((m->flags & 4) ? reinterpret_cast<const uint8_t*>(m)[0x194] : m->def[0x2c4]) != 0;
    bool ranged = false;
    if (!combo) {
      const float r = e.AnimConfigRange(asset, 0x5c8c0ec0);
      if (r >= 0.0f) {
        lo = MaxSS(r - 0.1f, 0.1f);
        ranged = true;
      }
    }
    if (!ranged) lo = f3 > 0.0f ? MaxSS(f3 - 0.3f, 0.1f) : 0.3f;
  }
  float to = f2;
  if (!(f2 >= 0.0f)) to = MaxSS(early, lo);
  float time = f3;
  if (!(f3 >= 0.0f)) time = MaxSS(to, lo);
  lock->move = h;
  lock->follow = !(f3 >= 0.0f);
  lock->from = lo;
  lock->to = to;
  lock->time = time;
  if (anim != 0) e.ReleaseAnim(a);
}

bool LockOnRequest(WamPicker& p, const WamAttackTiming* timing, uint32_t h, WamPickerEngine& e) {
  (void)p;
  if (!timing) return false;
  const WamMove* m = MoveOf(e.System(), h);
  if (!m) return false;
  const float a = timing->anticipation, d = timing->recovery, c = timing->toCombo;
  float b = timing->action;
  if (!(a > 0.0f) && !(b > 0.0f) && !(d > 0.0f)) return false;
  const uint32_t anim = Get<uint32_t>(m->variety, 0x14);
  const uint32_t ah = e.AcquireAnim(anim);
  const uint64_t asset = e.AnimAsset(ah);
  if (!asset) return false;
  e.AnimConfigBegin(asset);
  const float e1 = e.AnimConfigFloat(0x841294e0);
  const float e2 = e.AnimConfigFloat(0x5c8c0ec0);
  const float e3 = e.AnimConfigFloat(0x7eff416);
  float e4 = e.AnimConfigFloat(0x3bff28c9);
  if (!(e4 >= 0.0f)) e4 = e.AnimLength(asset);
  // The request (0x108, 0xfc5430): the anim, the count, 8 sections {tag, u8, -, from, to, value, 0, 0} (each section's
  // +5..+7 the original's stack leftovers, 0 here).
  uint8_t req[0x108] = {};
  for (int k = 0; k < 8; ++k) {
    Put<float>(req, 8 + 0x20 * size_t(k) + 8, -1e30f);
    Put<float>(req, 8 + 0x20 * size_t(k) + 0xc, 1e30f);
    Put<float>(req, 8 + 0x20 * size_t(k) + 0x10, 1.0f);
  }
  Put<uint32_t>(req, 0, anim);
  int32_t n = 0;
  auto add = [&](uint32_t tag, float from, float to, float value) {
    if (n >= 8) return;
    uint8_t* s = req + 8 + 0x20 * size_t(n);
    Put<uint32_t>(s, 0, tag);
    Put<float>(s, 8, from);
    Put<float>(s, 0xc, to);
    Put<float>(s, 0x10, value);
    ++n;
  };
  float t = 0.0f;
  // 0xfc5b82..0xfc5c5c, as the branches run.
  bool atB = false, atBd = false, maxE2 = false;
  if (a > 0.0f) {
    if (e1 > 0.0f) {
      add(0x26270aa, 0.0f, e1, a);
      t = e1;
      atB = true;
    } else if (!(b > 0.0f)) {
      maxE2 = true;
    } else if (e1 >= 0.0f) {
      atBd = true;
    } else {
      b = b + a;
      atB = true;
    }
  } else if (a >= 0.0f) {
    atB = true;
  } else if (!(b > 0.0f)) {
    maxE2 = true;
  } else {
    if (e1 > 0.0f) t = e1;
    atBd = true;
  }
  if (atB) {
    if (b > 0.0f) atBd = true;
    else maxE2 = true;
  }
  if (atBd) {
    if (e2 > 0.0f) {
      add(0x79b4c2f5, t, e2, b);
      t = MaxSS(e2, e2);
    }
  } else if (maxE2 && e2 > 0.0f) {
    t = MaxSS(t, e2);
  }
  if (c > 0.0f) {
    if (e3 > 0.0f) {
      add(0x486a219a, t, e3, c);
      t = e3;
    }
  } else if (e3 > 0.0f) {
    t = MaxSS(t, e3);
  }
  if (d > 0.0f && e4 > 0.0f) add(0x9422eb9, t, e4, d);
  Put<int32_t>(req, 4, n);
  e.AnimRequest(req);
  e.ReleaseAnim(ah);
  return true;
}

// ---- 0xfca0b0 ----------------------------------------------------------------------------------------------------

void PickerMoveEnd(WamPicker& p, WamPickerEngine& e) {
  WamSystem& s = e.System();
  if (const uint8_t* c = e.HeroComponentAe905c0()) {
    uint32_t* held;
    if (Get<int32_t>(c, 0x1184) < 0) {
      const uint32_t v = p.hitMove;
      MoveRelease(s, p.prevMove);
      p.prevMove = v;
      held = &p.prevMove;
    } else {
      const uint32_t v = p.lastMove;
      MoveRelease(s, p.prevMove);
      p.prevMove = v;
      MoveAddRef(s, p.prevMove);
      const uint32_t w = p.lastMove;
      MoveRelease(s, p.hitMove);
      p.hitMove = w;
      held = &p.hitMove;
    }
    MoveAddRef(s, *held);
  }
  if (uint8_t* lc = e.LockComponent()) Put<uint32_t>(lc, 0x58, 0);  // 0xfab1e0
  RemoveTags(p, e.ActorOf(p.target), e);
  MoveRelease(s, p.lastMove);
  p.lastMove = 0;
  MoveRelease(s, p.move);
  p.flags &= 0xfd;
  p.target = 0;
  p.move = 0;
  p.lock.move = 0;
  TransitionWindowInit(p.window, -1.0f);
  p.comboTime = 0.0;
}

void RemoveTags(WamPicker& p, uint64_t targetActor, WamPickerEngine& e) {
  WamSystem& s = e.System();
  if (const WamMove* m = MoveOf(s, p.tagMove)) {
    e.ComboTagsRemove(&m->heroTags);
    if (targetActor) e.TargetComboTagsRemove(targetActor, &m->targetTags);
    MoveRelease(s, p.tagMove);
    p.tagMove = 0;
  }
}

void ApplyTags(WamPicker& p, uint32_t h, uint64_t targetActor, WamPickerEngine& e) {
  WamSystem& s = e.System();
  RemoveTags(p, targetActor, e);
  if (const WamMove* m = MoveOf(s, h)) {
    e.ComboTagsAdd(&m->heroTags);
    if (targetActor) e.TargetComboTagsAdd(targetActor, &m->targetTags);
    MoveRelease(s, p.tagMove);
    p.tagMove = h;
    MoveAddRef(s, p.tagMove);
  }
}

void LockComponentStart(uint8_t* c, uint32_t h, WamSystem& s) {
  if (Get<int32_t>(c, 0x4c) == 1) {
    const WamMove* m = MoveOf(s, h);
    if (m && ((uint32_t(m->kind) - 1) & 0xfffffffd) == 0 && !(m->selector >> 10 & 1)) {
      // +0x60 takes 0xc10e6f4 and is cleared again below.
      Put<uint32_t>(c, 0x64, 0);
      Put<uint64_t>(c, 0x50, 0);
      Put<int32_t>(c, 0x4c, 2);
    }
  }
  if (Get<int32_t>(c, 0x4c) != 2) return;
  Put<uint32_t>(c, 0x58, h);
  Put<uint64_t>(c, 0x68, 0);
  Put<uint32_t>(c, 0x60, 0);
}

void PickerStart(WamPicker& p, uint32_t h, WamPickerEngine& e) {
  WamSystem& s = e.System();
  p.lock.move = 0;
  WamMove* m = MoveOf(s, h);
  if (!m) return;
  const double now = e.now;
  if (!(m->flags & 2) && p.isBuffered) {
    SetSlotTaken(p, p.buffered, now);
    if (SlotFlags(p, p.buffered) & 1) SetSlotTaken(p, SlotLinked(p, p.buffered), now);
  }
  const uint32_t anim = Get<uint32_t>(m->variety, 0x14);
  LockOnEntry(&p.lock, p, h, 0, e);
  bool requested = false;
  if (!e.noAttackTiming && MoveOf(s, h)) {
    const WamMove* m2 = MoveOf(s, h);
    if (m2 && m2->node)
      if (Instance* in = e.GraphInstance(NodeGraph(m2->node))) {
        // 0xfcca00: fires the action's AttackTiming output (+0x30) and runs the queue once (0xfccbf0, Run without inserts)
        // with the timing context (data object +0xb8: {hero handle, move}, +0xc0: {result byte, the timing request}).
        WamAttackTiming timing{};
        const uint32_t who[2] = {e.HeroHandle(), h};
        uint8_t result[0x10] = {};
        Put<WamAttackTiming*>(result, 8, &timing);
        Context tctx;
        std::memset(tctx.b, 0, sizeof tctx.b);
        const AttackTimingRun run{who, result, &e};
        std::memcpy(tctx.b, &run, sizeof run);
        wam::Candidates none{};
        RunFrom(*in, m2->node, 0x30, tctx, none);
        if (result[0] && LockOnRequest(p, &timing, h, e)) requested = true;
      }
  }
  if (!requested) e.AnimPlay(anim);
  const uint32_t t = m->targetCount > 0 ? m->targets[0] : 0;
  ApplyTags(p, h, e.ActorOf(t), e);
  MoveRelease(s, p.move);
  p.move = h;
  MoveAddRef(s, p.move);
  MoveRelease(s, p.lastMove);
  p.lastMove = h;
  MoveAddRef(s, p.lastMove);
  p.target = m->targetCount > 0 ? m->targets[0] : 0;
  p.lastKind = m->kind == -1 ? 0 : m->kind;
  p.started = now;
  p.startClock = e.ActorClock();
  p.resultTag = 0xe819c15e;
  p.flags |= 0x11;
  p.comboTime = 0;
  if (!(m->flags & 2)) p.isBuffered = 0;
  VarietyStarted(s, m->variety, e);
  if (uint8_t* c = e.LockComponent()) LockComponentStart(c, h, s);
}

}  // namespace msm2::wam
