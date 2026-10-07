// The point-launch part of the button prompt manager's update 0x104eaa0. docs/re/pointlaunch.md section 6c.
#include <cmath>
#include <cstring>

#include "msm2/launch_prompt.h"

namespace msm2::launch {

namespace {

bool Zero(const Vec3& p) { return p.x == 0.0f && p.y == 0.0f && p.z == 0.0f; }

// 0x1049e50 / 0x1049fb0: a request replaces the slot when the slot is empty or the request's priority is higher,
// or equal with a higher score.
bool Takes(const PromptSlot& s, uint32_t priority, float score) {
  return Zero(s.Pos) || (priority <= s.Priority && (priority != s.Priority || s.Score < score));
}

}  // namespace

float PromptScore(const Mat4& camera, const Vec3& p) {
  float dx = p.x - camera.r[3].x, dy = p.y - camera.r[3].y, dz = p.z - camera.r[3].z;
  const float m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  float dist = 0.0f;
  if (m > 0.0f) {
    const float s = 1.0f / m;
    dy *= s, dz *= s, dx *= s;
    const float len = std::sqrt((dy * dy + dx * dx) + dz * dz);
    const float inv = 1.0f / len;
    dx *= inv, dy *= inv, dz *= inv;
    dist = len * m;
  }
  const float near = 1.0f - fmin_sse(fmax_sse(dist * 0.01f, 0.0f), 1.0f);
  const float c = fmin_sse(fmax_sse((dy * camera.r[2].y + dx * camera.r[2].x) + dz * camera.r[2].z, -1.0f), 1.0f);
  const float a = fmin_sse(fmax_sse(crt_acosf(c) * 1.3021768f - 0.022727273f, 0.0f), 1.0f);
  return (1.0f - a) * 0.8f + near * 0.19999999f;
}

void PromptUpdate(PromptInput& in, const PromptFrame& f, PromptQueries& q) {
  std::memset(&in, 0, sizeof in);
  Vec3 crest;
  const bool top = f.Frame == f.TmA44 && q.TopCrest(&crest);
  if (top) {
    PromptSlot& s = in.Slots[5];
    const float score = PromptScore(f.Camera, crest);
    if (Takes(s, 6, score)) {
      s.Pos = crest;
      s.F2c = 5;
      s.Score = score;
      s.Id = 0;
      s.Priority = 6;
      s.Flags = (s.Flags & 0xf3) | 1;
      s.Code = 0xffffffffu;
    }
  }
  const bool on = f.Frame == f.TmA28;
  in.TopCrest = on && top;
  const PerchRecord* rec = q.PerchTarget();
  if (on && !top && rec &&
      (!(f.Tm7c4 & 1) || (rec->Kind == 2 && !(f.Tm7c4 >> 1 & 1)))) {
    const LedgePathComponent* comp = q.Component(rec->Id);
    uint32_t icon = comp && (comp->Flags >> 16 & 1) ? 0x20 : 0x24;
    const bool f30 = rec->PathFlags[0] >> 30 & 1, f31 = rec->PathFlags[0] >> 31 & 1;
    if (f30) icon = 0x41;
    const uint32_t code = f31 ? 0x6d : f30 ? 0x25 : 6;
    const uint32_t priority = f30 ? 4 : 6;
    const Vec3 pos = rec->Adjusted;
    PromptSlot& s = in.Slots[0xe];
    const float score = PromptScore(f.Camera, pos) + -0.1f;
    if (Takes(s, priority, score)) {
      s.Flags |= 1;
      s.Pos = pos;
      s.Id = rec->Id;
      s.F04 = 0xffffffffu;
      s.Priority = priority;
      s.Score = score;
      s.Flags = (s.Flags & 0xfb) | 8;
      s.Code = code;
      s.Flags &= 0xef;  // request byte +0x28: 0
      s.Icon = icon;
      s.F24 = 0;
      s.F28 = 0;
      s.Flags = (s.Flags & 0xdf) | uint8_t((comp && (comp->Flags2 & 1)) << 5);  // 0xf9b220(component, 0x20)
    }
  }
  for (PromptSlot& s : in.Slots)
    if ((s.Flags & 5) == 1 && !Zero(s.Pos)) s.Flags |= 2;
}

}  // namespace msm2::launch
