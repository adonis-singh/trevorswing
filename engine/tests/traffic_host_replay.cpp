// A held population, ped/vehicle AI, vehicle creation or driving controls call on engine memory: the player's GTA5_Enhanced.exe mapped by
// tse::mapGtaImage, the traffic state the call reads loaded from a traffic_capture.py capture of its held dump
// (tse::GtaCapture), and the call's translation (tse::traffic::VehiclePopulation / PedPopulation / PedAIStep /
// VehicleControls) run at the game's entry rsp, on stack pages at the game's addresses holding the call's recorded
// stack (GTA's code stores stack addresses). No GTA code runs. The AI queues are serial as in tse_traffic_replay
// (counts and worker counts 0), pool blocks come from a 0xcd arena, rand is the lifted CRT's on the recorded seed,
// the TLS slots point at the game thread's captured block.
// The call's post dumps of .data and of heap the capture holds are compared with the recording, word by word; a word
// only one side changed is counted apart (the population job runs inline here, on a worker in GTA). The pages
// veh_population_results 0xf03640 dumps (the finished job's results, later in the frame) are compared with that dump
// instead.
//
//   tse_traffic_host_replay <capture> <GTA dir> <recording dir> <hook> <seq>
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "../../tests/common/recording.h"
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/teb.h"
#include "tse/gta_capture.h"
#include "tse/gta_image.h"
#include "tse/traffic.h"
#include "tse/world_frame.h"
#include "traffic_fixture.h"
#include "tse/vehicle_boot.h"

uint64_t G(uint64_t rva) { return tse::gtaAddr(rva); }
uint64_t liftCode(uint64_t p) { return p - tse::kGtaImageBase; }
void liftBadTarget(uint64_t site, uint64_t target) {
  std::fprintf(stderr, "traffic: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
               (unsigned long long)target);
  std::abort();
}
void liftUnreached(uint64_t rva) {
  std::fprintf(stderr, "traffic: reached 0x%llx, not executed in the trace the translation was made from\n",
               (unsigned long long)rva);
  std::abort();
}

