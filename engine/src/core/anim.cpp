#include "tse/anim.h"

#include "tse/simd.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tse {

namespace {

template <class T>
T rd(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

uint32_t mask(uint32_t bits) { return bits >= 32 ? 0xffffffffu : (1u << bits) - 1; }  // .rdata 0x270c550

// qword at the dword holding bit `bit`, shifted down by bit & 31, as the evaluator reads bit fields.
uint64_t bitsAt(const uint8_t* base, uint32_t bit) { return rd<uint64_t>(base + (bit >> 5) * 4) >> (bit & 31); }

float lerpInt(float b0, float b1, float alpha) { return (b1 - b0) * alpha + b0; }

// x * (0.5 - r*r*x*0.5) * r + r) with r = rsqrtps(x): the Newton-refined rsqrt times x, per lane.
simd::f32x4 newtonRsqrt(simd::f32x4 x) {
    const simd::f32x4 half = simd::set1_ps(0.5f);
    simd::f32x4 r = simd::rsqrt_ps(x);
    simd::f32x4 t = simd::mul_ps(simd::mul_ps(simd::mul_ps(r, r), x), half);
    return simd::add_ps(simd::mul_ps(simd::sub_ps(half, t), r), r);
}

// sqrt(max(1 - (x*x + y*y) - z*z, 0)) as the static / cached quaternion paths compute it (0 when 1 - s <= FLT_MIN).
simd::f32x4 rebuildW(simd::f32x4 v) {
    simd::f32x4 sq = simd::mul_ps(v, v);
    simd::f32x4 s = simd::add_ps(simd::add_ps(simd::shuffle_ps<0x00>(sq, sq), simd::shuffle_ps<0x55>(sq, sq)), simd::shuffle_ps<0xaa>(sq, sq));
    simd::f32x4 d = simd::sub_ps(simd::set1_ps(1.0f), s);
    simd::f32x4 ok = simd::cmplt_ps(simd::set1_ps(1.17549435e-38f), d);
    return simd::and_ps(simd::mul_ps(newtonRsqrt(d), d), ok);
}

}  // namespace

void evalClipOps(const uint8_t* seq, const fmt::ClipOp* ops, uint32_t n, uint32_t frame, float alpha, float* out) {
    const uint32_t numFrames = rd<uint16_t>(seq + 0x16), chunkSize = seq[0x1e];
    const int32_t numChunks = (static_cast<int32_t>(numFrames + chunkSize) - 1) / static_cast<int32_t>(chunkSize);
    const uint8_t* data = seq + 0x20;
    const uint32_t frameLen = rd<uint16_t>(seq + 0x18);
    const uint8_t* f0 = data + rd<uint32_t>(seq + 0xc) + static_cast<uint32_t>(frameLen * frame);
    const uint8_t* f1 = f0 + frameLen;
    for (uint32_t i = 0; i < n; i++) {
        const fmt::ClipOp& op = ops[i];
        const uint8_t* ch = data + op.dataInt * 4u;
        float* dst = out + op.index;
        switch (op.type) {
            case 0: {  // static quaternion: xyz stored, w rebuilt
                simd::f32x4 v = simd::loadu_ps(reinterpret_cast<const float*>(ch));
                simd::store_ps(dst, simd::insert_ps<0x30>(v, rebuildW(v)));
                break;
            }
            case 1:  // static vector3 (the stored 16 bytes, w is whatever follows)
                simd::store_ps(dst, simd::loadu_ps(reinterpret_cast<const float*>(ch)));
                break;
            case 2: *dst = rd<float>(ch); break;
            case 3: {  // raw float per frame
                uint32_t o = (op.frameBit >> 3) & 0x1ffc;
                float v0 = rd<float>(f0 + o), v1 = rd<float>(f1 + o);
                *dst = (v1 - v0) * alpha + v0;
                break;
            }
            case 4: {  // quantised float per frame: bits * quantum + offset
                uint32_t o = (op.frameBit >> 3) & ~3u, sh = op.frameBit & 31, m = mask(rd<uint32_t>(ch));
                uint32_t b0 = static_cast<uint32_t>(rd<uint64_t>(f0 + o) >> sh) & m;
                uint32_t b1 = static_cast<uint32_t>(rd<uint64_t>(f1 + o) >> sh) & m;
                float v = lerpInt(static_cast<float>(static_cast<int64_t>(b0)), static_cast<float>(static_cast<int64_t>(b1)), alpha);
                *dst = v * rd<float>(ch + 4) + rd<float>(ch + 8);
                break;
            }
            case 5: {  // indirect quantised: per-frame index into a quantised value table
                uint32_t o = (op.frameBit >> 3) & ~3u, sh = op.frameBit & 31;
                uint32_t fm = mask(rd<uint32_t>(ch)), valueBits = rd<uint32_t>(ch + 4), vm = mask(valueBits);
                uint32_t i0 = static_cast<uint32_t>(rd<uint64_t>(f0 + o) >> sh) & fm;
                uint32_t i1 = static_cast<uint32_t>(rd<uint64_t>(f1 + o) >> sh) & fm;
                const uint8_t* table = ch + 0x14;
                uint32_t b0 = static_cast<uint32_t>(bitsAt(table, i0 * valueBits)) & vm;
                uint32_t b1 = static_cast<uint32_t>(bitsAt(table, i1 * valueBits)) & vm;
                float v = lerpInt(static_cast<float>(static_cast<int64_t>(b0)), static_cast<float>(static_cast<int64_t>(b1)), alpha);
                *dst = v * rd<float>(ch + 0xc) + rd<float>(ch + 0x10);
                break;
            }
            case 6: {  // linear float: per chunk a start value, then Elias-like coded second differences
                uint32_t chunk = frame / chunkSize, j = frame % chunkSize;
                uint32_t counts = rd<uint32_t>(ch + 4);
                uint32_t c1 = counts & 0xff, c2 = (counts >> 8) & 0xff, c3 = (counts >> 16) & 0xff;
                uint32_t chunkOff = static_cast<uint32_t>(bitsAt(ch, c1 * chunk + 0x80)) & mask(c1);
                uint32_t vpos = chunk * c2 + c1 * static_cast<uint32_t>(numChunks) + 0x80;
                uint32_t value = static_cast<uint32_t>(bitsAt(ch, vpos)) & mask(c2);
                uint32_t next = static_cast<uint32_t>(bitsAt(ch, vpos + c2)) & mask(c2);
                uint32_t pos = c2 * static_cast<uint32_t>(numChunks) + c1 * static_cast<uint32_t>(numChunks) + 0x80 + chunkOff;
                uint32_t prev = 0, inc = 0;
                for (uint32_t k = 0;; k++) {
                    prev = value;
                    uint32_t low = static_cast<uint32_t>(bitsAt(ch, pos)) & mask(c3);
                    pos += c3;
                    uint32_t rest = static_cast<uint32_t>(bitsAt(ch, pos));
                    uint32_t zeros = rest ? static_cast<uint32_t>(__builtin_ctz(rest)) : 32;
                    uint32_t mag = (zeros << (c3 & 31)) | low;
                    pos += 1 + zeros + (mag != 0);
                    uint32_t signWord = rest >> (zeros & 31);
                    uint32_t delta = (signWord & 2) ? 0u - mag : mag;
                    inc += delta;
                    value = prev + inc;
                    if (k >= j) break;
                }
                if (j == chunkSize - 1) value = next;
                float v = lerpInt(static_cast<float>(static_cast<int32_t>(prev)), static_cast<float>(static_cast<int32_t>(value)), alpha);
                *dst = rd<float>(ch + 8) * v + rd<float>(ch + 0xc);
                break;
            }
            case 7: {  // cached quaternion: the component op.index rebuilt from the other three (lanes 0-2)
                simd::f32x4 v = simd::load_ps(out), w = rebuildW(v);
                alignas(16) float a[4], b[4], r[4];
                simd::store_ps(a, v), simd::store_ps(b, w);
                for (uint32_t k = 0, src = 0; k < 4; k++) r[k] = k == op.index ? b[0] : a[src++];
                simd::store_ps(out, simd::load_ps(r));
                break;
            }
            case 8: {  // normalise the quaternion
                simd::f32x4 v = simd::load_ps(out), sq = simd::mul_ps(v, v);
                simd::f32x4 s = simd::add_ps(sq, simd::shuffle_ps<0xb1>(sq, sq));
                s = simd::add_ps(s, simd::shuffle_ps<0x4e>(s, s));
                simd::store_ps(out, simd::mul_ps(newtonRsqrt(s), v));
                break;
            }
            default: break;
        }
    }
}

ClipSet::ClipSet(const std::string& path) : file_(path) {
    clips_ = file_.get<fmt::Clip>("clips");
    anims_ = file_.get<fmt::ClipAnim>("anims");
    tracks_ = file_.get<fmt::ClipTrack>("tracks");
    seqs_ = file_.get<fmt::ClipSeq>("seqs");
    trackOps_ = file_.get<fmt::ClipTrackOps>("trackops");
    ops_ = file_.get<fmt::ClipOp>("ops");
    seqData_ = file_.bytes("seqdata").data();
    seqPtrs_.resize(seqs_.size());
    for (size_t s = 0; s < seqs_.size(); s++) seqPtrs_[s] = seqData_ + seqs_[s].offset;
    rageTracks_.resize(tracks_.size());
    for (size_t t = 0; t < tracks_.size(); t++)
        rageTracks_[t] = {static_cast<uint16_t>(tracks_[t].boneTag), static_cast<uint8_t>(tracks_[t].kind),
                          static_cast<uint8_t>(tracks_[t].track)};
    rage_.resize(anims_.size());
    for (size_t i = 0; i < anims_.size(); i++) {
        const fmt::ClipAnim& a = anims_[i];
        uint8_t* b = rage_[i].b;
        std::memset(b, 0, sizeof rage_[i].b);
        b[0x10] = static_cast<uint8_t>(a.flags), b[0x11] = static_cast<uint8_t>(a.flags >> 8);
        uint16_t frames = static_cast<uint16_t>(a.frames), limit = static_cast<uint16_t>(a.frameLimit),
                 count = static_cast<uint16_t>(a.seqCount), trackCount = static_cast<uint16_t>(a.trackCount);
        const uint8_t* const* arr = seqPtrs_.data() + a.seqStart;
        const RageTrack* trk = rageTracks_.data() + a.trackStart;
        const uint32_t sig = dofSignature(animDofs(static_cast<uint32_t>(i)));
        std::memcpy(b + 0x14, &frames, 2), std::memcpy(b + 0x16, &limit, 2), std::memcpy(b + 0x18, &a.duration, 4);
        std::memcpy(b + 0x1c, &sig, 4);
        std::memcpy(b + 0x40, &arr, 8), std::memcpy(b + 0x48, &count, 2), std::memcpy(b + 0x4a, &count, 2);
        std::memcpy(b + 0x50, &trk, 8), std::memcpy(b + 0x58, &trackCount, 2), std::memcpy(b + 0x5a, &trackCount, 2);
    }
    rageClips_.resize(clips_.size());
    rageEntries_.resize(anims_.size());
    for (size_t c = 0; c < clips_.size(); c++) {
        const fmt::Clip& cl = clips_[c];
        uint8_t* b = rageClips_[c].b;
        std::memset(b, 0, sizeof rageClips_[c].b);
        std::memcpy(b + 0x10, &cl.kind, 4);
        if (cl.kind == 1) {
            const fmt::ClipAnim& a = anims_[cl.animStart];
            const uint8_t* anim = rage_[cl.animStart].b;
            std::memcpy(b + 0x50, &anim, 8);
            std::memcpy(b + 0x58, &a.start, 4), std::memcpy(b + 0x5c, &a.end, 4), std::memcpy(b + 0x60, &a.rate, 4);
            continue;
        }
        if (cl.kind != 2) fatal(std::string(name(static_cast<uint32_t>(c))) + ": clip kind " + std::to_string(cl.kind));
        for (uint32_t k = 0; k < cl.animCount; k++) {
            const fmt::ClipAnim& a = anims_[cl.animStart + k];
            uint8_t* e = rageEntries_[cl.animStart + k].b;
            const uint8_t* anim = rage_[cl.animStart + k].b;
            std::memset(e, 0, sizeof rageEntries_[0].b);
            std::memcpy(e, &a.start, 4), std::memcpy(e + 4, &a.end, 4), std::memcpy(e + 8, &a.rate, 4);
            std::memcpy(e + 0x10, &anim, 8);
        }
        const uint8_t* entries = rageEntries_[cl.animStart].b;
        const uint16_t count = static_cast<uint16_t>(cl.animCount);
        const uint32_t one = 1;  // the ycd's ClipAnimationList +0x64, 1 in every file (CodeWalker's Clip.cs)
        std::memcpy(b + 0x50, &entries, 8), std::memcpy(b + 0x58, &count, 2), std::memcpy(b + 0x5a, &count, 2);
        std::memcpy(b + 0x60, &cl.duration, 4), std::memcpy(b + 0x64, &one, 4);
    }
}

std::vector<FrameDof> ClipSet::animDofs(uint32_t anim) const {
    const fmt::ClipAnim& a = anims_[anim];
    std::vector<FrameDof> dofs;
    for (const RageTrack& r : std::span(rageTracks_).subspan(a.trackStart, a.trackCount)) dofs.push_back({r.track, r.id, r.kind});
    return dofs;
}

std::span<const fmt::ClipOp> ClipSet::ops(const fmt::ClipAnim& a, uint32_t seq, uint32_t track) const {
    const fmt::ClipTrackOps& t = trackOps_[seqs_[a.seqStart + seq].trackOpStart + track];
    return ops_.subspan(t.opStart, t.opCount);
}

static const uint8_t* animSeq(const uint8_t* anim, uint32_t s) { return rd<const uint8_t* const*>(anim + 0x40)[s]; }

AnimFrame frameAt(const uint8_t* anim, float t) {
    uint32_t frames = rd<uint16_t>(anim + 0x14), frameLimit = rd<uint16_t>(anim + 0x16), seqCount = rd<uint16_t>(anim + 0x48);
    float pos = static_cast<float>(static_cast<int32_t>(frames - 1)) * t / rd<float>(anim + 0x18);
    float limit = static_cast<float>(static_cast<int32_t>(frameLimit));
    uint32_t s = static_cast<uint32_t>(static_cast<int64_t>(pos / limit));
    s = std::min(s, seqCount - 1);
    float local = pos - static_cast<float>(static_cast<int64_t>(static_cast<uint64_t>(frameLimit * s)));
    local = local < 0 ? 0.0f : (limit < local ? limit : local);
    uint32_t seqFrames = rd<uint16_t>(animSeq(anim, s) + 0x16);
    uint32_t f = std::min(static_cast<uint32_t>(static_cast<int64_t>(local)), seqFrames - 2);
    float alpha = local - static_cast<float>(static_cast<int64_t>(f));
    alpha = alpha < 0 ? 0.0f : (1.0f < alpha ? 1.0f : alpha);
    return {s, f, alpha};
}

bool moverAt(const uint8_t* anim, float t, float out[8]) {
    if (!(anim[0x11] & 1)) fatal("moverAt: animation without root motion refs (0x1d379e0 generic path not ported)");
    AnimFrame af = frameAt(anim, t);
    const uint8_t* seq = animSeq(anim, af.seq);
    alignas(16) float q[4] = {0, 0, 0, 1}, p[4] = {0, 0, 0, 0};
    uint8_t counts = seq[0x1f];
    const auto* refs = reinterpret_cast<const fmt::ClipOp*>(seq + rd<uint32_t>(seq + 0x10));
    evalClipOps(seq, refs, counts >> 4, af.frame, af.alpha, p);
    evalClipOps(seq, refs + (counts >> 4), counts & 0xf, af.frame, af.alpha, q);
    std::memcpy(out, q, sizeof q), std::memcpy(out + 4, p, sizeof p);
    return (counts & 0xf) != 0 || counts >= 0x10;
}

uint32_t ClipSet::find(std::string_view dict, std::string_view clip) const {
    for (uint32_t i = 0; i < clips_.size(); i++)
        if (dict == file_.str(clips_[i].dict) && clip == file_.str(clips_[i].name)) return i;
    fatal(file_.path() + ": no clip " + std::string(dict) + "/" + std::string(clip));
}

TrackMap::TrackMap(const ClipSet& clips, uint32_t clip, const FrameLayout& layout) {
    const fmt::Clip& c = clips.clips()[clip];
    std::vector<std::vector<FrameDof>> dofs;
    for (uint32_t a = c.animStart; a < c.animStart + c.animCount; a++) dofs.push_back(clips.animDofs(a));
    const std::vector<uint16_t> body = trackMapBody(layout, dofs);
    const uint32_t bytes = static_cast<uint32_t>(2 * body.size());
    lines_.resize(3 + (bytes + 15) / 16);
    uint8_t* m = lines_.front().b;
    std::memcpy(m + 4, &layout.signature, 4), std::memcpy(m + 0x18, &bytes, 4);
    std::memcpy(m + 0x30, body.data(), bytes);
}

PedComposer::PedComposer(const PedModel& ped, const ClipSet& clips)
    : ped_(ped), clips_(clips), layout_(ped.frameLayout()), composer_(layout_), base_(layout_.bytes / 16),
      baseObject_(composer_.frameObject(reinterpret_cast<const uint8_t*>(base_.data()))) {
    for (const FrameLayout::Entry& e : layout_.dofs) bone_.push_back(e.track <= 2 ? ped.boneByTag(e.id) : -1);
}

const TrackMap& PedComposer::map(uint32_t clip) {
    auto it = maps_.find(clip);
    if (it == maps_.end()) it = maps_.emplace(clip, TrackMap(clips_, clip, layout_)).first;
    return it->second;
}

const uint8_t* PedComposer::frame(const std::vector<BoneLocal>& base) {
    std::memset(base_.data(), 0xff, base_.size() * sizeof(Lane4));
    for (size_t i = 0; i < layout_.dofs.size(); i++) {
        if (bone_[i] < 0) continue;
        const FrameLayout::Entry& e = layout_.dofs[i];
        const BoneLocal& b = base[bone_[i]];
        const Vec3& v = e.track == 0 ? b.trans : b.scale;
        float* lane = base_[e.offset / 16].v;
        if (e.track == 1) std::memcpy(lane, b.rot, 16);
        else lane[0] = v.x, lane[1] = v.y, lane[2] = v.z, lane[3] = 0;
    }
    return reinterpret_cast<const uint8_t*>(base_.data());
}

void PedComposer::read(const uint8_t* frame, std::vector<BoneLocal>& pose) const {
    for (size_t i = 0; i < layout_.dofs.size(); i++) {
        if (bone_[i] < 0) continue;
        const FrameLayout::Entry& e = layout_.dofs[i];
        BoneLocal& b = pose[bone_[i]];
        float lane[4];
        std::memcpy(lane, frame + e.offset, 16);
        float* out[4] = {&b.trans.x, &b.trans.y, &b.trans.z, nullptr};
        if (e.track == 1) out[0] = b.rot, out[1] = b.rot + 1, out[2] = b.rot + 2, out[3] = b.rot + 3;
        if (e.track == 2) out[0] = &b.scale.x, out[1] = &b.scale.y, out[2] = &b.scale.z;
        for (int k = 0; k < 4; k++) {
            uint32_t bits;
            std::memcpy(&bits, lane + k, 4);
            if (out[k] && bits != 0xffffffffu) *out[k] = lane[k];
        }
    }
}

void PedComposer::pose(std::span<const Layer> layers, std::vector<BoneLocal>& base) {
    frame(base);
    nodes_.assign(1 + 8 * layers.size(), mt::Node{});
    size_t used = 0;
    auto node = [&] { return &nodes_[used++]; };
    auto clipNode = [&](uint32_t clip, float time) {
        mt::Node* n = node();
        mt::header(*n, mt::kClip);
        mt::clip(*n, clips_.rageClip(clip), map(clip).data(), time, 0, 0x80);
        return n;
    };
    auto blendNode = [&](float weight, bool atFull, mt::Node* a, mt::Node* b) {
        mt::Node* n = node();
        mt::header(*n, mt::kBlend);
        mt::blend(*n, mt::kBlend, weight, atFull);
        mt::children(*n, {a, b});
        return n;
    };
    mt::Node* below = node();
    mt::header(*below, mt::kFrame, mt::kKeepOutput);
    mt::frame(*below, &baseObject_);
    for (const Layer& l : layers) {
        mt::Node* clipsTree = clipNode(l.clips[0], l.time);
        if (l.n == 3) {
            const float w01 = l.weights[0] + l.weights[1], w012 = w01 + l.weights[2];
            clipsTree = blendNode(w01 > 0 ? l.weights[1] / w01 : 0, false, clipsTree, clipNode(l.clips[1], l.time));
            clipsTree = blendNode(w012 > 0 ? l.weights[2] / w012 : 0, false, clipsTree, clipNode(l.clips[2], l.time));
        }
        mt::Node* ref = node();
        mt::header(*ref, mt::kReference);
        mt::reference(*ref, below);
        mt::Node* task = blendNode(1, true, ref, clipsTree);
        below = l.weight >= 1 ? task : blendNode(l.weight, false, below, task);
        below->b[0xa] = mt::kKeepOutput;
    }
    read(composer_.run(*below), base);
}

void ClipPlayer::push(Layer l, float blendIn) {
    for (Layer& o : layers_)
        if (!o.out) o.out = true, o.speed = -1.0f / blendIn;
    layers_.push_back(l);
}

void ClipPlayer::play(uint32_t clip, float blendIn, float blendOut, bool loop, bool holdLast) {
    push({{clip, clip, clip}, {1, 0, 0}, 1, 0, 1, 0, 1.0f / blendIn, 1.0f / blendOut, loop, holdLast, false}, blendIn);
}

void ClipPlayer::playBlend(const uint32_t (&clips)[3], const float (&weights)[3], float blendIn, float blendOut, bool loop,
                           bool holdLast) {
    push({{clips[0], clips[1], clips[2]}, {weights[0], weights[1], weights[2]}, 3, 0, 1, 0, 1.0f / blendIn, 1.0f / blendOut, loop,
          holdLast, false},
         blendIn);
}

void ClipPlayer::setWeights(const float (&weights)[3]) {
    for (int i = 0; i < 3; i++) layers_.back().weights[i] = weights[i];
}

void ClipPlayer::stop(float blendSeconds) {
    for (Layer& l : layers_)
        if (!l.out) l.out = true, l.speed = -1.0f / blendSeconds;
}

void ClipPlayer::setTime(float t) { layers_.back().time = t; }
void ClipPlayer::setRate(float rate) { layers_.back().rate = rate; }

void ClipPlayer::update(float dt) {
    for (Layer& l : layers_) {
        float d = clips_.duration(l.clips[0]);
        l.time += l.rate * dt;
        if (l.loop) l.time = std::fmod(l.time, d);
        else if (l.time >= d) {
            l.time = d;
            if (!l.hold && !l.out) l.out = true, l.speed = -l.outSpeed;
        }
        l.weight = std::clamp(l.weight + l.speed * dt, 0.0f, 1.0f);
    }
    std::erase_if(layers_, [](const Layer& l) { return l.out && l.weight == 0; });
}

void ClipPlayer::pose(PedComposer& composer, std::vector<BoneLocal>& base) const {
    std::vector<PedComposer::Layer> layers;
    for (const Layer& l : layers_)
        layers.push_back({{l.clips[0], l.clips[1], l.clips[2]}, {l.weights[0], l.weights[1], l.weights[2]}, l.n, l.time, l.weight});
    composer.pose(layers, base);
}

}  // namespace tse
