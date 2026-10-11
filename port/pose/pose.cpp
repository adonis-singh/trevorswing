#include "msm2/pose.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../engine/src/core/lifted/crt.h"
#include "msm2/assets.h"
#include "msm2/qsort.h"
#include "tse/simd.h"

namespace msm2::pose {
namespace lifted {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 pose: %s\n", what);
  std::abort();
}

// 2921050 reads only byte0 of each 16-byte command descriptor at image+9efcbe0.
struct CommandSize { uint8_t bytes, unused[15]; };
const CommandSize kCommandSizes[9] = {{8, {}}, {72, {}}, {192, {}}, {24, {}}, {24, {}},
                                     {24, {}}, {32, {}}, {12, {}}, {216, {}}};

// .data 0x149efcdf0: pshufb masks gathering the 16-bit lanes of a 4-bit mask's set bits (16 x 16 B).
alignas(16) const uint8_t kCompact[0x100] = {
    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x02, 0x03, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x02, 0x03, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x04, 0x05, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x04, 0x05, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x02, 0x03, 0x04, 0x05, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x02, 0x03, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x02, 0x03, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x04, 0x05, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x04, 0x05, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
};
// .data 0x149efcc70: the mirror ops' shuffle and sign masks, 0x40 B per axis variant.
alignas(16) const uint8_t kMirrorMasks[0x180] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x0c, 0x0d, 0x0e, 0x0f, 0x08, 0x09, 0x0a, 0x0b, 0x04, 0x05, 0x06, 0x07, 0x00, 0x01, 0x02, 0x03,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x0c, 0x0d, 0x0e, 0x0f, 0x08, 0x09, 0x0a, 0x0b, 0x04, 0x05, 0x06, 0x07, 0x00, 0x01, 0x02, 0x03,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
// .data 0x14c10e6a0: the double 0x2920c00 scales into the buffer's +0x34 (0 in the image).
double g_cmdTimeScale = 0.0;

// .data 0x149efc190: the root decoder's 17 translation scales, 2^-k (0x28b9150 / 0x28b8480).
const uint32_t kTranslationScale[17] = {
    0x3f800000, 0x3f000000, 0x3e800000, 0x3e000000, 0x3d800000, 0x3d000000,
    0x3c800000, 0x3c000000, 0x3b800000, 0x3b000000, 0x3a800000, 0x3a000000,
    0x39800000, 0x39000000, 0x38800000, 0x38000000, 0x37800000,
};
// .data 0x14a019a90 / 0x14a019b50: 0x3126710's sine and 0x3126590's acos coefficients, as double bits.
const uint64_t kRootSin[11] = {
    0x3ff921fb520817f7ull, 0xbfe4abbc16acf9cdull, 0x3fb4668af65619a5ull, 0xbf7324cc645b6d0eull,
    0x3f23daf748a890afull, 0x3fd0000000000000ull, 0x3ff0000000000000ull, 0x4000000000000000ull,
    0x4008000000000000ull, 0x4010000000000000ull, 0x3fc45f306dc9c883ull,
};
const uint64_t kRootAcos[14] = {
    0x3ff921fb4e6a7138ull, 0xbfcb77f93950ff58ull, 0x3fb6c753b0ea08c1ull, 0xbfa9b0724ab68cb8ull,
    0x3f9fa21f0a6d7d6dull, 0xbf917f8cb268630full, 0x3f7b5218ad7437a2ull, 0xbf54af457f1a7a45ull,
    0x0000000000000000ull, 0x3fe0000000000000ull, 0x3ff0000000000000ull, 0x3ff8000000000000ull,
    0x3ff921fb54442d18ull, 0x400921fb54442d18ull,
};

// .data 0x14a0199c0: identity quaternion used by the modifier's translation
// slerp.
alignas(16) const float kIdentityQuat[4] = {0, 0, 0, 1};

struct ModifierBuildState {
  std::vector<uint8_t> scratch;
  std::vector<uint8_t>* result;
};
thread_local ModifierBuildState* modifierBuildState = nullptr;
uint64_t modifierScratch(uint64_t size) {
  if (!modifierBuildState) Fail("modifier allocator outside builder");
  modifierBuildState->scratch.resize(std::max<size_t>(16, size_t(size)));
  return uint64_t(modifierBuildState->scratch.data());
}
void modifierAllocate(uint64_t out, uint64_t size) {
  if (!modifierBuildState) Fail("modifier cache allocation outside builder");
  auto& result = *modifierBuildState->result;
  result.resize(size_t(size));
  const uint64_t p = uint64_t(result.data());
  std::memcpy(reinterpret_cast<void*>(out), &p, sizeof p);
  *reinterpret_cast<uint8_t*>(out + 8) = 1;
}

// The scratch arena the code allocates from (0x3132ba0 with flags 0: a bump of +0xc; callers restore +0xc).
struct Arena {
  uint64_t base;
  uint32_t capacity, mark, reserved, align, flags;
};
uint64_t poseAlloc(uint64_t arena, uint64_t size, uint64_t align) {
  Arena& a = *reinterpret_cast<Arena*>(arena);
  const uint64_t al = std::max<uint64_t>(align, a.align);
  const uint64_t p = (a.base + a.mark + al - 1) & ~(al - 1);
  if (p + size > a.base + a.capacity) Fail("scratch arena full");
  a.mark = uint32_t(p + size - a.base);
  return p;
}

[[noreturn]] void poseUnported(uint64_t rva) {
  std::fprintf(stderr, "msm2 pose: 0x%llx not ported\n", (unsigned long long)rva);
  std::abort();
}

thread_local std::span<const Modifier* const> currentModifiers;
// 0x28b6680 for an op's handle (+4): the modifier registered by Commands::Clip; none for 0.
uint64_t poseModifier(uint64_t handle) {
  uint32_t h;
  std::memcpy(&h, reinterpret_cast<const void*>(handle), 4);
  if (!h) return 0;
  if (h > currentModifiers.size()) Fail("unregistered pose modifier handle");
  return uint64_t(currentModifiers[h - 1]->Record());
}

#include "../../engine/src/core/lifted/runtime.h"

// 312a050's event-output bump allocator at ba9daa0: base/capacity/mark/alignment (+10).
struct EventArena {
  uint64_t base;
  uint32_t capacity, mark, alignment;
};
thread_local EventArena* eventArena = nullptr;
uint64_t G(uint64_t rva) {
  if (rva == 0xba9daa0) {
    if (!eventArena) Fail("event allocation outside command evaluation");
    return uint64_t(eventArena);
  }
  return rva;
}
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
  std::fprintf(stderr, "msm2 pose: jump at %#llx to %#llx\n", (unsigned long long)site, (unsigned long long)target);
  std::abort();
}

