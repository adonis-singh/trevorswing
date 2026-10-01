// CWanted (docs/re-gta/wanted.md). Float operation order follows the disassembly.
#include "tse/wanted.h"

#include <cmath>
#include <cstring>
#include <initializer_list>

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
        float radius = (in.network ? t.mpRadius : t.spRadius)[in.level];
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
            if (v[2] * v[2] + (v[0] * v[0] + v[1] * v[1]) > t.speedingSpeed * t.speedingSpeed) h.reportCrime(w);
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
            w.unk3f0 = 0;
            w.unk3e8 = 0;
            if (w.unk4d4 == 5 || w.unk4d4 == 3)
                for (uint32_t fn : {0xb4a1c0u, 0xc84030u, 0x1b03790u, 0x1832930u, 0x1888040u}) h.sideEffect(fn, 0, 0, 0);
            if (f.network && w.ped != 0) h.sideEffect(0x15a420, 0, 0, 0);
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
                for (int32_t i = 0; i < w.witnessCount; i++) {
                    const uint8_t* rec = w.witnesses + i * 0x90;
                    int32_t active;
                    std::memcpy(&active, rec + 0x68, 4);
                    if (active != 0 && rec[0x88] == 0) {
                        stay = true;
                        break;
                    }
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
        float radius = (f.network ? t.mpRadius : t.spRadius)[w.level];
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
    h.perFrame(0x12c9c50, w);
    h.perFrame(0x12c9d40, w);
    h.perFrame(0x12ca870, w);
    h.perFrame(0x12ca8e0, w);
    if (f.local && w.levelFlagsSeen != ((w.flagsA2 & 7) != 0)) {
        wantedSetLevelFromPoints(w, f, t, h, f.pos, false, false);
        w.levelFlagsSeen = (w.flagsA2 & 7) != 0;
    }
    h.perFrame(0x12cab80, w);
    w.flags &= 0xfd;
    h.perFrame(0x12caed0, w);
    if (!(t.difficultyPeriodSec > w.difficultyAgeSec)) {
        WantedDifficultyIn in{w.level,     w.searchCentre[0], w.searchCentre[1], w.decaySec, w.ped != 0,
                              f.pedPos[0], f.pedPos[1],       inHeli,            f.useRadius, f.network,
                              f.decayGate};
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
