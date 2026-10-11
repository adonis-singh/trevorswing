// SyncedAnimManagerGame's own virtuals (the manager's +0x50, +0x58, +0x60): vf10 0x16ec2b0, vf11 0x16ec510, vf12 0x16ec580,
// and the participant offset 0x36a09c0 vf10 uses. Float operations are the disassembly's, in its operand order; the engine
// calls are SyncedEnv calls, each in the order the exe makes it.
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

sf Abs(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) & 0x7fffffffu); }  // vandps with 0x52f5ab0
constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980 at run time
constexpr uint32_t kHeightComponent = 0xb87e170;  // the entity component vf10 writes the height step to (+0x74)

template <class T> T Load(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}

// The component of a class on an entity: its table when the entity's selector (+0x88) is above 0, else its list.
void* FindComponent(const uint8_t* ent, uint32_t cls, SyncedEnv& env) {
  return Load<uint16_t>(ent + 0x88) > 0 ? env.ComponentFromTable(ent + 0x80, cls) : env.ComponentFromList(ent + 0x58, cls);
}

}  // namespace

// 0x36a09c0
Vec3 ParticipantOffset(const SyncedAnimManager& m, uint32_t id, const Vec3* alt, Vec3* point, SyncedEnv& env) {
  const Vec3 none = {0.0f, 0.0f, 0.0f};
  if (m.count < 2) return none;
  const Participant* rec = nullptr;
  for (const Participant* p = m.part; p != m.part + m.count; ++p)
    if (p->id == id) {
      rec = p;
      break;
    }
  if (rec == nullptr) return none;
  const uint8_t* const ent = env.Entity(&rec->id);
  if (ent == nullptr) return none;
  const Vec3 v = alt != nullptr ? *alt : Vec3{rec->locator0.r[3].x, rec->locator0.r[3].y, rec->locator0.r[3].z};
  // the offset of v turned by the first participant's placed transform (no translation)
  const Mat4& X = m.part[0].xformCopy;
  const sf vx = v.x, vy = v.y, vz = v.z;
  const sf rx = (vy * sf(X.r[1].x) + vx * sf(X.r[0].x)) + vz * sf(X.r[2].x);
  const sf ry = (vy * sf(X.r[1].y) + vx * sf(X.r[0].y)) + vz * sf(X.r[2].y);
  const sf rz = (vy * sf(X.r[1].z) + vx * sf(X.r[0].z)) + vz * sf(X.r[2].z);
  // the participant's local point through the entity's actor object transform (the object starts with a Mat4)
  const uint8_t* const obj = Load<const uint8_t*>(ent);
  const Mat4 M = obj != nullptr ? Load<Mat4>(obj) : kIdentity;
  const sf dx = rec->localPoint.x, dy = rec->localPoint.y, dz = rec->localPoint.z;
  const sf ux = (dy * sf(M.r[1].x) + dx * sf(M.r[0].x)) + (dz * sf(M.r[2].x) + sf(M.r[3].x));
  const sf uy = (dy * sf(M.r[1].y) + dx * sf(M.r[0].y)) + (dz * sf(M.r[2].y) + sf(M.r[3].y));
  const sf uz = (dy * sf(M.r[1].z) + dx * sf(M.r[0].z)) + (dz * sf(M.r[2].z) + sf(M.r[3].z));
  const Vec3 pos = env.ActorPosition(m);
  const sf a = ux - sf(pos.x), b = uy - sf(pos.y), c = uz - sf(pos.z);
  if (point != nullptr) *point = {float(ux), float(uy), float(uz)};
  return {float(rx - a), float(ry - b), float(rz - c)};
}

