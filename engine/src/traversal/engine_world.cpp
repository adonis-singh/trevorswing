#include "engine_world.h"

#include <cstdlib>
#include <stdexcept>
#include <string>

#include "coords.h"

namespace tse {

// ---- MSM2 surfaces of GTA primitives (docs/re/world-queries.md "GTA surfaces") -------------------------------------

namespace {

// IgShapeTagCodec's triangle flags (enum at .data 0x9fa5530): kMove 1, kHeroMove 2, kGround 4, kProjectile 8,
// kTargeting 0x10, kCamera 0x20, kCamObstruct 0x40, kWallRun 0x80, kWater 0x100, kWallCrawl 0x200, kHeroAltMove 0x400.
// The classes of the GTA side, each the flags MSM2's static world carries on the like surface in the recorded hits
// (165,519 on the test set): the map's solid polygons as its building walls (0x6bf, 81 %), entities' (props) as its
// props (kDefault 0x43f), fences as its 0x4e7 railing hits (no projectile, targeting or crawl), foliage as its
// kFoliage / kFoliageThick hits (0x42f: no targeting, camera obstruction, wall run or crawl), water as its water
// (0x120, the web-zip recordings). Water is GTA's water surfaces, the primitives of type MapRiver (river, pool and
// fountain parts of the static ybns; the importer's water.xml bound), whatever their material: GTA's peds do not stand
// on them (their probes do not include river). WATER and PUDDLE polygons of the other parts are ground GTA's peds
// stand on (wet floors, puddles: 98 % face up), as MSM2's kWaterPuddle* render materials are its ground's.
enum Class : uint8_t { kSolid, kFence, kFoliage, kWater };
uint16_t classFlags(Class c, bool entity) {
    switch (c) {
    case kFence: return 0x4e7;
    case kFoliage: return 0x42f;
    case kWater: return 0x120;
    case kSolid: return entity ? 0x43f : 0x6bf;
    }
    std::abort();
}

// Every GTA material type (collision.tsc "materialnames", materials.dat order) with the PhysicsAVMaterials entry
// (descriptor .rdata 0x82e3020) its surface is closest to by name and use, and its class.
struct GtaMaterial {
    const char* name;
    int16_t msm2;
    Class cls;
};
const GtaMaterial kGtaMaterials[] = {
    {"DEFAULT", 0, kSolid},
    {"CONCRETE", 9, kSolid},
    {"CONCRETE_POTHOLE", 9, kSolid},
    {"CONCRETE_DUSTY", 10, kSolid},
    {"TARMAC", 2, kSolid},
    {"TARMAC_PAINTED", 2, kSolid},
    {"TARMAC_POTHOLE", 2, kSolid},
    {"RUMBLE_STRIP", 2, kSolid},
    {"BREEZE_BLOCK", 9, kSolid},
    {"ROCK", 71, kSolid},
    {"ROCK_MOSSY", 71, kSolid},
    {"STONE", 70, kSolid},
    {"COBBLESTONE", 70, kSolid},
    {"BRICK", 9, kSolid},
    {"MARBLE", 69, kSolid},
    {"PAVING_SLAB", 9, kSolid},
    {"SANDSTONE_SOLID", 71, kSolid},
    {"SANDSTONE_BRITTLE", 69, kSolid},
    {"SAND_LOOSE", 64, kSolid},
    {"SAND_COMPACT", 64, kSolid},
    {"SAND_WET", 64, kSolid},
    {"SAND_TRACK", 64, kSolid},
    {"SAND_UNDERWATER", 64, kSolid},
    {"SAND_DRY_DEEP", 64, kSolid},
    {"SAND_WET_DEEP", 64, kSolid},
    {"ICE", 34, kSolid},
    {"ICE_TARMAC", 34, kSolid},
    {"SNOW_LOOSE", 66, kSolid},
    {"SNOW_COMPACT", 66, kSolid},
    {"SNOW_DEEP", 67, kSolid},
    {"SNOW_TARMAC", 66, kSolid},
    {"GRAVEL_SMALL", 30, kSolid},
    {"GRAVEL_LARGE", 30, kSolid},
    {"GRAVEL_DEEP", 30, kSolid},
    {"GRAVEL_TRAIN_TRACK", 30, kSolid},
    {"DIRT_TRACK", 13, kSolid},
    {"MUD_HARD", 56, kSolid},
    {"MUD_POTHOLE", 56, kSolid},
    {"MUD_SOFT", 57, kSolid},
    {"MUD_UNDERWATER", 57, kSolid},
    {"MUD_DEEP", 57, kSolid},
    {"MARSH", 57, kSolid},
    {"MARSH_DEEP", 57, kSolid},
    {"SOIL", 13, kSolid},
    {"CLAY_HARD", 13, kSolid},
    {"CLAY_SOFT", 13, kSolid},
    {"GRASS_LONG", 29, kSolid},
    {"GRASS", 28, kSolid},
    {"GRASS_SHORT", 28, kSolid},
    {"HAY", 28, kSolid},
    {"BUSHES", 17, kFoliage},
    {"TWIGS", 17, kFoliage},
    {"LEAVES", 17, kFoliage},
    {"WOODCHIPS", 13, kSolid},
    {"TREE_BARK", 88, kSolid},
    {"METAL_SOLID_SMALL", 49, kSolid},
    {"METAL_SOLID_MEDIUM", 45, kSolid},
    {"METAL_SOLID_LARGE", 48, kSolid},
    {"METAL_HOLLOW_SMALL", 44, kSolid},
    {"METAL_HOLLOW_MEDIUM", 44, kSolid},
    {"METAL_HOLLOW_LARGE", 44, kSolid},
    {"METAL_CHAINLINK_SMALL", 43, kFence},
    {"METAL_CHAINLINK_LARGE", 43, kFence},
    {"METAL_CORRUGATED_IRON", 49, kSolid},
    {"METAL_GRILLE", 42, kFence},
    {"METAL_RAILING", 47, kFence},
    {"METAL_DUCT", 44, kSolid},
    {"METAL_GARAGE_DOOR", 49, kSolid},
    {"METAL_MANHOLE", 48, kSolid},
    {"WOOD_SOLID_SMALL", 89, kSolid},
    {"WOOD_SOLID_MEDIUM", 87, kSolid},
    {"WOOD_SOLID_LARGE", 88, kSolid},
    {"WOOD_SOLID_POLISHED", 85, kSolid},
    {"WOOD_FLOOR_DUSTY", 87, kSolid},
    {"WOOD_HOLLOW_SMALL", 86, kSolid},
    {"WOOD_HOLLOW_MEDIUM", 86, kSolid},
    {"WOOD_HOLLOW_LARGE", 86, kSolid},
    {"WOOD_CHIPBOARD", 89, kSolid},
    {"WOOD_OLD_CREAKY", 84, kSolid},
    {"WOOD_HIGH_DENSITY", 85, kSolid},
    {"WOOD_LATTICE", 89, kFence},
    {"CERAMIC", 69, kSolid},
    {"ROOF_TILE", 69, kSolid},
    {"ROOF_FELT", 72, kSolid},
    {"FIBREGLASS", 61, kSolid},
    {"TARPAULIN", 73, kSolid},
    {"PLASTIC", 61, kSolid},
    {"PLASTIC_HOLLOW", 61, kSolid},
    {"PLASTIC_HIGH_DENSITY", 61, kSolid},
    {"PLASTIC_CLEAR", 61, kSolid},
    {"PLASTIC_HOLLOW_CLEAR", 61, kSolid},
    {"PLASTIC_HIGH_DENSITY_CLEAR", 61, kSolid},
    {"FIBREGLASS_HOLLOW", 61, kSolid},
    {"RUBBER", 63, kSolid},
    {"RUBBER_HOLLOW", 63, kSolid},
    {"LINOLEUM", 74, kSolid},
    {"LAMINATE", 85, kSolid},
    {"CARPET_SOLID", 6, kSolid},
    {"CARPET_SOLID_DUSTY", 6, kSolid},
    {"CARPET_FLOORBOARD", 87, kSolid},
    {"CLOTH", 5, kSolid},
    {"PLASTER_SOLID", 9, kSolid},
    {"PLASTER_BRITTLE", 10, kSolid},
    {"CARDBOARD_SHEET", 60, kSolid},
    {"CARDBOARD_BOX", 60, kSolid},
    {"PAPER", 60, kSolid},
    {"FOAM", 62, kSolid},
    {"FEATHER_PILLOW", 62, kSolid},
    {"POLYSTYRENE", 62, kSolid},
    {"LEATHER", 62, kSolid},
    {"TVSCREEN", 24, kSolid},
    {"SLATTED_BLINDS", 20, kSolid},
    {"GLASS_SHOOT_THROUGH", 25, kSolid},
    {"GLASS_BULLETPROOF", 26, kSolid},
    {"GLASS_OPAQUE", 23, kSolid},
    {"PERSPEX", 61, kSolid},
    {"CAR_METAL", 45, kSolid},
    {"CAR_PLASTIC", 61, kSolid},
    {"CAR_SOFTTOP", 73, kSolid},
    {"CAR_SOFTTOP_CLEAR", 73, kSolid},
    {"CAR_GLASS_WEAK", 25, kSolid},
    {"CAR_GLASS_MEDIUM", 23, kSolid},
    {"CAR_GLASS_STRONG", 24, kSolid},
    {"CAR_GLASS_BULLETPROOF", 26, kSolid},
    {"CAR_GLASS_OPAQUE", 23, kSolid},
    {"WATER", 79, kSolid},
    {"BLOOD", 3, kSolid},
    {"OIL", 59, kSolid},
    {"PETROL", 59, kSolid},
    {"FRESH_MEAT", 15, kSolid},
    {"DRIED_MEAT", 15, kSolid},
    {"EMISSIVE_GLASS", 25, kSolid},
    {"EMISSIVE_PLASTIC", 61, kSolid},
    {"VFX_METAL_ELECTRIFIED", 45, kSolid},
    {"VFX_METAL_WATER_TOWER", 45, kSolid},
    {"VFX_METAL_STEAM", 45, kSolid},
    {"VFX_METAL_FLAME", 45, kSolid},
    {"PHYS_NO_FRICTION", 0, kSolid},
    {"PHYS_GOLF_BALL", 0, kSolid},
    {"PHYS_TENNIS_BALL", 0, kSolid},
    {"PHYS_CASTER", 0, kSolid},
    {"PHYS_CASTER_RUSTY", 0, kSolid},
    {"PHYS_CAR_VOID", 0, kSolid},
    {"PHYS_PED_CAPSULE", 0, kSolid},
    {"PHYS_ELECTRIC_FENCE", 43, kFence},
    {"PHYS_ELECTRIC_METAL", 45, kSolid},
    {"PHYS_BARBED_WIRE", 41, kFence},
    {"PHYS_POOLTABLE_SURFACE", 0, kSolid},
    {"PHYS_POOLTABLE_CUSHION", 0, kSolid},
    {"PHYS_POOLTABLE_BALL", 0, kSolid},
    {"BUTTOCKS", 15, kSolid},
    {"THIGH_LEFT", 15, kSolid},
    {"SHIN_LEFT", 15, kSolid},
    {"FOOT_LEFT", 15, kSolid},
    {"THIGH_RIGHT", 15, kSolid},
    {"SHIN_RIGHT", 15, kSolid},
    {"FOOT_RIGHT", 15, kSolid},
    {"SPINE0", 15, kSolid},
    {"SPINE1", 15, kSolid},
    {"SPINE2", 15, kSolid},
    {"SPINE3", 15, kSolid},
    {"CLAVICLE_LEFT", 15, kSolid},
    {"UPPER_ARM_LEFT", 15, kSolid},
    {"LOWER_ARM_LEFT", 15, kSolid},
    {"HAND_LEFT", 15, kSolid},
    {"CLAVICLE_RIGHT", 15, kSolid},
    {"UPPER_ARM_RIGHT", 15, kSolid},
    {"LOWER_ARM_RIGHT", 15, kSolid},
    {"HAND_RIGHT", 15, kSolid},
    {"NECK", 15, kSolid},
    {"HEAD", 15, kSolid},
    {"ANIMAL_DEFAULT", 15, kSolid},
    {"CAR_ENGINE", 45, kSolid},
    {"PUDDLE", 81, kSolid},
    {"CONCRETE_PAVEMENT", 9, kSolid},
    {"BRICK_PAVEMENT", 9, kSolid},
    {"PHYS_DYNAMIC_COVER_BOUND", 0, kSolid},
    {"VFX_WOOD_BEER_BARREL", 86, kSolid},
    {"WOOD_HIGH_FRICTION", 87, kSolid},
    {"ROCK_NOINST", 71, kSolid},
    {"BUSHES_NOINST", 17, kFoliage},
    {"METAL_SOLID_ROAD_SURFACE", 53, kSolid},
    {"STUNT_RAMP_SURFACE", 53, kSolid},
    {"TEMP_01", 0, kSolid},
    {"TEMP_02", 0, kSolid},
    {"TEMP_03", 0, kSolid},
    {"TEMP_04", 0, kSolid},
    {"TEMP_05", 0, kSolid},
    {"TEMP_06", 0, kSolid},
    {"TEMP_07", 0, kSolid},
    {"TEMP_08", 0, kSolid},
    {"TEMP_09", 0, kSolid},
    {"TEMP_10", 0, kSolid},
    {"TEMP_11", 0, kSolid},
    {"TEMP_12", 0, kSolid},
    {"TEMP_13", 0, kSolid},
    {"TEMP_14", 0, kSolid},
    {"TEMP_15", 0, kSolid},
    {"TEMP_16", 0, kSolid},
    {"TEMP_17", 0, kSolid},
    {"TEMP_18", 0, kSolid},
    {"TEMP_19", 0, kSolid},
    {"TEMP_20", 0, kSolid},
    {"TEMP_21", 0, kSolid},
    {"TEMP_22", 0, kSolid},
    {"TEMP_23", 0, kSolid},
    {"TEMP_24", 0, kSolid},
    {"TEMP_25", 0, kSolid},
    {"TEMP_26", 0, kSolid},
    {"TEMP_27", 0, kSolid},
    {"TEMP_28", 0, kSolid},
    {"TEMP_29", 0, kSolid},
    {"TEMP_30", 0, kSolid},
};

// The material key (hit +0x30, the render .material asset id) of each PhysicsAVMaterials entry: the key MSM2's static
// world hits carried most often on the test set (wallcorner.spec results), else the install's most used material asset
// of that primary entry (data/scratch/claude-worldq/re3/rep_keys.tsv), 0 for entries no asset uses.
const uint64_t kMaterialKeys[90] = {
    0xb8b3ee6bea274c4eull,  // 0 kNone (recorded)
    0x84bb9005248c1f5eull,  // 1 kAcid (install)
    0x9af27ebc5731d74dull,  // 2 kAsphalt (install)
    0xae130117c3acc3feull,  // 3 kBlood (install)
    0x960221786f6223b5ull,  // 4 kBuilding (install)
    0xb513717d88b795aeull,  // 5 kCanvas (recorded)
    0x9dd3a84a3e1138dbull,  // 6 kCarpet (install)
    0x8293af2d9c6f8fcaull,  // 7 kCarpetIndustrial (install)
    0x8a2d76f22bedd3dbull,  // 8 kCarpetSoft (install)
    0xbadca07e3bc06389ull,  // 9 kConcrete (recorded)
    0xb985561ae43e03afull,  // 10 kConcreteDirty (recorded)
    0x8c1cdb1cd25cbc8eull,  // 11 kConcreteWet (install)
    0x0ull,  // 12 kCloud (none)
    0x9605686c68cd3674ull,  // 13 kDirt (install)
    0x8e8d091a0fa74628ull,  // 14 kEnergy (install)
    0xa9b723b2575d9390ull,  // 15 kFlesh (install)
    0xb9b933480cf2959cull,  // 16 kFleshExotic (install)
    0x82fd4a0e7e742366ull,  // 17 kFoliage (recorded)
    0x822c172354e3c2d8ull,  // 18 kFoliageThick (recorded)
    0x0ull,  // 19 kFoliageThin (none)
    0xa888d9f9e50629feull,  // 20 kGenericManMade (install)
    0x8979cef3e1b5fcc5ull,  // 21 kGlassBroken (install)
    0x98ddd51f6eadaf9bull,  // 22 kGlassExoticUnbreakable (install)
    0x962cc898c7a347a6ull,  // 23 kGlassMedium (recorded)
    0x847c8029205ad5ebull,  // 24 kGlassThick (install)
    0xb488b0b3ea0d82d2ull,  // 25 kGlassThin (recorded)
    0x97d0f5ed436d234eull,  // 26 kGlassUnbreakable (recorded)
    0x95869f84fa7196d6ull,  // 27 kGoo (install)
    0x8c6377bce061cdd5ull,  // 28 kGrass (install)
    0x93c90908aebe5388ull,  // 29 kGrassThick (install)
    0x8c422bee12024027ull,  // 30 kGravel (install)
    0x0ull,  // 31 kGravelWet (none)
    0x0ull,  // 32 kGrindRail (none)
    0x0ull,  // 33 kHoverboardAutoKill (none)
    0x9f749bc32d70f73aull,  // 34 kIce (install)
    0xaaa7dd16c36853adull,  // 35 kIceThick (install)
    0x9f299bd4ae015a4cull,  // 36 kIceThin (install)
    0x0ull,  // 37 kIceWall (none)
    0x0ull,  // 38 kLavaActive (none)
    0x0ull,  // 39 kLavaLazy (none)
    0x0ull,  // 40 kMagBoot (none)
    0xbf03a6dca7b7eaa8ull,  // 41 kMetalCable (install)
    0xa12a4a3b05bfdd54ull,  // 42 kMetalGrate (install)
    0xbbe8fe34d0a98235ull,  // 43 kMetalChainLink (install)
    0xb8b3ee6bea274c4eull,  // 44 kMetalHollow (recorded)
    0xb7cda7e5d2d58d28ull,  // 45 kMetalMedium (recorded)
    0x8f2774e614d10098ull,  // 46 kMetalPipe (recorded)
    0xbe5241714e2f5560ull,  // 47 kMetalRail (install)
    0xbf166e0f1ce05e5dull,  // 48 kMetalThick (recorded)
    0x93dab0603c3431cdull,  // 49 kMetalThin (recorded)
    0xa242866341b59198ull,  // 50 kMetalWet (install)
    0xae8a50e2158e196eull,  // 51 kMetalFloorGrate (install)
    0x9216304e9b572fd6ull,  // 52 kMetalFloorHollow (install)
    0xb222f766f54a4227ull,  // 53 kMetalFloorMedium (install)
    0x978230fa0dd15d15ull,  // 54 kMetalFloorThick (install)
    0x9b952ee0ff4ad9f3ull,  // 55 kMetalFloorThin (install)
    0x8ab3be1280b1f985ull,  // 56 kMud (install)
    0x8acf81ff403b2635ull,  // 57 kMudWet (install)
    0x0ull,  // 58 kNarrowPlatform (none)
    0xa7721d75494533b1ull,  // 59 kOil (install)
    0x9533eb385f9a03a7ull,  // 60 kPaper (install)
    0x965242c214002881ull,  // 61 kPlasticHard (recorded)
    0xb45c79c02727bc3eull,  // 62 kPlasticSoft (recorded)
    0x8265b9f70a318feeull,  // 63 kRubber (install)
    0xa0b5d9567fe40a34ull,  // 64 kSand (install)
    0x0ull,  // 65 kSandThin (none)
    0x8cba369f61ef9c70ull,  // 66 kSnow (install)
    0x0ull,  // 67 kSnowDeep (none)
    0x0ull,  // 68 kSnowHard (none)
    0xab1bb2c5a55eaed7ull,  // 69 kStoneBrittle (recorded)
    0xa6b53988bf3bcd0eull,  // 70 kStoneMedium (install)
    0xa5a554806a5b1602ull,  // 71 kStoneSolid (install)
    0x918095988a8a3b61ull,  // 72 kTar (recorded)
    0x8e67f0aff12efc53ull,  // 73 kTarp (install)
    0x9cb38d60b231a32bull,  // 74 kVinyl (install)
    0x0ull,  // 75 kWaterAnkleHard (none)
    0x8064a8075cb0511bull,  // 76 kWaterAnkleSoft (install)
    0x0ull,  // 77 kWaterDeep (none)
    0x0ull,  // 78 kWaterfall (none)
    0x0ull,  // 79 kWaterOcean (none)
    0xb576e9b28ec53ddcull,  // 80 kWaterPuddleHard (install)
    0xb0b0fc86e52601ecull,  // 81 kWaterPuddleSoft (install)
    0x0ull,  // 82 kWaterWaistDeep (none)
    0x8e0e3b48c253fcf3ull,  // 83 kWeb (install)
    0x9e042f881ec2278aull,  // 84 kWoodCreaky (install)
    0xaa2c8a16878ec086ull,  // 85 kWoodHard (install)
    0x96b23ddf9052d8f8ull,  // 86 kWoodHollow (install)
    0x9259e692a3893e12ull,  // 87 kWoodMedium (recorded)
    0xb149ff5fe4712241ull,  // 88 kWoodThick (recorded)
    0xb354e7f521f4846bull,  // 89 kWoodThin (install)
};

// The surfaces by GTA material index (map, entity, water part), from the cache's names.
struct SurfaceTable {
    std::vector<Msm2Surface> map, entity, water;
};
const SurfaceTable& surfaceTable(const CollisionWorld& w) {
    static const SurfaceTable table = [&] {
        SurfaceTable t;
        for (uint32_t i = 0; std::string(w.materialName(i)) != "?"; ++i) {
            const char* name = w.materialName(i);
            const GtaMaterial* m = nullptr;
            for (const GtaMaterial& g : kGtaMaterials)
                if (std::string(g.name) == name) m = &g;
            if (!m) throw std::runtime_error(std::string("GTA material without an MSM2 surface: ") + name);
            t.map.push_back({classFlags(m->cls, false), m->msm2, kMaterialKeys[m->msm2]});
            t.entity.push_back({classFlags(m->cls, true), m->msm2, kMaterialKeys[m->msm2]});
            t.water.push_back({classFlags(kWater, false), m->msm2, kMaterialKeys[m->msm2]});
        }
        return t;
    }();
    return table;
}

}  // namespace

Msm2Surface msm2Surface(const CollisionWorld& w, uint32_t gtaMaterial, bool entity, uint32_t typeFlags) {
    const SurfaceTable& t = surfaceTable(w);
    if (gtaMaterial >= t.map.size()) throw std::runtime_error("GTA material type " + std::to_string(gtaMaterial));
    return typeFlags & typeflag::MapRiver ? t.water[gtaMaterial] : entity ? t.entity[gtaMaterial] : t.map[gtaMaterial];
}

Msm2Surface msm2Surface(const CollisionWorld& w, const char* gtaMaterial, bool entity, uint32_t typeFlags) {
    for (uint32_t i = 0; std::string(w.materialName(i)) != "?"; ++i)
        if (std::string(w.materialName(i)) == gtaMaterial) return msm2Surface(w, i, entity, typeFlags);
    throw std::runtime_error(std::string("no GTA material ") + gtaMaterial);
}

namespace {

// The host's map queries: include flags map | vehicles | objects | river, options 0. GTA's peds collide with polygons
// whose material is SEE_THROUGH or SHOOT_THROUGH (windows: bt1_02_0.ybn's GLASS_BULLETPROOF storefront at -380.9,
// -159.2, 43.4 stops a ped); a shape test's options 1 and 2 skip them, and with them the swing of
// sbs-perch-c5-20261005-101822 (web_wings_perch, row 223) passed through that window into the building. River: GTA's
// water surfaces, MSM2's water (0x120), which only the queries whose mask meets it (or mask 0) see.
const Probe kProbe = losProbe(1 | 2 | 16 | 128, 0);

Vec3 gta(msm2host::Vec3 m) {
    msm2host::GVec g = msm2host::toGta(m);
    return {g.x, g.y, g.z};
}
msm2host::Vec3 msm2(Vec3 g) { return msm2host::toMsm2({g.x, g.y, g.z}); }

// [ours] GTA's ped collision also meets the stair slopes (type MapStairs): a ramp over each staircase's treads that peds walk up
// smoothly, which the shape tests above do not see. The hero's mover and the stairs smoothing query with `stairs` (World::stairs),
// so MSM2's mover climbs the ramp where it would otherwise follow every tread (docs/log/claude-stairs.md round two).
Probe probeFor(bool stairs) {
    Probe p = kProbe;
    if (stairs) p.typeMask |= typeflag::MapStairs;
    return p;
}

// GtaWorld reports the entity for object hits (GTA instantiates props as objects) and 0 for map buildings; the MSM2
// surface of the primitive.
msm2host::RayHit hostHit(const CollisionWorld& w, const CollisionHit& h, float dist) {
    msm2host::RayHit r{};
    r.pos = msm2(h.pos);
    r.normal = msm2(h.normal);
    r.dist = dist;
    r.entity = h.entity >= 0 ? h.entity + 1 : 0;
    const Msm2Surface m = msm2Surface(w, h.materialType, h.entity >= 0, h.typeFlags);
    r.flags = m.flags, r.material = m.material, r.key = m.key;
    return r;
}

// The host probe keeping the primitives whose MSM2 flags meet `mask` (InsomniacCollisionFilter's mask test 0x2bd83c0:
// any common bit; mask 0 skips the test). Every surface has a flag in 0x7ff, so 0x7ff keeps every one too.
struct MaskedProbe {
    std::function<bool(uint32_t, int32_t, uint32_t)> accept;
    Probe probe;
    MaskedProbe(const CollisionWorld& w, uint16_t mask, bool stairs) : probe(probeFor(stairs)) {
        const uint16_t m = mask & 0x7ff;
        if (!m || m == 0x7ff) return;
        accept = [&w, m](uint32_t t, int32_t e, uint32_t f) { return (msm2Surface(w, t, e >= 0, f).flags & m) != 0; };
        probe.accept = &accept;
    }
    MaskedProbe(const MaskedProbe&) = delete;
};

}  // namespace

EngineWorld::EngineWorld(const CollisionWorld& collision, const std::string& tsvolPath) : collision_(collision) {
    volumes_.load(tsvolPath);
}

void EngineWorld::gather(msm2host::Vec3 center, float radius, std::vector<msm2host::Volume>& out) {
    volumes_.gather(center, radius, found_);
    out.clear();
    for (const tsvol::Record* r : found_) out.push_back({r, 0});
}

void EngineWorld::spheres(msm2host::Vec3 c, float r, std::vector<const tsvol::Record*>& out) { volumes_.spheres(c, r, out); }

bool EngineWorld::rayGta(Vec3 a, Vec3 b, CollisionHit& hit) const { return collision_.segment(a, b, kProbe, hit); }

bool EngineWorld::ray(msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit) { return hostRay(collision_, a, b, hit, stairs); }

bool hostRay(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit, bool stairs) {
    CollisionHit h;
    if (!w.segment(gta(a), gta(b), probeFor(stairs), h)) return false;
    hit = hostHit(w, h, h.t * msm2host::length(b - a));
    return true;
}

bool hostCapsuleCast(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                     msm2host::RayHit& hit, bool stairs) {
    CollisionHit h;
    if (!w.capsule(gta(a), gta(b), radius, gta(move), probeFor(stairs), h)) return false;
    hit = hostHit(w, h, h.t * msm2host::length(move));
    return true;
}

void hostOverlap(const CollisionWorld& w, msm2host::Vec3 c, float radius, std::vector<CollisionHit>& scratch,
                 std::vector<msm2host::RayHit>& out, bool stairs) {
    w.overlap(gta(c), radius, probeFor(stairs), scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(w, h, h.t));
}

void hostRays(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, uint16_t maxHits, uint16_t mask,
              std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out, bool stairs) {
    const MaskedProbe mp(w, mask, stairs);
    w.segment(gta(a), gta(b), mp.probe, maxHits, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(w, h, h.t * msm2host::length(b - a)));
}

void hostCapsuleCasts(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                      uint16_t maxHits, uint16_t mask, std::vector<CollisionHit>& scratch,
                      std::vector<msm2host::RayHit>& out, bool stairs) {
    const MaskedProbe mp(w, mask, stairs);
    w.capsule(gta(a), gta(b), radius, gta(move), mp.probe, maxHits, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(w, h, h.t * msm2host::length(move)));
}

void hostConvexCasts(const CollisionWorld& w, const std::vector<msm2host::Vec3>& pts, float radius, msm2host::Vec3 move,
                     uint16_t maxHits, uint16_t mask, std::vector<CollisionHit>& scratch,
                     std::vector<msm2host::RayHit>& out, bool stairs) {
    std::vector<Vec3> g;
    for (const msm2host::Vec3& p : pts) g.push_back(gta(p));
    const MaskedProbe mp(w, mask, stairs);
    w.convex(g.data(), int(g.size()), radius, gta(move), mp.probe, maxHits, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(w, h, h.t * msm2host::length(move)));
}

msm2host::Mat4 EngineWorld::entityTransform(int entity) {
    throw std::runtime_error("entity " + std::to_string(entity) + ": the engine has no moving entities yet");
}

}  // namespace tse
