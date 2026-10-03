// Recorded native 4db82a0 inputs; no reconstructed distance-probe positions or guessed object identities.
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>

#include "msm2/wwise_position.h"
#include "recording.h"

using namespace msm2::wwise;
namespace {
struct Incomplete : std::runtime_error { using std::runtime_error::runtime_error; };
const ts::Dump& Dump(const ts::Recording& rec, const ts::CallRecord& call, const char* label, size_t size,
                     uint64_t address = 0) {
  const auto& hook = rec.hooks.at(call.hook);
  for (const auto& def : hook.dumps) {
    if (def.phase != call.phase || def.label != label) continue;
    for (const auto& dump : call.dumps) {
      if (dump.id != def.id) continue;
      if (!dump.ok || dump.data.size() < size || (address && dump.addr != address)) throw Incomplete(label);
      return dump;
    }
  }
  throw Incomplete(label);
}
struct Replay {
  ts::Checker ck{"wwise_position_replay"};
  size_t rays = 0, probes = 0, positionedProbes = 0, sameObjects = 0, incomplete = 0;
  void Check(const ts::Recording& rec, const ts::CallRecord& pre, const ts::CallRecord& post) {
    try {
      ts::Regs regs;
      const auto& registers = Dump(rec, pre, "regs", sizeof regs);
      std::memcpy(&regs, registers.data.data(), sizeof regs);
      const auto listener = Dump(rec, pre, "listener", 0xa0, regs.rcx).data;
      const auto emitter = Dump(rec, pre, "emitter", 0x80, regs.rdx).data;
      const auto lOwner = Dump(rec, pre, "listener_owner", 0x60, ts::at<uint64_t>(listener, 8)).data;
      const auto eOwner = Dump(rec, pre, "emitter_owner", 0x60, ts::at<uint64_t>(emitter, 8)).data;
      const auto before = Dump(rec, pre, "ray", sizeof(AttenuationRay), regs.r8).data;
      const auto after = Dump(rec, post, "ray", sizeof(AttenuationRay), regs.r8).data;
      AudioListener l;
      std::memcpy(l.position.data(), listener.data() + 0x78, 24);
      std::memcpy(l.front.data(), listener.data() + 0x60, 12);
      std::memcpy(l.basis.data(), listener.data() + 0x3c, 36);
      l.scaling = ts::at<float>(listener, 0x90);
      const uint64_t probe = ts::at<uint64_t>(listener, 0x98);
      l.distanceProbe = probe != 0;
      if (probe) {
        const auto p = Dump(rec, pre, "probe", 0x10, probe).data;
        const auto owner = Dump(rec, pre, "probe_owner", 0x40, ts::at<uint64_t>(p, 8)).data;
        if (ts::at<uint16_t>(owner, 0x38) != 0) {
          const auto pos = Dump(rec, pre, "probe_position", 0x30, ts::at<uint64_t>(owner, 0x20)).data;
          std::array<double, 3> v;
          std::memcpy(v.data(), pos.data() + 0x18, 24);
          l.probePosition = v;
        }
      }
      AttenuationRay ray;
      std::memcpy(&ray, before.data(), sizeof ray);
      const bool same = ts::at<uint64_t>(lOwner, 0x58) == ts::at<uint64_t>(eOwner, 0x58);
      PositionRay(l, ts::at<float>(emitter, 0x78), same, ray);
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&ray), sizeof ray}, after.first(sizeof ray), "ray", pre.frame);
      ++rays;
      probes += l.distanceProbe;
      positionedProbes += l.probePosition.has_value();
      sameObjects += same;
    } catch (const Incomplete& e) {
      ++ck.failed;
      if (++incomplete <= 8) std::printf("frame %llu incomplete: %s\n", (unsigned long long)pre.frame, e.what());
    }
  }
  void Session(const char* path) {
    const auto rec = ts::Recording::load(path, {"ak_ray_position"});
    if (!rec.hook_by_name("ak_ray_position")) throw Incomplete("session lacks ak_ray_position");
    std::map<std::pair<uint32_t, uint64_t>, const ts::CallRecord*> active;
    for (const auto& record : rec.records) {
      const auto key = std::pair{record.tid, record.seq};
      if (record.phase == 0) {
        if (!active.emplace(key, &record).second) throw Incomplete("duplicate pre");
      } else {
        const auto it = active.find(key);
        if (it == active.end()) { ++incomplete; ++ck.failed; continue; }
        Check(rec, *it->second, record);
        active.erase(it);
      }
    }
    incomplete += active.size();
    ck.failed += active.size();
  }
};
}
int main(int argc, char** argv) {
  if (argc < 2) return 2;
  ts::set_game_mxcsr();
  Replay replay;
  for (int i = 1; i < argc; ++i) {
    try { replay.Session(argv[i]); }
    catch (const Incomplete& e) { std::printf("%s: %s\n", argv[i], e.what()); ++replay.ck.failed; }
  }
  std::printf("%zu rays, %zu probes (%zu positioned), %zu same objects, %zu incomplete\n",
              replay.rays, replay.probes, replay.positionedProbes, replay.sameObjects, replay.incomplete);
  if (!replay.rays) ++replay.ck.failed;
  return replay.ck.report();
}
