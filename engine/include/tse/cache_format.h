// Engine cache format, written by engine/importer (C#, CodeWalker.Core) and read by the runtime.
// Container: "TSECACHE" u32 version u32 sectionCount, sectionCount x SectionEntry, payloads aligned to 64.
// All fields little-endian; every struct below is a section element and must stay in sync with the importer.
// Strings are u32 byte offsets into the "strings" section (NUL-terminated UTF-8). See docs/engine/CACHE_FORMAT.md.
#pragma once
#include <cstdint>

namespace tse::fmt {

constexpr uint32_t kVersion = 1;
constexpr uint32_t kNone = 0xFFFFFFFFu;

struct SectionEntry {
    char name[24];
    uint64_t offset, size, count, elemSize;
};
static_assert(sizeof(SectionEntry) == 56);

// ---------------- world.tsc ----------------

enum YmapFlags : uint32_t {
    YmapScripted = 1,      // the ymap or an ancestor is flagged scripted (loaded by script, not by default)
    YmapMapGroup = 2,      // listed in a manifest map-data group (IPL), toggled by script
    YmapInCacheDat = 4,    // has a static map node in the cache.dat files
};

struct Ymap {
    uint32_t name, hash, parent /* ymap index or kNone */, flags, group /* string */, source /* rpf path */;
    uint32_t entityStart, entityCount, tcmodStart, tcmodCount;
    float entMin[3], entMax[3];
};
static_assert(sizeof(Ymap) == 64);

enum ArchetypeKind : uint32_t { ArchBase = 0, ArchTime = 1 };

struct Archetype {
    uint32_t hash, name, kind, drawable /* drawables.tsc index or kNone */, txdHash, txd /* string */;
    uint32_t physDictHash, flags, assetType, timeFlags, specialAttribute, collision /* collision.tsc bound or kNone */;
    float lodDist, hdTextureDist;
    float bbMin[3], bbMax[3], bsCentre[3], bsRadius;
};
static_assert(sizeof(Archetype) == 96);
// Section "archetypeeffects" of world.tsc: u32 per archetype, the number of its ytyp extensions. They come first in
// the archetype's 2d effect list, before its drawable's lights (a light's index there is fn_b63b20's seventh word).

enum EntityFlags2 : uint32_t {
    EntInRegion = 1,       // position inside the import region (+margin); otherwise imported as a LOD ancestor
    EntAnimatedArchetype = 2,  // archetype flag 0x200 with a clip dictionary (CBaseModelInfo +0x50 bit 1, +0x58 clip)
};

struct Entity {
    uint32_t archetype, ymap;
    int32_t parent;        // entity index of the LOD parent, -1 if none or not imported
    uint32_t numChildren;
    float pos[3], rot[4];  // rot: CEntityDef.rotation xyzw as stored (world-to-object); entityMatrix builds GTA's matrix
    float scaleXY, scaleZ, lodDist, childLodDist;
    uint32_t flags /* CEntityDef.flags */, lodLevel /* rage::eLodType */, priority;
    int32_t ao, artificialAo;
    uint32_t tint, guid, flags2;
};
static_assert(sizeof(Entity) == 92);

struct TcModBox {  // CTimeCycleModifier boxes placed in ymaps
    uint32_t name, hash, ymap;
    float min[3], max[3], percentage, range;
    uint32_t startHour, endHour;
};
static_assert(sizeof(TcModBox) == 52);

// One LOD light: CLODLight entry i of a lodlights ymap with entry i of its parent ymap's CDistantLODLight.
// Section "lodlights", ordered by ymap (the lodlights ymap; its parent is the distlodlights ymap).
struct LodLight {
    uint32_t ymap;
    float pos[3], dir[3];
    float falloff, falloffExponent;
    uint32_t timeAndStateFlags;      // bits 0-23 hours on, 26-30 light type (1 point, 2 spot, 4 capsule)
    uint32_t hash, rgbi;             // rgbi: r bits 16-23, g 8-15, b 0-7, intensity 24-31
    uint8_t coneInner, coneOuter;    // spot: degrees x 255/180; capsule: coneOuter = extent x 255/140
    uint8_t coronaIntensity, street; // street: index < CDistantLODLight.numStreetLights
    uint32_t category;               // CDistantLODLight.category: 0 small, 1 medium, 2 large
};
static_assert(sizeof(LodLight) == 56);

// Occluders: section "occludermaps" (ymaps with occluders whose streaming extents overlap the region, by ymap index),
// "boxoccluders" (CMapData boxOccluders as stored), "occludemodels" (CMapData occludeModels) and "occludedata"
// (each model's dataSize bytes from dataStart: numVertsInBytes of float xyz vertices, then u8 index triples).
struct OccluderMap {
    uint32_t ymap;
    float streamMin[3], streamMax[3];
    uint32_t boxStart, boxCount, modelStart, modelCount, mapFlags;
};
static_assert(sizeof(OccluderMap) == 48);
struct BoxOccluder {  // centre x 4; cos / sin of the heading x 16384; length, width, height x 4
    int16_t centre[3], cosZ, length, width, height, sinZ;
};
static_assert(sizeof(BoxOccluder) == 16);
struct OccludeModel {
    float bmin[3], bmax[3];
    uint32_t dataSize, dataStart;
    uint16_t numVertsInBytes, numTris;  // numTris bit 15: float xyz vertices
    uint32_t flags, pad[2];
};
static_assert(sizeof(OccludeModel) == 48);

// ---------------- heightmap.tsc ----------------

// Section "grid" (one element) of heightmap.dat; section "minheights": width x height bytes, row-major from bbMin,
// height = byte / 255 x (bbMax.z - bbMin.z) + bbMin.z.
struct HeightmapGrid {
    uint32_t width, height;  // 50 m cells
    float bbMin[3], bbMax[3];
};
static_assert(sizeof(HeightmapGrid) == 32);

// ---------------- drawables.tsc ----------------

enum DrawableKind : uint32_t { DrwYdr = 0, DrwYdd = 1, DrwYft = 2 };

struct Drawable {
    uint32_t hash, name, source, kind;
    float lodDist[4];                       // high, med, low, vlow
    uint32_t modelStart[4], modelCount[4];  // per LOD into "models"
    uint32_t materialStart, materialCount;
    float bbMin[3], bbMax[3];
};
static_assert(sizeof(Drawable) == 96);

enum ModelFlags : uint32_t { ModelSkinned = 1 };

struct Model {
    float xform[12];  // model-to-drawable, row-major 3x4 (bone pose for fragments / skeletons, identity otherwise)
    uint32_t geomStart, geomCount, renderMask, flags;
};
static_assert(sizeof(Model) == 64);

struct Geom {
    uint32_t material;              // index into "materials"
    uint32_t vertexStart, vertexCount, indexStart, indexCount;  // "vertices" / "indices" (u16, local to the geom)
    uint32_t srcVertexType;         // CodeWalker VertexType (declaration flags)
    float bbMin[3], bbMax[3];
};
static_assert(sizeof(Geom) == 48);

struct Material {
    uint32_t shaderHash, shaderName, fileHash, fileName, renderBucket, paramStart, paramCount, drawable;
};
static_assert(sizeof(Material) == 32);

constexpr uint32_t kTexUnresolved = 0xFFFFFFFFu;  // named texture that no dictionary in the lookup chain provides
constexpr uint32_t kTexNull = 0xFFFFFFFEu;        // texture slot left empty by the asset

enum ParamType : uint32_t { ParamTexture = 0, ParamVector = 1 };

struct Param {
    uint32_t hash, name, type;
    uint32_t texture /* textures.tsc index, kTexUnresolved or kTexNull */, texName;
    uint32_t valueStart, valueCount;  // float4s in "values"
};
static_assert(sizeof(Param) == 28);

struct Vertex {
    float pos[3];
    int16_t nrm[4];   // snorm16 xyz, w = 0
    float uv0[2], uv1[2];
    uint8_t col0[4], col1[4];  // as stored (R8G8B8A8 order of the D3D declaration)
    int8_t tan[4];    // snorm8 xyz + handedness
};
// trees_lod2 vertices (billboards) instead hold uv0 = (uv0 - 0.5) * uv2, col1 = float uv2.x, tan = float uv3.x.
static_assert(sizeof(Vertex) == 48);

// Light of a drawable or fragment: GTA's CLightAttr as stored in the resource (CodeWalker LightAttributes; the
// game's fn_400560 reads these offsets), with the first 8 bytes (zero in the file) replaced by the drawable index,
// followed by the bone-to-drawable transform of boneId (identity when the drawable has no such bone).
// Section "lights" of drawables.tsc, ordered by drawable. Section "entitylights" of world.tsc holds the ymap entities'
// own light effects (CExtensionDefLightEffect instances, same layout) with the entity index in place of the drawable
// and an identity bone transform, ordered by entity.
struct Light {
    uint32_t drawable, pad0;
    float pos[3];                    // +0x08, in bone space
    uint32_t pad14;
    uint8_t colour[3], flashiness;   // +0x18
    float intensity;                 // +0x1c
    uint32_t flags;                  // +0x20
    uint16_t boneId;                 // +0x24 bone tag
    uint8_t type, groupId;           // +0x26 type: 1 point, 2 spot, 4 capsule
    uint32_t timeFlags;              // +0x28 bit h: on during hour h
    float falloff, falloffExponent;  // +0x2c
    float cullingPlane[4];           // +0x34 normal, offset
    uint8_t shadowBlur, pad45;
    uint16_t pad46;
    uint32_t pad48;
    float volumeIntensity, volumeSizeScale;  // +0x4c
    uint8_t volumeOuterColour[3], lightHash;  // +0x54
    float volumeOuterIntensity, coronaSize, volumeOuterExponent;  // +0x58
    uint8_t lightFadeDistance, shadowFadeDistance, specularFadeDistance, volumetricFadeDistance;  // +0x64
    float shadowNearClip, coronaIntensity, coronaZBias;  // +0x68
    float direction[3], tangent[3];  // +0x74
    float coneInnerAngle, coneOuterAngle;  // +0x8c degrees
    float extent[3];                 // +0x94
    uint32_t projectedTextureHash, padA4;  // +0xa0
    float bone[12];                  // +0xa8 row-major 3x4, bone space -> drawable space
};
static_assert(sizeof(Light) == 216);

// ---------------- textures.tsc ----------------

struct Texture {
    uint32_t nameHash, name, txdHash, txd /* string: rpf path of the dictionary or drawable */;
    uint32_t vkFormat, srcFormat /* rage::sga::BufferFormat */, swizzle /* 4 x VkComponentSwizzle bytes, 0 = identity */;
    uint32_t width, height, mips, usage, pad;
    uint64_t offset, size;  // into "texdata"; mips consecutive, D3D/DDS pitch (BC: 4x4 blocks)
};
static_assert(sizeof(Texture) == 64);

// ---------------- collision.tsc ----------------

enum BoundKind : uint32_t { BoundStatic = 0 /* ybn, world space */, BoundArchetype = 1 /* prop, local space */ };
enum BoundFlags : uint32_t {
    BoundInterior = 1 /* an MLO instance's interior ybn, placed at the instance */, BoundMapGroup = 2,
    BoundHiDetail = 4 /* hi@ */, BoundMa = 8 /* ma@ */,
    BoundComposite = 16 /* archetype bound whose root is a composite */,
    BoundChildFlags = 32 /* that composite carries per-child type/include flags */
};

struct Bound {
    uint32_t hash, name, source, kind, layer, flags, group, partStart, partCount;
    float bbMin[3], bbMax[3];
};
static_assert(sizeof(Bound) == 60);

// Section "ybnresources", one per static bound: its .ybn as the game file holds it (the decompressed body: system
// pages, then graphics pages; RSC7 page flags as CodeWalker RpfResourcePageFlags), at [offset, offset + size) of
// section "ybndata". tse::bounds places it with GTA's own code (docs/re-gta/bounds.md).
struct YbnResource {
    uint32_t bound, systemFlags, graphicsFlags, pad;
    uint64_t offset, size;
};
static_assert(sizeof(YbnResource) == 32);

// Section "boundslots", the static bounds store's file slots in GTA's order (docs/re-gta/bounds.md, Slots): the .ybn
// name hash and its "ybnresources" row (~0u when the import's region has none).
struct BoundSlot {
    uint32_t hash, resource;
};
static_assert(sizeof(BoundSlot) == 8);

enum PartType : uint32_t { PartGeometry = 0, PartBox = 1, PartSphere = 2, PartCapsule = 3, PartCylinder = 4, PartDisc = 5 };

// Leaf of a flattened bound composite. xform: part-to-bound, row-major 3x4.
// p: box = min xyz, max xyz; sphere = centre xyz, radius; capsule = centre xyz, half length along local Y, radius;
//    cylinder = centre xyz, half height along local Y, radius; disc = centre xyz, half width along local X, radius.
struct BoundPart {
    float xform[12];
    uint32_t type, typeFlags, includeFlags, material;
    uint32_t matFlags;  // phMaterial flags of an analytic part (bound header bytes 3 and 0x5c); geometry polys carry their own
    uint32_t vertStart, vertCount, polyStart, polyCount;
    float p[8];
};
static_assert(sizeof(BoundPart) == 116);

enum PolyType : uint32_t { PolyTri = 0, PolyBox = 1, PolySphere = 2, PolyCapsule = 3, PolyCylinder = 4 };

// v: vertex indices local to the part (tri: 3, box: 4 corners, sphere: 1, capsule/cylinder: 2).
struct BoundPoly {
    uint32_t type, material, matFlags, v[4];
    float radius;
};
static_assert(sizeof(BoundPoly) == 32);

// materials.dat row per BoundsMaterialType index (strings: name, filter, FX group).
enum MaterialFlags : uint32_t { MatSeeThru = 1, MatShootThru = 2, MatShootThruFx = 4, MatNoDecal = 8, MatPorous = 16, MatHeatsTyre = 32 };
struct CollisionMaterial {
    uint32_t name, filter, fxGroup, flags;
};
static_assert(sizeof(CollisionMaterial) == 16);

// ---------------- peds.tsc ----------------
// The player ped (engine/importer/Ped.cs): skeleton of the ped's yft, the outfit's components (drawables in
// drawables.tsc) and one SkinVertex per drawables.tsc vertex in [vertexStart, vertexStart + vertexCount).

struct PedHeader {
    uint32_t model, name, boneCount, componentCount, vertexStart, vertexCount;
};
static_assert(sizeof(PedHeader) == 24);

// rot/trans/scale: parent-relative rest pose (rot xyzw); bindInv: model-to-bone of the bind pose, row-major 3x4.
struct PedBone {
    uint32_t tag, name;
    int32_t parent;
    float rot[4], trans[3], scale[3];
    float bindInv[12];
};
static_assert(sizeof(PedBone) == 100);

// "boneflags": u32 per bone, the yft's bone flags (rotation 0x7, translation 0x70, scale 0x700).
// Every expression of the ped's expression dictionary (peds.meta ExpressionDictionaryName) and of default.yed, with
// the DOFs it reads and writes (crExpressions tracks) in "exprdofs". wornBy: the component whose drawable has the
// expression's name (<comp>_<ddd>_<u|r>), kNone otherwise and for default.yed.
struct PedExpression {
    uint32_t dict /* string */, nameHash, wornBy, dofStart, dofCount;
};
static_assert(sizeof(PedExpression) == 20);

struct PedExprDof {
    uint16_t id;
    uint8_t track, kind;  // kind: 0 vector, 1 quaternion, 2 float
};
static_assert(sizeof(PedExprDof) == 4);

// component: 0 head .. 11 jbib; drawable/texture/palette: the GTA variation indices; cacheDrawable kNone when the
// ped has no such component.
struct PedComponent {
    uint32_t component;
    int32_t drawable, texture, palette;
    uint32_t cacheDrawable, file, texFile, diffuse;
};
static_assert(sizeof(PedComponent) == 32);

struct SkinVertex {
    uint16_t bone[4];   // skeleton bone indices
    uint8_t weight[4];  // /255
};
static_assert(sizeof(SkinVertex) == 12);

// ---------------- clips.tsc ----------------
// engine/importer/Clips.cs. A clip plays its animations together; animation time for clip time t is
// start + fmod(t * rate, end - start) (CodeWalker GetPlaybackTime). Animations stay in rage's compressed form:
// sections "seqdata" (each sequence's 32-byte header + data as rage holds it, 16-byte aligned), "ops" (ClipOp, the
// channel ops of one track in one sequence), evaluated by engine/src/core/anim.cpp.

struct Clip {
    uint32_t dictHash, dict, nameHash, name;
    float duration;  // seconds
    uint32_t animStart, animCount;
    uint32_t kind;  // crClip +0x10: 1 one animation (crClipAnimation), 2 a list (crClipAnimations)
};
static_assert(sizeof(Clip) == 32);

struct ClipAnim {
    float start, end, rate, duration;
    uint32_t frames, frameLimit;  // crAnimation +0x14 frames, +0x16 frames per sequence
    uint32_t flags;               // crAnimation +0x10 | +0x11 << 8; 0x10: has a mover, 0x100: sequences carry root motion refs
    uint32_t seqStart, seqCount, trackStart, trackCount, pad;
};
static_assert(sizeof(ClipAnim) == 48);

// track: 0 bone translation, 1 bone rotation, 2 scale, 5/6 mover translation/rotation, others facial/IK;
// kind: 0 vector, 1 quaternion, 2 float (the crAnimation track type, as in tse/frame_layout.h)
struct ClipTrack {
    uint32_t boneTag, track, kind;
};
static_assert(sizeof(ClipTrack) == 12);

struct ClipSeq {
    uint32_t offset, size;  // bytes into seqdata
    uint32_t trackOpStart;  // first ClipTrackOps of this sequence; one per track of the animation
    uint32_t pad;
};
static_assert(sizeof(ClipSeq) == 16);

struct ClipTrackOps {
    uint32_t opStart, opCount;
};
static_assert(sizeof(ClipTrackOps) == 8);

// One channel op, the layout of a sequence's root motion refs: channel type 0-8, component (cached quaternion:
// index of the reconstructed component), data dword offset from the sequence data, frame bit offset.
#pragma pack(push, 1)
struct ClipOp {
    uint8_t type, index;
    uint16_t dataInt, frameBit;
};
#pragma pack(pop)
static_assert(sizeof(ClipOp) == 6);

// ---------------- timecycle.tsc ----------------

struct TcSample { uint32_t name; float hour, duration; uint32_t uwTcMod; };
struct TcWeather {
    uint32_t name, hash, file;
    uint32_t fieldStart, fieldCount;  // "weatherfields": named floats from weather.xml
    uint32_t valueStart;              // "tcvalues": [region][var][sample] floats
};
struct TcField { uint32_t name; float value; };
struct TcMod { uint32_t name, hash, numMods, userFlags, valueStart, valueCount; };
struct TcModValue { uint32_t var; float v1, v2; };
struct TcVisual { uint32_t key; uint32_t valueStart, valueCount; };  // visualsettings.dat, floats in "visualvalues"
struct TcVarDef { uint32_t name; float defaultValue; uint32_t blend; };  // game variable table, code index order
// lensartefacts.ymt: a ghost samples bloom level `buffer` (0 the bloom buffer, 1..3 levels 1..3) at
// (1 - offset) + (uv - offset) * scale; `fadeAxis` 0 fades along x, 1 along y; `streak` 4 draws the ghost into the lens
// target, 0..3 into its own target and blurs it into the lens target as a light streak (0 horizontal, 1 vertical, 2, 3
// diagonals).
struct LensArtefact {
    uint32_t buffer;
    float scale[2], offset[2];
    uint32_t argb;
    float intensity;
    uint32_t fadeAxis;
    float fadeStart, fadeEnd;
    uint32_t streak, enabled;
};
static_assert(sizeof(TcSample) == 16 && sizeof(TcWeather) == 24 && sizeof(TcField) == 8);
static_assert(sizeof(TcMod) == 24 && sizeof(TcModValue) == 12 && sizeof(TcVisual) == 12 && sizeof(TcVarDef) == 12);
static_assert(sizeof(LensArtefact) == 48);

}  // namespace tse::fmt
