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

void ClipSet::sample(uint32_t clip, float t, const PedModel& ped, std::vector<BoneLocal>& pose) const {
    const fmt::Clip& c = clips_[clip];
    for (uint32_t ai = c.animStart; ai < c.animStart + c.animCount; ai++) {
        const fmt::ClipAnim& a = anims_[ai];
        float len = a.end - a.start;
        float u = t >= c.duration ? len : std::fmod(t * a.rate, len);
        AnimFrame af = frameAt(rage(ai), a.start + u);
        const uint8_t* seq = seqData(a, af.seq);
        for (uint32_t ti = 0; ti < a.trackCount; ti++) {
            const fmt::ClipTrack& tr = tracks_[a.trackStart + ti];
            if (tr.track > 1) continue;
            int b = ped.boneByTag(tr.boneTag);
            if (b < 0) continue;
            BoneLocal& bl = pose[b];
            alignas(16) float v[4];
            if (tr.track == 0) v[0] = bl.trans.x, v[1] = bl.trans.y, v[2] = bl.trans.z, v[3] = 0;
            else std::memcpy(v, bl.rot, sizeof v);
            auto o = ops(a, af.seq, ti);
            evalClipOps(seq, o.data(), static_cast<uint32_t>(o.size()), af.frame, af.alpha, v);
            if (tr.track == 0) bl.trans = {v[0], v[1], v[2]};
            else std::memcpy(bl.rot, v, sizeof v);
        }
    }
}

void blendPose(std::vector<BoneLocal>& a, const std::vector<BoneLocal>& b, float w) {
    if (w <= 0) return;
    if (w >= 1) {
        a = b;
        return;
    }
    float wi = 1 - w;
    for (size_t i = 0; i < a.size(); i++) {
        BoneLocal& x = a[i];
        const BoneLocal& y = b[i];
        x.trans = {wi * x.trans.x + w * y.trans.x, wi * x.trans.y + w * y.trans.y, wi * x.trans.z + w * y.trans.z};
        x.scale = {wi * x.scale.x + w * y.scale.x, wi * x.scale.y + w * y.scale.y, wi * x.scale.z + w * y.scale.z};
        float d = x.rot[0] * y.rot[0] + x.rot[1] * y.rot[1] + x.rot[2] * y.rot[2] + x.rot[3] * y.rot[3];
        float s = d < 0 ? -w : w, l = 0;
        for (int k = 0; k < 4; k++) x.rot[k] = wi * x.rot[k] + s * y.rot[k], l += x.rot[k] * x.rot[k];
        l = std::sqrt(l);
        for (int k = 0; k < 4; k++) x.rot[k] /= l;
    }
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

void ClipPlayer::pose(const PedModel& ped, std::vector<BoneLocal>& base) const {
    std::vector<BoneLocal> tmp, part;
    for (const Layer& l : layers_) {
        tmp = base;
        clips_.sample(l.clips[0], l.time, ped, tmp);
        // the weighted mean as running blends: clip i enters with its share of the weights so far
        float sum = l.weights[0];
        for (int i = 1; i < l.n; i++) {
            sum += l.weights[i];
            if (l.weights[i] <= 0) continue;
            part = base;
            clips_.sample(l.clips[i], l.time, ped, part);
            blendPose(tmp, part, l.weights[i] / sum);
        }
        blendPose(base, tmp, l.weight);
    }
}

}  // namespace tse
