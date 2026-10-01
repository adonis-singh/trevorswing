// The engine's AmbientHost before playback (tse/ambient_audio.h EngineAudio).
#include <cstdlib>
#include <cstring>

#include "tse/ambient_audio.h"
#include "tse/cache.h"

namespace tse::audio {

namespace {
template <class T>
void put(uint64_t a, T v) {
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof v);
}
template <class T>
T get(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}
}  // namespace

EngineAudio::EngineAudio(World& w) : world(w) { settings = block(uint64_t(kSounds) * 0x1b0); }

uint64_t EngineAudio::block(uint64_t size, uint64_t align) {
    void* p = std::aligned_alloc(align, (size + align - 1) & ~(align - 1));
    if (!p) fatal("audio: out of memory");
    std::memset(p, 0, size);
    blocks_[reinterpret_cast<uint64_t>(p)] = size;
    return reinterpret_cast<uint64_t>(p);
}

void EngineAudio::makeSound(uint32_t id, bool byRef, uint64_t ref, uint64_t init) {
    uint32_t index = 0;
    while (index < kSounds && settingUsed_[index]) index++;
    if (index == kSounds) return;
    settingUsed_[index] = true;
    const uint64_t s = block(0x100);
    put<uint64_t>(s + 0x28, ref);
    put<uint8_t>(s + 0x80, uint8_t(index));
    put<uint64_t>(ref, s);
    Sound snd{id, byRef, s, ref, {}};
    if (init) std::memcpy(snd.pos, reinterpret_cast<const void*>(init), sizeof snd.pos);
    sounds.push_back(snd);
    events.push_back({nowMs, 'c', id, byRef, {snd.pos[0], snd.pos[1], snd.pos[2]}});
}

void EngineAudio::end(size_t k) {
    const Sound s = sounds[k];
    const uint32_t index = get<uint8_t>(s.object + 0x80);
    std::memset(reinterpret_cast<void*>(settings + uint64_t(index) * 0x1b0), 0, 0x1b0);
    settingUsed_[index] = false;
    events.push_back({nowMs, 'e', s.id, s.byRef, {s.pos[0], s.pos[1], s.pos[2]}});
    std::free(reinterpret_cast<void*>(s.object));
    blocks_.erase(s.object);
    sounds.erase(sounds.begin() + k);
}

void EngineAudio::endFrame() {
    for (size_t k = sounds.size(); k-- > 0;)
        if (get<uint64_t>(sounds[k].ref) != sounds[k].object) end(k);
}

uint64_t EngineAudio::object(uint32_t hash, uint32_t type) { return metadataObject(0x3f3de80, hash, type); }
uint64_t EngineAudio::variable(uint32_t hash) { return gameVariable(hash); }
uint64_t EngineAudio::category(uint32_t hash) {
    uint64_t& c = categories_[hash];
    if (!c) c = block(16), put<uint32_t>(c, hash);
    return c;
}
void EngineAudio::createSound(uint32_t hash, uint64_t ref, uint64_t init) { makeSound(hash, false, ref, init); }
void EngineAudio::createSoundRef(uint32_t metadataRef, uint64_t ref, uint64_t init) {
    makeSound(metadataRef, true, ref, init);
}
bool EngineAudio::createSoundDeferred(uint32_t metadataRef, uint64_t init) {
    Event e{nowMs, 'd', metadataRef, true, {}};
    if (init) std::memcpy(e.pos, reinterpret_cast<const void*>(init), sizeof e.pos);
    events.push_back(e);
    return true;
}
void EngineAudio::prepare(uint64_t) {}
uint32_t EngineAudio::soundParameter(uint64_t, uint32_t hash) { return soundParameterOf(hash); }
bool EngineAudio::soundVariable(uint64_t, uint32_t, uint64_t) { return false; }
void EngineAudio::soundSetVariable(uint64_t, uint32_t, float) {}
uint32_t EngineAudio::soundPrepare(uint64_t, uint64_t) { return 1; }
bool EngineAudio::soundHasStream(uint32_t) { return false; }
uint64_t EngineAudio::streamSlotAllocate(uint64_t) { return 0; }

