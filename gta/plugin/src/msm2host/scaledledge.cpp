#include "scaledledge.h"

#include "scaledledge_base.h"

namespace msm2host {

struct HostScaledLedge::Impl {
    alignas(16) st::ScaledLedgeProc p{};
    alignas(16) st::ScaledLedgeDriver d{};
    ScaledLedgeBase b;
    Impl(const LedgeGrabTuning& tuning, uint32_t type, float gravity, tslp::LedgeWorld& lw, float moverHeight,
         SwingAnim& a)
        : b(tuning, type, gravity, lw, moverHeight, a, p, d) {}
};

HostScaledLedge::HostScaledLedge(const LedgeGrabTuning& tuning, uint32_t overLedgeType, float heroGravity,
                                 tslp::LedgeWorld& ledges, float moverHeight, SwingAnim& anim)
    : m_(std::make_unique<Impl>(tuning, overLedgeType, heroGravity, ledges, moverHeight, anim)) {}

HostScaledLedge::~HostScaledLedge() = default;

void HostScaledLedge::enter(const st::ScaledLedgeJumpData& r, bool jump, const ScaledLedgeFrame& f,
                            ScaledLedgeCamera& cam) {
    ScaledLedgeBase& m = m_->b;
    m.frame(f, cam);
    m.jump = jump;
    m.reset();
    if (jump)
        st::ScaledLedgeJumpOnEnter(m.d, r, m.drv);
    else
        st::ScaledLedgeDriverOnEnter(m.d, r.d, m.drv);
    st::ScaledLedgeOnEnter(m.p, st::kScaledAnimToLedgeClass, r.d, m.proc);
}

ScaledLedgeExit HostScaledLedge::check(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam, ScaledLedgeExits& exits) {
    ScaledLedgeBase& m = m_->b;
    m.frame(f, cam);
    m.exits = &exits;
    m.exit = ScaledLedgeExit::None;
    const bool left = m.jump ? st::ScaledLedgeJumpCheckTransitions(m.d, m.overLedgeType, m.drv)
                             : st::ScaledLedgeCheckTransitions(m.d, m.overLedgeType, m.drv);
    if (!left) return ScaledLedgeExit::None;
    st::ScaledLedgeDriverOnExit(m.d, m.drv);
    st::ScaledLedgeOnExit(m.p, m.proc);
    return m.exit;
}

void HostScaledLedge::leave(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam, ScaledLedgeExits& exits) {
    ScaledLedgeBase& m = m_->b;
    m.frame(f, cam);
    m.exits = &exits;
    st::ScaledLedgeDriverOnExit(m.d, m.drv);
    st::ScaledLedgeOnExit(m.p, m.proc);
}

HostScaledLedge::Motion HostScaledLedge::motion(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam) {
    ScaledLedgeBase& m = m_->b;
    m.frame(f, cam);
    m.hits.clear();
    m.out = {{0.0f, 0.0f, 0.0f}, {f.hero.r[2].x, f.hero.r[2].y, f.hero.r[2].z}};
    st::ScaledLedgeDriverUpdateA(m.d, f.dt, m.drv);
    st::ScaledLedgeUpdate(m.p, f.dt, m.proc);
    st::ScaledLedgeDriverUpdateB(m.d, f.dt, m.drv);
    if (m.d.camMotion) st::ScaledLedgeCameraMotion(m.d, m.drv);
    return m.out;
}

uint32_t HostScaledLedge::beamAnim() const { return m_->b.beamAnim; }
bool HostScaledLedge::beamTimed() const { return m_->b.beamTimed; }
const st::LedgeVaultData& HostScaledLedge::ledgeVault() const { return m_->b.vault; }
const st::OverLedgeData& HostScaledLedge::overLedge() const { return m_->b.overLedge; }
const ScaledLedgeTrackerBlend& HostScaledLedge::trackerBlend() const { return m_->b.blend; }
const st::ScaledLedgeJumpData& HostScaledLedge::request() const { return m_->b.req; }

}  // namespace msm2host
