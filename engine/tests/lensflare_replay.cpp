// Recorded CLensFlare::Draw geometry vs the translated function, including the mutable FX phases.
// Usage: tse_lensflare_replay <GTA recording dir>...
#include <array>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "tse/cache.h"
#include "tse/lensflare.h"

namespace {
const ts::Dump* optional(const ts::Recording& rec, const ts::CallRecord* c, const std::string& label) {
    for (const auto& def : rec.hooks.at(c->hook).dumps)
        if (def.phase == c->phase && def.label == label)
            for (const auto& dump : c->dumps)
                if (dump.id == def.id) return dump.ok ? &dump : nullptr;
    return nullptr;
}
std::span<const uint8_t> dump(const ts::Recording& rec, const ts::CallRecord* c, const std::string& label) {
    const ts::Dump* d = optional(rec, c, label);
    if (!d) tse::fatal("lens flare replay: missing/unreadable " + label);
    return d->data;
}
const ts::Regs& regs(const ts::Recording& rec, const ts::CallRecord* c) {
    return *reinterpret_cast<const ts::Regs*>(dump(rec, c, "regs").data());
}
std::span<const uint8_t> bytes(const void* p, size_t size) { return {static_cast<const uint8_t*>(p), size}; }
}
int main(int argc, char** argv) {
    if (argc < 2) tse::fatal("usage: tse_lensflare_replay <GTA recording dir>...");
    ts::Checker ck{"lensflare_geometry"};
    uint64_t draws = 0, batches = 0, vertices = 0;
    const auto directions = tse::lensFlareDirections();
    for (int a = 1; a < argc; ++a) {
        const auto rec = ts::Recording::load(argv[a], {"flare_draw", "flare_primitive", "flare_vertex", "flare_end",
                                                      "flare_quad", "flare_params", "flare_intensity", "flare_texture"});
        for (const ts::Call& c : rec.calls("flare_draw")) {
            tse::FlareDraw in;
            const auto object = c.pre_dump("flare");
            if (object.size() != in.object.size()) tse::fatal("lens flare replay: old draw layout; retake with current --flare spec");
            std::memcpy(in.object.data(), object.data(), object.size());
            const uint8_t hero = in.object[0x178];
            if (hero > 2) tse::fatal("lens flare replay: invalid hero");
            const uint16_t n = ts::at<uint16_t>(object, 0xc0 + hero * 0x58);
            const auto effects = c.pre_dump("effects");
            if (effects.size() < n * 0x3c) tse::fatal("lens flare replay: incomplete FX array");
            in.effects.resize(n);
            std::memcpy(in.effects.data(), effects.data(), n * 0x3c);
            const auto rectangles = c.pre_dump("rectangles");
            in.rectangles.resize(rectangles.size() / 16);
            std::memcpy(in.rectangles.data(), rectangles.data(), rectangles.size());
            for (uint32_t t = 0; t < 3; ++t) {
                in.texturePresent[t] = ts::at<uint64_t>(object, 8 + 8 * t) != 0;
                if (in.texturePresent[t]) {
                    const auto texture = c.pre_dump("tex" + std::to_string(t));
                    std::memcpy(in.textures[t].data(), texture.data(), in.textures[t].size());
                }
            }
            std::memcpy(in.screen.data(), c.pre_dump("light").data(), 16);
            in.color = ts::at<uint32_t>(c.pre_dump("color"), 0);
            in.sourceType = uint32_t(c.pre_regs().rdx);
            in.intensity = c.pre_regs().xmm_f(3);
            in.dt = ts::at<float>(c.pre_dump("dt"), 0);
            in.timeMs = ts::at<uint32_t>(c.pre_dump("render_time"), 0);
            in.aspect = ts::at<float>(c.pre_dump("context"), 0x43c);
            const uint64_t frame = c.frame;
            ck.eq_bytes(bytes(directions.data(), sizeof directions), c.pre_dump("directions"), "direction recurrence", frame);
            const auto got = tse::lensFlareGeometry(in);
            ck.eq_bytes(bytes(in.effects.data(), in.effects.size() * 0x3c), c.post_dump("effects").first(n * 0x3c), "FX phases", frame);
            size_t b = 0, v = 0;
            bool active = false;
            tse::FlareBatch binding{0, 0, 4, 0xffffffff, 0, 1, {1, 1, 1, 1}, {0, 0, 0, 0}};
            auto begin = [&](uint32_t topology, uint32_t count, uint32_t screen) {
                if (active || b >= got.batches.size()) tse::fatal("lens flare replay: primitive count mismatch");
                const auto& want = got.batches[b];
                ck.eq_u32(want.topology, topology, "topology", frame);
                ck.eq_u32(want.count, count, "batch count", frame);
                ck.eq_u32(want.screenSpace, screen, "coordinate space", frame);
                ck.eq_u32(want.texture, binding.texture, "texture", frame);
                ck.eq_f32(want.intensity, binding.intensity, "intensity", frame);
                ck.eq_bytes(bytes(want.scale.data(), 16), bytes(binding.scale.data(), 16), "shader scale", frame);
                ck.eq_bytes(bytes(want.bias.data(), 16), bytes(binding.bias.data(), 16), "shader bias", frame);
                v = want.first;
                active = true;
            };
            auto vertex = [&](tse::FlareVertex want) {
                if (!active || v >= got.vertices.size()) tse::fatal("lens flare replay: vertex outside primitive");
                ck.eq_bytes(bytes(&got.vertices[v], sizeof want), bytes(&want, sizeof want), "vertex xyz/uv/color", frame);
                ++v; ++vertices;
            };
            auto end = [&]() {
                if (!active) tse::fatal("lens flare replay: end outside primitive");
                ck.eq_u32(uint32_t(v), got.batches[b].first + got.batches[b].count, "completed vertices", frame);
                ++b; ++batches; active = false;
            };
            for (size_t j = size_t(c.pre - rec.records.data()) + 1; &rec.records[j] != c.post; ++j) {
                const auto& cr = rec.records[j];
                if (cr.tid != c.pre->tid || cr.phase != 0) continue;
                const auto& name = rec.hooks.at(cr.hook).name;
                if (name == "flare_params") {
                    std::memcpy(binding.scale.data(), dump(rec, &cr, "scale").data(), 16);
                    std::memcpy(binding.bias.data(), dump(rec, &cr, "bias").data(), 16);
                } else if (name == "flare_intensity") binding.intensity = regs(rec, &cr).xmm_f(0);
                else if (name == "flare_texture") {
                    const uint64_t texture = regs(rec, &cr).r8;
                    binding.texture = 0xffffffff;
                    if (texture) for (uint32_t t = 0; t < 3; ++t)
                        if (in.texturePresent[t] && texture == ts::at<uint64_t>(bytes(in.textures[t].data(), 0x38), 0x30)) binding.texture = t;
                } else if (name == "flare_primitive") {
                    const auto& r = regs(rec, &cr);
                    begin(uint32_t(r.rcx), uint32_t(r.rdx), 0);
                } else if (name == "flare_vertex") {
                    if (!active) tse::fatal("lens flare replay: unclassified immediate vertex in draw");
                    const auto& r = regs(rec, &cr);
                    const auto attr = dump(rec, &cr, "attrs");
                    vertex({r.xmm_f(0), r.xmm_f(1), r.xmm_f(2), ts::at<float>(attr, 0x18), ts::at<float>(attr, 0x20), ts::at<uint32_t>(attr, 0x10)});
                } else if (name == "flare_end") end();
                else if (name == "flare_quad") {
                    const auto& r = regs(rec, &cr);
                    const auto attr = dump(rec, &cr, "attrs");
                    const float x0 = r.xmm_f(0), y0 = r.xmm_f(1), x1 = r.xmm_f(2), y1 = r.xmm_f(3);
                    const float z = ts::at<float>(attr, 0), u0 = ts::at<float>(attr, 8), v0 = ts::at<float>(attr, 16);
                    const float u1 = ts::at<float>(attr, 24), v1 = ts::at<float>(attr, 32);
                    const uint32_t color = ts::at<uint32_t>(dump(rec, &cr, "color"), 0);
                    begin(3, 6, 1);
                    vertex({x0, y0, z, u0, v0, color}); vertex({x0, y1, z, u0, v1, color}); vertex({x1, y0, z, u1, v0, color});
                    vertex({x1, y0, z, u1, v0, color}); vertex({x0, y1, z, u0, v1, color}); vertex({x1, y1, z, u1, v1, color});
                    end();
                }
            }
            if (active) tse::fatal("lens flare replay: incomplete recorded batch");
            ck.eq_u32(uint32_t(b), uint32_t(got.batches.size()), "draw batch count", frame);
            ++draws;
        }
    }
    std::printf("%llu draws, %llu batches, %llu vertices\n", (unsigned long long)draws, (unsigned long long)batches, (unsigned long long)vertices);
    if (!draws) tse::fatal("lens flare replay: no complete draws");
    return ck.report();
}
