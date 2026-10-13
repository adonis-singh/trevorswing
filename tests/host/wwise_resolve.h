// Offline: does an event the host posts resolve to something Wwise can play, by the same bank rules the plugin uses (docs/log/claude-audio-combat.md round nine).
// The plugin's engine loads `init` and, for every event of the hero's, the enemy's and the shot's Conduits, the bank Events.wwiselookup names (HeroAudio's constructor:
// loadBankOf); a Play action whose target is in none of them plays nothing. From the loaded banks' hierarchy (msm2/wwise_player.h EventVoices: every sound the event
// reaches, with Volume + MakeUpGain summed over the sound and its parents) this reports, per event: the lookup has it, its bank is loaded, how many sounds it reaches,
// how many of those have their media (in the bank, or the streamed asset of the install) and the loudest one's gain in dB. Wwise itself is not run (it needs the game's
// process); the distance attenuation is not applied.
// Round ten: the gain is the whole chain's (the Player's ChainVolume: the sounds' and parents' Volume, MakeUpGain, OutputBusVolume with their states and RTPC curves, then the
// output bus chain up to the device), evaluated at the states and game parameters the host sets (audio_globals.h; a parameter the host sets while it runs is at its default),
// and again at the most favourable value of every curve and state ("best"); the RTPCs, states and switches the chain depends on that the host never sets are listed.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <string>
#include <map>
#include <unordered_map>
#include <vector>

#include "audio_globals.h"
#include "conduit.h"
#include "msm2/assets.h"
#include "msm2/event_lookup.h"
#include "msm2/wwise_bank.h"
#include "msm2/wwise_curve.h"
#include "msm2/wwise_player.h"
#include "wwise_engine.h"

namespace msm2host {

class EventResolver {
public:
    struct Result {
        bool inLookup = false, eventFound = false;
        int sounds = 0, withMedia = 0, synth = 0;  // sounds reached; with their media; speaker sounds synthesized by a source plugin (SoundSeed Woosh: no media exists)
        int inBank = 0, streamed = 0, prefetched = 0;  // by the source's stream type (0 in the bank, 1 streamed from the install, 2 prefetched: the bank holds the start)
        float loudestDb = -200;  // the loudest sound's Volume + MakeUpGain with the states (before the RTPC curves and the buses)
        float gainDb = -200, bestDb = -200;  // the loudest sound's whole chain at the host's values / at the most favourable curve and state values
        std::vector<std::string> unset;      // what the loudest sound's gain depends on that the host never sets (an RTPC, a state group, a switch group)
        bool audible() const { return (withMedia || synth) && gainDb > -60.0f; }  // the loudest sound's whole chain at the host's values
        std::string why;  // empty: it resolves
        bool noPlay = false;  // the event holds no Play action: nothing to resolve
        bool ok() const { return why.empty(); }
    };

    explicit EventResolver(const std::string& install) : archives_(install), lookup_(archives_) {
        loadAsset(msm2::assets::AssetId("sound\\banks\\init.soundbank"));
        std::vector<uint32_t> events;
        for (auto* c : {HeroConduits(archives_, [] { return std::string("kConcrete"); }).release(), EnemyConduits(archives_).release(), ShotConduits(archives_).release()}) {
            for (uint32_t e : c->soundEvents()) events.push_back(e);
            delete c;
        }
        for (uint32_t e : events)
            if (const auto* m = lookup_.Find(e)) loadAsset(m->asset);
    }

