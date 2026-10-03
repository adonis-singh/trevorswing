#include "msm2/skin_binding.h"

#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>

#include "../../engine/src/core/lifted/crt.h"
#include "msm2/assets.h"
#include "tse/simd.h"

namespace msm2::pose {
namespace {

template<class T> T get(const void* p, size_t off = 0) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
  return v;
}
template<class T> void put(void* p, size_t off, T v) {
  std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v);
}

struct MapState {
  std::array<std::array<uint8_t,0x140>,2> models{};
  std::array<std::array<uint8_t,0xe0>,2> instances{};
  std::vector<std::unique_ptr<uint8_t[]>> allocations;
};
thread_local MapState* mapState = nullptr;
const char kMapAllocationLabel[] = "SkinManager joint map";

uint64_t skinInstance(uint64_t handle) {
  const uint32_t h = get<uint32_t>(reinterpret_cast<const void*>(handle));
  if (!h) return 0;
  if (!mapState || h > mapState->instances.size()) throw std::logic_error("skin binding: invalid model handle");
  return uint64_t(mapState->instances[h - 1].data());
}
uint64_t skinAllocate(uint64_t bytes) {
  if (!mapState) throw std::logic_error("skin binding: allocation outside builder");
  auto& a = mapState->allocations.emplace_back(std::make_unique<uint8_t[]>(size_t(bytes)));
  return uint64_t(a.get());
}

#include "../../engine/src/core/lifted/runtime.h"
uint64_t G(uint64_t rva) { return rva; }  // lifted call return addresses; all data operands are bound
[[noreturn]] void liftBadTarget(uint64_t, uint64_t) { throw std::logic_error("skin binding: indirect target"); }
#include "binding.inc"

Mat4 mat(const Matrix& m) { Mat4 v; std::memcpy(&v, &m, sizeof v); return v; }
Matrix matrix(const Mat4& m) { Matrix v; std::memcpy(&v, &m, sizeof v); return v; }

}  // namespace

SkinBinding::SkinBinding(const Rig& source, const Rig& target, uint16_t flags)
    : source_(source), target_(target), flags_(flags) {
  if (flags & ~uint16_t(0x4002)) throw std::invalid_argument("skin binding: unsupported part mode");
  MapState state;
  const Rig* rigs[] = {&target, &source};
  for (size_t i = 0; i < 2; ++i) {
    put(state.models[i].data(), 0x138, uint64_t(rigs[i]->Record()));
    put(state.instances[i].data(), 0x80, uint64_t(state.models[i].data()));
  }
  std::array<uint8_t,0xb0> component{};
  std::array<uint8_t,0x790> part{};
  put(part.data(), 0, uint32_t(1));
  put(part.data(), 8, uint32_t(2));
  put(part.data(), 0x754, flags);
  MapState* prior = mapState;
  mapState = &state;
  try {
    f365d4f0::skinMapBuild(component.data(), part.data());
  } catch (...) {
    mapState = prior;
    throw;
  }
  mapState = prior;
  const auto* matches = get<const Match*>(part.data(), 0x10);
  const auto* trees = get<const Tree*>(part.data(), 0x20);
  const uint32_t matchCount = get<uint32_t>(part.data(), 0x38);
  const uint32_t treeCount = get<uint32_t>(part.data(), 0x34);
  if (matchCount) matches_.assign(matches, matches + matchCount);
  if (treeCount) trees_.assign(trees, trees + treeCount);
  std::vector<bool> covered(target.Joints());
  const auto* joints = get<const uint8_t*>(target.Record(), 8);
  for (const Match& m : matches_) {
    const uint16_t descendants = flags & 0x4000 ? get<uint16_t>(joints, size_t(m.joint) * 16 + 4) : 0;
    for (uint32_t i = m.joint; i <= uint32_t(m.joint) + descendants; ++i) covered.at(i) = true;
  }
  const auto* lookup = get<const uint8_t*>(target.Record(), 0x10);
  for (const Tree& t : trees_) {
    // 3660574 passes the stored index into 2b12a70's HASH lookup. Preserve the native lookup, including misses.
    for (uint32_t k = 0; k < target.Joints(); ++k) if (get<uint32_t>(lookup, k * 8) == t.joint) {
      const uint32_t joint = get<uint32_t>(lookup, k * 8 + 4);
      const uint16_t descendants = get<uint16_t>(joints, size_t(joint) * 16 + 4);
      for (uint32_t i = joint; i <= joint + descendants; ++i) covered.at(i) = true;
      break;
    }
  }
  for (uint16_t i = 0; i < target.Joints(); ++i) if (!covered[i]) unmapped_.push_back(i);
}

