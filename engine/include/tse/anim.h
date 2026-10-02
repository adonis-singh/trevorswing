// Animation clips (clips.tsc) on the player ped, and a clip player that layers clips the way the GTA host drives
// TASK_PLAY_ANIM: each play blends in over its blend time while every older layer blends out at the same speed. The
// layers are composed by GTA's motion-tree compose job (tse/motion_tree.h) on the ped's frame layout.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "tse/cache.h"
#include "tse/motion_tree.h"
#include "tse/ped.h"

namespace tse {

// rage crAnimation evaluation, ported from GTA5_Enhanced.
// Channel ops of one track, 0x1d280a0: evaluates `n` ops of the sequence `seq` (its 32-byte header + data) between
// frames `frame` and `frame + 1` at `alpha` into the track's vec4 `out` (16-byte aligned; components without an
// op keep their value). Quantised channels interpolate the integers, then scale; cached quaternions rebuild the
// missing component (or normalise) with rsqrtps and one Newton step.
void evalClipOps(const uint8_t* seq, const fmt::ClipOp* ops, uint32_t n, uint32_t frame, float alpha, float* out);

// Animation time -> sequence, frame within it and interpolation weight, as 0x1d379e0 computes them.
struct AnimFrame {
    uint32_t seq, frame;
    float alpha;
};

// The functions below take a crAnimation in GTA's in-memory layout (ClipSet::rage, 0x60 bytes): +0x10/+0x11 flag
// bytes, +0x14 u16 frames, +0x16 u16 frames per sequence, +0x18 duration, +0x1c track signature (dofSignature),
// +0x40 sequence pointer array, +0x48 u16 count, +0x50 tracks ({u16 id, u8 kind, u8 track}), +0x58 u16 count.
AnimFrame frameAt(const uint8_t* anim, float t);
// Mover at animation time t, 0x1d379e0 (root motion refs path, flag 0x11 bit 0): out = rotation quaternion xyzw
// (identity when absent), translation xyz_ (zero when absent). False when the sequence has no refs.
bool moverAt(const uint8_t* anim, float t, float out[8]);
// Mover change from time - delta to time, looping in [start, end], 0x1d36810 (machine translation,
// src/core/lifted): out = rotation, translation as moverAt. False when a mover sample fails.
bool moverDelta(const uint8_t* anim, float time, float delta, float start, float end, float out[8]);
// Mover extraction 0x15c7340 (machine translation): extractor (0x50 bytes, GTA layout: +0x20 -> {frame pointer
// array}, +0x38/+0x44 cached {u32 layout signature, u16 byte offset, u16 dof id, u8 track} of the mover translation /
// rotation DOFs, refreshed from the frame layout when the signature differs) reads the current frame's mover DOFs
// (frame +0x48 -> {+0 buffer, +8 layout, +0x1c signature}); out (0x70 bytes): +0 translation / dt, +0x60 yaw / dt.
// dt below 1e-6 in magnitude gives zeros.
void extractMover(uint8_t* extractor, float dt, float* out);

class ClipSet {
public:
    explicit ClipSet(const std::string& path);
    uint32_t find(std::string_view dict, std::string_view clip) const;  // fatal if absent
    float duration(uint32_t clip) const { return clips_[clip].duration; }
    const char* name(uint32_t clip) const { return file_.str(clips_[clip].name); }

