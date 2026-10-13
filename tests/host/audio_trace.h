// The audio seam of the offline rigs: the Wwise events the host would post in each frame of a move, without Wwise. It drains the same queues HeroAudio::frame does
// (actor_events.h) and answers them with the same Conduits (conduit.h HeroConduits / EnemyConduits, the lists hero_audio.cpp builds), in HeroAudio's order:
//   the hero graph's clip events (SoundEvent: posted as authored; Conduit-handled clip events: the hero's Conduits' answer) -> actor events (the hero's Conduits;
//   an event sent to a place goes to a proxy) -> impact sounds (the victim's Conduits, DeathConduitEvent first at a kill outside a finisher, then the impact's) ->
//   the bot graphs' clip SoundEvents (on the ped) -> actor events sent to a ped (the ped's Conduits).
// Footsteps and hand plants (they cast a ray) and the hero's dialogue are not traced. Each post has its frame, its object ("hero", "ped <entity>", "proxy"),
// its source, and the Wwise event's name, read from the install's events.wwiselookup (WwiseId of each string in it).
// What it does not do: the object of a locator, the switches and parameters, the Wwise engine (HeroAudio does those; the rigs cannot load it).
#pragma once
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "actor_events.h"
#include "conduit.h"
#include "sense_focus.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/sound_event.h"
#include "wwise_engine.h"

namespace msm2host {

class AudioTrace {
public:
    struct Post {
        int frame;
        std::string who;     // "hero", "proxy", "ped <entity>"
        std::string source;  // "clip", "event", "impact", "ped clip", "ped event"
        std::string name;
        uint32_t id;
    };
    std::vector<Post> posts;
    // The spider sense's focus parameters as HeroAudio::frame sets them, by frame: fast = SpiderSenseGlobalFocus.
    std::vector<float> focusFast, focusSlow;
    struct Switch {
        int frame;
        uint32_t group, value;  // a hero Conduit's kWWise switch response (not a post)
    };
    std::vector<Switch> switches;

    explicit AudioTrace(const std::string& install) : archives_(install) {
        hero_ = HeroConduits(archives_, [] { return std::string("kConcrete"); });
        enemy_ = EnemyConduits(archives_);
        shot_ = ShotConduits(archives_);
        const std::vector<uint8_t> lookup = archives_.Extract("sound\\banks\\events.wwiselookup");
        std::string run;
        for (size_t i = 0; i <= lookup.size(); ++i) {
            const char c = i < lookup.size() ? char(lookup[i]) : '\0';
            if (c >= 0x20 && c < 0x7f) {
                run += c;
                continue;
            }
            if (run.size() >= 3) names_[WwiseId(run.c_str())] = run;
            run.clear();
        }
    }

    // One frame: heroEvents the hero graph's events of this frame's step (GraphSwingAnim::events(), nullptr: none); the queues are drained.
    void frame(int f, const std::vector<msm2::animgraph::Graph::Event>* heroEvents) {
        now_ += 1.0 / 60.0;
        focus_.step(1.0f / 60, focusWas_);  // as HeroAudio::frame: the flag the last frame left
        focusWas_ = g_senseFocusOn;
        focusFast.resize(f + 1), focusSlow.resize(f + 1);
        focusFast[f] = focus_.fast, focusSlow[f] = focus_.slow;
        if (heroEvents)
            for (const auto& e : *heroEvents) clip(f, *e.ev);
        for (const ActorEvent& a : takeActorEvents()) {
            std::vector<ConduitResponse> rs;
            (a.shot ? shot_ : hero_)->respond(DecodeActorEvent(a.hash, a.payload.data()), now_, rs);
            for (const ConduitResponse& r : rs) {
                if (r.type == ConduitResponse::Type::Switch) switches.push_back({f, r.group, r.id});
                if (r.type == ConduitResponse::Type::Sound && r.id) add(f, a.shot ? "shot " + std::to_string(a.shot) : a.positioned ? "proxy" : "hero", "event", r.id);
            }
        }
        takeShotMoves();
        for (const ImpactSound& s : takeImpactSounds()) {
            const std::string who = "ped " + std::to_string(s.victim);
            ConduitEvent e;
            const char* level = nullptr;
            const bool known = ImpactConduitEvent(s.data, s.dead, &e, &level);
            if (s.dead && !s.finisher) enemyRespond(f, who, "impact", DeathConduitEvent());
            if (known) enemyRespond(f, who, "impact", e);
        }
        for (const EnemyClipSound& s : takeEnemyClipSounds()) add(f, "ped " + std::to_string(s.ped), "ped clip", s.id);
        for (const EnemyActorEvent& a : takeEnemyActorEvents())
            enemyRespond(f, "ped " + std::to_string(a.ped), "ped event", DecodeActorEvent(a.hash, a.payload.data()));
    }

