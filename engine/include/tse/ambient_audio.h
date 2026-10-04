// GTA's ambient audio zones and rules (docs/re-gta/audio.md), translated from GTA5_Enhanced by engine/tools/lift.py
// (engine/src/ambient/lifted/*.inc, regenerate with engine/tools/ambient/lift.sh). The translations run on
// GTA-layout memory: zones (0x1a0), the dat151 zone and rule objects in place (rules carry their last play time),
// sounds with their requested settings, and the game's globals in the mapped GTA image (tse/gta_image.h). The audio
// engine and world behind the cut calls are an AmbientHost.
#pragma once

#include <cstdint>
#include "tse/simd.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace tse::audio {

struct AmbientHost {
    virtual ~AmbientHost() = default;
    // 0xa97770: the dat151 object with this name hash and type byte, or 0
    virtual uint64_t object(uint32_t hash, uint32_t type) = 0;
    // 0xa9a080: the game variable (float*) with this name hash, or 0
    virtual uint64_t variable(uint32_t hash) = 0;
    // 0xa821c0: the category object with this name hash
    virtual uint64_t category(uint32_t hash) = 0;
    // 0x20e8370 on the ambient entity: create the sound and store it in *ref (0 when it cannot); the sound object
    // keeps ref at +0x28 and its requested settings at bucket +0x62 / index +0x80 of the settings table [0x4f1c920]
    virtual void createSound(uint32_t hash, uint64_t ref, uint64_t initParams) = 0;
    // 0x1fab840: prepare (load) the sound's waves
    virtual void prepare(uint64_t sound) = 0;
    // 0x1fac280: which built-in parameter a condition hash names for a sound (1 distance, 2-4 x/y/z, else 0)
    virtual uint32_t soundParameter(uint64_t sound, uint32_t hash) = 0;
    // 0x1faa530: a sound variable's value into *out; false if the sound has none
    virtual bool soundVariable(uint64_t sound, uint32_t hash, uint64_t out) = 0;
    // dynamic wave slots 0x3f5fbf0: free count 0x9958a0, allocate 0x975b20 (index or -1), get 0x975f00,
    // reference 0x975ec0, release 0x975f20
    virtual uint32_t slotsFree() = 0;
    virtual int32_t slotAllocate(float priority) = 0;
    virtual uint64_t slot(int32_t index) = 0;
    virtual void slotReference(int32_t index) = 0;
    virtual void slotRelease(int32_t index) = 0;
    // a rule's dynamic bank 0x98ff00 (loaded?) and its release 0x98eba0
    virtual bool bankLoaded(uint64_t bank) = 0;
    virtual void bankRelease(uint64_t bankRef) = 0;
    // environment groups (occlusion): new 0x1da2f30, init 0xa917e0 / 0x93f540, interior 0x1dd1bc0
    virtual uint64_t environmentGroup() = 0;
    virtual void environmentGroupInterior(uint64_t group, uint64_t interior, int32_t room) = 0;
    // audio scenes: the dat15 scene object with this name hash (0xa97770 on 0x3fa0028, type 2) or 0; start 0x1dcca20
    // (store the scene in *out, false when it cannot), stop 0x1dc6140
    virtual uint64_t sceneObject(uint32_t hash) = 0;
    virtual bool sceneStart(uint64_t object, uint64_t out) = 0;
    virtual void sceneStop(uint64_t scene) = 0;
    // the zone list 0x3f72040 with positioned zones: add 0xa20c10, remove 0xa20cb0
    virtual void zoneListAdd(uint64_t position, uint64_t zone) = 0;
    virtual void zoneListRemove(uint64_t zone) = 0;
    // world height map at (x, y) 0xc86240 (tse::Heightmap)
    virtual float groundHeight(float x, float y) = 0;
    // water height at the position into *height 0xb0c0c0: 0 no water, 1 ocean, 2 river
    virtual uint32_t waterHeight(uint64_t position, uint64_t height) = 0;
    // sound vf 1: set a sound variable
    virtual void soundSetVariable(uint64_t sound, uint32_t hash, float value) = 0;
    // 0x20e8210 on the ambient entity: create the sound from its metadata reference into *ref (as createSound)
    virtual void createSoundRef(uint32_t metadataRef, uint64_t ref, uint64_t initParams) = 0;
    // 0x20e84f0: queue a one-shot sound (metadata reference, init params or 0) for the audio thread; false when full
    virtual bool createSoundDeferred(uint32_t metadataRef, uint64_t initParams) = 0;
    // 0x1fabea0: prepare the sound into a wave slot; 1 when prepared
    virtual uint32_t soundPrepare(uint64_t sound, uint64_t slot) = 0;
    // 0xa99780 on the dat54 sounds 0x3fa03f8: the sound tree under the metadata reference has a streaming sound
    virtual bool soundHasStream(uint32_t metadataRef) = 0;
    // stream slots 0x3f7d400: allocate 0x980390 with {stop callback, has-stopped callback, user data, priority +0x14},
    // the slot (+0x30 wave slot, +0x38 state 1 = free for use) or 0
    virtual uint64_t streamSlotAllocate(uint64_t params) = 0;
    // wave slot loads 0xa583d0 (start) / 0xa58340 (0 loading, 1 loaded, else failed) of (bank, wave)
    virtual void slotLoad(uint64_t slot, uint32_t bank, uint32_t wave) = 0;
    virtual uint32_t slotLoadState(uint64_t slot, uint32_t bank, uint32_t wave) = 0;
    // 0x1e250a0: an environment group's occlusion update ([0x3f58538], the entity the sound follows)
    virtual void environmentGroupUpdate(uint64_t group, uint64_t frame, uint64_t entity) = 0;
    // 0x1dc7380: set an audio scene variable
    virtual void sceneSetVariable(uint64_t scene, uint32_t hash, float value) = 0;
    // bank requests 0x3f612e0: request 0x9ca790 (true when granted), loaded 0x9c9c10, release 0x9caf00
    virtual bool bankRequest(uint32_t bank) = 0;
    virtual bool bankRequestLoaded(uint32_t bank) = 0;
    virtual void bankRequestRelease(uint32_t bank) = 0;
    // dynamic bank loads 0x449e6150 for zone rules: busy 0xa271f0 (no new load while nonzero), load 0xa27260 of
    // (bank, slot type) -> the reference that bankLoaded / bankRelease take, or 0
    virtual uint32_t bankLoadsBusy() = 0;
    virtual uint64_t bankLoad(uint32_t bank, uint32_t slotType) = 0;
    // speech 0x3f59690: variations of (voice, context) 0x1fad1c0; request a line for the speech spec 0x9a3f50 (true
    // when started) and stop it 0x9a4050
    virtual uint32_t speechVariations(uint32_t voice, uint32_t context) = 0;
    virtual bool speechRequest(uint64_t spec, uint32_t context) = 0;
    virtual void speechStop(uint64_t spec) = 0;
    // game heap 0x18b0 (size, alignment) / 0x18d0
    virtual uint64_t alloc(uint64_t size, uint64_t align) = 0;
    virtual void free(uint64_t p) = 0;
    // the setup's pool (shore-line tree nodes): New 0x15a7c0 of an element of this size, Delete 0x15a930
    virtual uint64_t poolNew(uint64_t size) = 0;
    virtual void poolDelete(uint64_t p) = 0;
    // 0xa59da0: the audio engine's wave slot with this name hash (the static setup's bank map slots)
    virtual uint64_t waveSlotByName(uint32_t hash) = 0;
};