namespace {

constexpr uint64_t kQueues[] = {0x443beb8, 0x4440828, 0x4437478, 0x4445198};
constexpr uint64_t kQueueCount = 0x3008, kQueueWorkers = 0x4968;
constexpr uint64_t kStackBelow = 0x40000;  // stack pages mapped below the entry rsp
constexpr uint64_t kArenaSize = 64 << 20;

uint64_t g_arena = 0, g_arena_top = 0, g_createdVehicle = 0;
struct RemainingWorld final : tse::traffic::ControlServices {
  uint64_t call(uint64_t, uint64_t target, uint64_t, uint64_t, uint64_t, uint64_t, uint32_t) final {
    std::fprintf(stderr, "traffic held replay reached unresolved world callback %#llx\n",
                 (unsigned long long)liftCode(target));
    std::abort();
  }
} remainingWorld;
tse::traffic::NativeWorldServices world(remainingWorld);
uint64_t arena_alloc(uint64_t size) {
  uint64_t p = g_arena_top;
  g_arena_top += (size + 15) & ~15ull;
  if (g_arena_top > g_arena + kArenaSize) {
    std::fprintf(stderr, "arena full\n");
    std::abort();
  }
  return p;
}

void on_segv(int, siginfo_t* si, void* ctx) {
  std::fprintf(stderr, "fault at %p, rip %#llx\n", si->si_addr,
               (unsigned long long)((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP]);
  std::_Exit(3);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 6) {
    std::fprintf(stderr, "usage: %s <capture> <GTA dir> <recording dir> <hook> <seq>\n", argv[0]);
    return 2;
  }
  const std::string hook = argv[4];
  using Step = void (*)(uint64_t rsp, const ts::Regs& r);
  const std::map<std::string, Step> steps = {
      {"veh_population", [](uint64_t rsp, const ts::Regs&) { world.call(rsp,G(0xf03890)); }},
      {"ped_population", [](uint64_t rsp, const ts::Regs&) { world.call(rsp,G(0xd6a9d0)); }},
      {"veh_ai", [](uint64_t rsp, const ts::Regs& r) {
         float dt;
         std::memcpy(&dt, r.xmm[2], 4);
         tse::traffic::VehicleAIStep(rsp, r.rcx, r.rdx, dt);
       }},
      {"veh_create", [](uint64_t rsp, const ts::Regs& r) {
         g_createdVehicle = tse::traffic::VehicleCreate(rsp, r.rcx, r.rdx, r.r8, r.r9);
       }},
      {"veh_controls", [](uint64_t rsp, const ts::Regs& r) { tse::traffic::VehicleControls(rsp, r.rcx, r.rdx); }},
      {"ped_ai", [](uint64_t rsp, const ts::Regs& r) {
         float dt;
         std::memcpy(&dt, r.xmm[2], 4);
         tse::traffic::PedAIStep(rsp, r.rcx, r.rdx, dt);
       }}};
  if (!steps.count(hook)) {
    std::fprintf(stderr, "no translation for hook %s\n", hook.c_str());
    return 2;
  }
  const uint64_t seq = std::strtoull(argv[5], nullptr, 0);
  auto rec = ts::Recording::load(argv[3], {hook, "veh_population_results"});
  const ts::Call* call = nullptr;
  auto calls = rec.calls(hook);
  for (auto& c : calls)
    if (c.seq == seq) call = &c;
  if (!call) {
    std::fprintf(stderr, "%s has no complete %s call %lu\n", argv[3], hook.c_str(), (unsigned long)seq);
    return 2;
  }

  const ts::Call* results = nullptr;
  std::vector<ts::Call> finished;
  if (hook == "veh_population" && rec.hook_by_name("veh_population_results")) finished = rec.calls("veh_population_results");
  for (auto& r : finished)
    if (r.frame == call->frame) results = &r;

  tse::mapGtaImage(argv[2]);
  tse::GtaCapture cap(argv[1]);
  const uint64_t live = rec.image_base;
  for (uint64_t q : kQueues) {
    std::memset((void*)G(q + kQueueCount), 0, 4);
    std::memset((void*)G(q + kQueueWorkers), 0, 4);
  }
  g_arena = g_arena_top = (uint64_t)mmap(nullptr, kArenaSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  std::memset((void*)g_arena, 0xcd, kArenaSize);
  TrafficFixture trafficFixture(arena_alloc,tse::veh::runVehicleTask);
  tse::traffic::TrafficServiceScope trafficScope(trafficFixture);
  std::memcpy(&crtRandSeed, call->pre_dump("crt").data() + 0x1c, 4);
  const auto tls = call->pre_dump("tls_block");  // the game thread's TLS block, in the capture's blocks
  if (tls.size() != 8) {
    std::fprintf(stderr, "%s call %lu has no 8-byte tls_block dump\n", hook.c_str(), (unsigned long)seq);
    return 2;
  }
  uint64_t tls_block;
  std::memcpy(&tls_block, tls.data(), 8);
  useTls(tls_block);

  const uint64_t rsp = call->pre_regs().rsp;
  auto blocks = cap.blockRanges();
  for (uint64_t p = (rsp & ~0xfffull) - kStackBelow; p < ((rsp + 0x300 + 0xfff) & ~0xfffull); p += 0x1000) {
    bool captured = false;
    for (auto [lo, hi] : blocks) captured |= p >= lo && p < hi;
    if (!captured && mmap((void*)p, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                          -1, 0) != (void*)p) {
      std::fprintf(stderr, "stack page %#lx is taken\n", (unsigned long)p);
      return 2;
    }
  }
  auto stack = call->pre_dump("stack");
  std::memcpy((void*)rsp, stack.data(), stack.size());

  // The post dumps compared: image dumps at the mapped image, heap dumps the capture holds whole at their game
  // address; each one's input is that memory before the call.
  auto in_live = [&](uint64_t v) { return v >= live && v < live + 0x6000000; };
  auto captured = [&](uint64_t lo, uint64_t hi) {
    for (auto [blo, bhi] : blocks)
      if (lo >= blo && hi <= bhi) return true;
    return false;
  };
  // VehicleCreate 0xed0680's fifth argument is a Matrix* at entry rsp+0x28.
  // Restoring the recorded stack above overwrites the capture's relocation for an image-resident matrix.
  if (hook == "veh_create") {
    uint64_t matrix;
    std::memcpy(&matrix, reinterpret_cast<const void*>(rsp + 0x28), 8);
    if (in_live(matrix)) {
      matrix = matrix - live + tse::kGtaImageBase;
      std::memcpy(reinterpret_cast<void*>(rsp + 0x28), &matrix, 8);
    }
  }
  std::map<const ts::Dump*, std::vector<uint8_t>> inputs;
  for (auto& post : call->post->dumps) {
    if (!post.ok || post.kind != 0) continue;
    const uint8_t* at = in_live(post.addr) ? (const uint8_t*)G(post.addr - live) : (const uint8_t*)post.addr;
    if (in_live(post.addr) || captured(post.addr, post.addr + post.data.size()))
      inputs[&post].assign(at, at + post.data.size());
  }

  struct sigaction sa = {};
  sa.sa_sigaction = on_segv;
  sa.sa_flags = SA_SIGINFO;
  sigaction(SIGSEGV, &sa, nullptr);
  sigaction(SIGBUS, &sa, nullptr);
  ts::Regs regs = call->pre_regs();
  for (uint64_t* g : {&regs.rcx, &regs.rdx, &regs.r8, &regs.r9})  // arguments into the image (veh_controls' queue item)
    if (in_live(*g)) *g = *g - live + tse::kGtaImageBase;
  steps.at(hook)(rsp, regs);

  // A recorded dump's qwords pointing into the game's image relocated to the mapped image.
  ts::Checker vs_rec{hook + " translation on engine memory vs recording"};
  if (hook == "veh_create") {
    uint64_t want = call->post_regs().rax;
    if (in_live(want)) want = want - live + tse::kGtaImageBase;
    vs_rec.eq_bytes({reinterpret_cast<const uint8_t*>(&g_createdVehicle), 8},
                    {reinterpret_cast<const uint8_t*>(&want), 8}, "created vehicle", call->frame);
  }
  std::map<std::string, uint64_t> one_sided;
  for (auto& [dump, in] : inputs) {
    const ts::Dump& post = *dump;
    const ts::Dump* expect = &post;
    if (results)
      for (auto& d : results->pre->dumps)
        if (d.ok && d.kind == 0 && d.addr == post.addr && d.data.size() == post.data.size()) expect = &d;
    std::vector<uint8_t> want(expect->data.begin(), expect->data.end());
    for (size_t o = (8 - post.addr % 8) % 8; o + 8 <= want.size(); o += 8) {
      uint64_t q;
      std::memcpy(&q, want.data() + o, 8);
      if (in_live(q)) q = q - live + tse::kGtaImageBase;
      std::memcpy(want.data() + o, &q, 8);
    }
    const uint8_t* got = in_live(post.addr) ? (const uint8_t*)G(post.addr - live) : (const uint8_t*)post.addr;
    std::string label;
    for (auto& d : call->hook->dumps)
      if (d.id == post.id) label = d.label;
    for (size_t o = 0; o + 4 <= want.size(); o += 4) {
      bool wrote = std::memcmp(got + o, &in[o], 4) != 0, changed = std::memcmp(&want[o], &in[o], 4) != 0;
      if (std::memcmp(got + o, &want[o], 4) != 0 && wrote != changed) {
        std::printf("  %s +%#zx changed on one side: input %08x, recorded %08x, translation %08x\n", label.c_str(), o,
                    *(uint32_t*)&in[o], *(uint32_t*)&want[o], *(const uint32_t*)(got + o));
        std::memcpy(&want[o], got + o, 4);
        one_sided[label]++;
      }
    }
    vs_rec.eq_bytes({got, want.size()}, want, label.c_str(), call->frame);
  }
  for (auto& [l, k] : one_sided) std::printf("  %s: %lu words changed on one side only\n", l.c_str(), (unsigned long)k);
  return vs_rec.report();
}
