// MSM2's own game files, read at run time from the player's install: the toc, the DSAR archives (LZ4 blocks), DAT1
// containers, textures and materials. Formats as in Tkachov's ALERT (dat1lib); see docs/re/webline-render.md.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <variant>
#include "msm2/archive_lookup.h"

namespace msm2::assets {

// Asset id of a path: CRC-64 (poly 0xC96C5795D7870F42) of the lower-cased, '/'-separated path, >> 2 | 1 << 63.
uint64_t AssetId(std::string_view path);
// A DSAR archive block (Nixxes' IO layer parses the header in 3229150): type 3 LZ4, type 2 GDeflate; throws on any
// other type or a size mismatch.
void DecodeDsarBlock(uint8_t type,const uint8_t* stored,size_t storedBytes,uint8_t* out,size_t outBytes);

// The install's toc and archives. Extract returns the toc header followed by the asset body, as stored, from the
// nth span holding the asset (a texture's HD mips are its entry in the second).
class Archives {
 public:
  explicit Archives(const std::string& gameDir);
  Archives(const std::string& gameDir,uint64_t retainedBlockBytes);
  ~Archives();
  std::vector<uint8_t> Extract(std::string_view path, uint32_t nth = 0) const;
  std::vector<uint8_t> Extract(uint64_t id, uint32_t nth = 0) const;  // assets named by id only (streamed .wem)
  bool CanLoad(uint64_t id,int32_t flags,const ArchiveLanguageState&,ArchiveLookupServices&) const;
  bool Has(uint64_t id) const { return Locate(id, 0) != nullptr; }  // the install holds the asset (a streamed .wem is named by id only)
  struct Stats {
    uint64_t budgetBytes,retainedBytes,peakRetainedBytes,largestBlockBytes;
    uint64_t blocksDecoded,cacheHits,evictedBlocks,decodedBytes;
  };
  Stats stats() const; // decoded payload capacity only; excludes extracted copies and transient reads
  const std::string& dir() const { return dir_; }  // the install directory the archives were opened from

 private:
  struct Archive;
  struct BlockCache;
  struct Entry {
    uint32_t size, archive, offset;
    int32_t header;
  };
  const Entry* Locate(uint64_t id, uint32_t nth) const;  // null when absent
  std::vector<uint8_t> Read(const Entry& e) const;
  std::string dir_;
  std::vector<uint8_t> toc_;
  std::span<const uint64_t> ids_;
  std::span<const Entry> entries_;
  std::span<const std::array<uint32_t, 2>> spans_;
  const uint8_t* headers_ = nullptr;
  std::vector<std::string> archiveNames_;
  std::unique_ptr<BlockCache> blockCache_;
  mutable std::vector<std::unique_ptr<Archive>> archives_;
};

// The install's dag and dagstr (12-byte header, then a DAT1 each): asset paths (dagstr 0xD101A6CC, string offsets),
// per asset the start of its dependency list (0xF958372E, -1 for none) in 0xBC91D1CC (asset indices, -1 ends a list).
class Dag {
 public:
  explicit Dag(const std::string& gameDir);
  // The paths the asset depends on, as stored; fails on a path not in the dag.
  std::vector<std::string> Dependencies(std::string_view path) const;
  // The paths, as stored, whose normalized form starts with the normalized prefix, in normalized order.
  std::vector<std::string> WithPrefix(std::string_view prefix) const;
  // The stored path under the prefix whose asset id (AssetId of the path) is `id`, empty if none.
  std::string PathOfId(uint64_t id, std::string_view prefix) const;