extern AmbientHost* gAmbientHost;

// Full native register view shared with the existing private/replay translation CPU.
struct AmbientRegisters {
    simd::f32x4 (&x)[16];
    uint64_t (&g)[16];
};
struct AmbientListServices {
    virtual ~AmbientListServices() = default;
    // 18d0 with the native CALL return slot at g[4]; may update all registers/memory.
    virtual void free(AmbientRegisters registers) = 0;
};
// ccca30 clears the retained singly linked nodes. Reuses the ambient Init closure body;
// the fullCPU entry requires actual free services and caller-owned stack/list storage.
void clearLinkedList(AmbientRegisters registers, AmbientListServices& services);

struct AmbientMathServices {
    virtual ~AmbientMathServices() = default;
    // Actual51226d4 powf/51226e4 sinf CALL entry, with its native return slot at g[4].
    // Retain every output and stack write; return before RET with entry RSP unchanged.
    virtual void call(AmbientRegisters registers,uint32_t importRva) = 0;
};
// a859e0 uses RCX curve, XMM1/2 endpoints, XMM3 position and caller stack+28/+30 bounds.
// Imported sin/pow branches require fullCPU math services; no scalar-only ABI substitute.
void interpolateCurve(AmbientRegisters registers,AmbientMathServices* math = nullptr);
// a9ccc0 uses RCX retained ramp, XMM1 target and R8d time; no imported services.
void updateLinearRamp(AmbientRegisters registers);
// a91950: LOCK INC DWORD[RCX+50], preserving all registers and native entry RSP.
void retainSound(AmbientRegisters registers);


