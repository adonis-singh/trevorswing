#include "motion_case.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace ts {

namespace {

const DumpDef* def_of(const HookDef& h, int phase, const std::string& label) {
  for (auto& d : h.dumps)
    if (d.phase == phase && d.label == label) return &d;
  return nullptr;
}

const Dump& raw_of(const HookDef& h, const CallRecord& cr, const std::string& label, int kind_regs = 0) {
  for (auto& d : h.dumps) {
    if (d.phase != cr.phase) continue;
    if (kind_regs ? d.kind != 1 : d.label != label) continue;
    for (auto& x : cr.dumps)
      if (x.id == d.id) return x;
  }
  std::fprintf(stderr, "motion_case: hook %s has no %s dump %s\n", h.name.c_str(), cr.phase ? "post" : "pre",
               label.c_str());
  std::abort();
}

std::span<const uint8_t> dump_of(const HookDef& h, const CallRecord& cr, const std::string& label,
                                 int kind_regs = 0) {
  const Dump& x = raw_of(h, cr, label, kind_regs);
  if (!x.ok) {
    std::fprintf(stderr, "motion_case: %s dump %s unreadable at frame %llu\n", h.name.c_str(), label.c_str(),
                 (unsigned long long)cr.frame);
    std::abort();
  }
  return x.data;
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

const HookDef& need(const Recording& rec, const char* name) {
  const HookDef* h = rec.hook_by_name(name);
  if (!h) {
    std::fprintf(stderr, "motion_case: %s: hook %s missing\n", rec.path.c_str(), name);
    std::abort();
  }
  return *h;
}

}  // namespace

std::vector<MotionCase> motion_cases(const Recording& rec) {
  const HookDef* mot = rec.hook_by_name("swing_motion");
  if (!mot || !def_of(*mot, 0, "drv")) return {};  // recorded without the UpdateMotion dumps
  const HookDef& phys = need(rec, "swing_physics");
  const HookDef& refresh = need(rec, "swing_refresh_attach");
  const HookDef& collider = need(rec, "swing_collider");
  const HookDef& volume = need(rec, "swing_volume");
  const HookDef& grav = need(rec, "swing_gravscale");
  const HookDef& cammat = need(rec, "cam_matrix");
  const HookDef& stick = need(rec, "stick_world_dir");
  const HookDef& sturn = need(rec, "swing_stickturn");
  const HookDef& splat = need(rec, "swing_stickplat");
  const HookDef& sovr = need(rec, "swing_stickovr");
  const HookDef& sclamp = need(rec, "swing_stickclamp");
  const HookDef& setting = need(rec, "GetGameSetting");
  const HookDef& facereq = need(rec, "swing_facereq");
  const HookDef& camturn = need(rec, "swing_camturn");
  const HookDef& msg = need(rec, "swing_msg");
  // Hooks whose calls the oracle does not run as original code: records nested inside them belong to them.
  const std::set<uint32_t> opaque = {phys.id,   collider.id, volume.id, grav.id,    cammat.id,
                                     stick.id,  sturn.id,    splat.id,  sovr.id,    sclamp.id,
                                     setting.id, facereq.id, camturn.id, msg.id,    refresh.id};

  std::map<uint64_t, PhysicsCase> phys_by_seq;
  for (auto& p : physics_cases(rec)) phys_by_seq.emplace(p.seq, std::move(p));

  std::vector<MotionCase> out;
  const auto& R = rec.records;
  for (size_t i = 0; i < R.size(); ++i) {
    const CallRecord& pre = R[i];
    if (pre.hook != mot->id || pre.phase != 0) continue;
    size_t j = i + 1;
    while (j < R.size() && !(R[j].hook == mot->id && R[j].seq == pre.seq)) ++j;
    if (j == R.size()) continue;  // recording stopped inside the call
    const CallRecord& post = R[j];
    MotionCase c;
    c.frame = pre.frame;
    c.seq = pre.seq;
    c.dt = regs_of(*mot, pre).xmm_f(1);
    c.image_base = rec.image_base;
    c.drv = vec(dump_of(*mot, pre, "drv"));
    c.xform = vec(dump_of(*mot, pre, "xform"));
    c.hc_a0 = vec(dump_of(*mot, pre, "hc_a0"));
    c.hc_538 = vec(dump_of(*mot, pre, "hc_538"));
    c.g279a63 = dump_of(*mot, pre, "g279a63")[0];
    c.msg_desc = {vec(dump_of(*mot, pre, "msgdesc")), vec(dump_of(*mot, pre, "msgkeys")),
                  vec(dump_of(*mot, pre, "msgvals"))};
    c.drv_post = vec(dump_of(*mot, post, "drv"));
    c.f110_post = dump_of(*mot, post, "f110")[0];

    // Records on the same thread with no opaque hook open around them, pre and post joined by seq.
    std::vector<const CallRecord*> open;  // open calls that have post records
    std::map<std::pair<uint32_t, uint64_t>, const CallRecord*> pre_of;
    bool have_phys = false;
    for (size_t k = i + 1; k < j; ++k) {
      const CallRecord& r = R[k];
      if (r.tid != pre.tid) continue;
      const HookDef& h = rec.hooks.at(r.hook);
      bool has_post = false;
      for (auto& d : h.dumps) has_post |= d.phase == 1;
      if (r.phase == 1) {
        // Hooks on one function (swing_stickovr and zip.spec's stk_read, 0x145e9d0) post in the order they pre'd.
        size_t m = open.size();
        while (m > 0 && !(open[m - 1]->hook == r.hook && open[m - 1]->seq == r.seq) &&
               rec.hooks.at(open[m - 1]->hook).rva == h.rva)
          m--;
        if (m == 0 || open[m - 1]->hook != r.hook || open[m - 1]->seq != r.seq) {
          std::fprintf(stderr, "motion_case: %s: unbalanced %s post at frame %llu\n", rec.path.c_str(),
                       h.name.c_str(), (unsigned long long)r.frame);
          std::abort();
        }
        open.erase(open.begin() + (m - 1));
      }
      bool inside_opaque = false;
      for (auto* o : open) inside_opaque |= opaque.count(o->hook) != 0;
      if (r.phase == 0 && has_post) {
        open.push_back(&r);
        pre_of[{r.hook, r.seq}] = &r;
      }
      if (inside_opaque) continue;
      if (r.phase == 0) {
        if (r.hook == refresh.id) {
          if (!c.proc.empty()) {
            std::fprintf(stderr, "motion_case: two RefreshAttach calls at frame %llu\n", (unsigned long long)r.frame);
            std::abort();
          }
          c.proc = vec(dump_of(refresh, r, "proc"));
        } else if (r.hook == msg.id) {
          c.has_msg = true;
          c.proc_post = vec(dump_of(msg, r, "proc"));
          c.msgf = vec(dump_of(msg, r, "msgf"));
          c.msgm = vec(dump_of(msg, r, "msgm"));
        } else if (r.hook == setting.id) {
          c.setting.push_back({at<uint32_t>(dump_of(setting, r, "key"), 0), 0.0f});
        }
        continue;
      }
      if (r.hook == phys.id) {
        auto it = phys_by_seq.find(r.seq);
        if (it == phys_by_seq.end() || have_phys) {
          std::fprintf(stderr, "motion_case: physics call at frame %llu not usable\n", (unsigned long long)r.frame);
          std::abort();
        }
        c.phys = it->second;
        have_phys = true;
      } else if (r.hook == collider.id) {
        c.collider.push_back(vec(dump_of(collider, r, "col")));
      } else if (r.hook == volume.id) {
        c.volume.push_back(raw_of(volume, r, "ret").addr);
      } else if (r.hook == grav.id) {
        c.gravscale.push_back(at<float>(dump_of(grav, r, "v71c"), 0));
      } else if (r.hook == cammat.id) {
        std::array<uint8_t, 64> m;
        std::memcpy(m.data(), dump_of(cammat, r, "m").data(), 64);
        c.cam_matrix.push_back(m);
      } else if (r.hook == stick.id) {
        c.stick.push_back({vec3(dump_of(stick, r, "dir")), at<float>(dump_of(stick, r, "mag"), 0),
                           at<float>(dump_of(stick, r, "ang"), 0)});
      } else if (r.hook == sturn.id) {
        c.stickturn.push_back(vec3(dump_of(sturn, r, "ret")));
      } else if (r.hook == splat.id) {
        c.stickplat.push_back(vec3(dump_of(splat, r, "ret")));
      } else if (r.hook == sovr.id) {
        c.stickovr.push_back({(raw_of(sovr, r, "ret").addr & 0xff) != 0, vec3(dump_of(sovr, r, "dir"))});
      } else if (r.hook == sclamp.id) {
        c.stickclamp.push_back(vec3(dump_of(sclamp, r, "dir")));
      } else if (r.hook == setting.id) {
        c.setting.back().value = regs_of(setting, r).xmm_f(0);
      } else if (r.hook == facereq.id) {
        c.facereq.push_back({(raw_of(facereq, r, "ret").addr & 0xff) != 0, vec3(dump_of(facereq, r, "dir"))});
      } else if (r.hook == camturn.id) {
        ++c.camturn;
      }
    }
    if (!have_phys || c.proc.empty()) {
      std::fprintf(stderr, "motion_case: %s: UpdateMotion at frame %llu without %s record\n", rec.path.c_str(),
                   (unsigned long long)pre.frame, have_phys ? "RefreshAttach" : "Physics");
      std::abort();
    }
    out.push_back(std::move(c));
  }
  return out;
}

}  // namespace ts
