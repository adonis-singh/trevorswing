#include "oracle.h"

#include <sys/mman.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ts {

namespace {

constexpr uint64_t kArena = 0x300000000ull, kArenaSize = 0x20000;

// RVAs (docs/re/swing-physics.md).
constexpr uint64_t kPhysics = 0x1334640, kFloorPoint = 0xf0baa0, kGroundHeight = 0x145eda0,
                   kPlatVel = 0x145d7f0, kPlatDisp = 0x145e2e0, kSendMsg = 0x2a3eea0, kActorId = 0x29ba730,
                   kProcessor = 0x119f3f0, kNow = 0xc10e6e0;

QueryReplay g_replay;
MotionReplay g_mreplay;

// Messages handed out by stub_sendmsg since the last run_original_physics, with the value argument.
struct Msg {
  alignas(16) uint8_t buf[0x400];
  float value;
};
std::vector<Msg> g_msgs(64);
size_t g_nmsg = 0;

#define MS __attribute__((ms_abi))

MS bool stub_floorpoint(const float*, float* hit, int, void*) {
  auto& r = g_replay;
  if (r.fp >= r.c->floorpoint.size()) { r.errors++; return false; }
  auto& q = r.c->floorpoint[r.fp++];
  std::memcpy(hit, q.pos.data(), 12);
  return q.hit;
}

MS float stub_groundheight(const float* p) {
  auto& r = g_replay;
  if (r.gh >= r.c->groundheight.size()) { r.errors++; return -1e30f; }
  if (std::memcmp(p, r.c->groundheight_pos[r.gh].data(), 12) != 0) r.errors++;
  return r.c->groundheight[r.gh++];
}

MS float* stub_platvel(float* out, void*, const float*, const float*) {
  auto& r = g_replay;
  if (r.pv >= r.c->platvel.size()) { r.errors++; std::memset(out, 0, 12); return out; }
  std::memcpy(out, r.c->platvel[r.pv++].data(), 12);
  return out;
}

MS float* stub_platdisp(float* out, void*, const float*, const float* disp) {
  auto& r = g_replay;
  if (r.pd >= r.c->platdisp.size()) { r.errors++; std::memcpy(out, disp, 12); return out; }
  std::memcpy(out, r.c->platdisp[r.pd++].data(), 12);
  return out;
}

MS float stub_cam(void*) {
  auto& r = g_replay;
  if (r.cam >= r.c->cam.size()) { r.errors++; return 0.f; }
  return r.c->cam[r.cam++];
}

// 0x2a3eea0(queue, hash, actor id, 0, 0, 0, 0, 0, 1, value, value, 0, 0) -> message
MS void* stub_sendmsg(void*, uint32_t hash, uint32_t, uint32_t, uint32_t, uint8_t, uint64_t, uint32_t, uint8_t,
                      float value, float value2, uint64_t, uint64_t) {
  // 0x133c7e0 pitch category messages
  if (hash == 0xb0a6aa82u || hash == 0xf0651261u || hash == 0x1dfd3d84u || hash == 0x32177c49u) {
    alignas(16) static uint8_t buf[0x400];
    g_mreplay.sent.push_back(hash);
    return buf;
  }
  if (hash != 0xb63ed3a3u || std::memcmp(&value, &value2, 4) != 0 || g_nmsg == g_msgs.size()) {
    std::fprintf(stderr, "oracle: unexpected message 0x%08x\n", hash);
    std::abort();
  }
  Msg& m = g_msgs[g_nmsg++];
  std::memset(m.buf, 0, sizeof m.buf);
  m.value = value;
  return m.buf;
}
MS uint32_t* stub_actorid(void*, uint32_t* out) { *out = 0; return out; }
MS void* stub_processor(void*) { return physics_world().proc; }

// UpdateMotion's stubbed calls (tests/swing/motion_case.h), answered in call order.
constexpr uint64_t kMotion = 0x133b2b0, kSetMatrix = 0x2cf66b0, kVolume = 0x1007ee0, kGravScale = 0x1468b90,
                   kCollider = 0x14684c0, kStickWorld = 0x144e060, kStickTurn = 0x1457950,
                   kStickPlat = 0x145d140, kStickOvr = 0x145e9d0, kStickClamp = 0x145f1f0,
                   kGameSetting = 0x3603c70, kFaceReq = 0x28c8f30, kCamTurn = 0x1060cd0, kPostMsg = 0x3678bf0,
                   kMsgSlot = 0x3093b20, kFlagC279a63 = 0xc279a63;

template <class T>
const T* next(const std::vector<T>& v, size_t& i) {
  if (i >= v.size()) {
    g_mreplay.errors++;
    return nullptr;
  }
  return &v[i++];
}

// Transform::SetMatrix(xf, m, scale) without the scaled-transform branch (xf+0x5f == 1) and dirty tracking.
MS void stub_setmatrix(float* xf, const float* m, void*) {
  std::memcpy(xf, m, 64);
  xf[3] = xf[7] = xf[11] = 0.0f;
  xf[15] = 1.0f;
}
MS uint64_t stub_volume(const float*) {
  auto* v = next(g_mreplay.c->volume, g_mreplay.volume);
  return v ? *v : 0;
}
MS bool stub_gravscale(void*, float* f71c, float* f720) {
  auto* v = next(g_mreplay.c->gravscale, g_mreplay.gravscale);
  *f71c = v ? *v : 0.0f;
  *f720 = 1.0f;
  return true;
}
MS void stub_collider(uint8_t* col, float) {
  auto* v = next(g_mreplay.c->collider, g_mreplay.collider);
  if (v) std::memcpy(col, v->data(), v->size());
}
MS float* stub_cammatrix(void*, float* out) {
  auto* v = next(g_mreplay.c->cam_matrix, g_mreplay.cam_matrix);
  if (v) std::memcpy(out, v->data(), 64);
  return out;
}
MS float* stub_stickworld(float* out, void*, float* mag, float* ang) {
  auto* v = next(g_mreplay.c->stick, g_mreplay.stick);
  if (!v) return out;
  std::memcpy(out, v->dir.data(), 12);
  *mag = v->mag;
  *ang = v->ang;
  return out;
}
MS float* stub_stickturn(float* out, const float*, const float*, float) {
  auto* v = next(g_mreplay.c->stickturn, g_mreplay.stickturn);
  if (v) std::memcpy(out, v->data(), 12);
  return out;
}
MS float* stub_stickplat(void*, float* out, const float*) {
  auto* v = next(g_mreplay.c->stickplat, g_mreplay.stickplat);
  if (v) std::memcpy(out, v->data(), 12);
  return out;
}
MS bool stub_stickovr(void*, float* stick) {
  auto* v = next(g_mreplay.c->stickovr, g_mreplay.stickovr);
  if (!v) return false;
  if (v->hit) std::memcpy(stick, v->dir.data(), 12);
  return v->hit;
}
MS void stub_stickclamp(void*, float* stick, float, bool) {
  auto* v = next(g_mreplay.c->stickclamp, g_mreplay.stickclamp);
  if (v) std::memcpy(stick, v->data(), 12);
}
MS float stub_gamesetting(void*, const uint32_t* key) {
  auto* v = next(g_mreplay.c->setting, g_mreplay.setting);
  if (!v) return 0.0f;
  if (*key != v->key) g_mreplay.errors++;
  return v->value;
}
MS bool stub_facereq(void*, float* dir, void*) {
  auto* v = next(g_mreplay.c->facereq, g_mreplay.facereq);
  if (!v) return false;
  std::memcpy(dir, v->dir.data(), 12);
  return v->r;
}
MS void stub_camturn(void*, float, float) {
  if (g_mreplay.camturn++ >= g_mreplay.c->camturn) g_mreplay.errors++;
}
MS void stub_postmsg(void*, const uint8_t* msg) {
  std::memcpy(g_mreplay.msg, msg, sizeof g_mreplay.msg);
  g_mreplay.posted++;
}
MS void* stub_memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }

}  // namespace

