// CWanted (docs/re-gta/wanted.md). Float operation order follows the disassembly.
#include "tse/wanted.h"

#include <cmath>
#include <cstring>
#include <initializer_list>

#include "tse/simd.h"

namespace tse::ambient {

namespace {

int crtRand(uint32_t& s) {
    s = s * 214013u + 2531011u;
    return static_cast<int>((s >> 16) & 0x7fff);
}

}  // namespace

float wantedDifficulty(const WantedDifficultyIn& in, const WantedTuning& t, uint32_t& crtSeed) {
    if (!in.hasPed || static_cast<uint32_t>(in.level) > 5) return 0.0f;
    const WantedDifficulty& d = t.difficulty[in.level];
    float radiusTerm = 0.5f;
    if (in.useRadius) {
        float dy = in.pedY - in.centreY, dx = in.pedX - in.centreX;
        float dist = std::sqrt(dx * dx + dy * dy);
        float radius = t.spRadius[in.level];
        if (in.inHeli) radius = radius * t.heliRadiusScale;
        if (radius > 0.0f) radiusTerm = 1.0f - dist / radius;
    }
    float random = static_cast<float>(crtRand(crtSeed)) / 32767.0f + 0.0f;
    float v = random * d.randomWeight + (radiusTerm * d.radiusWeight + (d.base * d.baseWeight + 0.0f));
    if (!d.decayGated || in.decayGate) {
        float m = d.decayMaxSec, s = in.decaySec;
        float capped = s < 0.0f ? 0.0f : (m < s ? m : s);
        v = v * (1.0f - (capped / m * d.decayWeight + 0.0f));
    }
    float clamped = 1.0f < v ? 1.0f : v;
    return v < 0.0f ? 0.0f : clamped;
}

namespace {

constexpr uint32_t kCooldownMs = 600000;

// The stats character: 5 means the current one.
int32_t statCharacter(const Wanted& w, WantedHost& h) {
    int32_t c = w.character;
    return c == 5 ? h.currentCharacter() : c;
}

int32_t cvtt(float x) { return simd::cvttss_si32(simd::set_ss(x)); }

// The crime type's entry in the crime info array (lower bound by hash), or null.
const WantedCrimeInfo* crimeInfo(const WantedTuning& t, int32_t crime) {
    uint32_t key = t.crimeHash[crime];
    const WantedCrimeInfo* it = t.crimeInfo;
    size_t n = t.crimeInfoCount;
    while (n > 0) {
        size_t step = n >> 1;
        if (it[step].hash < key) {
            it += step + 1;
            n -= step + 1;
        } else {
            n = step;
        }
    }
    return it != t.crimeInfo + t.crimeInfoCount && it->hash == key ? it : nullptr;
}

// The factor of CWanted +0x38 in the points of the crime types that scale with it (0x12cbd40's jump table), or -1.
float crimeFactor(int32_t crime) {
    switch (crime) {
    case 2: case 3: case 4: case 11: case 43: case 44: case 48: return 5.0f;
    case 7: case 8: case 31: case 47: return 15.0f;
    case 9: case 10: return 3.0f;
    case 12: case 18: case 20: case 40: case 45: return 20.0f;
    case 13: case 23: case 46: return 35.0f;
    case 14: case 16: case 19: return 80.0f;
    case 15: return 18.0f;
    case 17: case 21: return 400.0f;
    case 22: case 36: return 25.0f;
    case 24: return 100.0f;
    case 25: case 39: return 70.0f;
    case 27: case 42: return 0.0f;
    case 28: return 10.0f;
    case 32: return 60.0f;
    case 37: return 55.0f;
    default: return -1.0f;
    }
}

// The points of a crime of this type (0x12cbd40 with 0x12c7f50); false if they are 0 or the grace period after a
// level cleared for reason 4 or 5 ignores them (they do not reach 2 stars).
bool crimePoints(const Wanted& w, const WantedFrame& f, const WantedTuning& t, int32_t crime, bool third, int32_t& out) {
    const WantedCrimeInfo* info = crimeInfo(t, crime);
    int32_t v = info ? info->points : 0;
    float s = 0.0f > w.crimeScale ? 0.0f : w.crimeScale;
    if (third) s = s * 0.333f;
    switch (crime) {
    case 5: case 6: case 34: out = 0; return false;
    case 35: v = 15; break;
    case 26: v = cvtt(s + s); break;
    case 41:
        v = w.level > 2 ? cvtt(s * 20.0f)
                        : static_cast<int32_t>(static_cast<uint32_t>(t.thresholds[3]) - static_cast<uint32_t>(w.pointsToApply) + 1u);
        break;
    default:
        if (float k = crimeFactor(crime); k >= 0.0f) v = cvtt(s * k);
    }
    out = v;
    if (v == 0) return false;
    if (w.graceUntilMs == 0 || w.graceUntilMs <= f.timerMs) return true;
    return static_cast<uint32_t>(v) + static_cast<uint32_t>(w.pointsToApply) >= static_cast<uint32_t>(t.thresholds[2]);
}

// The points that give a level (the pending points of a set).
int32_t levelPoints(const WantedTuning& t, int32_t level) {
    return static_cast<uint32_t>(level - 1) <= 4 ? t.thresholds[level] + 20 : 0;
}

// The checks 0x12be1b0 and 0x12cce70 make before setting a level worth target points.
bool levelReached(const Wanted& w, const WantedFrame& f, int32_t target) {
    if (target < w.pointsToApply) return true;
    return w.pendingNowMs != 0 && f.timerMs < w.pendingNowMs && target <= w.pendingPoints;
}

// 0x12cce70: applies the deferred level at +0xbc.
void applyDeferred(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const float pos[4]) {
    int32_t level = w.points;
    if (level == 0) return;
    w.lastCrimeMs = 0, w.unk24 = 0, w.points = 0;
    w.flags &= 0xfe;
    if (w.level >= level || levelReached(w, f, levelPoints(t, level))) return;
    wantedSetLevel(w, f, t, h, pos, level, 0, 0xf, 0xff);
}

// 0x12cd760: the state of a record reported through the witness manager (CWanted +0x410).
void witnessCheck(Wanted& w, const WantedFrame& f, WantedHost& h, WantedWitness& r) {
    int32_t state = r.state;
    if (state == 2) return;
    bool held = true;
    if (!r.unk8b) held = r.ref != 0 && r.unk40 == 1 && r.unk0 == r.ref;
    if (state != 1) return;
    bool slots = w.witnessSlots[0].active || w.witnessSlots[1].active || w.witnessSlots[2].active;
    int32_t n = r.unk40;
    if (n != 0 && held && !(f.timerMs > r.startMs + r.durationMs) && w.level <= 0) {
        int32_t busy = w.witnessSlots[0].active + w.witnessSlots[1].active + w.witnessSlots[2].active;
        float x = static_cast<float>(n) * 0.125f;
        x = x + x;
        x = x + 1.0f;
        if (cvtt(x) > busy && r.startMs + 1000 <= f.gameTimerMs) {
            h.witnessReport(w, r);
            return;
        }
    }
    if (slots || (held && w.level <= 0)) return;
    r.state = 2;
    for (int32_t i = 0; i < w.witnessCount; i++)
        if (w.witnesses[i].crime != 0) w.witnesses[i].state = 2;
}

}  // namespace

void wantedSpotted(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const WantedCop* cop,
                   const float pos[4], int32_t oldLevel, bool a, bool seenByCop) {
    int32_t level = w.level;
    if (level == 0) return;
    bool pedInVehicle = f.inVehicle && f.hasVehicle;
    if (cop) {
        if (cop->cop && w.unkac > 0 && static_cast<int32_t>(f.gameTimerMs - cop->lastMs) < w.unkac) return;
        float range = cop->range;
        if (cop->inVehicle && pedInVehicle) range = range > 80.0f ? range : 80.0f;
        float dx = cop->pos[0] - pos[0], dy = cop->pos[1] - pos[1], dz = cop->pos[2] - pos[2];
        if (range * range < dx * dx + dy * dy + dz * dz) return;
    }
    if (level > 0) {
        bool far = false;
        if (oldLevel > 0) {
            float dy = pos[1] - w.searchCentre[1], dx = pos[0] - w.searchCentre[0];
            far = std::sqrt(dx * dx + dy * dy) > 60.0f;
        }
        h.sideEffect(0x9999f0, static_cast<uint32_t>(oldLevel), a, far);
    }
    bool fresh = w.seenMs == 0;
    if (!fresh) {
        uint32_t now = f.timerMs, s = w.seenMs;
        uint32_t elapsed = now >= s ? now - s : now + ~s;
        if ((elapsed < 3600000 ? elapsed : 3600000) >= 2001) {
            if (w.level > oldLevel) h.sideEffect(0x12cb630, 0, 0, 0);
            if (cop) h.sideEffect(0x1b7b910, 0, 0, 0);
            h.sideEffect(0x7889f0, 0xdac, 0xfa0, 1);
        }
    }
    uint32_t now = f.timerMs;
    w.flags &= 0xef;
    w.lastSeen[0] = pos[0], w.lastSeen[1] = pos[1], w.lastSeen[2] = pos[2], w.lastSeen[3] = 0.0f;
    if (fresh || seenByCop) {
        w.hiddenMs = 0;
        w.unk90 = 0;
    } else if (w.hiddenMs != 0) {
        int32_t v = static_cast<int32_t>(w.unk90 != 0 ? w.unk90 : now - w.hiddenMs) - t.hiddenDecayMs;
        if (v <= 0) {
            w.hiddenMs = 0;
            v = 0;
        }
        w.unk90 = static_cast<uint32_t>(v);
    }
    uint32_t known = (seenByCop ? t.knownMs : t.knownMsUnseen) + now;
    if (known <= w.knownUntilMs) known = w.knownUntilMs;
    w.knownUntilMs = known;
    for (int i = 0; i < 4; i++) w.searchCentre[i] = pos[i];
    float seen[4];
    if (!f.pedAttached || !h.attachedPosition(seen))
        for (int i = 0; i < 4; i++) seen[i] = f.pedPos[i];
    for (int i = 0; i < 4; i++) w.seenPedPos[i] = seen[i];
    w.seenMs = now;
    if (seenByCop) {
        if (w.unk88 == 0) {
            w.unk88 = now;
        } else if (w.level == 1 && now - w.unk88 > t.speedingDelayMs && pedInVehicle) {
            float v[3];
            h.vehicleVelocity(v);
            if (v[2] * v[2] + (v[0] * v[0] + v[1] * v[1]) > t.speedingSpeed * t.speedingSpeed)
                wantedRaiseLevel(w, f, t, h, w.searchCentre, 2, 0, 0x10, 0xff);
        }
        h.sideEffect(0x9bae80, 0, 0, 0);
        w.seenMs2 = now;
        w.unk4cc = -1.0f;
    }
    h.perFrame(0x12cab80, w);
    if (a && pedInVehicle) h.markVehicle();
}

void wantedSetLevelFromPoints(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const float pos[4],
                              bool a, bool b) {
    int32_t points = w.pointsToApply;
    if (points > t.pointsCap) {
        w.pointsToApply = t.pointsCap;
        points = t.pointsCap;
    }
    int32_t old = w.level;
    int32_t level = 5;
    while (level > 0 && points < t.thresholds[level]) level--;
    if (level == 0) {
        if (old != 0) {
            w.crimeCount = 0;
            w.crimeTail = 0, w.crimeHead = 0;
            if (w.unk4d4 == 5 || w.unk4d4 == 3)
                for (uint32_t fn : {0xb4a1c0u, 0xc84030u, 0x1b03790u, 0x1832930u, 0x1888040u}) h.sideEffect(fn, 0, 0, 0);
        }
        w.level = 0;
        w.pendingPoints = 0;
        w.unk44 = 0;
        w.unk404 = 0;
        w.unka0 = 0;
        w.unk400 = 1e8f;
    } else {
        static constexpr struct { uint8_t u44, u404; uint16_t ua0; } kPerLevel[6] = {
            {}, {1, 1, 0}, {2, 3, 0}, {2, 4, 0xc}, {2, 6, 0x12}, {3, 10, 0x1e}};
        w.level = level;
        w.unk44 = kPerLevel[level].u44;
        w.unk404 = kPerLevel[level].u404;
        w.unka0 = kPerLevel[level].ua0;
        if (old == 0) {
            h.sideEffect(0x12cb630, 0, 0, 0);
            level = w.level;
        }
        if (old <= 3 && level == 4) h.requestNoose();
    }
    if (old != level) {
        if (old > level) {
            w.unk88 = 0;
            if (level == 0) {
                w.unk4c8 = f.gameTimerMs;
                h.sideEffect(0xb4a1c0, 0, 0, 0);
                h.sideEffect(0xc84030, 0, 0, 0);
                h.sideEffect(0x7889f0, 0xbb8, 0xbb8, 0);
            }
        }
        if (!f.g4738fbc) w.unk28 = f.timerMs;
        if (old == 0 && w.level > 0) w.unk4cc = w.unk4c1 ? h.dispatchDelay() + t.evasionBaseSec : t.evasionBaseSec;
        w.unk4c1 = 1;
    }
    if (b) wantedSpotted(w, f, t, h, nullptr, pos, old, a, false);
    if (w.flagsA2 & 7) {
        w.unk44 = 0;
        w.unk404 = 0;
        w.unka0 = 0;
    }
}

void wantedSetLevel(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const float pos[4],
                    int32_t level, uint32_t delayMs, int32_t reason, uint8_t team) {
    if (level != 0) {
        w.unk45 = team;
        if (w.points != 0) {
            int32_t deferred = w.points;
            w.lastCrimeMs = 0, w.unk24 = 0, w.points = 0;
            w.flags &= 0xfe;
            wantedRaiseLevel(w, f, t, h, pos, deferred, 0, 0xf, 0xff);
        }
    } else {
        if (reason == 5) w.unk4d8 = f.gameTimerMs;
        w.unk45 = 0xff;
        if (reason == 4 || reason == 5) w.graceUntilMs = t.graceMs + f.timerMs;
    }
    if (f.maxLevel < level) level = f.maxLevel;
    w.unk4d4 = reason;
    w.pendingPoints = levelPoints(t, level);
    for (int32_t i = 0; i < w.witnessCount; i++) {
        WantedWitness& r = w.witnesses[i];
        r.crime = 0;
        r.victim = 0;
        h.assignRef(r.ref, 0);
    }
    w.pendingNowMs = f.timerMs + delayMs;
    if (delayMs != 0) return;
    w.pointsToApply = w.pendingPoints;
    wantedSetLevelFromPoints(w, f, t, h, pos, true, true);
    w.pendingNowMs = 0;
}

void wantedRaiseLevel(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const float pos[4],
                      int32_t level, uint32_t delayMs, int32_t reason, uint8_t team) {
    if (w.points != 0) applyDeferred(w, f, t, h, pos);
    if (w.level >= level || levelReached(w, f, levelPoints(t, level))) return;
    wantedSetLevel(w, f, t, h, pos, level, delayMs, reason, team);
}

void wantedReportCrime(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, int32_t crime,
                       const float pos[4], bool thirdPoints, int32_t points, uint64_t victim, uint8_t team) {
    if (points == 0 && !crimePoints(w, f, t, crime, thirdPoints, points)) return;
    w.unk45 = team;
    if (w.crimeCount == 32) {
        w.crimeCount = 31;
        w.crimeTail = w.crimeTail == 0 ? 31 : w.crimeTail - 1;
    }
    WantedCrime& c = w.crimes[static_cast<int32_t>(w.crimeHead)];
    c.victim = victim;
    c.crime = crime;
    c.gameTimerMs = f.gameTimerMs;
    c.points = points;
    w.crimeHead = w.crimeHead == 0 ? 31 : w.crimeHead - 1;
    w.crimeCount++;
    int32_t old = w.level, deferred = w.points;
    int32_t sum = points + w.pointsToApply;
    w.pointsToApply = sum;
    if (crime >= 7 && deferred > 0) {
        w.pointsToApply = sum > w.unk24 ? sum : w.unk24;
        w.lastCrimeMs = 0, w.unk24 = 0, w.points = 0;
        w.flags &= 0xfe;
    }
    bool b = old == 0 || (crime >= 9 && crime != 15);
    wantedSetLevelFromPoints(w, f, t, h, pos, crime != 7 && crime != 8, b);
    if (!f.pedType2) return;
    bool rose = w.level > old;
    h.sideEffect(0x1b20bc0, static_cast<uint32_t>(crime), rose, 0);
    if (rose) {
        w.unk4d4 = 14;
        h.sideEffect(0x997900, static_cast<uint32_t>(crime), 0xffffffffu, 0);
    }
}

void wantedRelations(Wanted& w, const WantedFrame& f) {
    for (RelationshipGroup* g : f.policeGroups) {
        if (!g || !f.playerGroup) continue;
        if (w.level > 0) setRelation(*g, 4, *f.playerGroup);
        else if (g->hash != w.keepGroupHash) clearRelation(*g, *f.playerGroup);
    }
    *f.pedCounter = 0;
    w.keepGroupHash = 0;
}

void wantedEvasion(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h) {
    if (w.level <= 0) {
        w.decaySec = 0.0f;
        w.unk4cc = -1.0f;
        w.flags &= 0xf3;
        return;
    }
    if (w.unk4cc > 0.0f) {
        bool expired;
        if (w.searchArea && h.searchAreaBusy(w.searchArea)) {
            w.unk4cc = -1.0f;
            expired = true;
        } else {
            w.unk4cc = w.unk4cc - f.timestep;
            expired = w.unk4cc <= 0.0f;
        }
        if (expired && (w.flags & 0x10)) {
            w.hiddenMs = f.timerMs - w.unk90;
            w.unk90 = 0;
        }
    }
    if (f.evasionEnabled && (w.flags & 0x14) == 0x10 && w.hiddenMs != 0) {
        uint32_t now = f.timerMs, s = w.hiddenMs;
        uint32_t elapsed = now >= s ? now - s : now + ~s;
        if (elapsed > 3600000) elapsed = 3600000;
        if (elapsed > t.hiddenEvasionMs[w.level]) wantedSetLevel(w, f, t, h, f.pedPos, 0, 0, 0, 0xff);
    }
    uint32_t now = f.timerMs;
    bool active;
    if (w.seenMs != 0 && w.seenMs + 5000 < now) {
        active = true;
    } else if (f.inVehicle && f.hasVehicle) {
        float v[3];
        h.vehicleVelocity(v);
        active = v[2] * v[2] + (v[0] * v[0] + v[1] * v[1]) >= 25.0f;
    } else {
        active = f.pedMbr > 1.0f;
    }
    if (active) w.activeMs = now;
    if (active || w.activeMs + 5000 >= now) w.decaySec = f.timestep + w.decaySec;
    else w.decaySec = 0.0f;
    w.flags &= 0xf3;
}

void wantedWitnesses(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h) {
    for (int32_t i = 0; i < w.witnessCount; i++) {
        WantedWitness& r = w.witnesses[i];
        if (r.crime == 0) continue;
        bool done;
        if (r.viaWitnesses) {
            witnessCheck(w, f, h, r);
            bool slots = w.witnessSlots[0].active || w.witnessSlots[1].active || w.witnessSlots[2].active;
            done = f.timerMs > r.startMs + r.durationMs && (r.reported || !slots);
            if (r.state != 2) {
                if (done) {
                    r.crime = 0;
                    h.assignRef(r.ref, 0);
                    r.victim = 0;
                }
                continue;
            }
        } else {
            const WantedCrimeInfo* info = crimeInfo(t, r.crime);
            uint32_t delay = info ? info->reportDelayMs : 10000;
            done = f.timerMs > r.startMs + r.durationMs;
            if (f.timerMs <= r.startMs + delay) {
                if (done) {
                    r.crime = 0;
                    h.assignRef(r.ref, 0);
                    r.victim = 0;
                }
                continue;
            }
        }
        if (!r.reported) {
            wantedReportCrime(w, f, t, h, r.crime, r.pos, r.thirdPoints, r.points, r.victim, 0xff);
            r.reported = 1;
        }
        if (done) {
            r.crime = 0;
            h.assignRef(r.ref, 0);
            r.victim = 0;
        }
    }
}

void wantedUpdate(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, uint32_t& crtSeed) {
    w.difficultyAgeSec = w.difficultyAgeSec + f.timestep;
    w.unk400 = f.timestep + w.unk400;
    bool inHeli = f.inVehicle && f.hasVehicle && (f.vehicleType & ~1u) == 8;

    if (f.local && w.pendingNowMs != 0 && w.pendingNowMs <= f.timerMs) {
        w.pointsToApply = w.pendingPoints;
        wantedSetLevelFromPoints(w, f, t, h, f.pos, true, w.level == 0);
        w.pendingNowMs = 0;
    }

    if (w.level <= 0) {
        w.flags &= 0xef;
        w.knownUntilMs = 0;
        w.seenMs = w.seenMs2 = w.unk88 = w.hiddenMs = 0;
    } else {
        uint32_t now = f.timerMs;
        uint8_t fl = w.flags;
        if ((fl & 2) || f.vehicleSeen) {
            for (int i = 0; i < 4; i++) w.searchCentre[i] = f.pos[i];
            float seen[4];
            if (!f.pedAttached || !h.attachedPosition(seen))
                for (int i = 0; i < 4; i++) seen[i] = f.pedPos[i];
            for (int i = 0; i < 4; i++) w.seenPedPos[i] = seen[i];
            w.seenMs2 = now;
            w.seenMs = now;
            fl = w.flags & 0xef;
            w.flags = fl;
            w.lastSeen[0] = f.pos[0], w.lastSeen[1] = f.pos[1], w.lastSeen[2] = f.pos[2], w.lastSeen[3] = 0.0f;
            w.hiddenMs = 0;
            w.unk90 = 0;
            uint32_t known = t.knownMs + now;
            if (known <= w.knownUntilMs) known = w.knownUntilMs;
            w.knownUntilMs = known;
        }
        if (!(fl & 0x10)) {
            bool stay = false;
            if (w.knownUntilMs == 0 || now <= w.knownUntilMs) {
                float dx = w.lastSeen[0] - f.pos[0], dy = w.lastSeen[1] - f.pos[1], dz = w.lastSeen[2] - f.pos[2];
                float d2 = dx * dx + dy * dy + dz * dz;
                if (!(t.hiddenRadiusSq < d2) && !h.d3ff30(5.0f)) stay = true;
            }
            if (!stay) {
                for (int32_t i = 0; i < w.witnessCount; i++)
                    if (w.witnesses[i].crime != 0 && !w.witnesses[i].reported) {
                        stay = true;
                        break;
                    }
            }
            if (!stay) {
                w.flags |= 0x10;
                if (!(0.0f < w.unk4cc) && !std::isnan(w.unk4cc)) {
                    w.hiddenMs = f.timerMs - w.unk90;
                    w.unk90 = 0;
                }
            }
        }

        float dy = w.searchCentre[1] - f.pos[1], dx = w.searchCentre[0] - f.pos[0];
        float dist = std::sqrt(dx * dx + dy * dy);
        float radius = t.spRadius[w.level];
        if (inHeli) radius = radius * t.heliRadiusScale;
        bool cleared = true;
        if (dist > radius) {
            if (f.pedType2) w.outsideFlag = 1;
            int32_t ms = w.msOutsideRadius + static_cast<int32_t>(f.frameMs);
            w.msOutsideRadius = ms;
            if (!f.useRadius || ms < t.escapeMs) {
                cleared = false;
            } else if (f.local) {
                w.pointsToApply = 0;
                wantedSetLevelFromPoints(w, f, t, h, f.pos, true, true);
            }
        }
        if (cleared) {
            w.msOutsideRadius = 0;
            if (f.pedType2) w.outsideFlag = 0;
        }
    }

    if (f.local) {
        if (w.level <= 0) {
            h.assignRef(w.searchArea, 0);
        } else if (w.searchArea == 0) {
            uint32_t index;
            if (h.createSearchArea(w, index)) h.assignRef(w.searchArea, index < 0x32 ? h.searchAreaPool(index) : 0);
        }
    }

    if (f.singlePlayer) {
        int32_t level = w.level;
        if (level > 0) {
            if (!w.wantedTimed) {
                w.wantedMs = 0;
                w.wantedTimed = 1;
            }
            if (static_cast<uint32_t>(level) < 5) {
                if (w.fiveStarTimed) w.fiveStarTimed = 0;
            } else if (!w.fiveStarTimed) {
                w.fiveStarTimed = 1;
                w.fiveStarMs = 0;
            }
            bool counts = f.hasPlayerInfo && f.playerInfo274 == 0 &&
                          !(f.inVehicle && f.hasVehicle && f.vehicleType == 0xe);
            if (counts) {
                float ms = static_cast<float>(f.statFrameMs);
                w.wantedMs = w.wantedMs + ms;
                bool cooling = false;
                for (uint32_t c : f.cooldownMs)
                    if (c != 0 && f.gameTimerMs <= c + kCooldownMs) cooling = true;
                if (!cooling && f.local && static_cast<uint32_t>(level) >= 5) {
                    w.fiveStarMs = w.fiveStarMs + ms;
                    if (h.statsReady()) h.statOp(0x1c3b070, h.statIndex(0x4eef294, statCharacter(w, h)), ms, 3);
                }
            }
        } else {
            if (f.local && w.wantedMs > 0.0f && h.statsReady()) {
                bool skip = w.character == 5 && h.currentCharacter() == 5;
                if (!skip) {
                    float v = w.wantedMs;
                    h.statOp(0x1c3b070, h.statIndex(0x4eef2a8, statCharacter(w, h)), v, 3);
                    v = w.wantedMs;
                    h.statOp(0x1c3b090, h.statIndex(0x4eef26c, statCharacter(w, h)), v, 3);
                    v = w.wantedMs;
                    h.statOp(0x1c3aaa0, h.statIndex(0x4eef280, statCharacter(w, h)), v, 3);
                }
            }
            w.wantedMs = 0;
            w.fiveStarMs = 0;
            w.wantedTimed = 0;
            w.fiveStarTimed = 0;
        }
    }

    if (f.useRadius && f.timerMs > static_cast<uint32_t>(t.escapeMs) + w.lastCrimeMs && !(w.flags & 1)) {
        w.lastCrimeMs = 0;
        w.unk24 = 0;
        w.points = 0;
        w.flags &= 0xfe;
    }
    wantedRelations(w, f);
    h.perFrame(0x12c9d40, w);
    h.perFrame(0x12ca870, w);
    wantedWitnesses(w, f, t, h);
    if (f.local && w.levelFlagsSeen != ((w.flagsA2 & 7) != 0)) {
        wantedSetLevelFromPoints(w, f, t, h, f.pos, false, false);
        w.levelFlagsSeen = (w.flagsA2 & 7) != 0;
    }
    h.perFrame(0x12cab80, w);
    w.flags &= 0xfd;
    wantedEvasion(w, f, t, h);
    if (!(t.difficultyPeriodSec > w.difficultyAgeSec)) {
        WantedDifficultyIn in{w.level,     w.searchCentre[0], w.searchCentre[1], w.decaySec, w.ped != 0,
                              f.pedPos[0], f.pedPos[1],       inHeli,            f.useRadius, f.decayGate};
        w.difficulty = wantedDifficulty(in, t, crtSeed);
        w.difficultyAgeSec = 0;
    }
    if (w.level == 0) {
        if (w.obj3f8 != 0) {
            h.release3f8(w.obj3f8);
            h.assignRef(w.obj3f8, 0);
        }
    } else if (w.obj3f8 == 0) {
        h.assignRef(w.obj3f8, h.create3f8());
    }
    if ((w.unk4c2 || w.unk4c3) && (w.level == 0 || h.a0fac0() == 0)) w.unk4c2 = w.unk4c3 = 0;
    if (f.singlePlayer && h.statsReady()) h.cb100(w);
}

}  // namespace tse::ambient