// 0x1df8970 audAmbientZone update: zone (0x1a0), time ms, listener position, rain (rules with flag 0xc = 4 do not
// start), distance beyond which playing rules stop, minute of day
void zoneUpdate(uint64_t zone, uint32_t timeMs, uint64_t listener, bool rain, float maxDistance, uint32_t minute);
// 0x1df37d0 audAmbientAudioEntity update (the entity 0x49deea0, audio time ms [0x3fa02a0]): script and stream
// slots, walla, alarms, shore lines, the zone lists and their bank requests 0x1df8000, interior zones, scenes
void entityUpdate(uint64_t entity, uint32_t timeMs);
// the entity's static setup 0x1e09d50 (bank map, walla curve and banks) and Init 0x1df1e30 (curves, zones, shore
// lines, the rules' dynamic banks from the dat54 sound trees), on the metadata managers in the mapped image
void entitySetup(uint64_t entity);
// GTA's weather audio entity 0x3f58fe0: its constructor 0xa31d00 and Init (vf 0x38, 0x958ee0), and its update (vf
// 0x50, 0xa31ea0): the rain, wind and thunder sounds and the game variables 0x93c9a4a0 (rain where the player is not
// covered), 0x2930166a (rain smoothed), 0xb6749cc4 (CWeather +0x1b00) and 0xcd89bafa (wind)
void weatherAudioSetup();
void weatherAudioUpdate(uint32_t timeMs);

// GTA's audio metadata managers (0x78 bytes in the image's zero-filled .data) and the export's files for each
// (audiotool export: manifest.json, N.rel): the game's main file update.rpf x64/audio/config/<main>.dat<N>.rel as
// chunk 0 "BASE", then every other exported file of that dat version in export order
struct MetadataManager {
    uint32_t rva, version, nameHash;  // nameHash: atStringHash of the manager's name
    const char* main;
};
inline constexpr MetadataManager kMetadataManagers[] = {
    {0x3f3de80, 151, 0xa9dac789, "game"},     // GameObjects
    {0x3fa0028, 15, 0x427787c0, "dynamix"},   // DynamicMixer
    {0x3f9ffb0, 16, 0x53aaa037, "curves"},    // Curves
    {0x3fa0400, 54, 0x94fa081b, "sounds"},    // Sounds
};
struct MetadataFile {
    std::string file, path;  // N.rel in the export, the game path
};
std::vector<MetadataFile> metadataFiles(const std::string& exportDir, const MetadataManager& m);
// the manager as GTA's audio init leaves it before the first file (0xa81770 for the game objects, the same stores
// inline for the others): critical section +0x40 (InitializeCriticalSectionAndSpinCount 1000), +0x68 name hash,
// +0x6c dat version, +0x70 type 4, +0x74 buckets on, +0x75 keep the type 0x1a references (game objects only)
void metadataInit(const MetadataManager& m);
// every manager initialised and loaded with its files by the translated loader 0xa95510 (allocating through
// gAmbientHost)
void loadMetadata(const std::string& exportDir);
// the translated lookups the engine's host answers with: 0xa97770 (the object of the manager with this name hash and
// type byte, or 0) and 0xa9a080 (the game variable table 0x3fa00a0's float with this name hash, or 0)
uint64_t metadataObject(uint32_t managerRva, uint32_t hash, uint32_t type);
uint64_t gameVariable(uint32_t hash);
// 0xa9a0c0: set the game variable, adding it to the table when it is not there
void setGameVariable(uint32_t hash, float value);
// 0x1fac280: the built-in parameter a condition hash names (1 distance, 2-4 x/y/z, ..., 0 none)
uint32_t soundParameterOf(uint32_t hash);