// The samplers' call (out, mask, index, clip record, t, frame0, frame1, alpha, context): 0x28c4450 (simd) or 0x28c5b40
// on the record's clip, at t only (no frame pair given). out gets the joints rounded up to 4, mask a byte each,
// index the joint hashes and -1.
void poseSample(LiftCpu& c, bool simd) {
  const uint64_t* g = c.g;
  const Clip& clip = *reinterpret_cast<const Clip*>(g[9]);
  if (rd<uint64_t>(g[4] + 0x28) != 0 || rd<uint64_t>(g[4] + 0x30) != 0) poseUnported(simd ? 0x28c4450 : 0x28c5b40);
  const float t = rd<float>(g[4] + 0x20);
  std::vector<assets::JointPose> joints;
  std::vector<uint8_t> mask;
  if (simd)
    clip.clip.SampleSimd(t, joints, mask);
  else
    clip.clip.Sample(t, joints, mask);
  std::memcpy(reinterpret_cast<void*>(g[1]), joints.data(), joints.size() * sizeof(assets::JointPose));
  std::memcpy(reinterpret_cast<void*>(g[2]), mask.data(), mask.size());
  const auto hashes = clip.clip.JointHashes();
  std::memcpy(reinterpret_cast<void*>(g[8]), hashes.data(), hashes.size() * 4);
  const uint32_t end = 0xffffffffu;
  std::memcpy(reinterpret_cast<uint8_t*>(g[8]) + hashes.size() * 4, &end, 4);
}

