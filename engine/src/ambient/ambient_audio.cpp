// GTA's ambient audio zone code translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/ambient/lift.sh). The statements in the translations call the functions below, which forward to
// the AmbientHost; the game's globals are those of the mapped GTA image (G(rva) = gtaAddr(rva)).
#include "tse/ambient_audio.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "msm2/math.h"
#include "tse/cache.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

namespace tse::audio {

#include "../core/lifted/runtime.h"
#include "lift_host.inc"

AmbientHost* gAmbientHost = nullptr;

#ifdef TSE_LIFT_REPLAY
}  // namespace tse::audio
uint64_t liftMap(uint64_t a, size_t n);
void liftHostRange(const void* p, size_t n);
namespace tse::audio {
uint64_t liftImageBase = 0;
uint64_t liftMap(uint64_t a, size_t n) { return ::liftMap(a, n); }
void liftHostRange(const void* p, size_t n) { ::liftHostRange(p, n); }
#endif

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
uint64_t hostPoolNew(uint64_t size) { return gAmbientHost->poolNew(size); }
void hostPoolDelete(uint64_t p) { gAmbientHost->poolDelete(p); }
uint64_t hostWaveSlotByName(uint32_t hash) { return gAmbientHost->waveSlotByName(hash); }

// the .rel file the loader 0xa95510 reads: open 0x1012c0 returns it, read 0x1037e0 copies from it
struct RelStream {
    const std::vector<uint8_t>* bytes;
    size_t at;
};
RelStream gRel;
uint64_t hostRelOpen() {
    gRel.at = 0;
    return reinterpret_cast<uint64_t>(&gRel);
}
uint64_t hostRelRead(uint64_t stream, uint64_t dst, uint64_t n) {
    RelStream* s = reinterpret_cast<RelStream*>(stream);
    const size_t len = uint32_t(n);
    if (s->at + len > s->bytes->size()) fatal("metadata loader: read past the file");
    std::memcpy(reinterpret_cast<void*>(dst), s->bytes->data() + s->at, len);
    s->at += len;
    return len;
}
// 0xa9e040: type 0x1a references in the order of their object offsets (the low 24 bits)
int metadataRefOrder(const void* a, const void* b) {
    uint32_t x, y;
    std::memcpy(&x, a, 4), std::memcpy(&y, b, 4);
    x &= 0xffffff, y &= 0xffffff;
    return x == y ? 0 : x >= y ? 1 : -1;
}

namespace {
#include "lifted/1df8970.inc"
#include "lifted/1df37d0.inc"
#include "lifted/1e09d50.inc"
#include "lifted/1df1e30.inc"
#include "lifted/a95510.inc"
}  // namespace

void zoneUpdate(uint64_t zone, uint32_t timeMs, uint64_t listener, bool rain, float maxDistance, uint32_t minute) {
    f1df8970::liftedZoneUpdate(reinterpret_cast<const void*>(zone), timeMs, reinterpret_cast<const void*>(listener),
                               rain, maxDistance, minute);
}
void entityUpdate(uint64_t entity, uint32_t timeMs) {
    liftHostTeb();
    f1df37d0::liftedEntityUpdate(reinterpret_cast<const void*>(entity), timeMs);
}
void entitySetup(uint64_t entity) {
    liftHostTeb();
    f1e09d50::liftedStaticSetup();
    f1df1e30::liftedInit(reinterpret_cast<const void*>(entity));
}

std::vector<MetadataFile> metadataFiles(const std::string& exportDir, const MetadataManager& m) {
    const std::string manifestPath = exportDir + "/manifest.json";
    std::ifstream f(manifestPath);
    if (!f) fatal("cannot read " + manifestPath);
    const std::string manifest{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    auto value = [&](const char* key, size_t from) {
        const size_t at = manifest.find(key, from) + std::strlen(key);
        return manifest.substr(at, manifest.find('"', at) - at);
    };
    const std::string suffix = ".dat" + std::to_string(m.version) + ".rel";
    const std::string main = "update\\\\update.rpf\\\\x64\\\\audio\\\\config\\\\" + std::string(m.main) + suffix;
    std::vector<MetadataFile> files;
    for (size_t at = manifest.find("\"file\": \""); at != std::string::npos; at = manifest.find("\"file\": \"", at + 1)) {
        MetadataFile file{value("\"file\": \"", at), value("\"path\": \"", at)};
        if (!file.path.ends_with(suffix)) continue;
        if (file.path == main)
            files.insert(files.begin(), file);
        else
            files.push_back(file);
    }
    if (files.empty() || files[0].path != main) fatal(manifestPath + ": no " + main);
    return files;
}

void metadataInit(const MetadataManager& m) {
    uint8_t* p = reinterpret_cast<uint8_t*>(gtaAddr(m.rva));
    std::memset(p, 0, 0x78);
    std::memset(p + 0x40, 0xff, 12);
    const uint32_t spinCount = 1000, type = 4;
    std::memcpy(p + 0x60, &spinCount, 4);
    std::memcpy(p + 0x68, &m.nameHash, 4);
    std::memcpy(p + 0x6c, &m.version, 4);
    std::memcpy(p + 0x70, &type, 4);
    p[0x74] = 1;
    p[0x75] = m.nameHash == kMetadataManagers[0].nameHash;
}

void loadMetadata(const std::string& exportDir) {
    liftHostTeb();
    for (const MetadataManager& m : kMetadataManagers) {
        metadataInit(m);
        bool base = true;
        for (const MetadataFile& file : metadataFiles(exportDir, m)) {
            std::ifstream f(exportDir + "/" + file.file, std::ios::binary);
            const std::vector<uint8_t> rel{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
            if (rel.empty()) fatal("cannot read " + exportDir + "/" + file.file);
            gRel.bytes = &rel;
            const char* name = base ? "BASE" : file.path.c_str();
            if (!fa95510::liftedMetadataLoad(reinterpret_cast<const void*>(gtaAddr(m.rva)), name, file.path.c_str(), 0, 0))
                fatal("metadata loader: " + file.path + " not loaded");
            base = false;
        }
    }
}

}  // namespace tse::audio