// 0x16ec2b0, after the base's 0x369c530 (the translation's y from xform when the project flag is 0)
void OnParticipant(SyncedAnimManager& m, Participant& rec, SyncedEnv& env) {
  if (m.project == 0) rec.xformCopy.r[3] = {rec.xformCopy.r[3].x, rec.xform.r[3].y, rec.xformCopy.r[3].z, 1.0f};
  if (m.c9c == 0 || m.project != 0 || m.reqKind == 0 || rec.kind != 0 || m.count <= 1) return;
  const Participant& host = *reinterpret_cast<const Participant*>(m.raw + offsetof(SyncedAnimManager, part) + 0x344 * int64_t(m.hostIndex));
  const sf dt = env.StateDt(m);
  const Vec3 off = ParticipantOffset(m, host.id, nullptr, nullptr, env);
  const sf negY = -sf(off.y);
  const sf d1 = sf(host.xform.r[3].y) - sf(host.locator2.r[3].y);
  const sf d2 = sf(rec.xform.r[3].y) - sf(rec.locator2.r[3].y);
  // vcmpless 0, v: an ordered 0 <= v selects +1, else -1
  const auto sign = [](sf v) { return sf(0.0f) <= v ? 1.0f : -1.0f; };
  const float sa = sign(negY), sb = sign(d1), sc = sign(d2);
  const sf limit = Abs(negY);
  const sf g1 = sa == sb ? Abs(d1) : sf(0.0f);
  const sf g2 = sa == sc ? Abs(d2) : sf(0.0f);
  const sf step = (g2 + g1) + dt * sf(2.5f);  // .rdata 0x530c298
  const sf ca4 = m.ca4;
  m.ca4 = float(Abs(step) + ca4);
  const sf stepped = fmin_sse(ca4 + step, limit);
  const sf rate = m.ca0 != 0 ? sf(rec.rates[0]) : sf(1.0f);
  const sf adjust = (rate * stepped) * sf(sa);
  rec.xformCopy.r[3] = {rec.xformCopy.r[3].x, float(adjust + sf(rec.xformCopy.r[3].y)), rec.xformCopy.r[3].z, 1.0f};
  m.ca8 = float(adjust);
  if (m.c9d == 0) return;
  const uint8_t* const ent = env.Entity(&rec.id);
  if (ent == nullptr) return;
  if (uint8_t* const comp = static_cast<uint8_t*>(FindComponent(ent, kHeightComponent, env))) __builtin_memcpy(comp + 0x74, &m.ca8, 4);
}

// 0x16ec510
bool ParticipantReady(SyncedAnimManager&, const uint8_t* ent, SyncedEnv& env) {
  if (ent == nullptr) return false;
  constexpr uint32_t kClass = 0xc247f40;
  void* const comp = Load<uint16_t>(ent + 0x88) > 0 ? env.ComponentFromTable(ent + 0x80, kClass) : env.ComponentFromListB(ent + 0x58, kClass);
  if (comp == nullptr) return false;
  void* const key = env.E3f6410();
  return env.E3675a90(comp, key) != nullptr;
}

