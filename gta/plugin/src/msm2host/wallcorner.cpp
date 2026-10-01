// HostWallCorner (wallcorner.h).
#include "wallcorner.h"

#include <cstring>
#include <vector>

namespace msm2host {

namespace wcn = msm2::wallcorner;
namespace wp = msm2::wallprobe;

namespace {

struct Group final : wcn::RayGroup {
    Vec3 from[16], to[16];
    void get(int j, Vec3* f, Vec3* t) override { *f = from[j], *t = to[j]; }
    void set(int j, const Vec3& f, const Vec3& t) override { from[j] = f, to[j] = t; }
};

struct CornerWorld final : wcn::World {
    const WallCornerFrame& f;
    WallProbeWorld& pw;
    struct Batch {
        Vec3 from[16], to[16];
        uint64_t user;
        wp::Filter filter;
    };
    std::vector<Batch> batches;

    CornerWorld(const WallCornerFrame& fr, WallProbeWorld& w) : f(fr), pw(w) {}

    bool macroOn() override { return f.crawling; }
    void schedule(bool) override {}
    uint32_t frame() override { return f.frame; }
    Mat4 actorMatrix() override { return f.actor; }
    float moverRadius() override { return f.radius; }
    float moverHeight() override { return f.height; }
    bool actorQuery() override { return false; }
    bool hasMover() override { return f.surface != nullptr; }
    bool moverSurface(int row, int col, Vec3* n) override {
        const msm2::wallcrawl::ProbeHit& h = f.surface->hits[row * 8 + col];
        if (!h.valid) return false;
        *n = h.normal;
        return true;
    }
    uint32_t ray(const Vec3& from, const Vec3& to, const wp::Filter& fl) override { return pw.ray(from, to, fl, 0); }
    uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const wp::Filter& fl) override {
        return pw.sweep(from, to, radius, fl);
    }
    uint32_t capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move, const wp::Filter& fl) override {
        return pw.capsule(a, b, radius, move, fl);
    }
    void rayBatch(const Vec3* from, const Vec3* to, uint64_t user, uint32_t* out, const wp::Filter& fl) override {
        Batch& b = batches.emplace_back();
        std::memcpy(b.from, from, sizeof b.from);
        std::memcpy(b.to, to, sizeof b.to);
        b.user = user;
        b.filter = fl;
        for (int j = 0; j < 16; j++) out[j] = wcn::kNoProbe;
    }
    wp::HitList* take(uint32_t& h) override { return pw.result(h); }
    wp::HitList* peek(uint32_t h) override { return pw.result(h); }
    void release(uint32_t& h) override { h = wcn::kNoProbe; }
    uint32_t entity(wp::HitList* r, int i) override { return r->hits[i].entity & 0xffffff; }
    bool noCrawl(const Vec3&, const Vec3&) override { return false; }
};

}  // namespace

HostWallCorner::HostWallCorner() : h_(std::make_unique<wcn::Hunter>()) { reset(); }

void HostWallCorner::reset() {
    std::memset(h_.get(), 0, sizeof *h_);
    const uint32_t id = 1;
    std::memcpy(h_->component + 0x1c, &id, 4);
    wcn::construct(*h_);
    h_->maxAngleDeg = 40.0f;  // .data 0x99c1874; dev/wallcorner-1 from its first frame
    scheduled_ = false;
}

void HostWallCorner::begin(const WallCornerFrame& f, WallProbeWorld& w) {
    f_ = f;
    CornerWorld cw(f_, w);
    scheduled_ = h_->on;
    wcn::update0(*h_, cw, 0.0f);
    if (scheduled_) wcn::update1(*h_, cw);
}

void HostWallCorner::issue(WallProbeWorld& w) {
    if (!scheduled_) return;
    CornerWorld cw(f_, w);
    wcn::update2(*h_, cw);
    for (const CornerWorld::Batch& b : cw.batches) {
        Group g;
        std::memcpy(g.from, b.from, sizeof g.from);
        std::memcpy(g.to, b.to, sizeof g.to);
        for (int j = 0; j < 16; j++) {
            uint32_t h = w.ray(g.from[j], g.to[j], b.filter, 0);
            const wp::HitList* l = w.result(h);
            wcn::BatchHit hit{};
            int count = 0;
            if (l) {
                const wp::Hit& x = l->hits[0];
                hit.pos = {x.pos.x, x.pos.y, x.pos.z, 0.0f};
                hit.normal = {x.normal.x, x.normal.y, x.normal.z, 0.0f};
                count = l->count;
            }
            if (!wcn::batch_callback(*h_, b.user, j, &hit, count, g)) break;
        }
    }
}

void HostWallCorner::end(WallProbeWorld& w) {
    if (!scheduled_) return;
    CornerWorld cw(f_, w);
    wcn::update3(*h_, cw);
}

}  // namespace msm2host