    // switches: (group, value) the posting object has set (the host sets none on a shot's object but the Material of a hit).
    Result resolve(uint32_t event, const std::vector<std::pair<uint32_t, uint32_t>>& switches = {}) {
        Result r;
        const auto* m = lookup_.Find(event);
        r.inLookup = m != nullptr;
        if (!m) return r.why = "not in Events.wwiselookup (SourcePost posts nothing)", r;
        if (!loaded_.count(m->asset)) loadAsset(m->asset);  // an event outside the Conduits: its bank loads at its first post
        bool found = false;
        for (const msm2::wwise::Bank& b : banks_) found |= b.events.count(event) != 0;
        r.eventFound = found;
        if (!found) return r.why = "the lookup's bank holds no such event", r;
        msm2::wwise::Hierarchy h;
        for (const msm2::wwise::Bank& b : banks_) h.Add(b);
        msm2::wwise::Gamesyncs gs;
        for (const msm2::wwise::Bank& b : banks_)
            for (const auto& [id, n] : b.nodes)
                if (n.type == msm2::wwise::Hirc::Switch) (n.sw.groupType ? gs.states : gs.switches).try_emplace(n.sw.group, n.sw.defaultSwitch);
        for (const auto& [g, v] : switches) gs.switches[g] = v;
        const HostSets hs = hostSets();
        for (const auto& [g, v] : hs.states) gs.states[g] = v;
        float bestGain = -1000;
        for (const msm2::wwise::Voice& v : msm2::wwise::EventVoices(h, event, gs)) {
            ++r.sounds;
            const msm2::wwise::Source& s = v.sound->source;
            // The source's plugin type (low nibble): 1 a codec (Vorbis, Opus: media in the bank or streamed), 2 a source plugin (no media). SoundSeed Woosh 0x00780002 synthesizes
            // for the speakers (registered at exe 0xaaaf718 among the SDK's plugin initializers the host runs); the others (Seismix haptics) go to the controller.
            const bool codec = (s.plugin & 0xf) == 1, woosh = s.plugin == 0x00780002;
            bool media = !codec && !(s.plugin & 0xf);
            if (codec) media = s.stream == 0 ? mediaInBank(s.media) : archives_.Has(0xE000000000000000ull | s.media);
            r.withMedia += media;
            r.synth += woosh;
            if (codec) (s.stream == 0 ? r.inBank : s.stream == 1 ? r.streamed : r.prefetched)++;
            if (media) r.loudestDb = std::max(r.loudestDb, v.volume);
            if (media || woosh) {
                const float g = chain(h, v, hs, false, nullptr);
                r.bestDb = std::max(r.bestDb, chain(h, v, hs, true, nullptr));
                if (g > bestGain) {
                    bestGain = g, r.gainDb = g;
                    r.unset.clear();
                    std::vector<std::string> d;
                    chain(h, v, hs, false, &d);
                    for (const std::string& x : d)
                        if (std::find(r.unset.begin(), r.unset.end(), x) == r.unset.end()) r.unset.push_back(x);
                }
            }
        }
        if (!r.sounds) {
            // Which actions it holds: only stop / state / switch / parameter actions are not an error (CHR_ENM_..._Off, ..._STOP), a Play with no sound reached is.
            bool play = false;
            std::string types;
            for (const msm2::wwise::Bank& b : banks_)
                if (const auto e = b.events.find(event); e != b.events.end())
                    for (uint32_t a : e->second.actions)
                        for (const msm2::wwise::Bank& ab : banks_)
                            if (const auto x = ab.actions.find(a); x != ab.actions.end()) {
                                char t[16];
                                std::snprintf(t, sizeof t, "%s%04x", types.empty() ? "" : " ", x->second.type);
                                types += t;
                                play |= x->second.type == 0x0403 || x->second.type == 0x2403;
                            }
            r.why = play ? "a Play action reaches no sound (a target in a bank that is not loaded, or a container with no package for the switch)"
                         : "no Play action: only stop / state / switch / parameter actions (" + types + ")";
            r.noPlay = !play;
        }
        else if (!r.withMedia && !r.synth) r.why = "its sounds have no media in the bank or the install";
        else if (!r.audible()) r.why = "the loudest sound is below -60 dB through its whole chain (best case " + std::to_string(int(r.bestDb)) + " dB)";
        return r;
    }

