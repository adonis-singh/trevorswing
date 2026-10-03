// Replay the first captured ray of 0x4db67e0. Curves/modulation come from nested recorded helper inputs,
// not an inferred bank/object binding. Missing nonzero objects, required curves or successful modulation fail.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <unordered_map>

#include "msm2/wwise_attenuation.h"
#include "recording.h"

using namespace msm2::wwise;
namespace {
struct Incomplete : std::runtime_error { using std::runtime_error::runtime_error; };
const ts::Dump* Dump(const ts::Recording& rec, const ts::CallRecord* record, const char* label) {
  if (!record) return nullptr;
  const auto& hook = rec.hooks.at(record->hook);
  for (const auto& def : hook.dumps)
    if (def.phase == record->phase && def.label == label)
      for (const ts::Dump& dump : record->dumps) if (dump.id == def.id) return &dump;
  return nullptr;
}
std::span<const uint8_t> Bytes(const ts::Recording& rec, const ts::CallRecord* record,
                              const char* label, size_t minimum) {
  const auto* dump = Dump(rec, record, label);
  if (!dump || !dump->ok || dump->data.size() < minimum) throw Incomplete(label);
  return dump->data;
}
ts::Regs Regs(const ts::Recording& rec, const ts::CallRecord* record) {
  ts::Regs out;
  const auto bytes = Bytes(rec, record, "regs", sizeof out);
  std::memcpy(&out, bytes.data(), sizeof out);
  return out;
}
struct Pair { const ts::CallRecord* pre = nullptr; const ts::CallRecord* post = nullptr; };
struct Gain {
  Pair call, atten, obstruction;
  std::map<uint64_t, Pair> curves;  // first call of each shared table, before its first-ray evaluation
  std::vector<Pair> mods;
};
struct ModResult {
  unsigned channel;
  uint32_t input;
  bool found;
  float db = 0;
};
struct Env : RayAttenuationEnv {
  std::vector<ModResult> queries;
  size_t cursor = 0;
  bool Modulation(unsigned channel, float input, float& db) override {
    if (cursor == queries.size()) throw Incomplete("modulation call");
    const auto& q = queries[cursor++];
    if (q.channel != channel || q.input != std::bit_cast<uint32_t>(input))
      throw Incomplete("modulation channel/input order");
    db = q.db;
    return q.found;
  }
};
struct Replay {
  ts::Checker ck{"wwise_attenuation_replay"};
  size_t rays = 0, empty = 0, incomplete = 0, modulated = 0, configured = 0;