// 3080580 uses the canonical native Qsort; its two event-path comparators are 3080840 and 293e760.
void poseSort(LiftCpu& c) {
  const auto* g = c.g;
  if (int64_t(g[2]) <= 0) return;
  const auto comparator = rd<uint64_t>(g[9] + 8);
  msm2::QsortCmp cmp;
  if (comparator == G(0x3080840)) {
    if (g[8] != 4) Fail("unexpected event joint sort width");
    cmp = [](const void* a, const void* b) {
      const auto x = rd<uint32_t>(uint64_t(a)), y = rd<uint32_t>(uint64_t(b));
      return (x > y) - (x < y);
    };
  } else if (comparator == G(0x293e760)) {
    if (g[8] != 32) Fail("unexpected event record sort width");
    cmp = [](const void* a, const void* b) {
      const auto x = rd<float>(uint64_t(a) + 8), y = rd<float>(uint64_t(b) + 8);
      return (x > y) - (x < y);  // native unordered/equal comparisons both return zero
    };
  } else {
    Fail("unported event comparator");
  }
  msm2::Qsort(reinterpret_cast<void*>(g[1]), size_t(g[2]), size_t(g[8]), cmp);
}

#include "vm.inc"

}  // namespace lifted

using namespace lifted;
using namespace lifted::f2921c50;

namespace {

struct ModifierScope {
  std::span<const Modifier* const> prior;
  explicit ModifierScope(const Commands& commands) : prior(currentModifiers) {
    currentModifiers = commands.Modifiers();
  }
  ~ModifierScope() { currentModifiers = prior; }
};

template <class T>
T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T>
void Put(uint8_t* p, T v) {
  std::memcpy(p, &v, sizeof v);
}

}  // namespace

Rig::Rig(std::vector<uint8_t> modelAsset, uint64_t assetId) : asset_(std::move(modelAsset)), assetId_(assetId) {
  const assets::Dat1 d(asset_);
  const auto header = d.Section(0x90CDB60C);
  if (header.size() < sizeof record_) Fail("rig header shorter than 0x50");
  std::memcpy(record_, header.data(), sizeof record_);
  Put<uint64_t>(record_ + 0x48, Get<uint64_t>(header.data() + 0x10));
  auto section = [&](uint32_t tag) { return uint64_t(d.Section(tag).data()); };
  auto optional = [&](uint32_t tag) { return uint64_t(d.Find(tag).data()); };
  Put<uint64_t>(record_ + 0x08, section(0x15DF9D3B));
  Put<uint64_t>(record_ + 0x10, section(0xEE31971C));
  Put<uint64_t>(record_ + 0x18, section(0xDCC88A19));
  Put<uint64_t>(record_ + 0x20, section(0x2C2CA205));
  Put<uint64_t>(record_ + 0x28, optional(0x0AD3A708));
  Put<uint64_t>(record_ + 0x30, optional(0xC5354B60));
  Put<uint64_t>(record_ + 0x38, optional(0xB7380E8C));
  Put<uint64_t>(record_ + 0x40, optional(0x7496D749));
}

uint16_t Rig::Joints() const { return Get<uint16_t>(record_ + 2); }

void Modifier::Build(uint64_t key, std::span<const Match> matches, float angle, float translation) {
  ModifierBuildState state{{}, &record_};
  ModifierBuildState* prior = modifierBuildState;
  modifierBuildState = &state;
  modifierBuild(key, matches.data(), uint32_t(matches.size()), angle, translation);
  modifierBuildState = prior;
}

Modifier::Modifier(uint64_t key, std::span<const Match> matches, float angle, float translation) {
  Build(key, matches, angle, translation);
}