// 0x16ec580
void AdjustParticipant(SyncedAnimManager& m, const uint8_t* ent, Participant& rec, SyncedEnv& env) {
  const auto find = [&](uint32_t cls) { return FindComponent(ent, cls, env); };
  Vec4& pos = rec.xform.r[3];
  Vec3& shift = rec.shift;
  const sf zero = 0.0f;
  // the ground component: the height under the participant (0xfaa950) lifts the shift, and mode 2 puts the translation level with the locator
  if (void* const c = find(0xb215ce0)) {
    const uint32_t mode = uint32_t(m.c94);
    if ((mode & 0xfffffffcu) == 0 && mode != 1) {
      float h = 0.0f;
      if (env.Faa950(c, &h)) shift.y = float(sf(h) + sf(shift.y));
    }
    if (m.c94 == 2) pos = {pos.x, rec.locator2.r[3].y, pos.z, 1.0f};
  }
  if (void* const c = find(0xae90720)) {
    const Vec3 in = {float((sf(shift.x) + sf(pos.x)) - sf(rec.locator2.r[3].x)), float((sf(pos.y) + sf(shift.y)) - sf(rec.locator2.r[3].y)),
                     float((sf(pos.z) + sf(shift.z)) - sf(rec.locator2.r[3].z))};
    const float f = env.E28a5370(m.owner);
    const Vec3 out = env.Afa230(c, f, in);
    shift = {float((sf(out.x) - sf(in.x)) + sf(shift.x)), float((sf(out.y) - sf(in.y)) + sf(shift.y)),
             float((sf(out.z) - sf(in.z)) + sf(shift.z))};
  }
  bool second = true;  // the 0xae76ea0 component's push: skipped when the 0xb1e7120 lookup fails after the time test
  if (!(sf(rec.times[2]) > sf(rec.clipLimit)) && find(0xb1e7120) == nullptr) second = false;
  if (second) {
    if (void* const c = find(0xae76ea0)) {
      const Vec3 g = env.E9d9a60(c);
      const sf eps = 9.99999974737875e-05f;  // .rdata 0x52f7dd4
      if (Abs(g.x) > eps || Abs(g.y) > eps || Abs(g.z) > eps) {
        const sf dx = sf(pos.x) - sf(rec.locator2.r[3].x);
        const sf dy = sf(pos.y) - sf(rec.locator2.r[3].y);
        const sf dz = sf(pos.z) - sf(rec.locator2.r[3].z);
        const sf gx = g.x, gy = g.y, gz = g.z;
        const sf mx = fmax_sse(fmax_sse(Abs(gz), Abs(gy)), Abs(gx));
        sf nx = gx, ny = gy, nz = gz;
        if (mx > zero) {
          const sf s = sf(1.0f) / mx;
          const sf y = gy * s, z = gz * s, x = gx * s;
          const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
          nx = k * x, ny = k * y, nz = k * z;
        }
        const sf d = (ny * dy + nx * dx) + nz * dz;
        shift = {float((sf(shift.x) - d * nx) + gx), float((sf(shift.y) - d * ny) + gy), float((sf(shift.z) - d * nz) + gz)};
      }
    }
  }
  // the 0xc247f40 component: a point from its state, added to the translation
  constexpr uint32_t kClass = 0xc247f40;
  if (void* const c = Load<uint16_t>(ent + 0x88) > 0 ? env.ComponentFromTable(ent + 0x80, kClass) : env.ComponentFromListB(ent + 0x58, kClass)) {
    void* const key = env.E3675360();
    if (void* const q = env.E3675a90(c, key)) {
      Vec3 w = {0.0f, 0.0f, 0.0f};
      if (env.E3674f80(q, Load<uint32_t>(env.E3f68c0() + 0xc))) {
        w = env.E8a2e70(q);
      } else if (env.E3674f80(q, Load<uint32_t>(env.E3f5ba0() + 0xc))) {
        if (const uint8_t* const k = static_cast<const uint8_t*>(find(0xc22b320))) {
          const Vec3 v = Load<Vec3>(k + 0x2d4), a = Load<Vec3>(k + 0x3c4), b = Load<Vec3>(k + 0x304);
          w = {float((sf(v.x) - sf(a.x)) - sf(b.x)), float((sf(v.y) - sf(a.y)) - sf(b.y)), float((sf(v.z) - sf(a.z)) - sf(b.z))};
        }
      }
      pos = {float(sf(w.x) + sf(pos.x)), float(sf(w.y) + sf(pos.y)), float(sf(w.z) + sf(pos.z)), 1.0f};
    }
  }
  // the host's own participant, with its two components resolved: the translation moves by the engine's blend
  if (m.kind == 0 || m.kind == 1) {
    const Participant& host = *reinterpret_cast<const Participant*>(m.raw + offsetof(SyncedAnimManager, part) + 0x344 * int64_t(m.hostIndex));
    if (host.id == rec.id) {
      const uint8_t* const h1 = static_cast<const uint8_t*>(env.Resolve(&rec.handles[0]));
      const uint8_t* const h2 = static_cast<const uint8_t*>(env.Resolve(&rec.handles[1]));
      if (h1 != nullptr && h2 != nullptr && (Load<uint32_t>(h1 + 0x4c + 0x108) & 0x3c00) != 0) {
        const uint32_t y = Load<uint32_t>(h2 + 0x50);
        const uint64_t x = env.E354cbb0(const_cast<uint8_t*>(h2));
        const Vec3 o = env.E3f8490({rec.locator2.r[3].x, rec.locator2.r[3].y, rec.locator2.r[3].z}, {pos.x, pos.y, pos.z}, x, y);
        pos = {o.x, o.y, o.z, 1.0f};
      }
    }
  }
}

}  // namespace msm2::syncanim
