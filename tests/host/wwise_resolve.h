// Offline: does an event the host posts resolve to something Wwise can play, by the same bank rules the plugin uses (docs/log/claude-audio-combat.md round nine).
// The plugin's engine loads `init` and, for every event of the hero's, the enemy's and the shot's Conduits, the bank Events.wwiselookup names (HeroAudio's constructor:
// loadBankOf); a Play action whose target is in none of them plays nothing. From the loaded banks' hierarchy (msm2/wwise_player.h EventVoices: every sound the event
// reaches, with Volume + MakeUpGain summed over the sound and its parents) this reports, per event: the lookup has it, its bank is loaded, how many sounds it reaches,
// how many of those have their media (in the bank, or the streamed asset of the install) and the loudest one's gain in dB. Wwise itself is not run (it needs the game's
// process); the distance attenuation is not applied.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "conduit.h"
#include "msm2/assets.h"
#include "msm2/event_lookup.h"
#include "msm2/wwise_bank.h"
#include "msm2/wwise_player.h"
#include "wwise_engine.h"

namespace msm2host {

class EventResolver {
public:
    struct Result {
        bool inLookup = false, eventFound = false;
        int sounds = 0, withMedia = 0, audible = 0;  // sounds reached; with their media; with a gain above -60 dB
        int inBank = 0, streamed = 0, prefetched = 0;  // by the source's stream type (0 in the bank, 1 streamed from the install, 2 prefetched: the bank holds the start)
        float loudestDb = -200;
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
        for (const msm2::wwise::Voice& v : msm2::wwise::EventVoices(h, event, gs)) {
            ++r.sounds;
            const msm2::wwise::Source& s = v.sound->source;
            bool media = (s.plugin & 0xf) != 1 && (s.plugin & 0xf) != 2;  // a source plugin (synth): nothing to find
            if ((s.plugin & 0xf) == 1 || (s.plugin & 0xf) == 2)
                media = s.stream == 0 ? mediaInBank(s.media) : archives_.Has(0xE000000000000000ull | s.media);
            r.withMedia += media;
            if ((s.plugin & 0xf) == 1 || (s.plugin & 0xf) == 2) (s.stream == 0 ? r.inBank : s.stream == 1 ? r.streamed : r.prefetched)++;
            if (media && v.volume > -60.0f) ++r.audible;
            if (media) r.loudestDb = std::max(r.loudestDb, v.volume);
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
        else if (!r.withMedia) r.why = "its sounds have no media in the bank or the install";
        else if (!r.audible) r.why = "every sound is below -60 dB";
        return r;
    }

private:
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