Modifier::Modifier(const Rig& rig, std::span<const uint8_t> animset, uint64_t modelAsset) {
  const assets::Dat1 d(animset);
  const auto header = d.Find(0xD614B18B), bones = d.Find(0x42F16D0C);
  if (header.empty() || bones.empty()) return;
  if (header.size() < 0x38) Fail("short animset bone header");
  const uint64_t sourceHash = Get<uint64_t>(header.data() + 0x18);
  const auto* rec = static_cast<const uint8_t*>(rig.Record());
  const uint64_t targetHash = Get<uint64_t>(rec + 0x48);
  if (sourceHash == targetHash) return;
  const size_t tableOff = Get<uint32_t>(header.data() + 0x10);
  const size_t transOff = Get<uint32_t>(header.data() + 0x14);
  const size_t count = Get<uint16_t>(header.data());
  if (tableOff + (count + 1) * 12 > bones.size() || transOff + count * 12 > bones.size())
    Fail("animset bone tables outside section");
  const auto* table = reinterpret_cast<const uint8_t*>(Get<uint64_t>(rec + 0x10));
  const auto* local = reinterpret_cast<const Joint*>(Get<uint64_t>(rec + 0x18));
  std::vector<Match> matches;
  size_t s = 0, t = 0;
  while (s < count && t < rig.Joints()) {
    const uint32_t a = Get<uint32_t>(bones.data() + tableOff + s * 12), b = Get<uint32_t>(table + t * 8);
    if (a < b) {
      ++s;
      continue;
    }
    if (a > b) {
      ++t;
      continue;
    }
    const uint32_t j = Get<uint32_t>(table + t * 8 + 4);
    if (j >= rig.Joints()) Fail("animset modifier target joint outside rig");
    Match m{uint16_t(s), uint16_t(j), {}, {}};
    std::memcpy(m.from, bones.data() + transOff + s * 12, sizeof m.from);
    std::memcpy(m.to, local[j].trans, sizeof m.to);
    matches.push_back(m);
    ++s;
    ++t;
  }
  // 0x293f700 comparator used by 0x293fa40's sort: ascending target joint
  // index.
  std::sort(matches.begin(), matches.end(),
            [](const Match& a, const Match& b) { return a.target < b.target; });
  const uint64_t key = (targetHash & 0xffffffff00000000ull) | uint32_t(sourceHash);
  const uint32_t angleBits = 0x3f7fffe6;  // 0x28fa090: .rdata 0x536ed88
  float angle;
  std::memcpy(&angle, &angleBits, 4);
  Build(key, matches, angle, 1.0f);  // 0x28fa029: .rdata 0x52f5cb8
  Put<uint64_t>(record_.data() + 0x4c, Get<uint64_t>(header.data() + 8));
  Put<uint64_t>(record_.data() + 0x54, modelAsset ? modelAsset : rig.AssetId());
}

void Modifier::Apply(std::span<Joint> local) const {
  if (Empty()) return;
  const auto* indices = reinterpret_cast<const uint16_t*>(Get<uint64_t>(record_.data() + 0x30));
  const size_t count = Get<uint16_t>(record_.data() + 0xe) + Get<uint16_t>(record_.data() + 0x10);
  for (size_t i = 0; i < count; ++i)
    if (indices[i] >= local.size()) Fail("modifier joint outside local pose");
  alignas(16) uint8_t pose[0x20] = {};
  Put<uint64_t>(pose + 8, uint64_t(local.data()));
  modifierApply(record_.data(), pose);
}

namespace {

// The sorted {hash, index} locator table's entry for hash (0x2afcb10), or null.
const uint8_t* LocatorEntry(std::span<const uint8_t> table, uint32_t hash) {
  uint32_t lo = 0, hi = uint32_t(table.size() / 8);
  while (lo < hi) {
    const uint32_t mid = (lo + hi) / 2;
    if (Get<uint32_t>(table.data() + 8 * mid) < hash)
      lo = mid + 1;
    else
      hi = mid;
  }
  if (lo == table.size() / 8 || Get<uint32_t>(table.data() + 8 * lo) != hash) return nullptr;
  return table.data() + 8 * lo;
}

}  // namespace

bool Rig::HasLocator(uint32_t hash) const {
  const assets::Dat1 d(asset_);
  return LocatorEntry(d.Find(0x731CBC2E), hash) != nullptr;
}

Rig::Locator Rig::FindLocator(uint32_t hash) const {
  const assets::Dat1 d(asset_);
  const auto table = d.Section(0x731CBC2E), records = d.Section(0x9F614FAB);
  const uint8_t* e = LocatorEntry(table, hash);
  if (!e) Fail("no such locator");
  const uint8_t* r = records.data() + 64 * Get<uint32_t>(e + 4);
  Locator out;
  out.joint = Get<int32_t>(r + 8);
  std::memcpy(out.offset, r + 0x10, sizeof out.offset);
  return out;
}