    std::span<const fmt::ClipAnim> anims() const { return anims_; }
    std::span<const fmt::Clip> clips() const { return clips_; }
    const uint8_t* seqData(const fmt::ClipAnim& a, uint32_t seq) const { return seqData_ + seqs_[a.seqStart + seq].offset; }
    uint32_t seqSize(const fmt::ClipAnim& a, uint32_t seq) const { return seqs_[a.seqStart + seq].size; }
    const CacheFile& file() const { return file_; }
    // Ops of track `track` (index into the animation's tracks) in sequence `seq`.
    std::span<const fmt::ClipOp> ops(const fmt::ClipAnim& a, uint32_t seq, uint32_t track) const;
    const uint8_t* rage(uint32_t anim) const { return rage_[anim].b; }
    // The clip in GTA's layout (what a clip node +0x40 points at): +0x10 u32 kind; kind 1 +0x50 the animation, f32
    // +0x58 start, +0x5c end, +0x60 rate; kind 2 +0x50 entries (0x18 bytes: f32 +0 start, +4 end, +8 rate, +0x10 the
    // animation), u16 +0x58 count, f32 +0x60 duration.
    const uint8_t* rageClip(uint32_t clip) const { return rageClips_[clip].b; }
    std::vector<FrameDof> animDofs(uint32_t anim) const;  // the animation's tracks in their order

private:
    struct alignas(16) RageAnim {
        uint8_t b[0x60];
    };
    struct alignas(16) RageClip {
        uint8_t b[0x70];
    };
    struct alignas(8) RageClipEntry {
        uint8_t b[0x18];
    };
    static_assert(sizeof(RageClipEntry) == 0x18);
    struct RageTrack {  // crAnimation +0x50 entry
        uint16_t id;
        uint8_t kind, track;
    };
    CacheFile file_;
    std::span<const fmt::Clip> clips_;
    std::span<const fmt::ClipAnim> anims_;
    std::span<const fmt::ClipTrack> tracks_;
    std::span<const fmt::ClipSeq> seqs_;
    std::span<const fmt::ClipTrackOps> trackOps_;
    std::span<const fmt::ClipOp> ops_;
    const uint8_t* seqData_;
    std::vector<RageAnim> rage_;
    std::vector<RageClip> rageClips_;
    std::vector<RageClipEntry> rageEntries_;  // kind 2 clips' entries, one per animation
    std::vector<RageTrack> rageTracks_;
    std::vector<const uint8_t*> seqPtrs_;
};

// A clip's track map in GTA's layout (clip node +0xd0): +4 the frame layout's signature, u32 +0x18 the body's bytes,
// from +0x30 trackMapBody over the clip's animations.
class TrackMap {
public:
    TrackMap(const ClipSet& clips, uint32_t clip, const FrameLayout& layout);
    const uint8_t* data() const { return lines_.front().b; }

private:
    struct alignas(16) Line {
        uint8_t b[16];
    };
    std::vector<Line> lines_;
};

// The ped's clip layers composed by GTA's compose job over its frame layout (pedFrameLayout), the trees as GTA's anim
// tasks build them: the base pose as a Frame node, then per layer Blend(weight)[below, Blend(1, blending at full)
// [a reference to below, the layer's clips]] (TASK_PLAY_ANIM, compose_job_scripted_xfade), without the outer Blend at
// full weight (compose_job_scripted_blend's dive layer once blended in: a Blend at 1 is not exact); three clips are
// Blend(w2 / (w0 + w1 + w2))[Blend(w1 / (w0 + w1))[clip 0, clip 1], clip 2] (TASK_SCRIPTED_ANIMATION,
// compose_job_scripted_blend). The composed frame's bone DOFs are written back over the base, lane by valid lane.
class PedComposer {
public:
    PedComposer(const PedModel& ped, const ClipSet& clips);
    struct Layer {
        uint32_t clips[3];
        float weights[3];
        int n;             // 1 or 3 clips
        float time, weight;  // clip time in seconds
    };
    void pose(std::span<const Layer> layers, std::vector<BoneLocal>& base);
    // The base pose as the Frame node's frame (bone DOFs; every other lane invalid), valid until the next call.
    const uint8_t* frame(const std::vector<BoneLocal>& base);
    // The valid bone lanes of a frame written over pose.
    void read(const uint8_t* frame, std::vector<BoneLocal>& pose) const;
    const FrameLayout& layout() const { return layout_; }

private:
    struct alignas(16) Lane4 {
        float v[4];
    };
    const TrackMap& map(uint32_t clip);
    const PedModel& ped_;
    const ClipSet& clips_;
    FrameLayout layout_;
    mt::Composer composer_;
    std::vector<Lane4> base_;
    mt::Composer::FrameObject baseObject_;
    std::vector<int> bone_;  // per layout DOF: the ped's bone, -1
    std::unordered_map<uint32_t, TrackMap> maps_;
    std::vector<mt::Node> nodes_;
};

class ClipPlayer {
public:
    explicit ClipPlayer(const ClipSet& clips) : clips_(clips) {}
    // A clip that is neither looped nor held blends out over blendOut when it ends. A blend time of 0 cuts.
    void play(uint32_t clip, float blendIn, float blendOut, bool loop, bool holdLast);
    // Three clips weighted (weights sum to 1) as one layer, on the first clip's time line (TASK_SCRIPTED_ANIMATION's
    // three-way blend).
    void playBlend(const uint32_t (&clips)[3], const float (&weights)[3], float blendIn, float blendOut, bool loop,
                   bool holdLast);
    void setWeights(const float (&weights)[3]);  // newest layer, a blend
    void stop(float blendSeconds);  // blends every layer out
    void setTime(float t);          // newest layer: clip time in seconds
    void setRate(float rate);       // newest layer
    void update(float dt);
    // Poses the layers over base (the pose under them: rest or locomotion), oldest first.
    void pose(PedComposer& composer, std::vector<BoneLocal>& base) const;
    // The newest layer plays this clip and is not blending out.
    bool current(uint32_t clip) const { return !layers_.empty() && layers_.back().clips[0] == clip && !layers_.back().out; }

private:
    struct Layer {
        uint32_t clips[3];
        float weights[3];
        int n;  // 1: clips[0]; 3: the blend
        float time, rate, weight, speed, outSpeed;  // speed: weight change per second
        bool loop, hold, out;
    };
    void push(Layer l, float blendIn);
    const ClipSet& clips_;
    std::vector<Layer> layers_;
};

}  // namespace tse
