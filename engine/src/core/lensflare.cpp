#include "tse/lensflare.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "tse/cache.h"
#include "tse/simd.h"
#include "lifted/crt.h"

namespace tse {
namespace {
#include "lifted/runtime.h"

// These translations have no image state beyond the bindings below. G is used only for synthetic return slots.
uint64_t G(uint64_t rva) { return rva; }
struct Sink {
    alignas(16) uint8_t tls[0x16000]{};
    alignas(16) uint8_t context[0x470]{};
    FlareGeometry output;
    FlareBatch binding{0, 0, 4, 0xffffffff, 0, 1, {1, 1, 1, 1}, {0, 0, 0, 0}};
    std::array<uint64_t, 3> textures{};
    uint32_t expected = 0;
    bool active = false;
};
thread_local Sink* sink;
alignas(16) thread_local uint8_t flareTeb[0x60];
thread_local uint64_t flareTlsSlot;
thread_local uint32_t flareTlsIndex, flareTime;
thread_local float flareDt;
thread_local uint64_t flareDirections, flareRects;

// The device state save (0x30ee00) owns a copy of the context plus its original pointer at +0x460.
void hostStateSave(uint64_t dst) {
    std::memcpy(reinterpret_cast<void*>(dst), sink->context, 0x460);
    wr<uint64_t>(dst + 0x460, reinterpret_cast<uint64_t>(sink->context));
}
// Texture lifetime/bind restoration and shader matrix flushes belong to the drawing backend. Draw's vertices
// are already in clip space; the original installs identity world/view/projection for the entire flare pass.
void hostStateRestore(uint64_t) {}
void hostStateRelease(uint64_t) {}
void hostMatrix(uint64_t, uint64_t, int) {}
void hostMatrixFlush(uint64_t) {}
void hostShader(uint64_t) {}
void hostParams(uint64_t scale, uint64_t bias) {
    std::memcpy(sink->binding.scale.data(), reinterpret_cast<const void*>(scale), 16);
    std::memcpy(sink->binding.bias.data(), reinterpret_cast<const void*>(bias), 16);
}
void hostTexture(uint64_t texture) {
    sink->binding.texture = 0xffffffff;
    if (texture)
        for (uint32_t i = 0; i < sink->textures.size(); ++i)
            if (texture == sink->textures[i]) sink->binding.texture = i;
}
void hostIntensity(float value) { sink->binding.intensity = value; }
void hostBegin(uint64_t topology, uint64_t count) {
    if (sink->active) fatal("lens flare: nested primitive");
    sink->binding.first = static_cast<uint32_t>(sink->output.vertices.size());
    sink->binding.count = 0;
    sink->binding.topology = static_cast<uint32_t>(topology);
    sink->binding.screenSpace = 0;
    sink->expected = static_cast<uint32_t>(count);
    sink->active = true;
}
void hostVertex(float x, float y, float z) {
    if (!sink->active) fatal("lens flare: vertex outside a primitive");
    const uint64_t tls = reinterpret_cast<uint64_t>(sink->tls);
    sink->output.vertices.push_back({x, y, z, rd<float>(tls + 0x13950), rd<float>(tls + 0x13954), rd<uint32_t>(tls + 0x13944)});
    ++sink->binding.count;
}
void hostEnd() {
    if (!sink->active || sink->binding.count != sink->expected) fatal("lens flare: incomplete primitive");
    sink->output.batches.push_back(sink->binding);
    sink->active = false;
}
// 0x1c1f300 writes six vertices directly into the backend's quad stream. Inputs x/y are normalized screen
// coordinates; the drawing backend converts them to clip space (the strips already are there).
void hostQuad(LiftCpu& c) {
    const uint64_t sp = c.g[4];
    const float x0 = lane0(c.x[0]), y0 = lane0(c.x[1]), x1 = lane0(c.x[2]), y1 = lane0(c.x[3]);
    const float z = rd<float>(sp + 0x20), u0 = rd<float>(sp + 0x28), v0 = rd<float>(sp + 0x30);
    const float u1 = rd<float>(sp + 0x38), v1 = rd<float>(sp + 0x40);
    const uint32_t color = rd<uint32_t>(rd<uint64_t>(sp + 0x48));
    hostBegin(3, 6);  // RAGE 3 = triangle list, 4 = triangle strip
    sink->binding.screenSpace = 1;
    auto vertex = [&](float x, float y, float u, float v) {
        sink->output.vertices.push_back({x, y, z, u, v, color});
        ++sink->binding.count;
    };
    vertex(x0, y0, u0, v0); vertex(x0, y1, u0, v1); vertex(x1, y0, u1, v0);
    vertex(x1, y0, u1, v0); vertex(x0, y1, u0, v1); vertex(x1, y1, u1, v1);
    hostEnd();
}
#include "lensflare/b602b0.inc"
#include "lensflare/ccde50.inc"
}  // namespace

std::array<std::array<float, 4>, 176> lensFlareDirections() {
    alignas(16) std::array<std::array<float, 4>, 176> result{};
    fccde50::flareDirectionsInit(result.data(), static_cast<uint32_t>(result.size()));
    return result;
}
FlareGeometry lensFlareGeometry(FlareDraw& draw) {
    const uint8_t hero = draw.object[0x178];
    if (hero > 2 || draw.sourceType != 0 || draw.effects.size() > 0xffff || draw.rectangles.empty())
        fatal("lens flare: unsupported hero/source type or missing atlas");
    for (const auto& fx : draw.effects)
        if (fx[0x34] > 2 || fx[0x35] >= draw.rectangles.size()) fatal("lens flare: invalid texture/subgroup");
    Sink state;
    const auto directions = lensFlareDirections();
    sink = &state;
    // The original's thread state (2e97518 and gs:58): initialized, one render context, white immediate color.
    state.tls[0x638] = 1;
    wr<uint64_t>(reinterpret_cast<uint64_t>(state.tls) + 0x15c48, reinterpret_cast<uint64_t>(state.context));
    wr<uint32_t>(reinterpret_cast<uint64_t>(state.tls) + 0x13944, 0xffffffff);
    wr<float>(reinterpret_cast<uint64_t>(state.context) + 0x43c, draw.aspect);
    flareTlsIndex = 0;
    flareTlsSlot = reinterpret_cast<uint64_t>(state.tls);
    wr<uint64_t>(reinterpret_cast<uint64_t>(flareTeb) + 0x58, reinterpret_cast<uint64_t>(&flareTlsSlot));
    flareDt = draw.dt, flareTime = draw.timeMs;
    flareDirections = reinterpret_cast<uint64_t>(directions.data());
    flareRects = reinterpret_cast<uint64_t>(draw.rectangles.data());
    auto object = draw.object;  // preserve the asset object's original addresses; only the phase array mutates
    const uint64_t base = reinterpret_cast<uint64_t>(object.data());
    const size_t array = 0xb8 + 0x58 * hero;
    wr<uint64_t>(base + array, reinterpret_cast<uint64_t>(draw.effects.data()));
    wr<uint16_t>(base + array + 8, static_cast<uint16_t>(draw.effects.size()));
    for (uint32_t i = 0; i < state.textures.size(); ++i) {
        const uint64_t texture = draw.texturePresent[i] ? reinterpret_cast<uint64_t>(draw.textures[i].data()) : 0;
        state.textures[i] = texture ? rd<uint64_t>(texture + 0x30) : 0;
        wr<uint64_t>(base + 8 + i * 8, texture);
    }
    alignas(16) const auto screen = draw.screen;
    fb602b0::flareDraw(object.data(), draw.sourceType, &draw.color, draw.intensity, screen.data());
    if (state.active) fatal("lens flare: unterminated primitive");
    sink = nullptr;
    return std::move(state.output);
}
}  // namespace tse