Clip::Clip(const assets::AnimClip& c) : clip(c) {
  const auto h = c.Header();
  if (!(c.flags & 1) || h[0x15] == 2) Fail("clip record of a codec other than the bit-packed one");
  const auto motion = c.Motion();
  uint32_t flags = c.flags;
  if (!motion.empty() && Get<uint16_t>(motion.data() + 2) != 0) flags |= 0x8000000;
  if (flags & 0x10) flags |= 1u << 23;
  Put<uint32_t>(record + 0x30, flags);
  Put<uint16_t>(record + 0x34, c.frames);
  Put<float>(record + 0x40, c.fps);
  Put<float>(record + 0x44, c.duration);
  record[0x48] = h[0x14];  // 28b6ad7: clip segment count, used by native event times
  Put<uint64_t>(record + 0x68, uint64_t(motion.data()));
  // 28b722a..28b72b7 places the event header while preserving its unwritten bytes.
  const assets::Dat1 d(c.Asset());
  // 28b6ba6/28b6bfd: 293f170 uses the full authored hash table to build event joint masks.
  const auto hashes = d.Find(0xa3b26640);
  Put<uint64_t>(record + 0xa0, uint64_t(hashes.data()));
  Put<uint16_t>(record + 0xc0, uint16_t(hashes.size() / 4));
  const auto events = d.Find(0xdbf17de9);
  if (!events.empty()) {
    if (events.size() < 10 || events.data() + sizeof events_ > d.base + d.size)
      Fail("short native clip event header");
    std::memcpy(events_, events.data(), sizeof events_);
    Put<uint64_t>(events_ + 8, uint64_t(d.Find(0x6962f7de).data()));
    Put<uint16_t>(events_ + 0x10, Get<uint16_t>(events.data() + 8));
    Put<uint64_t>(events_ + 0x18, uint64_t(d.Find(0xfb110305).data()));
    Put<uint64_t>(record + 0x78, uint64_t(events_));
  }
  Put<uint16_t>(record + 0x80, c.joints);
  Put<uint64_t>(record + 0x90, uint64_t(c.BaseRecords()));
  Put<uint16_t>(record + 0xc2, Get<uint16_t>(h.data() + 0x32));
  record[0xc4] = h[0x15];
}

Commands::Commands(uint32_t bytes, uint16_t stackDepth, uint32_t flags) : buffer_(bytes) {
  if (cmdInit(buffer_.data(), bytes, stackDepth) == 0) Fail("command buffer size outside 0x2920c00's range");
  Put<uint32_t>(buffer_.data(), Get<uint32_t>(buffer_.data()) | flags);
}
uint16_t Commands::Nodes() const { return Get<uint16_t>(buffer_.data() + 0x18); }
uint8_t* Commands::Clip(const pose::Clip& clip, uint32_t handle, float t, float t1, float t0, uint32_t flags,
                        uint8_t tag) {
  return reinterpret_cast<uint8_t*>(cmdClip(buffer_.data(), &clip, handle, t, t1, t0, flags, tag));
}
uint8_t* Commands::ClipModified(const pose::Clip& clip, const Modifier* modifier, float t, float t1, float t0,
                                uint32_t flags, uint8_t tag) {
  uint32_t handle = 0;
  if (modifier && !modifier->Empty()) {
    auto it = std::find(modifiers_.begin(), modifiers_.end(), modifier);
    if (it == modifiers_.end()) {
      modifiers_.push_back(modifier);
      handle = uint32_t(modifiers_.size());
    } else {
      handle = uint32_t(it - modifiers_.begin()) + 1;
    }
  }
  return Clip(clip, handle, t, t1, t0, flags, tag);
}
uint8_t* Commands::Blend(float weight, uint8_t mode, uint8_t tag, uint8_t d, uint8_t e, uint8_t f, bool bit3) {
  return reinterpret_cast<uint8_t*>(cmdBlend(buffer_.data(), weight, mode, tag, d, e, f, bit3));
}
uint8_t* Commands::Mirror(uint8_t axis, uint8_t tag) {
  return reinterpret_cast<uint8_t*>(cmdMirror(buffer_.data(), axis, tag));
}
uint8_t* Commands::Empty(uint16_t kind, uint8_t tag) {
  return reinterpret_cast<uint8_t*>(cmdEmpty(buffer_.data(), kind, tag));
}
void Commands::Finish() { cmdFinish(buffer_.data()); }
void Commands::MarkTop() {
  uint8_t* h = buffer_.data();
  const uint8_t* stack = reinterpret_cast<const uint8_t*>(Get<uint64_t>(h + 8));
  Put<uint16_t>(h + 0x20, uint16_t(Get<uint16_t>(stack + 8 * Get<int16_t>(h + 0x1c)) - Get<uint16_t>(h + 0x10)));
}

