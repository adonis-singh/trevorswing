// GTA's ambient audio zones and rules (docs/re-gta/audio.md), translated from GTA5_Enhanced by engine/tools/lift.py
// (engine/src/ambient/lifted/*.inc, regenerate with engine/tools/ambient/lift.sh). The translations run on
// GTA-layout memory: zones (0x1a0), the dat151 zone and rule objects in place (rules carry their last play time),
// sounds with their requested settings, and the game's globals in the mapped GTA image (tse/gta_image.h). The audio
// engine and world behind the cut calls are an AmbientHost.
#pragma once

#include <cstdint>
#include <string>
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
    // world height map maximum at (x, y) 0xc86240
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

// 0x1df8970 audAmbientZone update: zone (0x1a0), time ms, listener position, rain (rules with flag 0xc = 4 do not
// start), distance beyond which playing rules stop, minute of day
void zoneUpdate(uint64_t zone, uint32_t timeMs, uint64_t listener, bool rain, float maxDistance, uint32_t minute);
// 0x1df37d0 audAmbientAudioEntity update (the entity 0x49deea0, audio time ms [0x3fa02a0]): script and stream
// slots, walla, alarms, shore lines, the zone lists and their bank requests 0x1df8000, interior zones, scenes
void entityUpdate(uint64_t entity, uint32_t timeMs);
// the entity's static setup 0x1e09d50 (bank map, walla curve and banks) and Init 0x1df1e30 (curves, zones, shore
// lines, the rules' dynamic banks from the dat54 sound trees), on the metadata managers in the mapped image
void entitySetup(uint64_t entity);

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

}  // namespace tse::audio
