// GTA's ambient audio zone code translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/ambient/lift.sh). The statements in the translations call the functions below, which forward to
// the AmbientHost; G() places the game's globals in gAmbient.
#include "tse/ambient_audio.h"

#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/math.h"
#include "tse/gta_image.h"

extern "C" float msm2cam_wine_acosf(float x);

namespace tse::audio {

#include "../core/lifted/runtime.h"

AmbientGlobals gAmbient;
AmbientHost* gAmbientHost = nullptr;

const AmbientRegion kAmbientRegions[] = {
    {0x3f3de00, offsetof(AmbientGlobals, audio), sizeof gAmbient.audio},
    {0x49dee80, offsetof(AmbientGlobals, entity), sizeof gAmbient.entity},
    {0x2944000, offsetof(AmbientGlobals, occlusion), sizeof gAmbient.occlusion},
    {0x289dc90, offsetof(AmbientGlobals, recorder), sizeof gAmbient.recorder},
    {0x29cb210, offsetof(AmbientGlobals, network), sizeof gAmbient.network},
    {0x2e97260, offsetof(AmbientGlobals, timers), sizeof gAmbient.timers},
    {0x3e31ac0, offsetof(AmbientGlobals, replay), sizeof gAmbient.replay},
    {0x42eab70, offsetof(AmbientGlobals, interior), sizeof gAmbient.interior},
    {0x434a950, offsetof(AmbientGlobals, player), sizeof gAmbient.player},
    {0x481dc00, offsetof(AmbientGlobals, consts), sizeof gAmbient.consts},
    {0x4f1c8f0, offsetof(AmbientGlobals, settings), sizeof gAmbient.settings},
    {0x51226d0, offsetof(AmbientGlobals, imports), sizeof gAmbient.imports},
};
const size_t kAmbientRegionCount = sizeof kAmbientRegions / sizeof *kAmbientRegions;

constexpr uint64_t kTextEnd = 0x247a400;

uint64_t G(uint64_t rva) {
    if (rva < kTextEnd) return gtaAddr(rva);
    for (const AmbientRegion& r : kAmbientRegions)
        if (rva >= r.rva && rva < r.rva + r.size)
            return reinterpret_cast<uint64_t>(&gAmbient) + r.offset + (rva - r.rva);
    std::fprintf(stderr, "ambient audio: global 0x%llx has no region\n", (unsigned long long)rva);
    std::abort();
}
uint64_t liftCode(uint64_t p) { return p - kGtaImageBase; }
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "ambient audio: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
                 (unsigned long long)target);
    std::abort();
}

float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtAcosf(float x) { return msm2cam_wine_acosf(x); }
float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }

// Windows TEB for gs operands: +0x58 TLS array, every slot the same block; +0x638 thread statics initialised,
// +0x7bc viewport index 0
alignas(16) uint8_t gTeb[0x60], gTlsBlock[0x1000];
uint8_t* gTlsArray[64];
struct TebInit {
    TebInit() {
        for (uint8_t*& s : gTlsArray) s = gTlsBlock;
        uint8_t** a = gTlsArray;
        std::memcpy(gTeb + 0x58, &a, sizeof a);
        gTlsBlock[0x638] = 1;
    }
} gTebInit;

uint64_t hostObject(uint64_t hash, uint64_t type) { return gAmbientHost->object(uint32_t(hash), uint8_t(type)); }
uint64_t hostVariable(uint64_t hash) { return gAmbientHost->variable(uint32_t(hash)); }
uint64_t hostCategory(uint64_t hash) { return gAmbientHost->category(uint32_t(hash)); }
void hostCreateSound(uint64_t hash, uint64_t ref, uint64_t init) {
    gAmbientHost->createSound(uint32_t(hash), ref, init);
}
void hostPrepare(uint64_t sound) { gAmbientHost->prepare(sound); }
uint64_t hostSoundParameter(uint64_t sound, uint64_t hash) {
    return gAmbientHost->soundParameter(sound, uint32_t(hash));
}
uint64_t hostSoundVariable(uint64_t sound, uint64_t hash, uint64_t out) {
    return gAmbientHost->soundVariable(sound, uint32_t(hash), out);
}
uint64_t hostSlotsFree() { return gAmbientHost->slotsFree(); }
uint64_t hostSlotAllocate(float priority) { return uint32_t(gAmbientHost->slotAllocate(priority)); }
uint64_t hostSlot(uint64_t index) { return gAmbientHost->slot(int32_t(index)); }
void hostSlotReference(uint64_t index) { gAmbientHost->slotReference(int32_t(index)); }
void hostSlotRelease(uint64_t index) { gAmbientHost->slotRelease(int32_t(index)); }
uint64_t hostBankLoaded(uint64_t bank) { return gAmbientHost->bankLoaded(bank); }
void hostBankRelease(uint64_t ref) { gAmbientHost->bankRelease(ref); }
uint64_t hostEnvironmentGroup() { return gAmbientHost->environmentGroup(); }
void hostEnvironmentGroupInterior(uint64_t group, uint64_t interior, uint64_t room) {
    gAmbientHost->environmentGroupInterior(group, interior, int32_t(room));
}
uint64_t hostSceneObject(uint64_t hash) { return gAmbientHost->sceneObject(uint32_t(hash)); }
uint64_t hostSceneStart(uint64_t object, uint64_t out) { return gAmbientHost->sceneStart(object, out); }
void hostSceneStop(uint64_t scene) { gAmbientHost->sceneStop(scene); }
void hostZoneListAdd(uint64_t position, uint64_t zone) { gAmbientHost->zoneListAdd(position, zone); }
void hostZoneListRemove(uint64_t zone) { gAmbientHost->zoneListRemove(zone); }
float hostGroundHeight(float x, float y) { return gAmbientHost->groundHeight(x, y); }
uint64_t hostAlloc(uint64_t size, uint64_t align) { return gAmbientHost->alloc(size, align); }
void hostFree(uint64_t p) { gAmbientHost->free(p); }

namespace {
#include "lifted/1df8970.inc"
}  // namespace

void zoneUpdate(uint64_t zone, uint32_t timeMs, uint64_t listener, bool rain, float maxDistance, uint32_t minute) {
    f1df8970::liftedZoneUpdate(reinterpret_cast<const void*>(zone), timeMs, reinterpret_cast<const void*>(listener),
                               rain, maxDistance, minute);
}

}  // namespace tse::audio