uint16_t Commands::Top() const {
  const uint8_t* h = buffer_.data();
  const int16_t top = Get<int16_t>(h + 0x1c);
  if (top < 0) return 0xffff;
  const auto* stack = reinterpret_cast<const uint8_t*>(Get<uint64_t>(h + 8));
  return uint16_t(Get<uint64_t>(stack + 8 * top) - Get<uint64_t>(h + 0x10));
}
uint8_t* Commands::Advance(uint16_t node, float delta, SyncRecord& record) {
  if (node != 0xffff && node >= Get<uint16_t>(buffer_.data() + 4)) Fail("retained command offset outside buffer");
  return reinterpret_cast<uint8_t*>(cmdAdvance(buffer_.data(), &record, delta, node));
}
void Commands::ResumeRetained() {
  if (Get<int16_t>(buffer_.data() + 0x1c) == -2) Put<int16_t>(buffer_.data() + 0x1c, 0);
}

Pose Run(const Commands& commands, const Rig& rig, const Matrix& parent) {
  const ModifierScope modifiers(commands);
  if (Get<uint32_t>(commands.Data()) & 0xf0000) Fail("command buffer with errors");
  const uint16_t n = rig.Joints();
  Pose out;
  out.local.resize(n);
  out.mask.resize(n);
  out.hashes.resize(n);
  std::vector<Matrix> model(n + 1u);
  model[0] = parent;
  // The local pose out (0x2928e40): u16 flags, +8 joints, +0x10 mask, +0x18 hashes.
  alignas(16) uint8_t local[0x20] = {};
  Put<uint64_t>(local + 0x08, uint64_t(out.local.data()));
  Put<uint64_t>(local + 0x10, uint64_t(out.mask.data()));
  Put<uint64_t>(local + 0x18, uint64_t(out.hashes.data()));
  static std::vector<uint8_t> scratch(8u << 20);
  Arena arena{uint64_t(scratch.data()), uint32_t(scratch.size()), 0, 0, 16, 0};
  animOpsRun(model.data() + 1, local, nullptr, commands.Data(), rig.Record(), nullptr, nullptr, 0, nullptr, &arena);
  if (arena.mark != 0) Fail("AnimOps_Run left the arena mark");
  out.model.assign(model.begin() + 1, model.end());
  out.flags = Get<uint16_t>(local);
  // 0x2928fa0 remaps local/model to rig order; 0x2928e40 leaves hashes in sampled order. Identify public
  // matrices by the original rig's joint table (+8, 16-byte entries, hash +8), including Empty(0).
  const auto* rec = static_cast<const uint8_t*>(rig.Record());
  const auto* joints = reinterpret_cast<const uint8_t*>(Get<uint64_t>(rec + 8));
  for (uint16_t i = 0; i < n; ++i) out.hashes[i] = Get<uint32_t>(joints + i * 16 + 8);
  return out;
}

std::vector<Matrix> ModelMatrices(std::span<const Joint> local, const Rig& rig, const Matrix& parent) {
  const uint16_t n = rig.Joints();
  if (local.size() != n) Fail("local pose does not match the rig's joint count");
  std::vector<Matrix> model(n + 1u);
  model[0] = parent;  // native parent -1 reads the matrix immediately before the output
  const auto* rec = static_cast<const uint8_t*>(rig.Record());
  const auto* joints = reinterpret_cast<const void*>(Get<uint64_t>(rec + 8));
  modelMatrices(model.data() + 1, local.data(), joints, n);
  model.erase(model.begin());
  return model;
}

RootBlock RootMotionBlock(const Commands& commands) {
  const ModifierScope modifiers(commands);
  if (Get<uint32_t>(commands.Data()) & 0xf0000) Fail("command buffer with errors");
  alignas(16) uint8_t out[0x78] = {};
  rootRun(out, commands.Data(), 2);
  RootBlock b;
  static constexpr size_t kQ[4] = {0x04, 0x24, 0x40, 0x5c}, kT[4] = {0x14, 0x34, 0x50, 0x6c};
  for (int i = 0; i < 4; ++i) {
    std::memcpy(&b.pair[i].q, out + kQ[i], sizeof b.pair[i].q);
    std::memcpy(&b.pair[i].t, out + kT[i], sizeof b.pair[i].t);
  }
  return b;
}

Root RootMotion(const Commands& commands) { return RootMotionBlock(commands).pair[0]; }

