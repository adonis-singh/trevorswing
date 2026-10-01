// Vehicle models from vehmodels.tsc: body and parts (wheels) posed on the CPU into world-space meshes, which the
// renderer draws with their drawables.tsc materials (as the player ped).
#include <cmath>

#include "tse/vehicle.h"

namespace tse::veh {

VehicleModels::VehicleModels(const Cache& cache, const std::string& path)
    : cache_(cache), file_(path), models_(file_.get<fmt::Model>("models")), parts_(file_.get<fmt::Part>("parts")) {}

int VehicleModels::find(const std::string& name) const {
    for (size_t i = 0; i < models_.size(); i++)
        if (name == file_.str(models_[i].name)) return static_cast<int>(i);
    tse::fatal("vehicle model not imported: " + name);
}

namespace {

void emit(const Cache& cache, uint32_t drawable, const Mat34& toWorld, bool useModelXform, std::vector<SkinnedMesh>& out) {
    auto drawables = cache.drawables.get<tse::fmt::Drawable>("drawables");
    auto models = cache.drawables.get<tse::fmt::Model>("models");
    auto geoms = cache.drawables.get<tse::fmt::Geom>("geoms");
    auto verts = cache.drawables.get<tse::fmt::Vertex>("vertices");
    auto idx = cache.drawables.get<uint16_t>("indices");
    const auto& d = drawables[drawable];
    for (uint32_t mi = d.modelStart[0]; mi < d.modelStart[0] + d.modelCount[0]; mi++) {
        const auto& mo = models[mi];
        Mat34 m = useModelXform ? toWorld * Mat34::from(mo.xform) : toWorld;
        auto rot = [&](float x, float y, float z) {
            Vec3 r{m.m[0] * x + m.m[1] * y + m.m[2] * z, m.m[4] * x + m.m[5] * y + m.m[6] * z, m.m[8] * x + m.m[9] * y + m.m[10] * z};
            float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
            return l > 0 ? Vec3{r.x / l, r.y / l, r.z / l} : r;
        };
        for (uint32_t gi = mo.geomStart; gi < mo.geomStart + mo.geomCount; gi++) {
            const auto& g = geoms[gi];
            SkinnedMesh& sm = out.emplace_back();
            sm.material = g.material;
            sm.idx.assign(idx.begin() + g.indexStart, idx.begin() + g.indexStart + g.indexCount);
            sm.verts.resize(g.vertexCount);
            for (uint32_t v = 0; v < g.vertexCount; v++) {
                const tse::fmt::Vertex& src = verts[g.vertexStart + v];
                tse::fmt::Vertex& o = sm.verts[v];
                o = src;
                Vec3 p = m.apply({src.pos[0], src.pos[1], src.pos[2]});
                o.pos[0] = p.x, o.pos[1] = p.y, o.pos[2] = p.z;
                Vec3 n = rot(src.nrm[0] / 32767.0f, src.nrm[1] / 32767.0f, src.nrm[2] / 32767.0f);
                o.nrm[0] = static_cast<int16_t>(std::lround(n.x * 32767)), o.nrm[1] = static_cast<int16_t>(std::lround(n.y * 32767)),
                o.nrm[2] = static_cast<int16_t>(std::lround(n.z * 32767));
                Vec3 t = rot(src.tan[0] / 127.0f, src.tan[1] / 127.0f, src.tan[2] / 127.0f);
                o.tan[0] = static_cast<int8_t>(std::lround(t.x * 127)), o.tan[1] = static_cast<int8_t>(std::lround(t.y * 127)),
                o.tan[2] = static_cast<int8_t>(std::lround(t.z * 127));
            }
        }
    }
}

}  // namespace

void VehicleModels::pose(int model, const Mat34& world, std::span<const Mat34> delta, std::vector<SkinnedMesh>& out) const {
    const auto& md = models_[model];
    emit(cache_, md.body, world, true, out);
    auto ps = parts(model);
    for (size_t i = 0; i < ps.size(); i++) {
        Mat34 rest = Mat34::from(ps[i].xform);
        Mat34 t = Mat34::identity(), r = rest;
        t.m[3] = rest.m[3], t.m[7] = rest.m[7], t.m[11] = rest.m[11];
        r.m[3] = r.m[7] = r.m[11] = 0;
        Mat34 local = delta.empty() ? rest : t * delta[i] * r;
        emit(cache_, ps[i].drawable, world * local, false, out);
    }
}

}  // namespace tse::veh
