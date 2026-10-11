// The participants' sync locators of SyncedAnimManagerGame: 0x36a42f0 (per participant) with the closure it hands
// 0x369cad0 (one locator at one clip time). Float operations are the disassembly's, in its operand order.
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

// 0x369cad0: the locator `which` (0 at the first clip time, 1 at the second) of `rec` at `time`. `t` is the clip time
// the caller computed, `forced` whether it must be written even when t has not reached `time`, `ent` the graph owner.
struct LocatorCtx {
  SyncedAnimManager& m;
  Participant& rec;
  Participant& rec0;
  const float& t;
  const bool& forced;
  const uint8_t* const& ent;
  SyncedEnv& env;

  void Run(int which, float timeArg) const {
    const sf time = timeArg;
    const uint32_t joint = rec.kind == 0 ? kSyncJoint[m.hostIndex] : kSyncJoint[rec.kind];
    Mat4& loc = which == 0 ? rec.locator0 : rec.locator1;
    // vucomiss + jne: equal or unordered both fall through to the copy
    const sf at = rec0.times[which * 3 + 1];
    if (int(rec.kind) == m.hostIndex && !(time < at || time > at) && (rec0.flags & 2) != 0) {
      loc = which == 0 ? rec0.locator0 : rec0.locator1;
      return;
    }
    if (!(sf(t) >= time) && !forced) return;
    const uint8_t* const actorObject = EntityView{m.owner}.Object();
    const float when = float(fmax_sse(sf(t), time));
    if (ent != nullptr) loc = env.JointMatrix(ent, actorObject, when, joint);
    // the locator's translation scaled by the owner object's scale (+0x70; 1, 1, 1 without an object)
    const uint8_t* obj;
    __builtin_memcpy(&obj, m.owner, 8);
    Vec3 s{1.0f, 1.0f, 1.0f};
    if (obj != nullptr) __builtin_memcpy(&s, obj + 0x70, 12);
    const sf tx = loc.r[3].x, ty = loc.r[3].y, tz = loc.r[3].z;
    loc.r[3] = {float(tx * sf(s.x)), float(sf(s.y) * ty), float(sf(s.z) * tz), 1.0f};
  }
};

}  // namespace

// 0x36a42f0
void UpdateLocators(SyncedAnimManager& m, Participant& rec, const uint8_t* ent, bool force, SyncedEnv& env) {
  const bool forced = ((rec.flags2 >> 1) & 1) != 0 || force;
  rec.flags2 &= 0xfd;
  if ((rec.flags & 2) == 0 && !forced) return;
  Participant& rec0 = m.part[0];
  bool instanced = false;
  if (ent == nullptr) {
    void* const comp = env.Resolve(&rec0.handle);
    if ((rec0.flags & 2) != 0) {
      ent = env.LookupOwner(env.GraphHandle(comp, 0));
    } else {
      ent = env.LookupOwner(env.InstanceHandle(comp, rec0.layer));
      if (ent != nullptr) {
        instanced = true;
        ApplyTags(m, m.owner, GraphOwnerView{ent}, env);
      }
    }
  }
  void* const c = env.Resolve(&rec.handle);
  float t = -1.0f;
  if ((rec.flags & 2) != 0 && c != nullptr) t = Retime(env.LayerTime(c, 0), rec.startOffset, rec0.startOffset);
  const float t1 = rec.times[1], t4 = rec.times[4];
  const LocatorCtx ctx{m, rec, rec0, t, forced, ent, env};
  ctx.Run(0, t1);
  if (!(sf(t1) < sf(t4) || sf(t1) > sf(t4))) rec.locator1 = rec.locator0;  // vucomiss + jne: unordered is equal
  else ctx.Run(1, t4);
  if (instanced) {
    uint32_t flag;
    __builtin_memcpy(&flag, ent + 0x42c, 4);
    env.SetSyncFlag(env.Resolve(&rec0.handle), flag);
  }
}

}  // namespace msm2::syncanim