std::vector<uint16_t> SkinBinding::InitialJoints(const assets::Dat1& model) {
  const auto lists = model.Section(0x811902d7);
  if (lists.size() < 0x50) throw std::invalid_argument("skin binding: missing default mesh joint list");
  const uint64_t offset = get<uint64_t>(lists.data(), 0x18);
  const uint16_t count = get<uint16_t>(lists.data(), 0x3e);
  if (offset > lists.size() || size_t(count) * 2 > lists.size() - offset)
    throw std::invalid_argument("skin binding: default mesh joint list outside asset");
  std::vector<uint16_t> result(count);
  if (count) std::memcpy(result.data(), lists.data() + offset, size_t(count) * 2);
  return result;
}

bool SkinBinding::Initialize(std::span<const Matrix> source, std::span<Matrix> target,
                             std::span<const uint16_t> joints) const {
  if (source.size() != source_.Joints() || target.size() != target_.Joints())
    throw std::invalid_argument("skin binding: source/target joint count");
  if (flags_ & 0x4000) return false;
  for (const uint16_t joint : joints) if (joint >= target_.Joints())
    throw std::invalid_argument("skin binding: initial joint outside target rig");
  MapState state;
  const Rig* rigs[] = {&target_, &source_};
  const void* matrices[] = {target.data(), source.data()};
  for (size_t i = 0; i < 2; ++i) {
    put(state.models[i].data(), 0x138, uint64_t(rigs[i]->Record()));
    put(state.instances[i].data(), 0x80, uint64_t(state.models[i].data()));
    put(state.instances[i].data(), 0xd8, uint64_t(matrices[i]));
  }
  f365d4f0::skinInitialCopy(state.instances[0].data(), state.instances[1].data());
  const auto* records = get<const uint8_t*>(target_.Record(), 8);
  const auto* locals = get<const uint8_t*>(target_.Record(), 0x18);
  bool placed = false;
  for (const uint16_t joint : joints) {
    const uint8_t* record = records + size_t(joint) * 16;
    if (f365d4f0::skinJointLookup(state.models[1].data(), get<uint32_t>(record, 8)) != uint32_t(-1)) continue;
    const int16_t parent = get<int16_t>(record);
    if (parent == -1) continue;
    const uint32_t sourceParent = f365d4f0::skinJointLookup(state.models[1].data(), get<uint32_t>(records, size_t(parent) * 16 + 8));
    if (sourceParent == uint32_t(-1)) continue;
    const uint8_t* qst = locals + size_t(joint) * 48;
    Matrix local;
    f365d4f0::skinLocalRotation(&local, qst + 0x10);
    for (size_t row = 0; row < 3; ++row) for (size_t col = 0; col < 3; ++col)
      local.m[row][col] = simd::cvtss_f32(simd::mul_ss(simd::set_ss(get<float>(qst, row * 4)), simd::set_ss(local.m[row][col])));
    for (size_t col = 0; col < 3; ++col) local.m[3][col] = get<float>(qst, 0x20 + col * 4);
    local.m[3][3] = 1;
    const Mat4 desired = Mul(mat(local), mat(source[sourceParent]));
    f365d4f0::skinInitialBranch(state.instances[0].data(), record, &desired);
    placed = true;
  }
  return placed;
}

void SkinBinding::Apply(std::span<const Matrix> source, std::span<Matrix> target, const Matrix* mirror,
                        const Matrix* actor) const {
  if (source.size() != source_.Joints() || target.size() != target_.Joints())
    throw std::invalid_argument("skin binding: source/target joint count");
  if (bool(flags_ & 2) != (mirror != nullptr)) throw std::invalid_argument("skin binding: mirror matrix required only for mirrored map");
  if (bool(flags_ & 0x4000) != (actor != nullptr)) throw std::invalid_argument("skin binding: actor required only for subtree matches");
  std::array<uint8_t,0x140> model{};
  std::array<uint8_t,0xe0> instance{};
  put(model.data(), 0x138, uint64_t(target_.Record()));
  put(instance.data(), 0x80, uint64_t(model.data()));
  put(instance.data(), 0xd8, uint64_t(target.data()));
  if (actor) std::memcpy(instance.data(), actor, sizeof *actor);
  const auto from = [&](uint16_t i) { return mirror ? Mul(mat(*mirror), mat(source[i])) : mat(source[i]); };
  for (const Match& m : matches_) {
    if (actor) {
      const Mat4 world = Mul(from(m.source), mat(*actor));  // 3660278/3660312 then in-place31151e0
      f365d4f0::skinJointWorldApply(instance.data(), m.hash, &world);
    } else target[m.joint] = matrix(from(m.source));  // 36603b0..3660454
  }
  for (const Tree& t : trees_) {
    // 3660490..3660574: local*sourceParent, then desired*inverse(existing branch root).
    const Mat4 desired = Mul(mat(t.local), from(t.source));
    const Mat4 delta = Mul(desired, InverseAffine(mat(target[t.joint])));
    f365d4f0::skinTreeApply(instance.data(), t.joint, &delta);  // native hash lookup, not inferred index placement
  }
}

}  // namespace msm2::pose
