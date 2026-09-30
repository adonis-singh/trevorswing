// swing_motion: the port of HeroStateSwingLocal::UpdateMotion (0x133b2b0) on every recorded call, engine
// services answered from the recording, compared bit for bit with the recorded outputs: every driver word
// (pointer words excepted), the actor transform, the processor, the HeroStateSwingAction fields, the camera
// hint, the tracker flags, the steep-upswing byte, the pitch messages and the service call sequence.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <string>

#include "compare.h"
#include "motion.h"
#include "oracle.h"

namespace {

using msm2::Vec3;

bool motion_pointer_word(size_t off) {
  return ts::drv_pointer_word(off) || off == 0xf8 || off == 0xfc || off == 0x110 || off == 0x114;
}

constexpr struct {
  uint32_t hash, size;
  size_t off;
  const char* name;
} kFields[] = {{0xcb86ef8f, 12, offsetof(msm2::SwingAction, disp), "msg disp"},
               {0xb37847ee, 12, offsetof(msm2::SwingAction, facing), "msg facing"},
               {0x44d96bd9, 12, offsetof(msm2::SwingAction, vel), "msg vel"},
               {0x25f068d0, 12, offsetof(msm2::SwingAction, dir), "msg dir"},
               {0x5becae87, 4, offsetof(msm2::SwingAction, yaw_rate), "msg yawrate"},
               {0x7a248ff0, 1, offsetof(msm2::SwingAction, facing_flag), "msg flag"}};

// Collision results read by SwingCollider_Update, rebuilt from the collider the original left behind: the line
// result when the line test was pending before the call, then the 7 look-ahead and 8 side sweeps (a stored
// hit position or normal means the sweep hit).
struct ReplayCollisions : msm2::attach::CollisionQueries {
  std::vector<bool> readies;
  std::vector<std::optional<Hit>> results;
  size_t yi = 0, ri = 0;
  bool overrun = false;

  static bool nonzero(const Vec3& v) {
    return __builtin_bit_cast(uint32_t, v.x) | __builtin_bit_cast(uint32_t, v.y) | __builtin_bit_cast(uint32_t, v.z);
  }
  void sweep(const Vec3& pos, const Vec3& normal) {
    if (nonzero(pos) || nonzero(normal))
      results.push_back(Hit{0.0f, pos, normal});
    else
      results.push_back(std::nullopt);
  }
  void add(const msm2::attach::SwingCollider& pre, const msm2::attach::SwingCollider& post) {
    if (0.0f > pre.lineFraction) {
      const bool ready = !(0.0f > post.lineFraction);
      readies.push_back(ready);
      if (ready) {
        if (post.lineFraction == 1.0f && !nonzero(post.lineHit))
          results.push_back(std::nullopt);
        else
          results.push_back(Hit{post.lineFraction, post.lineHit, {}});
      }
    }
    for (int i = 0; i < 7; i++) sweep(post.aheadHit[i], post.aheadNormal[i]);
    for (int i = 0; i < 4; i++) {
      sweep(post.sideHitA[i], post.sideNormalA[i]);
      sweep(post.sideHitB[i], post.sideNormalB[i]);
    }
  }
  bool consumed() const { return !overrun && yi == readies.size() && ri == results.size(); }

  uint32_t issue_ray(const Vec3&, const Vec3&) override { std::abort(); }
  uint32_t issue_sweep(const Vec3&, const Vec3&, float) override { std::abort(); }
  bool ready(uint32_t) override {
    if (yi >= readies.size()) return overrun = true, false;
    return readies[yi++];
  }
  bool result(uint32_t& handle, Hit* hit) override {
    handle = msm2::attach::kNoCollision;
    if (ri >= results.size()) return overrun = true, false;
    const auto& r = results[ri++];
    if (r) *hit = *r;
    return r.has_value();
  }
};

template <class T>
const T* next(const std::vector<T>& v, size_t& i) {
  if (i >= v.size()) {
    ts::motion_replay().errors++;
    return nullptr;
  }
  return &v[i++];
}

// Engine services answered from the case's replay queues (the same ones the oracle's stubs use).
struct ReplayMotionWorld : msm2::SwingMotionWorld {
  ts::ReplayWorld phys;
  std::vector<msm2::SwingAction> actions;
  std::vector<uint32_t> pitch;

