// A melee hit's camera and vibration words on the host without a game (docs/re/hit-effects.md): the install's CameraHitEffectsConfig, HostWam's hit-effect ops
// over the press rig (the start at the manager's CombatCameraStart, the impact's HeroMeleeVibrationEvent level, no shake for a move without ApplyCameraShake),
// HostHitFx's lens per frame for a finisher impact against the install's numbers, and the lens kick of dev/hitpause-1's wall combo against the take's lens.
//   hit_effects_host <recordings dir> <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>
#include <algorithm>
#include <map>

#include "actor_events.h"
#include "hit_effects.h"
#include "msm2/math.h"
#include "recording.h"
#include "wam_press_rig.h"

using namespace msm2host;
using namespace msm2host::rig;

namespace {

constexpr float kRad = 0.017453292f;
constexpr uint32_t kImpactLevel = 0xb2dda91f, kOverrideVibration = 0xa03983c1, kVibrationLevel = 0xf4c8b9a8;  // SyncedAnimImpactDataHero's fields
uint32_t Level(const char* name) { return msm2::wam::Crc32Name(name); }

// The lens offset the state machine's rule gives without the damper's lag: the entry's change inside [impact + start + in, impact + end).
struct Seen {
    int startFrame = -1, impactFrame = -1, endFrame = -1;
    uint32_t vibration = 0, vibrations = 0, shakes = 0;
    int32_t fovLevel = 0;
    std::vector<float> offset, clipTime;  // per frame after the start
    std::vector<uint8_t> state;
};

// An X move on the rig's ped to its impact: the ImpactSound HostWam queues for HeroAudio (ApplySounds 0xaf6ac0's inputs). The ped is alive in the world's
// snapshot on every frame, as it is in a game on the frame the state releases the move's hit and the impact falls on that same frame.
std::vector<ImpactSound> ImpactOf(const char* const* argv, float health, bool oneHit) {
    const bool rule = std::exchange(g_oneHit, oneHit);
    WorldPed ped = Rig::FacingPed();
    ped.health = health;
    Rig r(argv, ped);
    r.hero.impactData = {{0xb2dda91f, msm2::wam::Crc32Name("kImpact_Light")}};
    r.hero.clipOn = true;
    r.hero.clip.rate = 1.0f;
    r.hero.clip.duration = FakeHero::kDuration;
    r.hero.clip.phase = 0.0f;
    takeImpactSounds();
    const Pick p = Press(r, kX, 12);
    if (!p.found || !r.wam.start(p.move, 0)) throw std::runtime_error("the X move did not start");
    r.wam.takeStartHits();
    std::vector<ImpactSound> out;
    for (int f = 0; f < 110; ++f) {
        const float t = float(f) * kDt;
        r.hero.clipOn = t < FakeHero::kDuration;
        r.hero.clip.phase = t / FakeHero::kDuration;
        r.wam.setRealDt(kDt);
        r.frame(0);
        r.wam.takeHitFx();
        for (ImpactSound& s : takeImpactSounds()) out.push_back(std::move(s));
    }
    g_oneHit = rule;
    return out;
}

Seen Finisher(const char* const* argv, const msm2::hitfx::Config& config, std::vector<std::pair<uint32_t, uint32_t>> payload) {
    Seen out;
    Rig r(argv);
    r.fillBars(3);
    r.hero.impactData = std::move(payload);
    r.hero.clipOn = true;  // the hero plays the move's clip when the manager starts the combat camera (MSM2's order)
    r.hero.clip.rate = 1.0f;
    r.hero.clip.duration = FakeHero::kDuration;
    r.hero.clip.phase = 0.0f;
    const Pick p = Press(r, kY | kB, 12);
    if (!p.found || !r.wam.start(p.move, 0)) throw std::runtime_error("the finisher did not start");
    r.wam.takeStartHits();
    HostHitFx fx;
    fx.setConfig(config);
    fx.reset(r.now);
    for (int f = 0; f < 260; ++f) {
        const float t = float(f) * kDt;
        r.hero.clipOn = t < FakeHero::kDuration;
        r.hero.clip.phase = t / FakeHero::kDuration;
        r.wam.setRealDt(kDt);
        r.frame(0);
        fx.frame(kDt, fx.clipClass() ? r.hero.currentOf(fx.clipClass()) : nullptr, r.now);
        for (const HostWam::HitFxOp& op : r.wam.takeHitFx()) {
            switch (op.kind) {
                case HostWam::HitFxOp::Kind::Start:
                    out.startFrame = f;
                    fx.start(op.move, op.def, op.selector, op.clipClass, op.in, r.hero.currentOf(op.clipClass), r.now);
                    out.fovLevel = op.def[0x348 + 0x28] ? int32_t(op.def[0x348 + 0x2c]) : -1;
                    break;
                case HostWam::HitFxOp::Kind::End: out.endFrame = f, fx.end(r.now); break;
                case HostWam::HitFxOp::Kind::Vibration: out.vibration = op.level, out.vibrations++, out.impactFrame = f; break;
                case HostWam::HitFxOp::Kind::Shake: out.shakes++; break;
            }
        }
        out.offset.push_back(fx.offset());
        out.clipTime.push_back(t);
        out.state.push_back(fx.state());
    }
    return out;
}

// dev/hitpause-1's wall combo (docs/re/hit-effects.md section 5): the hit effects' starts at the cc_start frames 3957 / 3992 / 4029 (Combo_Wall_1, Combo_Wall_2,
// Combo_Ground_3: wam_peter.twam's FOVLevel Light, Medium, Medium with OverrideImpactFOV), the hero clip's time from the synced manager (cc_solve +0x4c +0x330),
// the impact time the time the take's clip holds during the hit pause, the frame times the recording's. Compared: the shown lens (cam_lens) minus the combat
// camera's 80 degrees.
void TakeLens(const std::string& recordings, const msm2::hitfx::Config& config) {
    const ts::Recording rec = ts::Recording::load(recordings + "/dev/hitpause-1", {"cam_lens", "cc_solve", "cc_start", "hp_apply"});
    std::map<uint64_t, float> lens, clip, dt;
    std::map<uint64_t, uint32_t> starts;
    std::vector<uint64_t> applies;
    for (const auto& c : rec.calls("cam_lens")) lens[c.frame] = c.post_regs().xmm_f(0);
    for (const auto& c : rec.calls("cc_solve")) clip[c.frame] = ts::at<float>(c.post_dump("mgr"), 0x4c + 0x330);
    for (const auto& c : rec.calls("cc_start")) starts[c.frame] = uint32_t(c.pre_regs().rdx);
    for (const auto& c : rec.calls("hp_apply")) {  // the hero's own pauses (0.06 / 0.068 s; the bots' are 0.0334, 0.075 and 0.1 s)
        const float d = c.pre_regs().xmm_f(2);
        if (std::fabs(d - 0.068f) < 1e-4f || std::fabs(d - 0.06f) < 1e-4f) applies.push_back(c.frame);
    }
    for (const auto& f : rec.frames) dt[f.index] = float(f.dt_f64());
    struct Move {
        uint64_t start;
        uint8_t level;
    };
    const Move moves[] = {{3957, 1}, {3992, 2}, {4029, 2}};
    for (const Move& m : moves) Check(starts.count(m.start) != 0, "the take starts a move's combat camera at frame " + std::to_string(m.start));
    HostHitFx fx;
    fx.setConfig(config);
    fx.reset(0.0);
    double now = 0.0;
    msm2::animgraph::Instance inst{};
    inst.duration = 1.0f;
    uint32_t cls = 0;
    float worst = 0.0f, worstHold = 0.0f, lowest = 0.0f;
    uint64_t worstAt = 0;
    int compared = 0;
    for (uint64_t f = 3950; f <= 4075; ++f) {
        now += dt.count(f) ? dt[f] : kDt;
        const bool has = clip.count(f) && clip[f] >= 0.0f;
        inst.phase = has ? clip[f] : 0.0f;
        fx.frame(dt.count(f) ? dt[f] : kDt, cls && has ? &inst : nullptr, now);
        for (size_t k = 0; k < 3; ++k)
            if (moves[k].start == f) {
                // The impact event's time: the clip time the move's last hit pause holds (Combo_Wall_2 pauses twice here, at 0.3209 and 0.3402 s; its clip has one impact event, at 0.3353 s).
                const uint64_t next = k + 1 < 3 ? moves[k + 1].start : f + 60;
                float impact = -1.0f;
                for (uint64_t a : applies)
                    if (a > f && a < next && clip.count(a + 1)) impact = clip[a + 1];
                std::array<uint8_t, 0x430> def{};
                def[0x348 + 0x28] = 1, def[0x348 + 0x2c] = moves[k].level;
                msm2::hitfx::StartIn in;
                in.impactEvent = in.impactPayload = true, in.eventTime = impact, in.impactLevel = 0;
                fx.start(uint32_t(f), def.data(), 0, cls = uint32_t(f), in, has ? &inst : nullptr, now);
            }
        if (!lens.count(f)) continue;
        const float take = lens[f] / kRad - 80.0f, host = fx.offset() / kRad;
        if (std::getenv("HITFX_TRACE") && ((f >= 3978 && f <= 3994) || (f >= 4006 && f <= 4031) || (f >= 4044 && f <= 4060))) std::printf("   %lu clip %.4f take %.3f host %.3f\n", (unsigned long)f, has ? clip[f] : -1.0f, take, host);
        const float d = std::fabs(take - host);
        if (d > worst) worst = d, worstAt = f;
        lowest = std::min(lowest, host);
        // the frames a kick is at rest in the take (the lens stands still for 20 frames and more before the next start)
        if ((f >= 4000 && f <= 4016) || (f >= 4036 && f <= 4050) || (f >= 4066 && f <= 4074)) worstHold = std::max(worstHold, d);
        ++compared;
    }
    std::printf("   take dev/hitpause-1 3950..4075: %d frames, lens offset against the take's: worst %.3f deg at %lu, at rest %.3f deg, lowest %.3f deg (the take: -7.500)\n", compared, worst,
                (unsigned long)worstAt, worstHold, lowest);
    Check(compared > 120, "the take's lens is read on the wall combo's frames");
    Check(worstHold < 0.05f, "the kicks at rest: -3.35 after Combo_Wall_1's light (frozen by the next start), -7.34 after Combo_Wall_2's, -7.5 after Combo_Ground_3's (within 0.05 deg)");
    Check(worst < 0.15f, "the lens offset of every frame is within 0.15 deg of the take's");
    Check(std::fabs(lowest + 7.5f) < 0.05f, "the lowest offset is Medium's -7.5 deg");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 6) {
        std::fprintf(stderr, "usage: hit_effects_host <recordings dir> <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>\n");
        return 2;
    }
    GameMxcsr game;
    try {
        const msm2::assets::Archives archives(argv[2]);
        const msm2::hitfx::Config config = LoadHitEffectsConfig(archives);
        {  // the install's numbers
            const auto change = [&](const char* n) {
                const msm2::hitfx::FovEntry* e = msm2::hitfx::Fov(config, msm2::wam::Crc32Name(n));
                return e ? e->change : 999.0f;
            };
            Check(change("kImpact_Light") == -4.0f && change("kImpact_Medium") == -7.5f && change("kImpact_Heavy") == -10.0f && change("kImpact_Extreme") == -12.5f,
                  "the install's FOV entries by impact level: -4, -7.5, -10, -12.5 degrees");
            Check(change("kPopUp") == 5.0f && change("kComboEnder") == 5.0f, "and by selector tag: kPopUp +5, kComboEnder +5");
            Check(std::fabs(config.relStart - 0.0333f) < 1e-6f && std::fabs(config.blendIn - 0.0667f) < 1e-6f && config.relEnd == 0.5f && config.blendOut == 0.7f,
                  "FOVDefaultBlendTimes: start 0.0333 s after the impact, in over 0.0667 s, held until 0.5 s; the blend out's 0.7 s is the class default (0x1dcb0c0)");
            Check(std::fabs(config.phasePercent - 0.33f) < 1e-6f && config.phaseStart == 4.5f && config.phaseFull == 3.5f, "FOVChangePhaseOut: 0.33; the distances 4.5 / 3.5 m are the class defaults (0x1dcaf90)");
            Check(config.maxDegreesPerFrame == 1000.0f && std::fabs(config.yawSpeedToRoll - 0.1f) < 1e-6f && config.resetRollGain == -5.0f && config.resetGain == -2.8f && config.minDistance == 3.5f,
                  "joint tracking: 1000 degrees a frame, yaw speed to roll 0.1, roll reset gain -5; the reset gain -2.8 and the 3.5 m minimum distance are class defaults (0x1dcafd0)");
            const msm2::hitfx::JointEntry* light = msm2::hitfx::Joint(config, msm2::wam::Crc32Name("kImpact_Light"));
            const msm2::hitfx::JointEntry* medium = msm2::hitfx::Joint(config, msm2::wam::Crc32Name("kImpact_Medium"));
            Check(light && std::fabs(light->yaw - 0.7f) < 1e-6f && light->pitch == 1.0f && light->roll == 1.0f && light->maxRoll == 1.5f && !light->cameraSpace,
                  "the joint entry kImpact_Light: yaw 0.7, pitch 1, roll 1, max roll 1.5 degrees, not in camera space");
            Check(medium && std::fabs(medium->yaw - 0.9f) < 1e-6f && std::fabs(medium->pitch - 1.2f) < 1e-6f && medium->roll == 1.5f && medium->maxRoll == 2.0f,
                  "kImpact_Medium: yaw 0.9, pitch 1.2, roll 1.5; its max roll 2 degrees is the class default (0x1dcb190)");
            const msm2::hitfx::Config follow = LoadHitEffectsConfig(archives, "configs/camera/camera_follow_camera_hit_effects.config");
            Check(follow.fov.empty() && follow.joint.empty(), "the follow camera's config has no entry: MSM2's follow camera has no lens kick");
        }
        const char* const* rigArgv = argv + 1;
        {  // a finisher's impact: no FOVLevel on the move, the clip's Extreme, the move's vibration level
            const Seen s = Finisher(rigArgv, config, {{kImpactLevel, Level("kImpact_Extreme")}});
            Check(s.startFrame == 0, "the manager's CombatCameraStart starts the hit effects on the move's first frame");
            Check(s.fovLevel == -1, "the finisher's def has no OverrideImpactFOV: the clip's impact names the level");
            const float impact = FakeHero::kImpactTime, to = -12.5f * kRad;
            float worstHold = 0.0f, before = 0.0f;
            int first = -1;
            for (size_t f = 0; f < s.offset.size(); ++f) {
                if (s.clipTime[f] < impact + config.relStart) before = std::max(before, std::fabs(s.offset[f]));
                else if (first < 0 && s.offset[f] != 0.0f) first = int(f);
                if (s.clipTime[f] > impact + config.relStart + config.blendIn + 0.3f && s.clipTime[f] < FakeHero::kDuration) worstHold = std::max(worstHold, std::fabs(s.offset[f] - to));
            }
            Check(before == 0.0f, "the lens is untouched until 0.0333 s after the impact event");
            Check(first >= 0 && std::fabs(s.clipTime[size_t(first)] - (impact + config.relStart)) <= 2.0f * kDt, "the kick starts within 2 frames of impact + 0.0333 s (frame " + std::to_string(first) + ")");
            Check(worstHold < 0.01f * kRad, "and holds Extreme's -12.5 degrees (0.3 s after the blend in: within 0.01 deg)");
            // The damper: each frame of the hold moves the offset by 1 - exp(-20 dt) of what is left.
            const size_t k = size_t(first) + 6;
            const float want = msm2::ExpDecay(s.offset[k - 1], to, -20.0f, kDt);
            Check(s.offset[k] == want, "the offset follows ExpDecay(-20) to the target bit for bit");
            // After the clip: the idle decay at -2.
            const size_t e = size_t(FakeHero::kDuration / kDt) + 12;
            Check(s.state[e] == 0 && s.offset[e] == msm2::ExpDecay(s.offset[e - 1], 0.0f, -2.0f, kDt), "once the clip is gone the offset returns at ExpDecay(-2)");
            Check(std::fabs(s.offset.back()) < std::fabs(s.offset[e]) * 0.2f, "and is mostly back a second later");
            Check(s.vibrations == 1 && s.vibration == 1, "the impact posts one HeroMeleeVibrationEvent with the move's VibrationLevel (FinisherGround: Light)");
            Check(s.shakes == 0, "and no camera shake (the move has no ApplyCameraShake)");
        }
        {  // the payload's vibration override
            const Seen s = Finisher(rigArgv, config, {{kImpactLevel, Level("kImpact_Heavy")}, {kOverrideVibration, 1}, {kVibrationLevel, Level("kImpact_Heavy")}});
            Check(s.vibrations == 1 && s.vibration == 3, "OverrideVibration on the impact payload: its VibrationLevel (Heavy)");
            float low = 0.0f;
            for (float v : s.offset) low = std::min(low, v);
            Check(std::fabs(low - -10.0f * kRad) < 0.02f * kRad, "a Heavy impact kicks the lens by -10 degrees (" + std::to_string(low / kRad) + ")");
        }
        {  // a payload override of level None posts nothing
            const Seen s = Finisher(rigArgv, config, {{kOverrideVibration, 1}, {kVibrationLevel, Level("kImpact_None")}});
            Check(s.vibrations == 0, "OverrideVibration with kImpact_None: no event");
            float low = 0.0f;
            for (float v : s.offset) low = std::min(low, v);
            Check(low == 0.0f, "an impact without a level (kImpact_None) and a move without FOVLevel: no kick");
        }
        {  // joint tracking and roll on HostHitFx: the cameraTarget joint slides to the camera's right at 1 m/s for 20 frames of a tracked move, then stands
            HostHitFx fx;
            fx.setConfig(config);
            fx.reset(0.0);
            std::array<uint8_t, 0x430> def{};
            def[0x348 + 0x30] = 1, def[0x348 + 0x34] = 1, def[0x348 + 0x38] = 1;  // OverrideImpactRoll, RollLevel Light, EnableCameraJointTracking (ComboGround1's)
            msm2::animgraph::Instance inst{};
            inst.duration = 1.0f;
            msm2::hitfx::StartIn in;
            in.impactEvent = in.impactPayload = true, in.eventTime = 0.3f;
            fx.start(1, def.data(), 0, 7, in, &inst, 0.0);
            Check(fx.tracking(), "a move with EnableCameraJointTracking and a roll level starts the tracking (the joint entry of the level)");
            const msm2::Mat4 identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
            msm2::Mat4 camera = identity;  // at the origin, looking along +Z
            msm2::Mat4 hero = identity;
            hero.r[3] = {0.0f, 0.0f, 6.0f, 1.0f};  // the hero 6 m ahead
            double now = 0.0;
            float yawPeak = 0.0f, rollPeak = 0.0f, yawEnd = 0.0f, rollEnd = 0.0f, pitchWorst = 0.0f;
            for (int f = 0; f < 200; ++f) {
                now += kDt;
                msm2::Mat4 joint = identity;
                joint.r[3] = {std::min(f, 20) * kDt, 1.5f, 0.0f, 1.0f};
                if (f == 60) fx.end(now);  // the move ends: the tracking stops, the roll returns
                fx.track(&joint, {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}});
                inst.phase = float(f) * kDt;
                fx.frame(kDt, f < 60 ? &inst : nullptr, now);
                const msm2::Mat4 out = fx.turn(kDt, camera, hero);
                const float yaw = std::atan2(out.r[2].x, out.r[2].z) / kRad, pitch = std::asin(std::clamp(out.r[2].y, -1.0f, 1.0f)) / kRad;
                const float roll = std::asin(std::clamp(out.r[0].y, -1.0f, 1.0f)) / kRad;
                if (std::fabs(yaw) > std::fabs(yawPeak)) yawPeak = yaw;
                if (std::fabs(roll) > std::fabs(rollPeak)) rollPeak = roll;
                pitchWorst = std::max(pitchWorst, std::fabs(pitch));
                yawEnd = yaw, rollEnd = roll;
            }
            std::printf("   tracking: yaw peak %.3f deg, roll peak %.3f deg, pitch within %.4f deg, at the end yaw %.4f roll %.4f\n", yawPeak, rollPeak, pitchWorst, yawEnd, rollEnd);
            // The joint 6 m ahead moved 1/3 m to the right: 3.18 degrees of bearing, times the entry's yaw scale 0.7, less what the reset gain -2.8 took back meanwhile.
            Check(yawPeak > 1.2f && yawPeak < 2.3f, "the camera yaws after the joint: 0.7 of its 3.18 degrees of bearing, less the reset's pull (peak " + std::to_string(yawPeak) + " deg)");
            Check(std::fabs(rollPeak) > 0.2f && std::fabs(rollPeak) <= 1.5f + 1e-3f, "and rolls against the yaw's speed, within the entry's 1.5 degrees");
            Check(pitchWorst < 0.02f, "a level slide leaves the pitch alone");
            Check(std::fabs(yawEnd) < 0.05f && std::fabs(rollEnd) < 0.01f && !fx.tracking(), "after the move the yaw returns at the reset gain and the roll at its own; the tracking is off");
        }
        TakeLens(argv[1], config);
        // ---- the impact's IsDead (the sounds of a kill): the move's own hit kills the ped although the world's snapshot still shows it alive (the game's
        // sessions of 2026-10-13: about one kill in three voiced as a hit that does not kill, when the hit's release and the impact fell on one frame).
        {
            const std::vector<ImpactSound> kill = ImpactOf(rigArgv, 150.0f, true), spare = ImpactOf(rigArgv, 100000.0f, false);
            Check(kill.size() == 1 && kill[0].dead && !kill[0].finisher,
                  "an X move's impact on a ped the snapshot shows alive, under the one-hit rule: one ImpactSound, IsDead set (the kill's death voice and killing haptic)");
            Check(spare.size() == 1 && !spare[0].dead, "without the rule and with health the hit leaves above the dead line: IsDead clear");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("hit_effects_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