// The globals the entity's setup and update read that other GTA systems set at runtime and that no engine system owns
// yet (checked against the dump in tse_ambient_entity_oracle): the level list 0x42e6c78 with one level (gta5,
// current 0x28ef940 = 0), the sound settings pool [0x4f1c920] (bucket 0 at +0x83c0: settings, stride 0x4f1c8fc =
// 0x1b0), no replay recorder [0x289dc90], no curve instance registry [0x3fa3278], no script entities (0x444af80),
// script audio requests (0x43528c0), global rule instances (0x49e6190) or scenes (0x49e6280), the player's audio
// entity [0x3f85340] (0x400 zero bytes), the audio RNG state 0x3fa337c, carry 0x3fa3380 and byte 0x3fa3384 as the
// audio engine init 0xa87c40 seeds them from timeGetTime() (seedMs) and the zones-enabled flag 0x49e6188. The pool
// and the audio entity come from gAmbientHost.
void entityStartState(uint64_t settings, uint32_t seedMs);

// The engine's audio engine side of the ambient entity, before playback: objects and variables from the translated
// lookups on the image's managers and variable table, categories, scenes and wave slots as engine blocks, every
// sound the entity creates kept with its metadata id and requested settings (bucket 0, kSounds of them) until the
// entity drops its reference (a sound does not end by itself before playback knows its length), banks and wave
// slots loaded at once, no streams, speech or occlusion. Heights from the engine's world.
struct EngineAudio final : AmbientHost {
    static constexpr uint32_t kSounds = 256, kWaveSlots = 64;
    struct World {
        virtual ~World() = default;
        virtual float groundHeight(float x, float y) = 0;
        // 0 no water, 1 ocean, 2 river, and the water height
        virtual uint32_t water(float x, float y, float z, float& height) = 0;
    };
    struct Sound {
        uint32_t id;           // name hash, or metadata reference
        bool byRef;            // id is a metadata reference
        uint64_t object, ref;  // the GTA-layout sound (0x100: +0x28 ref, +0x62 bucket, +0x80 settings index)
        float pos[3];          // CreateSound init params +0
    };
    // c created, d deferred one-shot, e dropped by the entity
    struct Event {
        uint32_t timeMs;
        char kind;
        uint32_t id;
        bool byRef;
        float pos[3];
    };
    explicit EngineAudio(World& world);
    // the sounds whose reference no longer points at them end (after each entity update)
    void endFrame();
    uint32_t nowMs = 0;
    uint64_t settings;  // kSounds requested settings, 0x1b0 each
    std::vector<Sound> sounds;
    std::vector<Event> events;
    World& world;

