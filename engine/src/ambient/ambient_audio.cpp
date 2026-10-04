// GTA's ambient audio zone code translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/ambient/lift.sh). The statements in the translations call the functions below, which forward to
// the AmbientHost; the game's globals are those of the mapped GTA image (G(rva) = gtaAddr(rva)).
#include "tse/ambient_audio.h"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "tse/cache.h"
#include "tse/gta_image.h"
#include "tse/simd.h"
#include "tse/wind.h"

#ifdef TSE_LIFT_REPLAY
namespace tse::wind { extern uint64_t liftImageBase; }
#endif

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

// Canonical2a9ab0 lives in the wind tree; callers keep the native entry RSP/full CPU.
extern "C" void lift_2a9ab0(LiftCpu& cpu) {
#ifdef TSE_LIFT_REPLAY
    struct Scope {
        uint64_t prior;
        ~Scope() { wind::liftImageBase = prior; }
    } scope{wind::liftImageBase};
    wind::liftImageBase = liftImageBase;
#endif
    wind::queryBufferedFlag({cpu.x, cpu.g});
}

uint64_t hostObject(uint64_t manager, uint64_t hash, uint64_t type) {
    if (manager == G(0x3fa0028)) {
        if (type != 2) fatal("ambient audio: mixer object type " + std::to_string(type));
        return gAmbientHost->sceneObject(uint32_t(hash));
    }
    if (manager != G(0x3f3de80)) fatal("ambient audio: object lookup in another metadata manager");
    return gAmbientHost->object(uint32_t(hash), uint8_t(type));
}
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
thread_local bool fullMathApi=false;
thread_local AmbientMathServices* mathServices=nullptr;
void hostAmbientMath(LiftCpu& cpu,uint32_t returnRva,uint32_t importRva) {
    if(!fullMathApi) {
        wr<uint64_t>(cpu.g[4]-8,G(returnRva));
        cpu.x[0]=simd::set_ss(importRva==0x51226d4?crtPowf(lane0(cpu.x[0]),lane0(cpu.x[1])):crtSinf(lane0(cpu.x[0])));
        return;
    }
    if(!mathServices)throw std::logic_error("ambient curve: fullCPU imported math service is not bound");
    cpu.g[4]-=8;const auto entryRsp=cpu.g[4];wr<uint64_t>(entryRsp,G(returnRva));
    mathServices->call({cpu.x,cpu.g},importRva);
    if(cpu.g[4]!=entryRsp)throw std::logic_error("ambient curve: imported math service changed entry RSP");
    cpu.g[4]+=8;
}
thread_local AmbientListServices* listServices = nullptr;
}
template<class Cpu>
void hostListFree(Cpu& cpu,uint64_t entryRsp) {
    const auto callerRsp=cpu.g[4];
    cpu.g[4]=entryRsp;
    if(listServices) {
        listServices->free({cpu.x,cpu.g});
        if(cpu.g[4]!=entryRsp) fatal("ambient list: free service changed its entry stack");
    } else {
        // Preserve the legacy audio host boundary; the public fullCPU entry always binds services.
        hostFree(cpu.g[1]);
    }
    cpu.g[4]=callerRsp;
}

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
#include "lifted/a97770.inc"
#include "lifted/a9a080.inc"
#include "lifted/a9a0c0.inc"
#include "lifted/1fac280.inc"
#include "lifted/a31d00.inc"
#include "lifted/958ee0.inc"
#include "lifted/a31ea0.inc"
template <class T>
void store(uint64_t rva, T v) {
    std::memcpy(reinterpret_cast<void*>(gtaAddr(rva)), &v, sizeof v);
}
template <class Cpu>
void runFullCpu(AmbientRegisters registers,void (*routine)(Cpu&)) {
    Cpu cpu;
    std::memcpy(cpu.x,registers.x,sizeof cpu.x);
    std::memcpy(cpu.g,registers.g,sizeof cpu.g);
    routine(cpu);
    std::memcpy(registers.x,cpu.x,sizeof cpu.x);
    std::memcpy(registers.g,cpu.g,sizeof cpu.g);
}
}  // namespace

void clearLinkedList(AmbientRegisters registers,AmbientListServices& services) {
    struct Scope {
        AmbientListServices* prior;
        ~Scope() {listServices=prior;}
    } scope{listServices};
    listServices=&services;
    runFullCpu(registers,f1df1e30::fccca30);
}

void interpolateCurve(AmbientRegisters registers,AmbientMathServices* math) {
    struct Scope {
        bool priorFull;AmbientMathServices* prior;
        ~Scope(){fullMathApi=priorFull;mathServices=prior;}
    } scope{fullMathApi,mathServices};
    fullMathApi=true;mathServices=math;
    runFullCpu(registers,f1df37d0::fa859e0);
}
void updateLinearRamp(AmbientRegisters registers) {
    runFullCpu(registers,fa31ea0::fa9ccc0);
}
void retainSound(AmbientRegisters registers) {
    runFullCpu(registers,f1df37d0::fa91950);
}

uint64_t metadataObject(uint32_t managerRva, uint32_t hash, uint32_t type) {
    return fa97770::liftedObject(reinterpret_cast<const void*>(gtaAddr(managerRva)), hash, type);
}
uint64_t gameVariable(uint32_t hash) {
    return fa9a080::liftedVariable(reinterpret_cast<const void*>(gtaAddr(0x3fa00a0)), hash);
}
void setGameVariable(uint32_t hash, float value) {
    fa9a0c0::liftedSetVariable(reinterpret_cast<const void*>(gtaAddr(0x3fa00a0)), hash, value);
}
uint32_t soundParameterOf(uint32_t hash) { return f1fac280::liftedSoundParameter(nullptr, hash); }

