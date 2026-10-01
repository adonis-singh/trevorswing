// Targeting context snapshot 0x11414b0, numeric head and tail: ContextHead / ContextTail from the recorded inputs
// (hero transform, camera matrix, FOV 0x29851a0, config words 0x107df10, HeroAbilityLock queries 0x33cf2b0, height
// query 0x145ec70, dt) on the recorded context before the call, against the recorded +0x54..+0x147 and the tail
// words. The camera matrix is taken from the recorded +0x94 after the call (the original copies camera vf+0x88
// there verbatim; without a camera it is the hero matrix), so the check covers what is derived from it: flat
// forward +0x138, FOV +0x144, transposed basis +0xd4, the copy +0xf8 and the origin +0x128. ContextMotion takes the
// mover velocity and the stick query from the recorded +0x148, +0x184 and +0x1d8 (the stick is only replaced below
// magnitude 0.05) and is checked on +0x148..+0x1db without the aim +0x1a8.
#include "msm2/zip_target.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_ctxnum"};
  uint64_t n = 0, nPlane = 0, nBlend = 0, nLock = 0, nTimer = 0, nFloor = 0;
  uint64_t nSlow = 0, nSteep = 0, nIdle = 0, nIdleVel = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"ctx_cfg", "ctx_floor", "ctx_fov", "ctx_lock", "zip_ctx"});
    if (!rec.hook_by_name("zip_ctx") || !rec.hook_by_name("ctx_fov")) continue;
    auto fovs = rec.calls("ctx_fov"), cfgs = rec.calls("ctx_cfg"), locks = rec.calls("ctx_lock");
    auto floors = rec.calls("ctx_floor");
    for (auto& c : rec.calls("zip_ctx")) {
      const ts::Dump* heroxf = zt::raw(rec, c.pre, "heroxf");
      if (!heroxf || !heroxf->ok) __builtin_trap();
      const ts::Call* fov = zt::inner(rec, fovs, c);
      const ts::Call* cfg = zt::inner(rec, cfgs, c);
      const ts::Call* floor = zt::inner(rec, floors, c);
      if (!fov || !cfg || !floor) __builtin_trap();

      ContextNumericInputs in{};
      std::memcpy(&in.hero, heroxf->data.data(), sizeof in.hero);
      auto post = c.post_dump("head");
      if (ts::at<uint64_t>(c.pre_dump("cam"), 0))
        std::memcpy(&in.cam, post.data() + (0x94 - 0x54), sizeof in.cam);
      else
        in.cam = in.hero;
      in.fov_rad = fov->post_regs().xmm_f(0);
      in.dt = c.pre_regs().xmm_f(1);
      in.cfg_9d8 = ts::at<uint32_t>(cfg->post_dump("cfg"), 0);
      in.cfg_9dc = ts::at<uint32_t>(cfg->post_dump("cfg"), 4);
      auto lk = zt::inner_all(rec, locks, c);
      if (!lk.empty() && lk.size() != 3) __builtin_trap();
      in.lock = !lk.empty();
      for (auto* x : lk) {
        const bool on = (x->post_regs().rax & 0xff) != 0;
        switch ((uint32_t)x->pre_regs().rdx) {
          case 0x1c: in.locked_1c = on; break;
          case 0x20: in.locked_20 = on; break;
          case 0x21: in.locked_21 = on; break;
          default: __builtin_trap();
        }
      }
      in.c1c0 = ts::at<uint64_t>(c.pre_dump("c1c0"), 0) != 0;
      in.floor = floor->post_regs().xmm_f(0);
      in.floor_id = ts::at<uint32_t>(floor->post_dump("fid"), 0);
      in.vel = ts::at<Vec3>(post, 0x148 - 0x54);
      in.stick_dir = ts::at<Vec3>(post, 0x184 - 0x54);
      in.stick_mag = ts::at<float>(post, 0x1d8 - 0x54);

      TargetingCtx t{};
      uint8_t* raw = reinterpret_cast<uint8_t*>(&t);
      std::memcpy(raw + (0x54 - 0x40), c.pre_dump("head").data(), 0x1c0);
      std::memcpy(raw + (0x200 - 0x40), c.pre_dump("tail").data(), 0x64);
      ContextHead(t, in);
      ContextMotion(t, in);
      ContextTail(t, in);

      chk.eq_bytes({raw + (0x54 - 0x40), 0x148 - 0x54}, post.subspan(0, 0x148 - 0x54), "head", c.frame);
      chk.eq_bytes({raw + (0x148 - 0x40), 0x1a8 - 0x148}, post.subspan(0x148 - 0x54, 0x1a8 - 0x148),
                   "+0x148 velocity, stick", c.frame);
      chk.eq_bytes({raw + (0x1b4 - 0x40), 0x1dc - 0x1b4}, post.subspan(0x1b4 - 0x54, 0x1dc - 0x1b4),
                   "+0x1b4 sides, stick magnitude", c.frame);
      auto tail = c.post_dump("tail");
      auto cmp = [&](uint32_t off, uint32_t len, const char* what) {
        chk.eq_bytes({raw + (off - 0x40), len}, tail.subspan(off - 0x200, len), what, c.frame);
      };
      cmp(0x200, 8, "+0x200 height, +0x204 id");
      cmp(0x22c, 8, "+0x22c config");
      cmp(0x250, 3, "+0x250 locks");
      cmp(0x25c, 8, "+0x25c timer");
      n++;
      const float fy = in.cam.r[2].y;
      nPlane += t.f236 && fy > 0.7f;
      const float e = float(sf(NegElev({in.cam.r[2].x, fy, in.cam.r[2].z})) * FloatFromBits(0x3fd189f1) -
                            FloatFromBits(0x3fa49249));
      nBlend += e > 0.0f && e < 1.0f;
      nLock += in.lock && (in.locked_1c || in.locked_20 || in.locked_21);
      float timer;
      std::memcpy(&timer, c.pre_dump("tail").data() + 0x60, 4);
      nTimer += timer >= 0.0f;
      nFloor += in.floor_id != 0;
      nSlow += !(t.speed >= 0.001f);
      nSteep += !(sf(t.vel_dir.x) * t.vel_dir.x + sf(t.vel_dir.z) * t.vel_dir.z >= sf(0.01f));
      if (0.05f > in.stick_mag) {
        nIdle++;
        nIdleVel += float(LenXZ_MaxZX(t.vel.x, t.vel.z)) > 0.05f;
      }
    }
  }
  std::printf("context snapshots: %llu (%llu origin on the side plane, %llu origin blends, %llu with a lock, %llu "
              "timer running, %llu height actor; %llu below 0.001 m/s, %llu with a steep velocity, %llu stick idle, "
              "%llu of them from the velocity)\n",
              (unsigned long long)n, (unsigned long long)nPlane, (unsigned long long)nBlend,
              (unsigned long long)nLock, (unsigned long long)nTimer, (unsigned long long)nFloor,
              (unsigned long long)nSlow, (unsigned long long)nSteep, (unsigned long long)nIdle,
              (unsigned long long)nIdleVel);
  return chk.report();
}