uint32_t EngineAudio::slotsFree() {
    uint32_t n = 0;
    for (bool used : slotUsed_) n += !used;
    return n;
}
int32_t EngineAudio::slotAllocate(float) {
    for (uint32_t k = 0; k < kWaveSlots; k++)
        if (!slotUsed_[k]) return slotUsed_[k] = true, int32_t(k);
    return -1;
}
uint64_t EngineAudio::slot(int32_t index) {
    uint64_t& s = waveSlots_[index];
    if (!s) s = block(0x80);
    return s;
}
void EngineAudio::slotReference(int32_t) {}
void EngineAudio::slotRelease(int32_t index) { slotUsed_[index] = false; }
void EngineAudio::slotLoad(uint64_t, uint32_t, uint32_t) {}
uint32_t EngineAudio::slotLoadState(uint64_t, uint32_t, uint32_t) { return 1; }
uint64_t EngineAudio::waveSlotByName(uint32_t hash) {
    uint64_t& s = namedSlots_[hash];
    if (!s) s = block(0x100);
    return s;
}

bool EngineAudio::bankLoaded(uint64_t) { return true; }
void EngineAudio::bankRelease(uint64_t) {}
uint32_t EngineAudio::bankLoadsBusy() { return 0; }
// a dynamic bank reference: +0x20 the wave slot (into the CreateSound init params +0x58), +0x30 the bank
uint64_t EngineAudio::bankLoad(uint32_t bank, uint32_t) {
    const uint64_t r = block(0x40);
    put<uint64_t>(r + 0x20, block(0x80));
    put<uint32_t>(r + 0x30, bank);
    return r;
}
bool EngineAudio::bankRequest(uint32_t) { return true; }
bool EngineAudio::bankRequestLoaded(uint32_t) { return true; }
void EngineAudio::bankRequestRelease(uint32_t) {}

uint64_t EngineAudio::environmentGroup() { return block(0x140); }
void EngineAudio::environmentGroupInterior(uint64_t, uint64_t, int32_t) {}
void EngineAudio::environmentGroupUpdate(uint64_t, uint64_t, uint64_t) {}

uint64_t EngineAudio::sceneObject(uint32_t hash) { return metadataObject(0x3fa0028, hash, 2); }
bool EngineAudio::sceneStart(uint64_t, uint64_t out) {
    put<uint64_t>(out, block(0x40));
    return true;
}
void EngineAudio::sceneStop(uint64_t scene) { free(scene); }
void EngineAudio::sceneSetVariable(uint64_t, uint32_t, float) {}

void EngineAudio::zoneListAdd(uint64_t, uint64_t) {}
void EngineAudio::zoneListRemove(uint64_t) {}
float EngineAudio::groundHeight(float x, float y) { return world.groundHeight(x, y); }
uint32_t EngineAudio::waterHeight(uint64_t position, uint64_t height) {
    float h = 0;
    const uint32_t kind = world.water(get<float>(position), get<float>(position + 4), get<float>(position + 8), h);
    if (kind) put<float>(height, h);
    return kind;
}

uint32_t EngineAudio::speechVariations(uint32_t, uint32_t) { return 0; }
bool EngineAudio::speechRequest(uint64_t, uint32_t) { return false; }
void EngineAudio::speechStop(uint64_t) {}

uint64_t EngineAudio::alloc(uint64_t size, uint64_t align) { return block(size, align < 16 ? 16 : align); }
// a sound whose reference was in the block is dropped with it
void EngineAudio::free(uint64_t p) {
    auto it = blocks_.find(p);
    if (it == blocks_.end()) fatal("audio: free of a block it did not allocate");
    const uint64_t end = p + it->second;
    for (size_t k = sounds.size(); k-- > 0;)
        if (sounds[k].ref >= p && sounds[k].ref < end) EngineAudio::end(k);
    blocks_.erase(it);
    std::free(reinterpret_cast<void*>(p));
}
uint64_t EngineAudio::poolNew(uint64_t size) { return block(size); }
void EngineAudio::poolDelete(uint64_t p) { free(p); }

}  // namespace tse::audio