 private:
  std::vector<uint8_t> dag_, str_;
  std::vector<std::string> names_;
  std::vector<std::pair<std::string, uint32_t>> byName_;  // normalized path, index; sorted
  std::span<const int32_t> depIndex_, deps_;
};

//3099fa0: sorted serialized {tag,offset,bytes} header; input is the actual DAT1 base.
const uint8_t* FindSectionHeader(const void* dat1,uint32_t tag);
// A DAT1 container inside an asset (located by its magic).
struct Dat1 {
  explicit Dat1(std::span<const uint8_t> asset);
  std::span<const uint8_t> Section(uint32_t tag) const;  // fails on a missing section
  std::span<const uint8_t> Find(uint32_t tag) const;     // empty for a missing section
  bool Has(uint32_t tag) const;
  const char* String(uint32_t offset) const { return reinterpret_cast<const char*>(base + offset); }
  const uint8_t* base;
  uint32_t size;
  std::span<const uint8_t> asset;
};

// A .texture asset, all mips: header section 0x4EDE3593 {u32 SD bytes, u32 HD bytes, u16 width, height, SD width,
// SD height, array size, u16, u32, u8 DXGI format, u8 flags, u8 SD mips, u8 HD mips}; the SD mips follow the DAT1, the
// HD mips (the larger ones) are the asset's second toc entry.
struct Texture {
  uint32_t width, height, layers, mips, dxgiFormat;
  // Tightly packed blocks, layer 0's mips (mip 0 first), then layer 1's, ... (D3D subresource order).
  std::vector<uint8_t> data;
  std::optional<std::array<uint8_t, 32>> header = std::nullopt; // authored4EDE3593; absent for generated/native default textures
};
Texture LoadTexture(const Archives& a, std::string_view path);

// A .material over its .materialgraph (a variation material is its own graph): the material constant buffer (graph defaults 0xA59F667B at the offsets of
// 0x45C4F4C0, overridden by the material's 0xF5260180 values with the same name hash; names the graph lacks are
// dropped) and the texture of each graph slot (0x1CAFE804, overridden by slot name hash).
struct Material {
  std::string graph;
  std::vector<float> constants;
  struct Slot {
    uint32_t nameHash;
    uint32_t unit;  // the programs' textureUnit<n>
    std::string texture;
  };
  std::vector<Slot> slots;
  // Material 0xe1275683; graph 0xbc93fb5e's 0x120-byte passes and 0x1a915d8d's default +0xf4 field.
  std::array<uint8_t, 80> sceneHeader{};
  struct GraphPass { uint64_t flags; float value110, value114, value118; uint8_t type; };
  std::vector<GraphPass> graphPasses;
  uint64_t graphFlags = 0;
  int16_t graphValueF4 = 0;
  // 0x77d77983 = 64-byte packed BRDF + 64-byte override mask; graph defaults are 0xbb85a495's first 64 bytes.
  std::vector<uint32_t> brdfOverride;
  std::array<uint32_t, 16> graphBrdfDefaults{};
  // 2ae6375..64cd: scene header+8 bit28 selects D9B12454's nine raw words and four DAT1 strings.
  // An absent authored path leaves the native default texture service responsible for its handle.
  struct Fur {
    std::array<uint32_t, 9> words{};
    std::array<std::optional<std::string>, 4> textures;
  };
  std::optional<Fur> fur;
};
Material LoadMaterial(const Archives& a, std::string_view path);

// A .model's LOD 0 meshes. Vertices are 16 bytes in the spline tube's format (webmesh_tube.h) with position =
// i16 * positionScale; idx is a triangle list. A skinned mesh (flags bit 0) has skin = its cluster words (one per 32
// vertices), then the per-vertex joint/weight bytes, as engine/shaders/msm2_skin.comp reads them.
struct ModelMesh {
  float positionScale;
  uint32_t material;
  uint32_t flags;
  std::vector<uint8_t> verts;
  std::vector<uint16_t> idx;
  std::vector<uint32_t> skin;
  uint32_t skinClusters;
  std::vector<uint32_t> uv[2];  // streams at +0x44/+0x48 (0 means absent); +0x44 interleaves UV1/UV2 with flags bit 3
  std::array<uint32_t, 32> record{};  // original 128-byte mesh record, consumed by the GPU subset uploader
};
// Model skeleton sections 0x15DF9D3B, 0xDCC88A19 and 0x2C2CA205 (assets/msm2lib/model.py).
struct ModelJoint {
  int16_t parent;
  uint16_t descendants, flags;
  uint32_t hash;
  std::string name;
  std::array<float, 12> local;  // vec4 scale, quaternion xyzw, vec4 translation, parent-relative
  std::array<float, 16> inverseBind;  // row-vector matrix, translation in the last row
};
struct Model {
  std::vector<std::string> materials;
  std::vector<ModelMesh> meshes;
  std::vector<std::string> materialNames;  // mapping names, parallel to materials (SuitLook overrides use these)
  std::vector<ModelJoint> joints;  // empty for a rigid model without skeleton sections
  // SceneObjectGpu fallbacks: native Model +80/+a4, placed by2afbfc0 from header283d0383 +14/+12.
  std::array<int16_t,2> sceneFields{};
  // Native2afbfc0 copies header +20/+30 to Model +e0/+f0 before stream placement.
  std::array<float,4> boundsSphere{};
  std::array<float,3> boundsHalf{};
  // Header +0/+1c -> native Model +40/+56 (2afbfc0); later runtime flags are separate.
  uint64_t headerFlags = 0;
  uint8_t sceneKind = 0;
};
Model LoadModel(const Archives& a, std::string_view path);
// Actor's primary model: DAT1 section 0x32FAC8E0 is its path string offset. Other dependencies are effects/props.
std::string ActorModel(const Archives& a, std::string_view actor);
// Ordered AnimControllerComponent.AnimSets in the actor's serialized component properties.
std::vector<std::string> ActorAnimsets(const Archives& a, std::string_view actor);

// A .config's content (section 0xE501186F) as a tree; scalars as double, strings and asset paths as text. at() fails
// fast on a missing field, find() returns null.
struct ConfigNode {
  enum class Kind : uint8_t { Number, String, Object, Array, Null } kind = Kind::Null;
  double number = 0;
  std::string text;
  std::vector<ConfigNode> items;   // object fields or array elements
  std::vector<std::string> names;  // object: the field names, parallel to items
  uint8_t type = 0x13;  // serialized scalar type; arrays retain their element type
  uint64_t bits = 0;    // exact scalar storage, including u64 asset/instance ids
  uint32_t nameHash = 0, stringHash = 0;  // stored field/name CRCs, without rehashing text
  const ConfigNode* find(std::string_view name) const;
  const ConfigNode& at(std::string_view name) const;
  float f32() const { return float(number); }
};

// Audio animation events: reflected SoundEvent3609711f/FootstepEventf786c9b6/
// DialogEventb3badb74. Optional fields distinguish authored values from constructor defaults.
using EventEnum = std::variant<uint32_t, std::string>;
struct SoundEventFields {
  std::optional<EventEnum> action;
  std::optional<std::string> name, initiator, triggerLocator;
  std::optional<uint32_t> id;
  std::optional<bool> useNpcVersion;
};
struct FootstepEventFields {
  std::optional<std::string> locator, label;
  std::optional<float> checkDistance;
  std::optional<std::array<float, 3>> collisionDirection;
  std::optional<EventEnum> material, foot, strength, speed;
  std::optional<uint64_t> materialAsset, queryHandle;
  std::optional<uint32_t> footIndex, autoGenFrame;
  std::optional<bool> doCollision, inWater, foundCollision;
};
struct DialogEventFields {
  SoundEventFields sound;
  std::optional<uint32_t> uniqueId, lineIndex, localizationTag, localHeroNameHash, queuedFrameNum;
  std::optional<float> seekOffset, startTime;
  std::optional<bool> displaySubtitle, tickSubtitlesOnPause, ignoreAnimPerformance, playOnlyOnAuthority;
  std::optional<EventEnum> provenance;
};
// The time scale events (docs/re/finisher-feel.md section 16): TimeScaleStartEvent (hero clips) and AnimCameraTimeScaleStartEvent (camera clips) carry
// Data {Type: "TimeScaleRampedPrius" | "TimeScaleBasePrius", Obj: the prius' authored fields} and IsEnabled; TimeScaleCancelEvent carries a Channel.
// Each field is present only where the clip authors it (the class default applies otherwise, see HostTimeScaleDefaults in the host).
constexpr uint32_t kTimeScaleStartEvent = 0x659a8191, kAnimCameraTimeScaleStartEvent = 0xdc029525, kTimeScaleCancelEvent = 0x298310ec;
struct TimeScaleEventFields {
  bool cancel = false;  // a TimeScaleCancelEvent: only channel is set
  std::optional<std::string> priusType;
  std::optional<bool> isEnabled;
  std::optional<float> timeScale, duration, blendInDuration, blendInExponent, blendOutDuration, blendOutExponent;
  std::optional<EventEnum> channel, durationUnits;
};
struct AnimEvent {
  uint32_t hash, type, group, index;  // original table order, not an event-name inference
  uint16_t kind, time;
  ConfigNode payload;  // Null when the event has no serialized payload
  std::optional<SoundEventFields> Sound() const;
  std::optional<FootstepEventFields> Footstep() const;
  std::optional<DialogEventFields> Dialog() const;
  std::optional<TimeScaleEventFields> TimeScale() const;  // empty for other types and for an event with no payload body
};
// Native clip sections DBF17DE9/6962F7DE. Keeps table order and parses the audio and time scale payloads only. Event time in seconds is time / 65535 * ClipDuration.
std::vector<AnimEvent> ClipEvents(const Dat1& clip);
// The clip's duration in seconds (the built header section 9DF23F77 +16, as AnimClip::duration), without decoding the clip.
float ClipDuration(const Dat1& clip);
struct Config {
  std::string type;
  ConfigNode content;
};
// Actor component properties (135832C8 records,6D4301EF objects), by serialized component name.
ConfigNode ActorComponent(const Archives& a, std::string_view actor, std::string_view component);
Config LoadConfig(const Archives& a, std::string_view path);
// Conduit's authored root (CEB30E68); owned tree, with exact scalar/instance-id storage.
ConfigNode LoadConduit(const Archives& a, std::string_view path);
// 307b620 with seededb88320: case-sensitive name CRC, no final xor; empty names hash to0.
uint32_t NameHash(std::string_view name);

}  // namespace msm2::assets
