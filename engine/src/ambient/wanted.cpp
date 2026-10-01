// CWanted (docs/re-gta/wanted.md). Float operation order follows the disassembly.
#include "tse/wanted.h"

#include <cmath>
#include <cstring>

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

void wantedUpdate(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, uint32_t& crtSeed) {
    w.difficultyAgeSec = w.difficultyAgeSec + f.timestep;
    w.unk400 = f.timestep + w.unk400;
    bool inHeli = f.inVehicle && f.hasVehicle && (f.vehicleType & ~1u) == 8;

    if (f.local && w.pendingNowMs != 0 && w.pendingNowMs <= f.timerMs) {
        w.pointsToApply = w.pendingPoints;
        h.setLevelFromPoints(w, f.pos, true, w.level == 0);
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
                h.setLevelFromPoints(w, f.pos, true, true);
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
        h.setLevelFromPoints(w, f.pos, false, false);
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