void MotionReplay::reset(const MotionCase* cs) {
  *this = MotionReplay{};
  c = cs;
}

int MotionReplay::leftover() const {
  return (int)(c->cam_matrix.size() - cam_matrix) + (int)(c->stick.size() - stick) +
         (int)(c->stickturn.size() - stickturn) + (int)(c->stickplat.size() - stickplat) +
         (int)(c->stickovr.size() - stickovr) + (int)(c->stickclamp.size() - stickclamp) +
         (int)(c->setting.size() - setting) + (int)(c->volume.size() - volume) +
         (int)(c->gravscale.size() - gravscale) + (int)(c->collider.size() - collider) +
         (int)(c->facereq.size() - facereq) + (int)(c->camturn - camturn);
}

MotionReplay& motion_replay() { return g_mreplay; }

int QueryReplay::leftover() const {
  return (int)(c->floorpoint.size() - fp) + (int)(c->groundheight.size() - gh) + (int)(c->platvel.size() - pv) +
         (int)(c->platdisp.size() - pd) + (int)(c->cam.size() - cam);
}

QueryReplay& query_replay() { return g_replay; }

Oracle& Oracle::get() {
  static Oracle* o = [] {
    auto* o = new Oracle;
    std::string home = std::getenv("HOME");
    o->exe = PeImage::load(home + "/Games/MSM2/Spider-Man2.exe");
    o->ucrt = PeImage::load(home + "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    for (auto& [key, slot] : o->exe.iat) {
      auto bang = key.find('!');
      std::string dll = key.substr(0, bang), name = key.substr(bang + 1);
      if (dll.rfind("api-ms-win-crt-math", 0) == 0 && o->ucrt.exports.count(name))
        *reinterpret_cast<uint64_t*>(slot) = o->ucrt.exports.at(name);
    }
    auto& e = o->exe;
    e.patch_jump(kFloorPoint, (void*)&stub_floorpoint);
    e.patch_jump(kGroundHeight, (void*)&stub_groundheight);
    e.patch_jump(kPlatVel, (void*)&stub_platvel);
    e.patch_jump(kPlatDisp, (void*)&stub_platdisp);
    e.patch_jump(kSendMsg, (void*)&stub_sendmsg);
    e.patch_jump(kActorId, (void*)&stub_actorid);
    e.patch_jump(kProcessor, (void*)&stub_processor);
    e.patch_jump(kSetMatrix, (void*)&stub_setmatrix);
    e.patch_jump(kVolume, (void*)&stub_volume);
    e.patch_jump(kGravScale, (void*)&stub_gravscale);
    e.patch_jump(kCollider, (void*)&stub_collider);
    e.patch_jump(kStickWorld, (void*)&stub_stickworld);
    e.patch_jump(kStickTurn, (void*)&stub_stickturn);
    e.patch_jump(kStickPlat, (void*)&stub_stickplat);
    e.patch_jump(kStickOvr, (void*)&stub_stickovr);
    e.patch_jump(kStickClamp, (void*)&stub_stickclamp);
    e.patch_jump(kGameSetting, (void*)&stub_gamesetting);
    e.patch_jump(kFaceReq, (void*)&stub_facereq);
    e.patch_jump(kCamTurn, (void*)&stub_camturn);
    e.patch_jump(kPostMsg, (void*)&stub_postmsg);
    e.set_import("vcruntime140.dll!memcpy", (void*)&stub_memcpy);
    return o;
  }();
  return *o;
}