    // The frame of the first post of the event on the object (-1: none); count of its posts.
    int first(const char* name, const std::string& who = "hero") const {
        for (const Post& p : posts)
            if (p.id == WwiseId(name) && p.who == who) return p.frame;
        return -1;
    }
    int count(const char* name, const std::string& who = "hero") const {
        int n = 0;
        for (const Post& p : posts) n += p.id == WwiseId(name) && p.who == who;
        return n;
    }
    // Any object whose name starts with `prefix` ("ped").
    int firstOn(const char* name, const std::string& prefix) const {
        for (const Post& p : posts)
            if (p.id == WwiseId(name) && p.who.rfind(prefix, 0) == 0) return p.frame;
        return -1;
    }

    void print(const char* title, const char* indent = "      ") const {
        std::printf("%s%s: %zu posts\n", indent, title, posts.size());
        for (const Post& p : posts) std::printf("%s  %4d  %-8s %-9s %s\n", indent, p.frame, p.who.c_str(), p.source.c_str(), p.name.c_str());
    }

private:
    std::string nameOf(uint32_t id) const {
        const auto it = names_.find(id);
        if (it != names_.end()) return it->second;
        char hex[16];
        std::snprintf(hex, sizeof hex, "%08x", id);
        return hex;
    }
    void add(int f, const std::string& who, const char* source, uint32_t id) { posts.push_back({f, who, source, nameOf(id), id}); }
    void clip(int f, const msm2::animgraph::ClipEvent& ev) {
        constexpr uint32_t kSoundEvent = 0x3609711f, kFootstep = 0xf786c9b6, kHandplant = 0xe944bdd7, kDialog = 0xb3badb74;
        if (ev.type == kSoundEvent) {
            if (!ev.authored) return;
            const auto s = msm2::audio::BindAuthoredSoundEvent(*ev.authored);
            if (s && s->id) add(f, "hero", "clip", s->id);
            return;
        }
        if (ev.type == kFootstep || ev.type == kHandplant || ev.type == kDialog || !hero_->handles(ev.type)) return;
        std::vector<ConduitResponse> rs;
        hero_->respond(DecodeClipEvent(ev.type, ev.fields), now_, rs);
        for (const ConduitResponse& r : rs)
            if (r.type == ConduitResponse::Type::Sound && r.id) add(f, "hero", "clip event", r.id);
    }
    void enemyRespond(int f, const std::string& who, const char* source, const ConduitEvent& e) {
        std::vector<ConduitResponse> rs;
        enemy_->respond(e, now_, rs);
        for (const ConduitResponse& r : rs)
            if (r.type == ConduitResponse::Type::Sound && r.id) add(f, who, source, r.id);
    }

    msm2::assets::Archives archives_;
    std::unique_ptr<Conduits> hero_, enemy_, shot_;
    std::map<uint32_t, std::string> names_;
    double now_ = 10.0;
    SenseFocus focus_;
    bool focusWas_ = false;
};

}  // namespace msm2host