namespace {
// the game variables the audio engine's game update 0x9611b0 sets, in the order it first sets them (the order of
// the table 0x3fa00a0): player x, y, z (0x961e3d), player speed (0x961ebf), listener x, y, z (0x961f5d)
constexpr uint32_t kVariables[] = {0xa39016e6, 0x91297215, 0x7ee44d8b, 0x8ce50515, 0xe67cf42f, 0xa3c06eb7, 0x85e73305};
template <class T>
T image(uint64_t rva) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(gtaAddr(rva)), sizeof v);
    return v;
}
}  // namespace

AmbientAudio::AmbientAudio(const std::string& exportDir, EngineAudio::World& world) : host(world) {
    if (!image<uint64_t>(0x3d73c30)) fatal("ambient audio: the polygon shore lines query the wind field, windInit first");
    if (!image<uint64_t>(0x434a958)) fatal("ambient audio: no player at [0x434a958]");
    gAmbientHost = &host;
    loadMetadata(exportDir);
    entityStartState(host.settings, image<uint32_t>(0x2e97268));
    for (uint32_t h : kVariables) setGameVariable(h, 0);
    weatherAudioSetup();
    entitySetup(gtaAddr(0x49deea0));
}

// 0x9611b0: the player's position and speed (the distance from the previous position 0x3f585a0 over the time step
// 0x2e97274), the listener's position
void AmbientAudio::setVariables(const AudioFrame& f) {
    uint64_t ped;
    std::memcpy(&ped, reinterpret_cast<const void*>(image<uint64_t>(0x434a958) + 8), 8);
    const float* p = reinterpret_cast<const float*>(ped + 0x90);
    setGameVariable(0xa39016e6, p[0]), setGameVariable(0x91297215, p[1]), setGameVariable(0x7ee44d8b, p[2]);
    const float dx = image<float>(0x3f585a0) - p[0], dy = image<float>(0x3f585a4) - p[1];
    const float dz = image<float>(0x3f585a8) - p[2];
    setGameVariable(0x8ce50515, std::sqrt(dz * dz + (dx * dx + dy * dy)) / image<float>(0x2e97274));
    store(0x3f585a0, p[0]), store(0x3f585a4, p[1]), store(0x3f585a8, p[2]);
    setGameVariable(0xe67cf42f, f.position[0]), setGameVariable(0xa3c06eb7, f.position[1]);
    setGameVariable(0x85e73305, f.position[2]);
}

// the viewport's two listener matrices (rows +0/+0x10/+0x20, position +0x30) at 0x3fa0750 and 0x3fa0790; the audio
// engine's clock 0x3fa02a0 (its writer is not located; 70736 in the dump, the game timer 69386, the real one 75250)
// as the game timer 0x2e97268
void AmbientAudio::update(const AudioFrame& f) {
    const uint32_t timeMs = image<uint32_t>(0x2e97268);
    for (uint64_t m : {0x3fa0750u, 0x3fa0790u})
        for (const float* row : {f.right, f.forward, f.up, f.position}) {
            store(m, row[0]), store(m + 4, row[1]), store(m + 8, row[2]);
            m += 0x10;
        }
    store(0x3fa02a0, timeMs);
    setVariables(f);
    host.nowMs = timeMs;
    weatherAudioUpdate(timeMs);
    entityUpdate(gtaAddr(0x49deea0), timeMs);
    host.endFrame();
}

void entityStartState(uint64_t settings, uint32_t seedMs) {
    const uint64_t pedAudio = gAmbientHost->alloc(0x400, 16);
    std::memset(reinterpret_cast<void*>(pedAudio), 0, 0x400);
    store<uint16_t>(0x42e6c88, 1);
    store<int32_t>(0x28ef940, 0);
    const uint64_t pool = gAmbientHost->alloc(0x83d0, 16);
    std::memset(reinterpret_cast<void*>(pool), 0, 0x83d0);
    std::memcpy(reinterpret_cast<void*>(pool + 0x83c0), &settings, 8);
    store<uint64_t>(0x4f1c920, pool);
    store<uint32_t>(0x4f1c8fc, 0x1b0);
    store<uint64_t>(0x289dc90, 0);
    store<uint64_t>(0x3fa3278, 0);
    std::memset(reinterpret_cast<void*>(gtaAddr(0x444af80)), 0, 0x80);
    std::memset(reinterpret_cast<void*>(gtaAddr(0x43528c0)), 0, 0x60);
    std::memset(reinterpret_cast<void*>(gtaAddr(0x49e6190)), 0, 30 * 8);
    std::memset(reinterpret_cast<void*>(gtaAddr(0x49e6280)), 0, 10 * 0x18);
    store<uint64_t>(0x3f85340, pedAudio);
    store<uint32_t>(0x3fa337c, seedMs ? seedMs : 1);
    store<uint32_t>(0x3fa3380, std::rotl(seedMs, 16) ^ seedMs);
    store<uint8_t>(0x3fa3384, 0);
    store<uint8_t>(0x49e6188, 1);
}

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
void weatherAudioSetup() {
    liftHostTeb();
    const void* weather = reinterpret_cast<const void*>(gtaAddr(0x3f58fe0));
    fa31d00::liftedWeatherAudioConstruct(weather);
    f958ee0::liftedWeatherAudioInit(weather);
}
void weatherAudioUpdate(uint32_t timeMs) {
    liftHostTeb();
    fa31ea0::liftedWeatherAudioUpdate(reinterpret_cast<const void*>(gtaAddr(0x3f58fe0)), timeMs);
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
