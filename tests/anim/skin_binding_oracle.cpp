// Original SkinManagerBase 365d4f0 and 365ff40 pose update vs SkinBinding, on installed suit rigs.
// Model handles, writable joint-buffer placement, actor placement and notification/bounds are boundaries;
// original mapping, mirror lookup, QST math, copy and subtree transforms execute in the mapped executable.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/skin_binding.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
// Enter the original creation block with its own stack/register context. The
// original prologue has rbp=rsp+100 and xmm6=1;365df6f is patched to leave before
// ownership/cloth allocation. All hash/copy/local/subtree code between executes.
extern "C" uint8_t SkinInitialOriginal(void* target, void* source, const void* entry);
extern "C" void SkinInitialOriginalReturn();
asm(R"(
.text
.global SkinInitialOriginal
.type SkinInitialOriginal,@function
SkinInitialOriginal:
  push %rbx
  push %rbp
  push %r12
  push %r13
  push %r14
  push %r15
  sub $0x408,%rsp
  lea 0x100(%rsp),%rbp
  mov %rsi,%r15
  movb $0,0x278(%rbp)
  mov $0x3f800000,%eax
  movd %eax,%xmm6
  jmp *%rdx
.global SkinInitialOriginalReturn
SkinInitialOriginalReturn:
  movzbl 0x278(%rbp),%eax
  add $0x408,%rsp
  pop %r15
  pop %r14
  pop %r13
  pop %r12
  pop %rbp
  pop %rbx
  ret
.size SkinInitialOriginal,.-SkinInitialOriginal
)");
namespace {
using namespace msm2;
using namespace msm2::pose;
template<class T> T get(const void* p, size_t off = 0) { T v; std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v); return v; }
template<class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }
struct State {
  std::array<std::array<uint8_t,0x140>,2> models{};
  std::array<std::array<uint8_t,0xe0>,2> instances{};
  std::array<uint8_t,0xb0> component{};
  std::array<uint8_t,0x790> part{};
  std::array<uint8_t,0x18> controller{};
  std::array<uint8_t,0x50> initialList{};
  std::vector<std::unique_ptr<uint8_t[]>> allocations;
  State(const Rig& source, const Rig& target, uint16_t flags) {
    const Rig* rigs[] = {&target, &source};
    for (size_t i = 0; i < 2; ++i) {
      put(models[i].data(), 0x138, uint64_t(rigs[i]->Record()));
      put(instances[i].data(), 0x80, uint64_t(models[i].data()));
      for (size_t j = 0; j < 4; ++j) put(instances[i].data(), j * 20, 1.0f);
    }
    put(controller.data(), 0, uint64_t(instances[1].data()));
    put(controller.data(), 0x10, uint32_t(1));
    put(component.data(), 0x10, uint64_t(controller.data()));
    put(part.data(), 0, uint32_t(1));
    put(part.data(), 8, uint32_t(2));
    put(part.data(), 0x754, flags);
  }
  void initialJoints(std::span<const uint16_t> joints) {
    put(initialList.data(), 0x18, uint64_t(joints.data()));
    put(initialList.data(), 0x3e, uint16_t(joints.size()));
    put(models[0].data(), 0xc0, uint64_t(initialList.data()));
    put(instances[0].data(), 0x94, uint16_t(0xffff));
  }
};
State* bindingState;
MSABI void* Instance(const uint32_t* handle) { return *handle ? bindingState->instances.at(*handle - 1).data() : nullptr; }
MSABI void* Allocate(size_t bytes, const char*, uint32_t) {
  auto& p = bindingState->allocations.emplace_back(std::make_unique<uint8_t[]>(bytes));
  return p.get();
}
MSABI void* Writable(void* pointer) { return pointer; }
MSABI void Place(void* instance, const void* matrix, const void*) { std::memcpy(instance, matrix, 64); }
MSABI void Boundary() {}
void jump(ts::Oracle& o, uint64_t site, uint64_t target) {
  const int32_t delta = int32_t(target - site - 5);
  *reinterpret_cast<uint8_t*>(o.exe.base + site) = 0xe9;
  std::memcpy(reinterpret_cast<void*>(o.exe.base + site + 1), &delta, 4);
}
auto bytes(const auto& v) { return std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(v.data()), v.size() * sizeof v[0]); }
Matrix matrix(const Mat4& m) { Matrix v; std::memcpy(&v, &m, sizeof v); return v; }
uint64_t randomState = 0x54626ba9;
float random(float scale) {
  randomState = randomState * 6364136223846793005ull + 1442695040888963407ull;
  return (float(randomState >> 40) * 0x1p-23f - 1.0f) * scale;
}
// Real suit hashes make3660574's index-as-hash miss. A controlled hash on an otherwise
// installed rig reaches the actual2b12a70 descendant update, without substituting the callee.
bool lowHashBranch(const Rig& source, Rig& target) {
  const SkinBinding map(source, target);
  if (map.Trees().empty()) return false;
  const uint16_t joint = map.Trees().front().joint;
  auto* joints = get<uint8_t*>(target.Record(), 8);
  put(joints, size_t(joint) * 16 + 8, uint32_t(joint));
  auto* lookup = get<uint8_t*>(target.Record(), 0x10);
  std::vector<std::array<uint32_t,2>> rows(target.Joints());
  for (size_t i = 0; i < rows.size(); ++i) {
    rows[i] = get<std::array<uint32_t,2>>(lookup, i * 8);
    if (rows[i][1] == joint) rows[i][0] = joint;
  }
  std::sort(rows.begin(), rows.end());
  std::memcpy(lookup, rows.data(), rows.size() * 8);
  return true;
}
}

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  using Build = MSABI void (*)(void*, void*);
  using Frame = MSABI void (*)(void*, void*, void*);
  using Euler = MSABI void* (*)(void*, const void*, uint32_t);
  const auto build = o.fn<Build>(0x365d4f0);
  const auto frame = o.fn<Frame>(0x365ff40);
  o.exe.patch_jump(0x2cf61a0, (const void*)&Instance);
  o.exe.patch_jump(0x2af3e10, (const void*)&Allocate);
  o.exe.patch_jump(0x3098620, (const void*)&Writable);
  o.exe.patch_jump(0x2cf66b0, (const void*)&Place);
  o.exe.patch_jump(0x2b13cb0, (const void*)&Boundary);
  o.exe.patch_jump(0x3661d80, (const void*)&Boundary);
  o.exe.patch_jump(0x2cf6400, (const void*)&Boundary);
  o.exe.patch_jump(0x365df6f, (const void*)&SkinInitialOriginalReturn);
  // Skip only the Windows thread-safe static guard. Compute its mirror matrix with the original initializer.
  jump(o, 0x365ffda, 0x366000b);
  const float euler[3] = {0, 0x1.921fb6p+1f, 0};
  o.fn<Euler>(0x311c960)(reinterpret_cast<void*>(o.exe.base + 0xc246c80), euler, 0);
  const Matrix mirror = get<Matrix>(reinterpret_cast<const void*>(o.exe.base + 0xc246c80));
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const Rig peter(archives.Extract(animgraph::HeroModel("peter")));
  const Rig miles(archives.Extract(animgraph::HeroModel("miles")));
  const uint32_t frames = argc > 1 ? uint32_t(std::strtoul(argv[1], nullptr, 10)) : 32;
  std::ifstream list(argc > 2 ? argv[2] : "re/cloth/suits.txt");
  if (!list) return 2;
  ts::Checker k{"skin_binding_oracle"};
  uint64_t cases = 0, jointWords = 0, matches = 0, trees = 0, unmapped = 0, lowHashRigs = 0,
           initialCases = 0, initialWords = 0, initialBranches = 0;
  std::string path;
  while (std::getline(list, path)) {
    const Rig& source = path.find("miles") == std::string::npos ? peter : miles;
    for (bool lowHash : {false, true}) {
      const auto modelAsset = archives.Extract(path);
      Rig target(modelAsset);
      const auto initialJoints = SkinBinding::InitialJoints(assets::Dat1(modelAsset));
      if (lowHash) {
        if (!lowHashBranch(source, target)) continue;
        ++lowHashRigs;
      }
      Matrix identity{};
      for (size_t i = 0; i < 4; ++i) identity.m[i][i] = 1;
      Commands bind(0x2000, 0x32, 0);
      bind.Empty(0, 0);
      bind.Finish();
      const auto initial = Run(bind, target, identity).model;
      for (uint16_t flags : {uint16_t(0), uint16_t(2), uint16_t(0x4000), uint16_t(0x4002)}) {
        const bool mirrored = flags & 2, subtrees = flags & 0x4000;
        const SkinBinding port(source, target, flags);
        State native(source, target, flags);
        bindingState = &native;
        build(native.component.data(), native.part.data());
        const uint32_t count = get<uint32_t>(native.part.data(), 0x38);
        const uint32_t branchCount = get<uint32_t>(native.part.data(), 0x34);
        k.eq_u32(port.Matches().size(), count, "matched count", cases);
        k.eq_u32(port.Trees().size(), branchCount, "tree count", cases);
        k.eq_bytes(bytes(port.Matches()), {get<const uint8_t*>(native.part.data(), 0x10), count * sizeof(SkinBinding::Match)}, "joint map", cases);
        k.eq_bytes(bytes(port.Trees()), {get<const uint8_t*>(native.part.data(), 0x20), branchCount * sizeof(SkinBinding::Tree)}, "unmatched local matrices", cases);
        std::vector<Matrix> sourcePose(source.Joints()), original = initial, got = initial;
        put(native.instances[0].data(), 0xd8, uint64_t(original.data()));
        put(native.instances[1].data(), 0xd8, uint64_t(sourcePose.data()));
        // Actual default lists, an empty runtime list and reversed lists exercise
        // the native recorded iteration order and the copy-only creation path.
        std::vector<uint16_t> reversed = initialJoints;
        std::reverse(reversed.begin(), reversed.end());
        for (const std::span<const uint16_t> selected : {std::span<const uint16_t>(initialJoints),
              std::span<const uint16_t>(), std::span<const uint16_t>(reversed)}) {
          original = initial;
          got = initial;
          for (Matrix& m : sourcePose) {
            Mat4 mat = QuatToMat4(AxisAngle({0.2f, 0.8f, 0.5f}, random(3.0f)));
            mat.r[3] = {random(8), random(8), random(8), 1};
            m = matrix(mat);
          }
          native.initialJoints(selected);
          const bool expected = subtrees ? false : SkinInitialOriginal(native.instances[0].data(), native.instances[1].data(),
                                                                       reinterpret_cast<const void*>(o.exe.base + 0x365dd61));
          const bool placed = port.Initialize(sourcePose, got, selected);
          k.eq_u32(placed, expected, "initial helper-placement flag", initialCases);
          k.eq_bytes(bytes(got), bytes(original), "initial full target matrices", initialCases);
          initialWords += uint64_t(target.Joints()) * 16;
          initialBranches += placed;
          ++initialCases;
        }
        // Subsequent updates retain the initialized entity matrices, including helpers.
        for (uint32_t f = 0; f < frames; ++f) {
          Mat4 actorMat = QuatToMat4(AxisAngle({0.1f, 0.9f, 0.3f}, random(3.0f)));
          actorMat.r[3] = {random(100), random(100), random(100), 1};
          const Matrix actor = matrix(actorMat);
          std::memcpy(native.instances[1].data(), &actor, sizeof actor);
          for (Matrix& m : sourcePose) {
            Mat4 mat = QuatToMat4(AxisAngle({0.2f, 0.8f, 0.5f}, random(3.0f)));
            mat.r[3] = {random(8), random(8), random(8), 1};
            m = matrix(mat);
          }
          // Perturb prior helper poses as cloth would; copied joints and native subtree preservation still agree.
          if (f & 1) for (size_t i = 0; i < got.size(); ++i) {
            const float offset = random(0.05f);
            original[i].m[3][0] += offset;
            got[i].m[3][0] += offset;
          }
          frame(native.component.data(), native.part.data(), nullptr);
          port.Apply(sourcePose, got, mirrored ? &mirror : nullptr, subtrees ? &actor : nullptr);
          if (std::memcmp(got.data(), original.data(), got.size() * sizeof(Matrix)) && k.failed < 8) {
            for (size_t j = 0; j < got.size(); ++j) if (std::memcmp(&got[j], &original[j], sizeof(Matrix))) {
              std::printf("%s flags%04x frame%u first joint%zu\n", path.c_str(), flags, f, j);
              break;
            }
          }
          k.eq_bytes(bytes(got), bytes(original), "full target entity matrices", cases);
          jointWords += uint64_t(target.Joints()) * 16;
          ++cases;
        }
        matches += count;
        trees += branchCount;
        unmapped += port.Unmapped().size();
        std::printf("%s lowhash%d flags%04x: joints%u matches%u trees%u unmapped%zu\n", path.c_str(), lowHash, flags,
                    target.Joints(), count, branchCount, port.Unmapped().size());
      }
    }
  }
  std::printf("skin_binding_oracle: %llu frames, %llu matrix words, %llu matches, %llu trees, %llu unmapped\n",
              (unsigned long long)cases, (unsigned long long)jointWords, (unsigned long long)matches,
              (unsigned long long)trees, (unsigned long long)unmapped);
  std::printf("controlled index-as-hash branch rigs: %llu\n", (unsigned long long)lowHashRigs);
  std::printf("native part creation: %llu cases, %llu matrix words, %llu helper-placement flags\n",
              (unsigned long long)initialCases, (unsigned long long)initialWords, (unsigned long long)initialBranches);
  return k.report();
}