ControllerRoots FrameRoots(const Commands& commands) {
  const ModifierScope modifiers(commands);
  if (Get<uint32_t>(commands.Data()) & 0xf0000) Fail("command buffer with errors");
  // 28cb4c6/28cb4bb/28cb4ac: full, marked-frame and marked-0..current records in the controller.
  alignas(16) uint8_t controller[0x628] = {};
  thread_local std::vector<uint8_t> scratch(1u << 20);
  Arena arena{uint64_t(scratch.data()), uint32_t(scratch.size()), 0, 0, 16, 0};
  frameRun(nullptr, nullptr, controller + 0x4c0, controller + 0x538, controller + 0x5b0,
           nullptr, nullptr, nullptr, nullptr, nullptr, commands.Data(), nullptr, 0, 0, 2, &arena, 0);
  if (arena.mark != 0) Fail("frame root executor left the arena mark");
  frameLocal(controller);
  ControllerRoots r;
  std::memcpy(&r.frame.q, controller + 0x53c, sizeof r.frame.q);
  std::memcpy(&r.frame.t, controller + 0x54c, sizeof r.frame.t);
  std::memcpy(&r.fromStart.q, controller + 0x5b4, sizeof r.fromStart.q);
  std::memcpy(&r.fromStart.t, controller + 0x5c4, sizeof r.fromStart.t);
  return r;
}

std::vector<CommandEvent> Events(const Commands& commands, const Rig& rig, std::span<uint8_t> scratch,
                                 uint32_t type, uint32_t maxEvents) {
  const ModifierScope modifiers(commands);
  if (Get<uint32_t>(commands.Data()) & 0xf0000) Fail("command buffer with errors");
  // Only these model members are read by 2afcb10/2afca60, the original event-group locator/joint lookup.
  // Populate them from the owning installed model, rather than casting the 50-byte skeleton as a model.
  const assets::Dat1 model(rig.Asset());
  const auto table = model.Find(0x731cbc2e), records = model.Find(0x9f614fab);
  if (table.size() % 8 || table.size() / 8 > 0xffff)
    Fail("invalid event model locator tables");
  // The record section also contains variable-size authored data after its 64-byte locator records.
  for (size_t off = 0; off < table.size(); off += 8)
    if (Get<uint32_t>(table.data() + off + 4) >= records.size() / 64)
      Fail("event locator index outside the model record section");
  alignas(16) uint8_t lookup[0x150] = {};
  Put<uint16_t>(lookup + 0x50, uint16_t(table.size() / 8));
  Put<uint64_t>(lookup + 0x138, uint64_t(rig.Record()));
  Put<uint64_t>(lookup + 0x140, uint64_t(records.data()));
  Put<uint64_t>(lookup + 0x148, uint64_t(table.data()));
  if (scratch.empty() || scratch.size() > 0xffffffffu) Fail("invalid command event scratch capacity");
  thread_local std::vector<uint8_t> storage;
  storage.resize(std::max((size_t(commands.Nodes()) + 1) * 128, size_t(maxEvents)) * sizeof(CommandEvent));
  Arena arena{uint64_t(scratch.data()), uint32_t(scratch.size()), 0, 0, 16, 0};
  EventArena output{uint64_t(storage.data()), uint32_t(storage.size()), 0, 16};
  if (eventArena) Fail("nested command event evaluation");
  eventArena = &output;
  const void* events = nullptr;
  uint32_t count = 0;
  frameRun(&events, &count, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, lookup,
           commands.Data(), nullptr, maxEvents, type, 2, &arena, 0);
  eventArena = nullptr;
  if (arena.mark != 0) Fail("command event executor left the arena mark");
  if (count > storage.size() / sizeof(CommandEvent) || (count && !events)) Fail("invalid command event output");
  std::vector<CommandEvent> out(count);
  if (count) std::memcpy(out.data(), events, count * sizeof(CommandEvent));
  return out;
}

Mat4 Pose::Joint(uint32_t hash) const {
  const auto j = std::find(hashes.begin(), hashes.end(), hash);
  if (j == hashes.end()) Fail("no such joint in the rig");
  Mat4 m;
  std::memcpy(&m, &model[size_t(j - hashes.begin())], sizeof m);
  return m;
}

Mat4 Pose::Locator(const Rig& rig, uint32_t hash) const {
  const Rig::Locator loc = rig.FindLocator(hash);
  Mat4 offset{}, joint;
  for (int i = 0; i < 4; ++i) offset.r[i] = {loc.offset[i][0], loc.offset[i][1], loc.offset[i][2], 0.0f};
  offset.r[3].w = 1.0f;
  if (loc.joint < 0) return offset;
  std::memcpy(&joint, &model.at(loc.joint), sizeof joint);
  return Mul(offset, joint);
}

}  // namespace msm2::pose
