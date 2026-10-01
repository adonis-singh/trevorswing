// Wall run animation stages 0x1427ce0 with the clip request 0x1424b40 and the loop fallback 0x1427500.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

bool RequestAnim(WallRunMove& d, uint32_t hash, float t, bool flag, WallRunWorld& w) {
  AnimClipInfo c;
  if (!w.RequestClip(hash, &c)) return false;
  d.anim_event = float(sf(c.length) - sf(0.03f));
  for (uint32_t i = 0; i < c.n_events; ++i)
    if (sf(c.events[i]) > sf(t)) {
      d.anim_event = c.events[i];
      break;
    }
  d.anim_range0 = c.range[0];
  d.anim_range1 = c.range[1];
  float v = c.range[2];
  if (!(sf(v) >= sf(0.0f))) v = flag ? -1.0f : 1e30f;
  d.anim_range2 = v;
  v = c.range[3];
  if (!(sf(v) >= sf(0.0f))) v = flag ? 0.25f : 1e30f;
  d.anim_range3 = v;
  d.anim_length = c.length;
  return true;
}

void AnimLoop(WallRunMove& d, WallRunWorld& w) {
  uint32_t h = 0x3397cc6a;
  if (w.HasVolume() && w.VolumeAnim() != 0) h = w.VolumeAnim();
  d.f214 = 1;
  d.anim_hash = h;
  d.f1f6 = 0;
  SetStateValue(d.anim, 2, w);
}

void Anim(WallRunMove& d, WallRunWorld& w) {
  d.f1f0 = 0;
  AnimClip clip;
  uint32_t clip_hash = 0;
  sf progress = 0.0f;
  if (w.CurrentClip(&clip)) {
    progress = sf(clip.length) * sf(clip.phase);
    clip_hash = clip.hash;
  }
  bool input = (w.HeroA0() & 1) ? (w.HeroA8() & 1) : true;
  bool ok;
  switch (d.anim.value) {
    case 0: {
      if (!d.anim_start) break;
      uint32_t h = 0xf5b6c18d;
      d.anim_hash = h;
      sf up = d.vel_dir.y;
      bool side = true;
      if (up > sf(0.98f)) {
        sf v = -(sf(d.w2a4.z) * sf(d.normal.z)) - (sf(d.w2a4.y) * sf(d.normal.y) + sf(d.w2a4.x) * sf(d.normal.x));
        if (v > sf(20.0f)) {
          h = 0xf0be60c6;
          d.anim_hash = h;
          side = false;
        } else if (up >= sf(0.99f)) {
          side = false;
        }
      }
      if (side) {
        sf s = sf(d.vel_dir.z) * sf(d.normal.x) - sf(d.normal.z) * sf(d.vel_dir.x);
        if (s > sf(0.0f)) h = 0xfb9fcee;
        d.anim_hash = h;
      }
      float t = -1.0f;
      if (d.anim_keep_clip) {
        t = float(progress);
        h = clip_hash ? clip_hash : h;
        d.anim_hash = h;
      }
      if (d.anim_override) {
        d.anim_hash = d.anim_override;
        h = d.anim_override;
      }
      d.f214 = !d.anim_keep_clip;
      d.f1f6 = sf(d.f1f8) < sf(1e30f) || sf(d.f1f8) > sf(1e30f);
      ok = RequestAnim(d, h, t, true, w);
      SetStateValue(d.anim, 1, w);
      if (ok) return;
      break;
    }
    case 1:
    case 4:
      if (d.f214) return;
      if (clip_hash == d.anim_hash && !(progress > sf(d.anim_event)) && !input) return;
      break;
    case 2:
      if (!d.f42c) return;
      if (sf(0.2f) > sf(d.f428)) return;
      d.anim_hash = 0x3397cc6a;
      d.f1f6 = 0;
      SetStateValue(d.anim, 5, w);
      return;
    case 3:
      if (!(StateAge(d.anim, w) > 0.5f)) return;
      break;
    case 5:
      if (d.f42c) return;
      d.f214 = 1;
      d.anim_hash = 0xf0be60c6;
      d.f1f6 = 0;
      ok = RequestAnim(d, 0xf0be60c6, 0.0f, true, w);
      SetStateValue(d.anim, 1, w);
      if (ok) return;
      break;
    default:
      return;
  }
  AnimLoop(d, w);
}

}  // namespace msm2::wallrun
