#include "physics_case.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace ts {

namespace {

const DumpDef* def_of(const HookDef& h, int phase, const std::string& label) {
  for (auto& d : h.dumps)
    if (d.phase == phase && d.label == label) return &d;
  return nullptr;
}

std::span<const uint8_t> dump_of(const HookDef& h, const CallRecord& cr, const std::string& label, int kind_regs = 0) {
  for (auto& d : h.dumps) {
    if (d.phase != cr.phase) continue;
    if (kind_regs ? d.kind != 1 : d.label != label) continue;
    for (auto& x : cr.dumps)
      if (x.id == d.id) {
        if (!x.ok) {
          std::fprintf(stderr, "physics_case: dump %s unreadable at frame %llu\n", label.c_str(),
                       (unsigned long long)cr.frame);
          std::abort();
        }
        return x.data;
      }
  }
  std::fprintf(stderr, "physics_case: hook %s has no %s dump %s\n", h.name.c_str(), cr.phase ? "post" : "pre",
               label.c_str());
  std::abort();
}

const Regs& regs_of(const HookDef& h, const CallRecord& cr) {
  return *reinterpret_cast<const Regs*>(dump_of(h, cr, "regs", 1).data());
}

std::vector<uint8_t> vec(std::span<const uint8_t> s) { return {s.begin(), s.end()}; }

std::array<float, 3> vec3(std::span<const uint8_t> s) {
  std::array<float, 3> v;
  std::memcpy(v.data(), s.data(), 12);
  return v;
}

}  // namespace

std::vector<PhysicsCase> physics_cases(const Recording& rec) {
  const HookDef* phys = rec.hook_by_name("swing_physics");
  if (!phys || !def_of(*phys, 0, "cache")) return {};  // recorded without swing-physics.spec
  const HookDef* fp = rec.hook_by_name("swing_floorpoint");
  const HookDef* gh = rec.hook_by_name("swing_groundheight");
  const HookDef* pv = rec.hook_by_name("swing_platvel");
  const HookDef* pd = rec.hook_by_name("swing_platdisp");
  const HookDef* cam = rec.hook_by_name("cam_vf20");
  std::vector<PhysicsCase> out;
  const auto& R = rec.records;
  for (size_t i = 0; i < R.size(); ++i) {
    const CallRecord& pre = R[i];
    if (pre.hook != phys->id || pre.phase != 0) continue;
    size_t j = i + 1;
    while (j < R.size() && !(R[j].hook == phys->id && R[j].seq == pre.seq)) ++j;
    if (j == R.size()) continue;  // recording stopped inside the call
    const CallRecord& post = R[j];
    PhysicsCase c;
    c.frame = pre.frame;
    c.seq = pre.seq;
    c.dt = regs_of(*phys, pre).xmm_f(2);
    c.drv = vec(dump_of(*phys, pre, "drv"));
    for (auto& d : pre.dumps)
      if (d.id == def_of(*phys, 0, "drv")->id) c.drv_addr = d.addr;
    c.actor = vec(dump_of(*phys, pre, "actor"));
    c.actorxf = vec(dump_of(*phys, pre, "actorxf"));
    c.cache = vec(dump_of(*phys, pre, "cache"));
    c.trk = vec(dump_of(*phys, pre, "trk"));
    c.swcfg0 = vec(dump_of(*phys, pre, "swcfg0"));
    c.swcfg1 = vec(dump_of(*phys, pre, "swcfg1"));
    c.mover = vec(dump_of(*phys, pre, "mover"));
    c.now = at<double>(dump_of(*phys, pre, "time"), 0);
    c.swflag = dump_of(*phys, pre, "swflag")[0];
    c.plat = at<uint64_t>(dump_of(*phys, pre, "plat"), 0);
    std::memcpy(c.camhint_pre.data(), dump_of(*phys, pre, "camhint").data(), 16);
    c.drv_post = vec(dump_of(*phys, post, "drv"));
    c.disp = vec3(dump_of(*phys, post, "disp"));
    std::memcpy(c.camhint_post.data(), dump_of(*phys, post, "camhint").data(), 16);
    c.trk76c_post = at<uint32_t>(dump_of(*phys, post, "trk76c"), 0);
    // Nested queries on the same thread, joined pre/post by sequence number.
    std::map<std::pair<uint32_t, uint64_t>, const CallRecord*> open;
    for (size_t k = i + 1; k < j; ++k) {
      const CallRecord& r = R[k];
      if (r.tid != pre.tid) continue;
      if (r.phase == 0) {
        open[{r.hook, r.seq}] = &r;
        continue;
      }
      const CallRecord* q = open.count({r.hook, r.seq}) ? open[{r.hook, r.seq}] : nullptr;
      if (fp && r.hook == fp->id) {
        c.floorpoint.push_back({(regs_of(*fp, r).rax & 0xff) != 0, vec3(dump_of(*fp, r, "hit"))});
      } else if (gh && r.hook == gh->id) {
        c.groundheight.push_back(regs_of(*gh, r).xmm_f(0));
        c.groundheight_pos.push_back(vec3(dump_of(*gh, *q, "pos")));
      } else if (pv && r.hook == pv->id) {
        c.platvel.push_back(vec3(dump_of(*pv, r, "out")));
      } else if (pd && r.hook == pd->id) {
        c.platdisp.push_back(vec3(dump_of(*pd, r, "out")));
      } else if (cam && r.hook == cam->id) {
        c.cam.push_back(regs_of(*cam, r).xmm_f(0));
      }
    }
    out.push_back(std::move(c));
  }
  return out;
}

}  // namespace ts
