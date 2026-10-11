// Replay of the participant motion (port/syncanim/motion.cpp, 0x369f210) on the recorded calls (hook sam_motion2: the manager
// before, edx = the participant id, and the two output vectors at r8 / r9 after) with the engine's answers taken from the calls
// recorded inside it (hooks em_<rva>: the entity lookup and the actor matrix) and State_Dt from the recorded frame's dt.
// What the recording does not hold: the actor object's own transform (+0x00 .. 0x40, read in place) and its scale (+0x70): the
// replay builds the object from the recorded actor matrix (the same matrix with its basis rows divided by the scale) and a scale of 1,
// so it only replays the calls whose object had a scale of exactly (1, 1, 1) in the nearest dumps before and after the call (the scale
// drifts by a few ulps later in the take). The third output (the up vector, a stack argument) is not recorded either.
// Usage: syncanim_sam_motion_replay <recordings> <session> [<session> ...]
#include "sam_recorded.h"

using namespace samreplay;

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings> <session>...\n", argv[0]);
    return 2;
  }
  ts::Checker k{"syncanim_sam_motion_replay"};
  std::set<std::string> keep = {"sam_motion2", "eu_28da300"};
  char name[32];
  for (uint32_t r : kRecordedEngineRvas) std::snprintf(name, sizeof name, "em_%x", r), keep.insert(name);
  const std::set<uint32_t> transparent;
  uint64_t calls = 0, eligible = 0, noBracket = 0, scaleNot1 = 0, errors = 0, engineCalls = 0, checks = 0, bytes = 0, flagged = 0;
  for (int a = 2; a < argc; a++) {
    ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[a], keep);
    const std::vector<Parent> parents = CollectParents(rec, "sam_motion2", "em_", transparent);
    GlobalMemory global;
    for (const ts::CallRecord& cr : rec.records)
      if (rec.hooks.at(cr.hook).name == "eu_28da300") global.AddRecord(cr, cr.frame);
    uint64_t sessionFailed = k.failed;
    for (size_t i = 0; i < parents.size(); i++) {
      const Parent& p = parents[i];
      const EnvCall pc{0, &rec, p.pre, p.post};
      Image img(pc.dump(0, "mgr"));
      const auto wantA = pc.dump(1, "a"), wantB = pc.dump(1, "b");
      RecordedEnv env(p, rec.image_base, global, k, i, p.pre->frame);
      env.mgrRec = pc.preRegs().rcx;
      env.arena.AddView(env.mgrRec, img.bytes, sizeof img.bytes);
      env.ScanSelectors();
      // State_Dt: the frame's f64 dt as a float times the manager's +0x18
      float scale18;
      std::memcpy(&scale18, img.bytes + 0x18, 4);
      env.stateDt = float(sf(float(rec.frame(p.pre->frame).dt_f64())) * sf(scale18));
      // the actor object: its transform is the recorded actor matrix, its scale 1
      Mat4 actor{};
      for (const EnvCall& c : p.calls)
        if (c.rva == 0x3967b0) std::memcpy(&actor, c.dump(1, "o_rdx").data(), sizeof actor);
      env.patchObject = [&](uint8_t* obj) {
        std::memcpy(obj, &actor, sizeof actor);
        const float one[3] = {1.0f, 1.0f, 1.0f};
        std::memcpy(obj + 0x70, one, sizeof one);
      };
      Vec3 a3{}, b3{}, c3{};
      bool ok = true;
      try {
        Motion(img.m(), int(pc.preRegs().rdx), &a3, &b3, &c3, env);
        if (env.cursor() != env.total()) throw ReplayError("the recording holds engine calls the port did not make");
      } catch (const ReplayError& e) {
        ok = false;
        ++errors, ++k.failed;
        if (errors <= 20) std::fprintf(stderr, "[%s] parent %zu: %s\n", k.name.c_str(), i, e.what());
      }
      ++calls, engineCalls += env.calls, checks += env.checks;
      if (!ok) continue;
      // is the object's scale exactly 1 around this call?
      uint8_t before[12] = {}, after[12] = {};
      const float one[3] = {1.0f, 1.0f, 1.0f};
      if (!global.Around(env.objectAddr + 0x70, 12, p.pre->frame, before, after)) {
        ++noBracket;
        continue;
      }
      if (std::memcmp(before, one, 12) != 0 || std::memcmp(after, one, 12) != 0) {
        ++scaleNot1;
        continue;
      }
      ++eligible;
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&a3), 12}, wantA, "a", i);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&b3), 12}, wantB, "b", i);
      bytes += 24;
      flagged += (img.m().part[0].flags & 2) != 0;
    }
    std::fprintf(stderr, "%s: %zu calls, %llu failed\n", argv[a], parents.size(), (unsigned long long)(k.failed - sessionFailed));
  }
  std::fprintf(stderr,
               "%llu calls, %llu engine calls replayed, %llu argument checks; %llu replayed with a scale of exactly 1 around them (%llu of them "
               "with the first participant playing), %llu without dumps of the scale on both sides, %llu with another scale (not compared); %llu bytes "
               "compared (outputs a and b), %llu run errors\n",
               (unsigned long long)calls, (unsigned long long)engineCalls, (unsigned long long)checks, (unsigned long long)eligible,
               (unsigned long long)flagged, (unsigned long long)noBracket, (unsigned long long)scaleNot1, (unsigned long long)bytes,
               (unsigned long long)errors);
  return k.report();
}