PhysicsWorld& physics_world() {
  static PhysicsWorld* w = [] {
    void* a = mmap(reinterpret_cast<void*>(kArena), kArenaSize, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (a != reinterpret_cast<void*>(kArena)) { std::fprintf(stderr, "oracle: arena mmap failed\n"); std::abort(); }
    auto* w = new PhysicsWorld;
    auto p = [](uint64_t off) { return reinterpret_cast<uint8_t*>(kArena + off); };
    w->drv = p(0x0000);
    w->cache = p(0x1000);
    w->trk = p(0x2000);
    w->mover = p(0x3000);
    w->camera = p(0x4000);  // vtable at +0x4400
    w->player = p(0x5000);
    w->cfgtab = p(0x5100);
    w->swcfg0 = p(0x6000);
    w->swcfg1 = p(0x8000);
    w->actor = p(0xa000);
    w->actorxf = p(0xa100);
    w->proc = p(0xb000);
    w->plat = p(0xd000);
    return w;
  }();
  return *w;
}

uint64_t rebase_trk(const PhysicsCase& c, uint64_t game_ptr, const PhysicsWorld& w) {
  uint64_t game_trk = at<uint64_t>(c.cache, 0x250);
  return reinterpret_cast<uint64_t>(w.trk) + (game_ptr - game_trk);
}

void PhysicsWorld::load(const PhysicsCase& c) {
  std::memset(reinterpret_cast<void*>(kArena), 0, kArenaSize);
  auto put = [](uint8_t* dst, const std::vector<uint8_t>& src) { std::memcpy(dst, src.data(), src.size()); };
  auto setp = [](uint8_t* obj, size_t off, const void* p) { std::memcpy(obj + off, &p, 8); };
  put(drv, c.drv);
  put(cache, c.cache);
  put(trk, c.trk);
  put(mover, c.mover);
  put(swcfg0, c.swcfg0);
  put(swcfg1, c.swcfg1);
  put(actor, c.actor);
  put(actorxf, c.actorxf);
  std::memcpy(camera + 0x14c, c.camhint_pre.data(), 16);
  setp(camera, 0, camera + 0x400);
  setp(camera + 0x400, 0xa0, (void*)&stub_cam);
  setp(player, 0x48, cfgtab);
  setp(cfgtab, 0x5f8, swcfg0);
  setp(cfgtab, 0x618, swcfg1);
  setp(actor, 0, actorxf);
  setp(drv, 0x10, actor);
  setp(drv, 0x128, cache);
  for (size_t off : {0x398, 0x3a0, 0x3a8, 0x3b0, 0x3b8})
    setp(drv, off, reinterpret_cast<void*>(rebase_trk(c, at<uint64_t>(c.drv, off), *this)));
  setp(cache, 0x80, player);
  setp(cache, 0xf8, mover);
  setp(cache, 0x108, camera);
  setp(cache, 0x250, trk);
  setp(cache, 0x2f8, c.plat ? plat : nullptr);
}

PhysicsResult run_original_physics(const PhysicsCase& c) {
  auto& o = Oracle::get();
  auto& w = physics_world();
  w.load(c);
  o.exe.ref<double>(kNow) = c.now;
  o.exe.ref<uint8_t>(0xb220200) = c.swflag;
  g_replay.reset(&c);
  g_nmsg = 0;
  alignas(16) float disp[4] = {};
  o.fn<void(MS*)(void*, float*, float)>(kPhysics)(w.drv, disp, c.dt);
  PhysicsResult r;
  r.drv.assign(w.drv, w.drv + 0x730);
  std::memcpy(r.disp.data(), disp, 12);
  std::memcpy(r.camhint.data(), w.camera + 0x14c, 16);
  std::memcpy(&r.trk76c, w.trk + 0x76c, 4);
  r.query_errors = g_replay.errors + g_replay.leftover();
  return r;
}

std::vector<std::array<float, 2>> original_impacts() {
  std::vector<std::array<float, 2>> v;
  for (size_t i = 0; i < g_nmsg; ++i) {
    float f138;
    std::memcpy(&f138, g_msgs[i].buf + 0x138, 4);
    v.push_back({g_msgs[i].value, f138});
  }
  return v;
}

bool ReplayWorld::FloorPoint(const msm2::Vec3& a, msm2::Vec3* hit) { return stub_floorpoint(&a.x, &hit->x, 1, nullptr); }
float ReplayWorld::GroundHeight(const msm2::Vec3& p) { return stub_groundheight(&p.x); }
msm2::Vec3 ReplayWorld::PlatformVelocity(const msm2::Vec3& p0, const msm2::Vec3& v) {
  msm2::Vec3 out;
  stub_platvel(&out.x, nullptr, &p0.x, &v.x);
  return out;
}
msm2::Vec3 ReplayWorld::PlatformDisplacement(const msm2::Vec3& p0, const msm2::Vec3& disp) {
  msm2::Vec3 out;
  stub_platdisp(&out.x, nullptr, &p0.x, &disp.x);
  return out;
}
float ReplayWorld::CameraTurn() { return stub_cam(nullptr); }

double actor_clock(const PhysicsCase& c) {
  return (c.now - at<double>(c.actor, 0x98)) * (double)at<float>(c.actor, 0x90) + at<double>(c.actor, 0xa0);
}

msm2::SwingEnv physics_env(const PhysicsCase& c, PhysicsWorld& w, msm2::SwingWorld* world) {
  return {world,
          reinterpret_cast<msm2::TraversalTracker*>(w.trk),
          reinterpret_cast<const msm2::HeroSwingConfig*>(c.swflag ? w.swcfg1 : w.swcfg0),
          reinterpret_cast<const msm2::MoverStandard*>(w.mover),
          reinterpret_cast<msm2::SwingCameraHint*>(w.camera + 0x14c),
          reinterpret_cast<msm2::SwingProcessor*>(w.proc),
          c.plat != 0,
          actor_clock(c)};
}

MotionWorld& motion_world() {
  static MotionWorld* w = [] {
    physics_world();
    auto* w = new MotionWorld;
    auto p = [](uint64_t off) { return reinterpret_cast<uint8_t*>(kArena + off); };
    w->hchar = p(0xe000);
    w->f110 = p(0xf000);  // byte +0xa54 written by 0x113a4e0
    w->msgdesc = p(0x10000);
    w->msgkeys = p(0x10400);
    w->msgvals = p(0x10800);
    return w;
  }();
  return *w;
}

void load_motion(const MotionCase& c) {
  auto& o = Oracle::get();
  auto& w = physics_world();
  auto& m = motion_world();
  w.load(c.phys);
  auto put = [](uint8_t* dst, const std::vector<uint8_t>& src) { std::memcpy(dst, src.data(), src.size()); };
  auto setp = [](uint8_t* obj, size_t off, const void* p) { std::memcpy(obj + off, &p, 8); };
  put(w.drv, c.drv);
  put(w.actorxf, c.xform);
  put(w.proc, c.proc);
  put(m.hchar + 0xa0, c.hc_a0);
  put(m.hchar + 0x538, c.hc_538);
  setp(w.drv, 0x10, w.actor);
  setp(w.drv, 0x128, w.cache);
  for (size_t off : {0x398, 0x3a0, 0x3a8, 0x3b0, 0x3b8})
    setp(w.drv, off, reinterpret_cast<void*>(rebase_trk(c.phys, at<uint64_t>(c.drv, off), w)));
  setp(w.drv, 0xf8, m.msgdesc);
  setp(w.drv, 0x110, m.f110);
  setp(w.cache, 0x50, m.hchar);
  // Tracker +0x48 is the character cache (0xf30200 reads the camera through it).
  if (at<uint64_t>(c.phys.trk, 0x48) != at<uint64_t>(c.drv, 0x128)) {
    std::fprintf(stderr, "oracle: frame %llu: tracker+0x48 is not the cache\n", (unsigned long long)c.frame);
    std::abort();
  }
  setp(w.trk, 0x48, w.cache);
  setp(w.mover, 0, reinterpret_cast<void*>(at<uint64_t>(c.phys.mover, 0) - c.image_base + o.exe.base));
  setp(w.camera + 0x400, 0x80, (void*)&stub_cammatrix);
  // Message descriptor: open-addressed hash table (keys at +0x10, values at +0x18, capacity +0x24,
  // value stride +0x2c) and per-field byte counts at +0x180/+0x1a0.
  const MsgDesc& d = c.msg_desc;
  uint32_t cap = at<uint32_t>(d.desc, 0x24), stride = at<uint32_t>(d.desc, 0x2c);
  if (cap * 4 > d.keys.size() || cap * stride > d.vals.size()) {
    std::fprintf(stderr, "oracle: message table (capacity %u, stride %u) larger than recorded\n", cap, stride);
    std::abort();
  }
  put(m.msgdesc, d.desc);
  put(m.msgkeys, d.keys);
  put(m.msgvals, d.vals);
  setp(m.msgdesc, 0x10, m.msgkeys);
  setp(m.msgdesc, 0x18, m.msgvals);
  o.exe.ref<double>(kNow) = c.phys.now;
  o.exe.ref<uint8_t>(0xb220200) = c.phys.swflag;
  o.exe.ref<uint8_t>(kFlagC279a63) = c.g279a63;
  g_replay.reset(&c.phys);
  g_mreplay.reset(&c);
  g_nmsg = 0;
}

MotionResult run_loaded_motion(const MotionCase& c) {
  auto& o = Oracle::get();
  auto& w = physics_world();
  o.fn<void(MS*)(void*, float)>(kMotion)(w.drv, c.dt);
  MotionResult r;
  r.drv.assign(w.drv, w.drv + 0x730);
  r.xform.assign(w.actorxf, w.actorxf + 64);
  r.proc.assign(w.proc, w.proc + 0x2f0);
  r.f110 = motion_world().f110[0xa54];
  std::memcpy(r.camhint.data(), w.camera + 0x14c, 16);
  std::memcpy(&r.trk76c, w.trk + 0x76c, 4);
  r.query_errors = g_replay.errors + g_replay.leftover();
  r.call_errors = g_mreplay.errors + g_mreplay.leftover();
  return r;
}

MotionResult run_original_motion(const MotionCase& c) {
  load_motion(c);
  return run_loaded_motion(c);
}

int msg_slot(uint32_t hash) {
  auto* p = Oracle::get().fn<const uint8_t*(MS*)(const void*, uint32_t)>(kMsgSlot)(motion_world().msgdesc + 0x10, hash);
  return p ? *p : -1;
}

}  // namespace ts
