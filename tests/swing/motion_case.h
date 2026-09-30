// One recorded call of HeroStateSwingLocal::UpdateMotion (0x133b2b0): its pre state, the nested Physics call
// (which also supplies tracker, configs, mover, cache and actor), the results of the stubbed external calls in
// call order, and the outputs. Spec: harness/hook/specs/testset/swing.spec.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "physics_case.h"
#include "recording.h"

namespace ts {

// HeroStateSwingAction message descriptor (driver +0xf8).
struct MsgDesc {
  std::vector<uint8_t> desc, keys, vals;
};

struct MotionCase {
  uint64_t frame = 0, seq = 0;
  float dt = 0;
  uint64_t image_base = 0;                 // runtime image base of the recording
  std::vector<uint8_t> drv, xform, proc, hc_a0, hc_538;
  uint8_t g279a63 = 0;                     // img+0xc279a63
  PhysicsCase phys;                        // the Physics call made by this UpdateMotion
  MsgDesc msg_desc;
  // Results of stubbed calls, in call order.
  std::vector<std::array<uint8_t, 64>> cam_matrix;         // HeroCameraManager vf16 0x1059030
  struct Stick {
    std::array<float, 3> dir;
    float mag, ang;
  };
  std::vector<Stick> stick;                                // 0x144e060
  std::vector<std::array<float, 3>> stickturn, stickplat;  // 0x1457950, 0x145d140
  struct StickOvr {
    bool hit;
    std::array<float, 3> dir;
  };
  std::vector<StickOvr> stickovr;                          // 0x145e9d0
  std::vector<std::array<float, 3>> stickclamp;            // 0x145f1f0
  struct Setting {
    uint32_t key;
    float value;
  };
  std::vector<Setting> setting;                            // 0x3603c70
  std::vector<uint64_t> volume;                            // 0x1007ee0
  std::vector<float> gravscale;                            // 0x1468b90 (+0x71c)
  std::vector<std::vector<uint8_t>> collider;              // 0x14684c0 (drv+0x140, 0x258 bytes after)
  struct FaceReq {
    bool r;
    std::array<float, 3> dir;
  };
  std::vector<FaceReq> facereq;                            // 0x28c8f30
  uint32_t camturn = 0;                                    // 0x1060cd0 calls
  // Outputs.
  std::vector<uint8_t> drv_post;
  uint8_t f110_post = 0;                                   // [drv+0x110]+0xa54
  bool has_msg = false;                                    // processor handler 0x1328ec0 was reached
  std::vector<uint8_t> proc_post, msgf, msgm;              // at the handler: processor, message +0x10, +0x410
};

// All UpdateMotion calls of a recording with complete pre and post records (empty if recorded without the
// swing.spec dumps).
std::vector<MotionCase> motion_cases(const Recording& rec);

}  // namespace ts
