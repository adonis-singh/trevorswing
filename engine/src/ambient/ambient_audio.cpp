// GTA's ambient audio zone code translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/ambient/lift.sh). The statements in the translations call the functions below, which forward to
// the AmbientHost; the game's globals are those of the mapped GTA image (G(rva) = gtaAddr(rva)).
#include "tse/ambient_audio.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/math.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

namespace tse::audio {

#include "../core/lifted/runtime.h"

AmbientHost* gAmbientHost = nullptr;

#ifdef TSE_LIFT_REPLAY
}  // namespace tse::audio
uint64_t liftMap(uint64_t a, size_t n);
void liftHostRange(const void* p, size_t n);
namespace tse::audio {
uint64_t liftImageBase = 0;
uint64_t liftMap(uint64_t a, size_t n) { return ::liftMap(a, n); }
void liftHostRange(const void* p, size_t n) { ::liftHostRange(p, n); }
#else
uint64_t G(uint64_t rva) { return gtaAddr(rva); }
uint64_t liftCode(uint64_t p) { return p - kGtaImageBase; }
#endif
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "ambient audio: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
                 (unsigned long long)target);
    std::abort();
}

float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtAcosf(float x) { return msm2::crt_acosf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }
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
uint64_t hostWaterHeight(uint64_t position, uint64_t height) { return gAmbientHost->waterHeight(position, height); }
void hostSoundSetVariable(uint64_t sound, uint64_t hash, float value) {
    gAmbientHost->soundSetVariable(sound, uint32_t(hash), value);
}
void hostCreateSoundRef(uint64_t metadataRef, uint64_t ref, uint64_t init) {
    gAmbientHost->createSoundRef(uint32_t(metadataRef), ref, init);
}
uint64_t hostCreateSoundDeferred(uint64_t metadataRef, uint64_t init) {
    return gAmbientHost->createSoundDeferred(uint32_t(metadataRef), init);
}
uint64_t hostSoundPrepare(uint64_t sound, uint64_t slot) { return gAmbientHost->soundPrepare(sound, slot); }
bool hostSoundHasStream(uint32_t metadataRef) { return gAmbientHost->soundHasStream(metadataRef); }
uint64_t hostStreamSlotAllocate(uint64_t params) { return gAmbientHost->streamSlotAllocate(params); }
void hostSlotLoad(uint64_t slot, uint64_t bank, uint64_t wave) {
    gAmbientHost->slotLoad(slot, uint32_t(bank), uint32_t(wave));
}
uint64_t hostSlotLoadState(uint64_t slot, uint64_t bank, uint64_t wave) {
    return gAmbientHost->slotLoadState(slot, uint32_t(bank), uint32_t(wave));
}
void hostEnvironmentGroupUpdate(uint64_t group, uint64_t frame, uint64_t entity) {
    gAmbientHost->environmentGroupUpdate(group, frame, entity);
}
void hostSceneSetVariable(uint64_t scene, uint64_t hash, float value) {
    gAmbientHost->sceneSetVariable(scene, uint32_t(hash), value);
}
uint64_t hostBankRequest(uint64_t bank) { return gAmbientHost->bankRequest(uint32_t(bank)); }
uint64_t hostBankRequestLoaded(uint64_t bank) { return gAmbientHost->bankRequestLoaded(uint32_t(bank)); }
void hostBankRequestRelease(uint64_t bank) { gAmbientHost->bankRequestRelease(uint32_t(bank)); }
uint64_t hostBankLoadsBusy() { return gAmbientHost->bankLoadsBusy(); }
uint64_t hostBankLoad(uint64_t bank, uint64_t slotType) {
    return gAmbientHost->bankLoad(uint32_t(bank), uint32_t(slotType));
}
uint32_t hostSpeechVariations(uint64_t voice, uint64_t context) {
    return gAmbientHost->speechVariations(uint32_t(voice), uint32_t(context));
}
uint64_t hostSpeechRequest(uint64_t spec, uint64_t context) {
    return gAmbientHost->speechRequest(spec, uint32_t(context));
}
void hostSpeechStop(uint64_t spec) { gAmbientHost->speechStop(spec); }
uint64_t hostAlloc(uint64_t size, uint64_t align) { return gAmbientHost->alloc(size, align); }
void hostFree(uint64_t p) { gAmbientHost->free(p); }

namespace {
#include "lifted/1df8970.inc"
#include "lifted/1df37d0.inc"
}  // namespace

void zoneUpdate(uint64_t zone, uint32_t timeMs, uint64_t listener, bool rain, float maxDistance, uint32_t minute) {
    f1df8970::liftedZoneUpdate(reinterpret_cast<const void*>(zone), timeMs, reinterpret_cast<const void*>(listener),
                               rain, maxDistance, minute);
}
void entityUpdate(uint64_t entity, uint32_t timeMs) {
#ifdef TSE_LIFT_REPLAY
    liftHostRange(gTeb, sizeof gTeb), liftHostRange(gTlsArray, sizeof gTlsArray);
    liftHostRange(gTlsBlock, sizeof gTlsBlock);
#endif
    f1df37d0::liftedEntityUpdate(reinterpret_cast<const void*>(entity), timeMs);
}

}  // namespace tse::audio