    // What the host sets: the boot states and global parameters (audio_globals.h), the parameters it sets while it runs (value not evaluated) and the source's switches.
    struct HostSets {
        std::unordered_map<uint32_t, uint32_t> states, switches;
        std::unordered_map<uint32_t, float> parameters;
        std::set<uint32_t> running;
    };
    HostSets hostSets() const {
        HostSets h;
        for (const GlobalState& s : kGlobalStates) h.states[s.group] = s.value;
        for (const GlobalParameter& p : kGlobalParameters) h.parameters[WwiseId(p.name)] = p.value;
        h.running = {kCameraHeight, kSpeed3D, kComboDepth, kHasMask, kGlobalFocus, kInstigatorFocus, kGlobalFocusSlow};
        // HeroAudio's constructor: the flow / momentum / ground parameters and the flow switch group, from the install's configs; the hero source's and the enemy's switch groups.
        const auto flow = msm2::assets::LoadConfig(archives_, "configs/hero/hero_swingconfig.config").content.at("MomentumConfig").at("AudioData");
        h.running.insert({WwiseId(flow.at("RTCPNameFlow").text.c_str()), WwiseId(flow.at("RTCPNameMomentum").text.c_str())});
        h.switches[WwiseId(flow.at("SwitchGroupName").text.c_str())] = WwiseId(flow.at("SwitchGroupDefault").text.c_str());
        h.running.insert(WwiseId(msm2::assets::LoadConfig(archives_, "configs/hero/hero_raycastsoundsource.config").content.at("RaycastSoundSource").at("DistanceToGroundRtpcName").text.c_str()));
        for (const char* actor : {"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor", kEnemyConduitsActor})
        {
            const auto source = msm2::assets::ActorComponent(archives_, actor, "SoundSourceComponent");
            for (const auto& sw : source.at("SwitchGroupList").items)
                h.switches[uint32_t(sw.at("SwitchGroupId").number)] = uint32_t(sw.at("SwitchId").number);
        }
        for (const auto& g : {WwiseId("SpiderHero_Vanity"), WwiseId("CHR_HASMASK_SWITCH"), WwiseId("Material"), WwiseId("GROUND_MATERIAL")}) h.switches.try_emplace(g, 0);
        return h;
    }

private:
    // One RTPC curve's value at x, and its extremes over the curve's points.
    struct CurveRange {
        float at, lo, hi;
    };
    static CurveRange rangeOf(const msm2::wwise::RtpcCurve& r, float x) {
        const msm2::wwise::CurveTable t(r.curve);
        uint32_t seg = 0;
        CurveRange c{t.Eval(x, seg), 1e9f, -1e9f};
        for (const auto& p : r.curve.points) {
            if (std::fabs(p.from) > 1e30f) continue;
            uint32_t sg = 0;
            const float y = t.Eval(p.from, sg);
            c.lo = std::min(c.lo, y), c.hi = std::max(c.hi, y);
        }
        return c;
    }
    static std::string hex(uint32_t v) {
        char b[16];
        std::snprintf(b, sizeof b, "%08x", v);
        return b;
    }