  void Check(const ts::Recording& rec, const Gain& g) {
    const uint64_t frame = g.call.pre->frame;
    try {
      const auto array = Bytes(rec, g.call.pre, "array", 12);
      if (ts::at<uint32_t>(array, 8) == 0) { ++empty; return; }
      const auto pre = Bytes(rec, g.call.pre, "ctx", 0x1ec);
      const auto post = Bytes(rec, g.call.post, "ctx", 0x1ec);
      RayAttenuation context;
      if (ts::at<uint64_t>(pre, 0x1c8) != 0) {
        context.obstructionEnabled = (Regs(rec, g.obstruction.post).rax & 0xff) != 0;
      }
      const ts::Dump* attenuation = nullptr;
      if (pre[0x18c] & 0x40) {
        const auto regs = Regs(rec, g.atten.post);
        if (regs.rax != 0) {
          attenuation = Dump(rec, g.atten.post, "atten");
          if (!attenuation || !attenuation->ok || attenuation->data.size() < 0x220 || attenuation->addr != regs.rax)
            throw Incomplete("nonzero attenuation object");
          context.configured = true;
          context.coneEnabled = (attenuation->data[0x20b] & 1) != 0;
          context.coneInside = ts::at<float>(attenuation->data, 0x18);
          context.coneOutside = ts::at<float>(attenuation->data, 0x1c);
          context.coneVolume = ts::at<float>(pre, 0x180);
          constexpr unsigned slots[] = {0, 1, 2, 7, 10, 13, 16};
          for (unsigned role = 0; role < context.selectors.size(); ++role)
            context.selectors[role] = int8_t(attenuation->data[0x1f8 + slots[role]]);
        }
      }
      // 0x4d6b1b0 refreshes these external modulation-presence bits before any ray numeric work.
      for (unsigned channel = 0; channel < 4; ++channel) context.modulated[channel] = (post[0x1e8] >> channel) & 1;
      Env env;
      for (const Pair& pair : g.mods) {
        const auto stack = Bytes(rec, pair.pre, "stk", 0x30);
        const uint64_t ret = ts::at<uint64_t>(stack, 0) - rec.image_base;
        constexpr uint64_t returns[] = {0x4db6d50, 0x4db6e77, 0x4db6fa1, 0x4db70a1};
        const auto found = std::find(std::begin(returns), std::end(returns), ret);
        if (found == std::end(returns)) throw Incomplete("modulation caller");
        ModResult query{unsigned(found - std::begin(returns)), ts::at<uint32_t>(stack, 0x28),
                         (Regs(rec, pair.post).rax & 0xff) != 0};
        if (query.found) {
          if (stack.size() < 0x38) throw Incomplete("legacy modulation output-pointer capture");
          const auto* db = Dump(rec, pair.post, "db");
          if (!db || !db->ok || db->data.size() != 4 || db->addr != ts::at<uint64_t>(stack, 0x30))
            throw Incomplete("modulation output");
          query.db = ts::at<float>(db->data, 0);
        }
        env.queries.push_back(query);
      }
      const auto input = Bytes(rec, g.call.pre, "ray", sizeof(AttenuationRay));
      const auto expected = Bytes(rec, g.call.post, "ray", sizeof(AttenuationRay));
      AttenuationRay ray;
      std::memcpy(&ray, input.data(), sizeof ray);
      const float inputs[] = {ray.occlusion, ray.occlusionAux, ray.obstruction, ray.obstructionAux};
      const auto needed = [&](unsigned role) {
        if (role < RayAttenuation::Obstruction) return true;
        constexpr unsigned channels[] = {2, 0, 3, 1};
        const unsigned channel = channels[role - RayAttenuation::Obstruction];
        if (inputs[channel] == 0.0f) return false;
        if (!context.modulated[channel]) return true;
        for (const auto& q : env.queries) if (q.channel == channel) return !q.found;
        throw Incomplete("modulation fallback decision");
      };
      std::map<uint64_t, std::unique_ptr<RayCurve>> tables;
      const auto curve = [&](std::span<const uint8_t> header, uint64_t address, bool required) -> RayCurve* {
        if (ts::at<uint64_t>(header, 0) == 0) return nullptr;
        if (const auto found = tables.find(address); found != tables.end()) return found->second.get();
        const auto call = g.curves.find(address);
        if (call == g.curves.end()) {
          if (required) throw Incomplete("required curve call");
          return nullptr;  // this role has no numeric effect on the first captured ray
        }
        const auto metadata = Bytes(rec, call->second.pre, "table", 0x18);
        const auto points = Bytes(rec, call->second.pre, "points", 12);
        const uint32_t count = ts::at<uint32_t>(metadata, 8), scaling = ts::at<uint32_t>(metadata, 12);
        if (count < 3 || size_t(count) * 20 - 8 > points.size()) throw Incomplete("truncated curve points/coefficients");
        Curve source{uint8_t(scaling), {}};
        for (unsigned i = 1; i + 1 < count; ++i) source.points.push_back(ts::at<GraphPoint>(points, 12 * i));
        auto port = std::make_unique<RayCurve>(source);
        if (std::memcmp(port->table.points.data(), points.data(), 12 * count) != 0 ||
            std::memcmp(port->table.coefs.data(), points.data() + 12 * count, 8 * (count - 1)) != 0)
          throw Incomplete("captured curve layout differs from native conversion table");
        port->segment = ts::at<uint32_t>(Bytes(rec, call->second.pre, "segment", 4), 0);
        auto* ptr = port.get();
        tables.emplace(address, std::move(port));
        return ptr;
      };
      const auto defaults = Bytes(rec, g.call.pre, "defaults", 0x68);
      const uint64_t defaultAddress = Dump(rec, g.call.pre, "defaults")->addr;
      std::array<RayCurve*, 19> pointers{};
      for (unsigned role = 0; role < context.selectors.size(); ++role) {
        if (!context.obstructionEnabled && (role == RayAttenuation::Obstruction || role == RayAttenuation::ObstructionAux)) continue;
        const int index = context.configured ? context.selectors[role] : -2;
        if (index >= 0 && context.configured) {
          if (index >= int(pointers.size())) throw Incomplete("curve selector outside object");
          const size_t offset = 0x30 + 24 * size_t(index);
          pointers[index] = curve(attenuation->data.subspan(offset, 24), attenuation->addr + offset, needed(role));
        } else if (index == -2 && role >= RayAttenuation::Obstruction) {
          const bool occlusion = role == RayAttenuation::Occlusion || role == RayAttenuation::OcclusionAux;
          const size_t offset = occlusion ? 0x50 : 8;
          if (defaults[occlusion ? 3 : 0]) {
            RayCurve* ptr = curve(defaults.subspan(offset, 24), defaultAddress + offset, needed(role));
            if (occlusion) context.defaultOcclusion = ptr;
            else context.defaultObstruction = ptr;
          }
        }
      }
      context.curves = pointers;
      AttenuateRays(context, {&ray, 1}, env);
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&ray), sizeof ray}, expected, "first ray", frame);
      ++rays;
      configured += context.configured;
      modulated += env.cursor != 0;
    } catch (const Incomplete& e) {
      ++ck.failed;
      if (++incomplete <= 8) std::printf("frame %llu incomplete: %s\n", (unsigned long long)frame, e.what());
    }
  }

  void Session(const char* path) {
    const auto rec = ts::Recording::load(path, {"ak_ray_gain", "ak_ray_atten", "ak_ray_curve", "ak_ray_mod", "ak_ray_obstruction"});
    if (!rec.hook_by_name("ak_ray_curve")) throw Incomplete("session lacks curve boundaries");
    std::unordered_map<uint32_t, Gain> active;
    std::unordered_map<uint64_t, const ts::CallRecord*> pre;
    for (const auto& record : rec.records) {
      const auto& name = rec.hooks.at(record.hook).name;
      if (name == "ak_ray_gain") {
        if (record.phase == 0) {
          if (active.contains(record.tid)) throw Incomplete("nested gain pass");
          active[record.tid].call.pre = &record;
        } else if (auto gain = active.find(record.tid); gain != active.end()) {
          gain->second.call.post = &record;
          Check(rec, gain->second);
          active.erase(gain);
        } else ++incomplete, ++ck.failed;
        continue;
      }
      const auto gain = active.find(record.tid);
      if (gain == active.end()) continue;
      if (record.phase == 0) pre[record.seq] = &record;
      else {
        Pair pair{nullptr, &record};
        if (const auto found = pre.find(record.seq); found != pre.end()) {
          pair.pre = found->second;
          pre.erase(found);
        }
        if (name == "ak_ray_atten") gain->second.atten = pair;
        if (name == "ak_ray_obstruction") gain->second.obstruction = pair;
        if (name == "ak_ray_mod") gain->second.mods.push_back(pair);
        if (name == "ak_ray_curve") {
          try { gain->second.curves.try_emplace(Regs(rec, pair.pre).rcx, pair); }
          catch (const Incomplete&) { ++incomplete; ++ck.failed; }
        }
      }
    }
    incomplete += active.size();
    ck.failed += active.size();
  }
};
}  // namespace
int main(int argc, char** argv) {
  if (argc < 2) return 2;
  ts::set_game_mxcsr();
  Replay replay;
  for (int i = 1; i < argc; ++i) {
    try { replay.Session(argv[i]); }
    catch (const Incomplete& e) { std::printf("%s: %s\n", argv[i], e.what()); ++replay.ck.failed; }
  }
  std::printf("%zu first rays (%zu configured, %zu modulated), %zu empty, %zu incomplete\n",
              replay.rays, replay.configured, replay.modulated, replay.empty, replay.incomplete);
  if (replay.rays == 0) ++replay.ck.failed;
  return replay.ck.report();
}
