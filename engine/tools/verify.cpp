// Loads an imported cache through the runtime reader and checks every cross-reference and buffer range:
// entities -> archetypes -> drawables -> models -> geoms -> vertices/indices, materials -> params -> textures -> texdata,
// archetypes -> collision bounds -> parts -> polys -> verts, ymaps, timecycle tables.
// Prints counts and one line per problem; exit code = number of problems (0 = the region loads without error).
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "tse/cache.h"
#include "tse/world.h"

using namespace tse;

static int problems = 0;
#define CHECK(cond, ...)                          \
    do {                                          \
        if (!(cond)) {                            \
            if (problems < 50) {                  \
                std::printf("PROBLEM: " __VA_ARGS__); \
                std::printf("\n");                \
            }                                     \
            problems++;                           \
        }                                         \
    } while (0)

int main(int argc, char** argv) {
    Cache c(argc > 1 ? argv[1] : "data/engine/cache");
    WorldView w(c, {});
    auto drawables = c.drawables.get<fmt::Drawable>("drawables");
    auto models = c.drawables.get<fmt::Model>("models");
    auto geoms = c.drawables.get<fmt::Geom>("geoms");
    auto materials = c.drawables.get<fmt::Material>("materials");
    auto params = c.drawables.get<fmt::Param>("params");
    auto values = c.drawables.get<std::array<float, 4>>("values");
    auto vertices = c.drawables.get<fmt::Vertex>("vertices");
    auto indices = c.drawables.get<uint16_t>("indices");
    auto textures = c.textures.get<fmt::Texture>("textures");
    auto texdata = c.textures.bytes("texdata");
    auto bounds = c.collision.get<fmt::Bound>("bounds");
    auto parts = c.collision.get<fmt::BoundPart>("parts");
    auto polys = c.collision.get<fmt::BoundPoly>("polys");
    auto verts = c.collision.get<Vec3>("verts");

    // world
    uint32_t inRegion = 0, inRegionDrawn = 0, noDrawable = 0, shadowOnly = 0, withCollision = 0;
    std::map<std::string, uint32_t> noDrawableNames;
    for (uint32_t i = 0; i < w.entities.size(); i++) {
        const auto& e = w.entities[i];
        CHECK(e.archetype < w.archetypes.size(), "entity %u archetype %u", i, e.archetype);
        CHECK(e.ymap < w.ymaps.size(), "entity %u ymap %u", i, e.ymap);
        CHECK(e.parent < 0 || static_cast<uint32_t>(e.parent) < w.entities.size(), "entity %u parent %d", i, e.parent);
        CHECK(std::isfinite(e.pos[0]) && std::isfinite(e.pos[1]) && std::isfinite(e.pos[2]), "entity %u position", i);
        float qn = e.rot[0] * e.rot[0] + e.rot[1] * e.rot[1] + e.rot[2] * e.rot[2] + e.rot[3] * e.rot[3];
        CHECK(std::fabs(qn - 1.0f) < 1e-3f, "entity %u quaternion norm %f", i, qn);
        const auto& a = w.archetypes[e.archetype];
        if (e.flags2 & fmt::EntInRegion) {
            inRegion++;
            if (a.drawable == fmt::kNone) {
                noDrawable++;
                noDrawableNames[c.world.str(a.name)]++;
            } else inRegionDrawn++;
            if (a.flags & archflag::ShadowOnly) shadowOnly++;
            if (a.collision != fmt::kNone) withCollision++;
        }
    }
    for (uint32_t i = 0; i < w.ymaps.size(); i++) {
        const auto& y = w.ymaps[i];
        CHECK(y.entityStart + y.entityCount <= w.entities.size(), "ymap %u entity range", i);
        for (uint32_t k = y.entityStart; k < y.entityStart + y.entityCount; k++) CHECK(w.entities[k].ymap == i, "ymap %u entity %u", i, k);
    }
    for (uint32_t i = 0; i < w.archetypes.size(); i++) {
        const auto& a = w.archetypes[i];
        CHECK(a.drawable == fmt::kNone || a.drawable < drawables.size(), "archetype %u drawable", i);
        CHECK(a.collision == fmt::kNone || a.collision < bounds.size(), "archetype %u collision", i);
        if (a.drawable != fmt::kNone) CHECK(drawables[a.drawable].hash == a.hash, "archetype %s drawable hash", c.world.str(a.name));
    }

    // drawables
    uint64_t tris = 0, nanUv = 0;  // NaN texcoords exist in the source vertex buffers (counted by the importer too)
    for (uint32_t i = 0; i < drawables.size(); i++) {
        const auto& d = drawables[i];
        CHECK(d.materialStart + d.materialCount <= materials.size(), "drawable %u materials", i);
        int levels = 0;
        for (int l = 0; l < 4; l++) {
            CHECK(d.modelStart[l] + d.modelCount[l] <= models.size(), "drawable %u lod %d models", i, l);
            if (d.modelCount[l]) levels++;
        }
        CHECK(levels > 0, "drawable %s has no models", c.drawables.str(d.name));
        for (int l = 0; l < 4; l++)
            for (uint32_t m = d.modelStart[l]; m < d.modelStart[l] + d.modelCount[l]; m++) {
                const auto& mo = models[m];
                CHECK(mo.geomStart + mo.geomCount <= geoms.size(), "model %u geoms", m);
                for (float f : mo.xform) CHECK(std::isfinite(f), "model %u transform", m);
                for (uint32_t g = mo.geomStart; g < mo.geomStart + mo.geomCount; g++) {
                    CHECK(geoms[g].material >= d.materialStart && geoms[g].material < d.materialStart + d.materialCount, "geom %u material outside its drawable", g);
                }
            }
    }
    for (uint32_t g = 0; g < geoms.size(); g++) {
        const auto& ge = geoms[g];
        CHECK(ge.vertexStart + ge.vertexCount <= vertices.size(), "geom %u vertex range", g);
        CHECK(ge.indexStart + ge.indexCount <= indices.size(), "geom %u index range", g);
        CHECK(ge.indexCount % 3 == 0, "geom %u index count %u", g, ge.indexCount);
        for (uint32_t k = ge.indexStart; k < ge.indexStart + ge.indexCount; k++) CHECK(indices[k] < ge.vertexCount, "geom %u index %u", g, indices[k]);
        for (uint32_t v = ge.vertexStart; v < ge.vertexStart + ge.vertexCount; v++) {
            CHECK(std::isfinite(vertices[v].pos[0]) && std::isfinite(vertices[v].pos[1]) && std::isfinite(vertices[v].pos[2]), "geom %u vertex %u position", g, v);
            if (!std::isfinite(vertices[v].uv0[0]) || !std::isfinite(vertices[v].uv0[1])) nanUv++;
        }
        tris += ge.indexCount / 3;
    }
    uint32_t texParams = 0, texResolved = 0, texUnresolved = 0, texNull = 0;
    for (uint32_t m = 0; m < materials.size(); m++) {
        const auto& ma = materials[m];
        CHECK(ma.paramStart + ma.paramCount <= params.size(), "material %u params", m);
        CHECK(ma.drawable < drawables.size(), "material %u drawable", m);
    }
    for (uint32_t p = 0; p < params.size(); p++) {
        const auto& pa = params[p];
        if (pa.type == fmt::ParamTexture) {
            texParams++;
            if (pa.texture == fmt::kTexUnresolved) texUnresolved++;
            else if (pa.texture == fmt::kTexNull) texNull++;
            else {
                texResolved++;
                CHECK(pa.texture < textures.size(), "param %u texture %u", p, pa.texture);
            }
        } else {
            CHECK(pa.valueStart + pa.valueCount <= values.size(), "param %u values", p);
        }
    }
    for (uint32_t t = 0; t < textures.size(); t++) {
        const auto& tx = textures[t];
        CHECK(tx.offset + tx.size <= texdata.size(), "texture %u data range", t);
        CHECK(tx.vkFormat != 0 && tx.width > 0 && tx.height > 0 && tx.mips > 0, "texture %u header", t);
    }

    // collision
    uint64_t colTris = 0;
    for (uint32_t b = 0; b < bounds.size(); b++) {
        const auto& bo = bounds[b];
        CHECK(bo.partStart + bo.partCount <= parts.size(), "bound %u parts", b);
        for (uint32_t pi = bo.partStart; pi < bo.partStart + bo.partCount; pi++) {
            const auto& p = parts[pi];
            if (p.type != fmt::PartGeometry) continue;
            CHECK(p.vertStart + p.vertCount <= verts.size() && p.polyStart + p.polyCount <= polys.size(), "part %u ranges", pi);
            for (uint32_t k = p.polyStart; k < p.polyStart + p.polyCount; k++) {
                const auto& q = polys[k];
                int nv = q.type == fmt::PolyTri ? 3 : q.type == fmt::PolyBox ? 4 : q.type == fmt::PolySphere ? 1 : 2;
                for (int v = 0; v < nv; v++) CHECK(q.v[v] < p.vertCount, "poly %u vertex %u >= %u", k, q.v[v], p.vertCount);
                if (q.type == fmt::PolyTri) colTris++;
            }
        }
    }

    // timecycle
    auto samples = c.timecycle.get<fmt::TcSample>("samples");
    auto regions = c.timecycle.get<uint32_t>("regions");
    auto vars = c.timecycle.get<uint32_t>("tcvars");
    auto weathers = c.timecycle.get<fmt::TcWeather>("weathers");
    auto tcv = c.timecycle.get<float>("tcvalues");
    auto mods = c.timecycle.get<fmt::TcMod>("mods");
    auto modvalues = c.timecycle.get<fmt::TcModValue>("modvalues");
    CHECK(tcv.size() == weathers.size() * regions.size() * vars.size() * samples.size(), "tcvalues size");
    for (const auto& m : mods) CHECK(m.valueStart + m.valueCount <= modvalues.size(), "mod %s values", c.timecycle.str(m.name));

    std::printf("entities %zu (in region+margin %u, LOD ancestors %zu), ymaps %zu, archetypes %zu\n", w.entities.size(), inRegion,
                w.entities.size() - inRegion, w.ymaps.size(), w.archetypes.size());
    std::printf("in-region entities with a drawable %u, without %u, shadow-only %u, with prop collision %u\n", inRegionDrawn, noDrawable,
                shadowOnly, withCollision);
    for (auto& [n, k] : noDrawableNames) std::printf("  no drawable: %s x%u\n", n.c_str(), k);
    std::printf("drawables %zu, models %zu, geoms %zu, vertices %zu, triangles %lu, materials %zu\n", drawables.size(), models.size(),
                geoms.size(), vertices.size(), static_cast<unsigned long>(tris), materials.size());
    std::printf("vertices with NaN uv0 in the source data: %lu\n", static_cast<unsigned long>(nanUv));
    std::printf("texture params %u: resolved %u, unresolved %u, empty %u; textures %zu, %.2f GiB\n", texParams, texResolved, texUnresolved,
                texNull, textures.size(), texdata.size() / 1073741824.0);
    std::printf("collision bounds %zu, parts %zu, polys %zu (triangles %lu), verts %zu\n", bounds.size(), parts.size(), polys.size(),
                static_cast<unsigned long>(colTris), verts.size());
    std::printf("timecycle: %zu weathers x %zu regions x %zu vars x %zu samples, %zu modifiers\n", weathers.size(), regions.size(),
                vars.size(), samples.size(), mods.size());
    std::printf("problems %d\n", problems);
    return problems;
}