    // The whole chain of one sound (Player::ChainVolume + BusChainVolume) in dB: v.volume (the sound's and its parents' Volume + MakeUpGain with the host's states), OutputBusVolume,
    // the RTPC curves, the bus chain. best: every curve at its highest point and every state group in its highest state. deps: what the host does not set.
    float chain(const msm2::wwise::Hierarchy& h, const msm2::wwise::Voice& v, const HostSets& hs, bool best, std::vector<std::string>* deps) const {
        using msm2::wwise::Param;
        float db = v.volume;
        const auto prop = [](const msm2::wwise::Props& p, msm2::wwise::Prop id) {
            float f = 0;
            for (const auto& [k, raw] : p.values)
                if (k == uint8_t(id)) std::memcpy(&f, &raw, 4);
            return f;
        };
        const auto rtpcs = [&](const std::vector<msm2::wwise::RtpcCurve>& curves, std::initializer_list<Param> params, const std::string& what) {
            float sum = 0;
            for (const msm2::wwise::RtpcCurve& r : curves) {
                if (r.type != 0 || std::find(params.begin(), params.end(), Param(r.param)) == params.end()) continue;
                const bool fixed = hs.parameters.count(r.rtpc) != 0;
                const float x = fixed ? hs.parameters.at(r.rtpc) : h.GameParameterAt(r.rtpc).value;
                const CurveRange c = rangeOf(r, x);
                sum += best ? c.hi : c.at;
                if (!fixed && deps && c.hi - c.lo > 0.5f) {
                    char b[200];
                    std::snprintf(b, sizeof b, "RTPC %s on %s (%.1f..%.1f dB; at its default %.2f: %.1f)%s", hex(r.rtpc).c_str(), what.c_str(), c.lo, c.hi, x, c.at,
                                  hs.running.count(r.rtpc) ? ", set by the host while it runs" : ", never set");
                    deps->push_back(b);
                }
            }
            return sum;
        };
        const auto states = [&](const std::vector<msm2::wwise::StateGroup>& groups, std::initializer_list<Param> params, bool highest) {
            float total = 0;
            for (const msm2::wwise::StateGroup& g : groups) {
                float lo = 0, hi = 0, host = 0;
                const auto cur = hs.states.find(g.group);
                for (const auto& [state, object] : g.states) {
                    float sum = 0;
                    for (const auto& [param, value] : h.StateAt(object).props)
                        if (std::find(params.begin(), params.end(), Param(param)) != params.end()) sum += value;
                    lo = std::min(lo, sum), hi = std::max(hi, sum);
                    if (cur != hs.states.end() && cur->second == state) host = sum;
                }
                total += highest ? hi : host;
            }
            return total;
        };
        const auto stateDeps = [&](const std::vector<msm2::wwise::StateGroup>& groups, std::initializer_list<Param> params, const std::string& what) {
            for (const msm2::wwise::StateGroup& g : groups) {
                if (hs.states.count(g.group)) continue;
                float lo = 0, hi = 0;
                for (const auto& [state, object] : g.states) {
                    float sum = 0;
                    for (const auto& [param, value] : h.StateAt(object).props)
                        if (std::find(params.begin(), params.end(), Param(param)) != params.end()) sum += value;
                    lo = std::min(lo, sum), hi = std::max(hi, sum);
                }
                if (hi - lo > 0.5f || hi > 0.5f || lo < -0.5f) deps->push_back("state group " + hex(g.group) + " on " + what + " (" + std::to_string(int(lo)) + ".." + std::to_string(int(hi)) + " dB), never set");
            }
        };
        for (const msm2::wwise::Node* n = v.sound; n; n = h.FindNode(n->base.parent)) {
            const std::string what = "node " + std::to_string(n->id);
            db += prop(n->base.props, msm2::wwise::Prop::OutputBusVolume) + states(n->base.stateGroups, {Param::OutputBusVolume}, best) +
                  rtpcs(n->base.rtpcs, {Param::Volume, Param::MakeUpGain, Param::OutputBusVolume}, what);
            if (best) db += states(n->base.stateGroups, {Param::Volume, Param::MakeUpGain}, true) - states(n->base.stateGroups, {Param::Volume, Param::MakeUpGain}, false);
            if (deps) {
                stateDeps(n->base.stateGroups, {Param::Volume, Param::MakeUpGain, Param::OutputBusVolume}, what);
                if (n->type == msm2::wwise::Hirc::Switch && !(n->sw.groupType ? hs.states.count(n->sw.group) : hs.switches.count(n->sw.group)))
                    deps->push_back(std::string(n->sw.groupType ? "state" : "switch") + " group " + hex(n->sw.group) + " of container " + std::to_string(n->id) + " (its default " + hex(n->sw.defaultSwitch) + " plays), never set");
            }
        }
        const msm2::wwise::Node* o = v.sound;
        while (o && !o->base.bus) o = h.FindNode(o->base.parent);
        for (const msm2::wwise::Bus* b = &h.BusAt(o->base.bus);; b = &h.BusAt(b->parent)) {
            const std::string what = "bus " + std::to_string(b->id);
            db += prop(b->props, msm2::wwise::Prop::Volume) + prop(b->props, msm2::wwise::Prop::BusVolume) + prop(b->props, msm2::wwise::Prop::MakeUpGain) +
                  states(b->stateGroups, {Param::Volume, Param::BusVolume, Param::MakeUpGain}, best) + rtpcs(b->rtpcs, {Param::Volume, Param::BusVolume, Param::MakeUpGain}, what);
            if (deps) stateDeps(b->stateGroups, {Param::Volume, Param::BusVolume, Param::MakeUpGain}, what);
            if (!b->parent) break;
        }
        return db;
    }

    bool mediaInBank(uint32_t id) const {
        for (const msm2::wwise::Bank& b : banks_)
            if (b.media.count(id)) return true;
        return false;
    }
    void loadAsset(uint64_t asset) {
        if (!loaded_.insert(asset).second) return;
        assets_.push_back(archives_.Extract(asset));
        const std::vector<uint8_t>& a = assets_.back();
        const auto at = std::search(a.begin(), a.end(), std::begin("BKHD"), std::end("BKHD") - 1);
        banks_.push_back(msm2::wwise::ReadBank({&*at, size_t(a.end() - at)}));
    }

    msm2::assets::Archives archives_;
    msm2::audio::EventLookup lookup_;
    std::deque<std::vector<uint8_t>> assets_;
    std::deque<msm2::wwise::Bank> banks_;
    std::set<uint64_t> loaded_;
};

}  // namespace msm2host
