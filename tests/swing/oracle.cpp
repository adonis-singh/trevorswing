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

}  // namespace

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

}  // namespace ts