  bool FloorPoint(const Vec3& a, Vec3* hit) override { return phys.FloorPoint(a, hit); }
  float GroundHeight(const Vec3& p) override { return phys.GroundHeight(p); }
  Vec3 PlatformVelocity(const Vec3& p0, const Vec3& v) override { return phys.PlatformVelocity(p0, v); }
  Vec3 PlatformDisplacement(const Vec3& p0, const Vec3& d) override { return phys.PlatformDisplacement(p0, d); }
  float CameraTurn() override { return phys.CameraTurn(); }
  void Impact(float value, float f138) override { phys.Impact(value, f138); }

  msm2::Mat4 CameraMatrix() override {
    auto& r = ts::motion_replay();
    msm2::Mat4 m{};
    if (auto* v = next(r.c->cam_matrix, r.cam_matrix)) std::memcpy(&m, v->data(), 64);
    return m;
  }
  Vec3 StickWorldDirection(float* mag, float* angle) override {
    auto& r = ts::motion_replay();
    Vec3 d{};
    if (auto* v = next(r.c->stick, r.stick)) {
      std::memcpy(&d, v->dir.data(), 12);
      *mag = v->mag;
      *angle = v->ang;
    }
    return d;
  }
  Vec3 StickTurn(const Vec3&, const msm2::Mat4&, float) override {
    auto& r = ts::motion_replay();
    Vec3 d{};
    if (auto* v = next(r.c->stickturn, r.stickturn)) std::memcpy(&d, v->data(), 12);
    return d;
  }
  // The recording has a 0x145d140 result exactly when the handle resolved to an object.
  void StickObject(uint32_t, Vec3* stick) override {
    auto& r = ts::motion_replay();
    if (r.stickplat < r.c->stickplat.size()) std::memcpy(stick, r.c->stickplat[r.stickplat++].data(), 12);
  }
  bool StickOverride(Vec3* stick) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->stickovr, r.stickovr);
    if (!v) return false;
    if (v->hit) std::memcpy(stick, v->dir.data(), 12);
    return v->hit;
  }
  void StickClamp(Vec3* stick, float, bool) override {
    auto& r = ts::motion_replay();
    if (auto* v = next(r.c->stickclamp, r.stickclamp)) std::memcpy(stick, v->data(), 12);
  }
  float GameSetting(uint32_t id) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->setting, r.setting);
    if (!v) return 0.0f;
    if (v->key != id) r.errors++;
    return v->value;
  }

  uint8_t FaceRequest(Vec3* out, const Vec3&) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->facereq, r.facereq);
    if (!v) return 0;
    std::memcpy(out, v->dir.data(), 12);
    return v->r;
  }
  msm2::Quat CharacterRotation() override {
    msm2::Quat q;
    std::memcpy(&q, ts::motion_world().hchar + 0x53c, 16);
    return q;
  }

  // Transform::SetMatrix without the scaled-transform branch and dirty tracking, as the oracle's stub.
  void SetActorMatrix(const msm2::Mat4& m) override {
    float* xf = reinterpret_cast<float*>(ts::physics_world().actorxf);
    std::memcpy(xf, &m, 64);
    xf[3] = xf[7] = xf[11] = 0.0f;
    xf[15] = 1.0f;
  }
  uint64_t VolumeObject(const Vec3&) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->volume, r.volume);
    return v ? *v : 0;
  }
  void GravityVolumes(float* f71c, float* f720) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->gravscale, r.gravscale);
    *f71c = v ? *v : 0.0f;
    *f720 = 1.0f;
  }
  msm2::attach::CollisionQueries& Collisions() override {
    auto& r = ts::motion_replay();
    msm2::attach::SwingCollider pre, post;
    std::memcpy(&pre, r.c->drv.data() + 0x140, sizeof pre);
    if (auto* v = next(r.c->collider, r.collider)) {
      std::memcpy(&post, v->data(), sizeof post);
      collisions.add(pre, post);
    }
    return collisions;
  }
  ReplayCollisions collisions;
  void CameraSwingTurn(float, float) override {
    auto& r = ts::motion_replay();
    if (r.camturn++ >= r.c->camturn) r.errors++;
  }
  // The recordings have no camera component behind the handle (the oracle's entity table is empty too).
  bool CameraBlendRange(float*, float*, float*, float*) override { return false; }
  void SetCameraBlendRange(float, float) override { std::abort(); }
  void SetSteepUpswing(bool on) override { ts::motion_world().f110[0xa54] = on; }
  uint8_t CharacterByte(uint32_t off) override { return ts::motion_world().hchar[off]; }
  float StateClock(const msm2::SwingStateValue& sv) override {
    std::fprintf(stderr, "swing_motion: state value time source 0x%02x not recorded\n", sv.flags);
    std::abort();
  }
  void PostAction(const msm2::SwingAction& a) override { actions.push_back(a); }
  void PostPitch(uint32_t hash) override { pitch.push_back(hash); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swing_motion"};
  ts::FieldStats st;
  std::map<std::string, uint64_t> cover;
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::motion_cases(rec);
    uint64_t before = chk.failed, n0 = chk.checked;
    for (auto& c : cases) {
      {
        const auto& a = *reinterpret_cast<const msm2::SwingDriver*>(c.drv.data());
        const auto& b = *reinterpret_cast<const msm2::SwingDriver*>(c.drv_post.data());
        auto tr = [&](const char* n, int x, int y) { cover[std::string(n) + " " + std::to_string(x) + "->" + std::to_string(y)]++; };
        tr("mode", a.mode, b.mode);
        tr("facing_mode", (int8_t)a.facing_mode.value, (int8_t)b.facing_mode.value);
        tr("anim_stage", (int8_t)a.anim_stage.value, (int8_t)b.anim_stage.value);
        tr("loop/loop_done", a.loop * 2 + a.loop_done, b.loop * 2 + b.loop_done);
        cover["entry_blend < 1"] += 1.0f > a.entry_blend;
        cover["f57c < 0"] += 0.0f > a.f57c;
        cover["steep upswing flag"] += c.f110_post != 0;
        cover["pitch_cat change"] += a.pitch_cat != 0xff && a.pitch_cat != b.pitch_cat;
        cover["impact sent"] += !a.impact_sent && b.impact_sent;
        cover["mover contact"] += reinterpret_cast<const msm2::MoverStandard*>(c.phys.mover.data())->contact != 0;
        cover["platforms"] += c.phys.plat != 0;
        cover["stick_turn"] += a.stick_turn != 0;
        cover["pull back (input < 0)"] += b.input < 0.0f;
        cover["far_below"] += b.far_below != 0;
        cover["collider stuck timer"] += b.collider.stuckTime != 0.0f;
        cover["collider line read"] += 0.0f > a.collider.lineFraction && !(0.0f > b.collider.lineFraction);
        cover["collider line blocked"] += b.collider.lineBlockedTime != 0.0f;
        const float sp2 = (b.vel.x * b.vel.x + b.vel.y * b.vel.y) + b.vel.z * b.vel.z;
        cover["rest: |90 - arc| < 5"] += std::fabs(90.0f - b.arc) < 5.0f;
        cover["rest: speed < 3"] += sp2 < 9.0f;
        cover["rest: both"] += std::fabs(90.0f - b.arc) < 5.0f && sp2 < 9.0f;
        if (sp2 < 9.0f) {
          char h[64];
          std::snprintf(h, sizeof h, "rest: slow, arc %03d mode %d", (int)(b.arc / 10) * 10, b.mode);
          cover[h]++;
        }
        if (a.anim_hash != b.anim_hash) {
          char h[48];
          std::snprintf(h, sizeof h, "anim_hash -> 0x%08x", b.anim_hash);
          cover[h]++;
        }
      }
      ts::load_motion(c);
      auto& w = ts::physics_world();
      auto& mw = ts::motion_world();
      ReplayMotionWorld world;
      msm2::SwingMotionEnv env{ts::physics_env(c.phys, w, &world), c.phys.now, c.g279a63 != 0};
      auto& d = *reinterpret_cast<msm2::SwingDriver*>(w.drv);
      msm2::Swing_UpdateMotion(d, env, world, c.dt);

      auto& q = ts::query_replay();
      auto& mr = ts::motion_replay();
      chk.eq_u32((uint32_t)(q.errors + q.leftover()), 0, "world query count", c.frame);
      chk.eq_u32((uint32_t)(mr.errors + mr.leftover()), 0, "stubbed call count", c.frame);
      chk.eq_u32(world.collisions.consumed(), 1, "collision results read", c.frame);
      for (size_t off = 0; off + 4 <= c.drv_post.size(); off += 4) {
        if (motion_pointer_word(off)) continue;
        char label[32];
        std::snprintf(label, sizeof label, "drv+0x%03zx", off);
        uint32_t got;
        std::memcpy(&got, w.drv + off, 4);
        if (!chk.eq_u32(got, ts::at<uint32_t>(c.drv_post, off), label, c.frame))
          st.bad[off]++;
      }
      chk.eq_bytes({w.actorxf, 64}, c.phys.actorxf, "actor xform", c.frame);
      chk.eq_u32(mw.f110[0xa54], c.f110_post, "[drv+0x110]+0xa54", c.frame);
      chk.eq_bytes({w.camera + 0x14c, 16}, c.phys.camhint_post, "camhint", c.frame);
      uint32_t t76c;
      std::memcpy(&t76c, w.trk + 0x76c, 4);
      chk.eq_u32(t76c, c.phys.trk76c_post, "trk+0x76c", c.frame);
      chk.eq_u32((uint32_t)world.actions.size(), 1, "messages posted", c.frame);
      if (c.has_msg && world.actions.size() == 1) {
        chk.eq_bytes({w.proc, 0x2f0}, c.proc_post, "processor", c.frame);
        const auto* a = reinterpret_cast<const uint8_t*>(&world.actions[0]);
        for (auto& f : kFields) {
          int idx = ts::msg_slot(f.hash);
          if (idx < 0) continue;
          chk.eq_bytes({a + f.off, f.size}, {c.msgf.data() + 32 * idx, f.size}, f.name, c.frame);
        }
      }
      uint8_t p0 = c.drv[0x72f], p1 = c.drv_post[0x72f];
      bool sent = p0 != 0xff && p0 != p1;
      chk.eq_u32((uint32_t)world.pitch.size(), sent ? 1 : 0, "pitch messages", c.frame);
      if (sent && world.pitch.size() == 1) {
        static const uint32_t kPitch[4] = {0xb0a6aa82, 0xf0651261, 0x1dfd3d84, 0x32177c49};
        chk.eq_u32(world.pitch[0], kPitch[p1 & 3], "pitch message hash", c.frame);
      }
    }
    std::printf("%s: %zu UpdateMotion calls, %llu checks, %llu mismatches\n", dir.c_str(), cases.size(),
                (unsigned long long)(chk.checked - n0), (unsigned long long)(chk.failed - before));
  }
  st.print("swing_motion");
  std::printf("coverage (calls):\n");
  for (auto& [what, n] : cover) std::printf("  %-36s %llu\n", what.c_str(), (unsigned long long)n);
  return chk.report();
}