    uint64_t object(uint32_t hash, uint32_t type) override;
    uint64_t variable(uint32_t hash) override;
    uint64_t category(uint32_t hash) override;
    void createSound(uint32_t hash, uint64_t ref, uint64_t initParams) override;
    void prepare(uint64_t sound) override;
    uint32_t soundParameter(uint64_t sound, uint32_t hash) override;
    bool soundVariable(uint64_t sound, uint32_t hash, uint64_t out) override;
    uint32_t slotsFree() override;
    int32_t slotAllocate(float priority) override;
    uint64_t slot(int32_t index) override;
    void slotReference(int32_t index) override;
    void slotRelease(int32_t index) override;
    bool bankLoaded(uint64_t bank) override;
    void bankRelease(uint64_t bankRef) override;
    uint64_t environmentGroup() override;
    void environmentGroupInterior(uint64_t group, uint64_t interior, int32_t room) override;
    uint64_t sceneObject(uint32_t hash) override;
    bool sceneStart(uint64_t object, uint64_t out) override;
    void sceneStop(uint64_t scene) override;
    void zoneListAdd(uint64_t position, uint64_t zone) override;
    void zoneListRemove(uint64_t zone) override;
    float groundHeight(float x, float y) override;
    uint32_t waterHeight(uint64_t position, uint64_t height) override;
    void soundSetVariable(uint64_t sound, uint32_t hash, float value) override;
    void createSoundRef(uint32_t metadataRef, uint64_t ref, uint64_t initParams) override;
    bool createSoundDeferred(uint32_t metadataRef, uint64_t initParams) override;
    uint32_t soundPrepare(uint64_t sound, uint64_t slot) override;
    bool soundHasStream(uint32_t metadataRef) override;
    uint64_t streamSlotAllocate(uint64_t params) override;
    void slotLoad(uint64_t slot, uint32_t bank, uint32_t wave) override;
    uint32_t slotLoadState(uint64_t slot, uint32_t bank, uint32_t wave) override;
    void environmentGroupUpdate(uint64_t group, uint64_t frame, uint64_t entity) override;
    void sceneSetVariable(uint64_t scene, uint32_t hash, float value) override;
    bool bankRequest(uint32_t bank) override;
    bool bankRequestLoaded(uint32_t bank) override;
    void bankRequestRelease(uint32_t bank) override;
    uint32_t bankLoadsBusy() override;
    uint64_t bankLoad(uint32_t bank, uint32_t slotType) override;
    uint32_t speechVariations(uint32_t voice, uint32_t context) override;
    bool speechRequest(uint64_t spec, uint32_t context) override;
    void speechStop(uint64_t spec) override;
    uint64_t alloc(uint64_t size, uint64_t align) override;
    void free(uint64_t p) override;
    uint64_t poolNew(uint64_t size) override;
    void poolDelete(uint64_t p) override;
    uint64_t waveSlotByName(uint32_t hash) override;

private:
    void makeSound(uint32_t id, bool byRef, uint64_t ref, uint64_t initParams);
    void end(size_t k);
    uint64_t block(uint64_t size, uint64_t align = 16);
    std::unordered_map<uint32_t, uint64_t> categories_, namedSlots_;
    std::unordered_map<uint64_t, uint64_t> blocks_;  // live heap block -> size
    uint64_t waveSlots_[kWaveSlots] = {};
    bool slotUsed_[kWaveSlots] = {}, settingUsed_[kSounds] = {};
};

// The listener (the camera) in GTA coordinates.
struct AudioFrame {
    float right[3], forward[3], up[3], position[3];
};

// GTA's ambient and weather audio entities (0x49deea0, 0x3f58fe0) in the engine: the metadata loaded from the
// export, the start state, the game variables Init and the rules read, both entities' setup, then per frame the
// weather entity's update and the ambient entity's (their order in GTA is not located). The player is the image's
// ([0x434a958], tse::GtaPlayer) and the wind field must exist (tse::wind::windInit).
class AmbientAudio {
public:
    AmbientAudio(const std::string& exportDir, EngineAudio::World& world);
    // after the frame's clock, weather and wind
    void update(const AudioFrame& f);
    EngineAudio host;

private:
    void setVariables(const AudioFrame& f);
};

}  // namespace tse::audio
