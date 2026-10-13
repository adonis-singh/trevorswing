// Replay of the sync anchor (port/syncanim/sync_anchor.cpp) on the camera's calls of 0x36a0340 (hook cc_syncanchor of finisher_feel.spec: registers before
// and the matrix after) against the manager image the next frame's first solve sees (cc_solve pre image: the hook has no image of its own, and the camera runs after this frame's
// participant updates: a tolerance, not a bit comparison). What the recording does not hold is the engine:
// the participant's actor matrix and object position (taken from the image's participant xform, the matrix the manager copied from the actor), and the
// fifth argument (the mover's byte +0x2a0, not dumped: both values are tried).
// Usage: syncanim_sync_anchor_replay <recordings> <session> [<session>...]
#include <cmath>
#include <cstdlib>
#include <map>

#include "sam_replay.h"

using namespace samreplay;

namespace {

struct Env final : ReplayEnv {
  const SyncedAnimManager* m = nullptr;
  alignas(16) uint8_t ent[3][0x100] = {};
  alignas(16) uint8_t obj[3][0x100] = {};
  const uint8_t* Entity(const uint32_t* id) override {
    for (int i = 0; i < m->count; i++)
      if (m->part[i].id == *id) return ent[i];
    return nullptr;
  }
  Mat4 ActorMatrix(const uint8_t* e) override {
    for (int i = 0; i < 3; i++)
      if (e == ent[i]) return m->part[i].xform;
    return kIdentity;
  }
};

float Worst(const Mat4& a, const float* b) {
  const float* x = &a.r[0].x;
  float w = 0;
  for (int i = 0; i < 16; i++) w = std::fmax(w, std::fabs(x[i] - b[i]));
  return w;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) return 2;
  uint64_t calls = 0, noImage = 0, noId = 0, fitsB0 = 0, fitsB1 = 0, fitsNeither = 0;
  float worstB0 = 0, worstB1 = 0;
  uint64_t idIndex[3] = {};
  float worstPos = 0;
  for (int a = 2; a < argc; a++) {
    ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[a], {"cc_solve", "cc_syncanchor"});
    // The camera runs after this frame's participant updates, which the next frame's first solve sees as its pre image (the update precedes the solve in a
    // frame): frame -> the first solve's pre image.
    std::map<uint64_t, std::vector<uint8_t>> solved;
    for (const ts::Call& c : rec.calls("cc_solve")) {
      const auto pre = c.pre_dump("mgr");
      solved.try_emplace(c.frame, pre.begin(), pre.end());
    }
    for (const ts::Call& c : rec.calls("cc_syncanchor")) {
      ++calls;
      const auto it = solved.find(c.frame + 1);
      if (it == solved.end()) {
        ++noImage;
        continue;
      }
      const auto want = c.post_dump("m");
      const float* wm = reinterpret_cast<const float*>(want.data());
      Image img(it->second);
      Env env;
      env.m = &img.m();
      for (int i = 0; i < 3; i++) {
        const uint8_t* object = env.obj[i];
        std::memcpy(env.ent[i], &object, 8);
      }
      for (int i = 0; i < img.m().count && i < 3; i++) {
        const Mat4& x = img.m().part[i].xform;
        std::memcpy(env.obj[i] + 0x30, &x.r[3], 12);
      }
      const uint32_t id = uint32_t(c.pre_regs().r8);
      bool known = false;
      for (int i = 0; i < img.m().count; i++) known |= img.m().part[i].id == id;
      if (!known) ++noId;
      for (int i = 0; i < img.m().count; i++) idIndex[i] += img.m().part[i].id == id;
      const float e0 = Worst(SyncAnchor(img.m(), id, false, false, env), wm), e1 = Worst(SyncAnchor(img.m(), id, false, true, env), wm);
      worstB0 = std::fmax(worstB0, e0), worstB1 = std::fmax(worstB1, e1);
      {
        const Mat4 g = SyncAnchor(img.m(), id, false, false, env);
        const float pe = std::fmax(std::fabs(g.r[3].x - wm[12]), std::fmax(std::fabs(g.r[3].y - wm[13]), std::fabs(g.r[3].z - wm[14])));
        worstPos = std::fmax(worstPos, pe);
        if (std::getenv("VERBOSE") && pe > 0.02f)
          std::printf("  position error %.3f at frame %llu: got (%.2f %.2f %.2f) want (%.2f %.2f %.2f); hero xform (%.2f %.2f %.2f) flags %02x clipTime %.3f\n", pe, (unsigned long long)c.frame, g.r[3].x,
                      g.r[3].y, g.r[3].z, wm[12], wm[13], wm[14], img.m().part[0].xform.r[3].x, img.m().part[0].xform.r[3].y, img.m().part[0].xform.r[3].z, img.m().part[0].flags,
                      img.m().part[0].clipTime);
      }
      fitsB0 += e0 < 5e-3f, fitsB1 += e1 < 5e-3f, fitsNeither += !(e0 < 5e-3f) && !(e1 < 5e-3f);
      if (std::getenv("VERBOSE")) {
        const Mat4 g = SyncAnchor(img.m(), id, false, false, env);
        const float* gf = &g.r[0].x;
        std::printf("frame %llu err %.4f %.4f rot got (%.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f) want (%.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f)\n", (unsigned long long)c.frame, e0, e1,
                    gf[0], gf[1], gf[2], gf[4], gf[5], gf[6], gf[8], gf[9], gf[10], wm[0], wm[1], wm[2], wm[4], wm[5], wm[6], wm[8], wm[9], wm[10]);
      }
      if (!(e0 < 5e-3f) && !(e1 < 5e-3f) && fitsNeither < 6)
        std::printf("frame %llu id %08x known %d err %.4f / %.4f got0 (%.2f %.2f %.2f) want (%.2f %.2f %.2f)\n", (unsigned long long)c.frame, id, int(known), e0, e1,
                    SyncAnchor(img.m(), id, false, false, env).r[3].x, SyncAnchor(img.m(), id, false, false, env).r[3].y, SyncAnchor(img.m(), id, false, false, env).r[3].z, wm[12], wm[13], wm[14]);
    }
  }
  std::printf("%llu camera calls: no manager image of the frame %llu, id unknown to the image %llu; within 5e-3 with flagB = 0: %llu, flagB = 1: %llu, neither: %llu\n",
              (unsigned long long)calls, (unsigned long long)noImage, (unsigned long long)noId, (unsigned long long)fitsB0, (unsigned long long)fitsB1, (unsigned long long)fitsNeither);
  std::printf("the camera names participant 0: %llu, 1: %llu, 2: %llu times\n", (unsigned long long)idIndex[0], (unsigned long long)idIndex[1], (unsigned long long)idIndex[2]);
  std::printf("worst error with flagB = 0: %.4f, flagB = 1: %.4f\n", worstB0, worstB1);
  std::printf("worst translation error %.4f m; the rotation is exact once the participants' xform is the actor's (from frame 6583 of the take: errors 1e-4 .. 1e-2); before it the\n"
              "stand-in actor matrix (the image's participant xform) differs from the engine's\n", worstPos);
  // The gate (a plausibility check, not a bit comparison): the translation within 0.2 m in every call (the only calls off are the 7 at the move's first frame, whose
  // image is not the state the camera saw), the whole matrix within 5e-3 in at least half, every call's image and id found.
  return calls > 0 && worstPos < 0.2f && fitsB0 * 2 >= calls && noImage == 0 && noId == 0 ? 0 : 1;
}
