// The web shooter's fire animation on the hero (the user's note on clip 10: "trevors hands don't do the animation of webbing them up, they do like one
// movement and its a snap"), through the whole traversal on the rig of webshooter_host (ped_world.h): RB tapped at a ped 7 m ahead with a wall behind it.
// HeroWeaponStateFiring requests the fire animation of the hand it fires from (Dual_Fire_Right 0x7da387ea on layer 4, Dual_Fire_Left 0x10dfef3d on layer 3) and the
// hand's additive animation (Dual_Fire_Add_Right 0x6f82e31d, _Left 0x86524864) on the hero graph (port/state/weapon_firing_anim.cpp, 0x146f1c0 / 0x146f0e0), keeps
// them in the batch 0x1470990 and lets them go at their AllowEarlyTransitionEvent or at its OnExit 0x146ea70. Checked, per tap (the graph after each frame's step):
//   - the fire animation and its additive one are instances of the hero graph for several frames, in the layers the animset gives them, the hands taking turns
//     within a burst as the takes' do (dev/webshot-5: R L R / L R L / ..., state_weapon_firing_replay prints them);
//   - the fire animation's blend weight rises from 0 to 1 and falls again to 0 (the graph's crossfades over the class's blend times, not a cut);
//   - the hero's hand moves: the web hand's locator (igLoc_RT_webEnd / _LF_webEnd) relative to the chest changes by more than 5 cm over the shot.
// Usage: webfire_anim_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
#include <algorithm>

#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {

constexpr uint32_t kFire[2] = {0x10dfef3d, 0x7da387ea};  // Dual_Fire_Left, Dual_Fire_Right
constexpr uint32_t kAdd[2] = {0x86524864, 0x6f82e31d};   // Dual_Fire_Add_Left, Dual_Fire_Add_Right
constexpr int kLayer[2] = {3, 4};

// One instance of a fire animation on the hero graph: from the frame it first shows to the frame it is gone.
struct Play {
    uint32_t handle = 0;
    int hand = 0;  // 0 left, 1 right
    int first = -1, last = -1, toFull = -1;  // the frames it first shows, last shows, and first has weight 1
    float firstWeight = 0, lowest = 1;       // its weight when it first shows, and its lowest after the peak
    int layer = -1;
    float maxRate = 0, minRate = 99;  // its clock rate over its life: the fire event's time over the fire time at first, then the rest of the clip in PostFireDuration
    float maxMove = 0;  // the web hand relative to the chest: its largest distance from where it was on the frame before the play
};

std::vector<Play> Plays(const Result& r) {
    std::vector<Play> out;
    for (size_t f = 0; f < r.animFrames.size(); ++f)
        for (const Result::AnimFrame::Inst& in : r.animFrames[f].inst) {
            for (int h = 0; h < 2; ++h) {
                if (in.cls != kFire[h]) continue;
                auto it = std::find_if(out.begin(), out.end(), [&](const Play& p) { return p.handle == in.handle; });
                if (it == out.end()) {
                    Play p;
                    p.handle = in.handle, p.hand = h, p.first = int(f), p.firstWeight = in.weight, p.layer = in.layer;
                    out.push_back(p);
                    it = out.end() - 1;
                }
                it->last = int(f);
                it->maxRate = std::max(it->maxRate, in.rate), it->minRate = std::min(it->minRate, in.rate);
                if (in.weight >= 0.999f && it->toFull < 0) it->toFull = int(f);
            }
        }
    for (Play& p : out) {
        const Result::AnimFrame& before = r.animFrames[size_t(std::max(p.first - 1, 0))];
        const bool right = p.hand == 1;
        const Vec3 base = right ? before.handR - before.chest : before.handL - before.chest;
        for (int f = p.first; f < std::min(p.first + 40, int(r.animFrames.size())); ++f) {
            const Result::AnimFrame& a = r.animFrames[size_t(f)];
            const Vec3 d = (right ? a.handR - a.chest : a.handL - a.chest) - base;
            p.maxMove = std::max(p.maxMove, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z));
        }
    }
    return out;
}

void Scene(const char* const* argv, const char* name, int gap, int taps) {
    PedWorld w;
    w.ped[7].m = PedAt(0, 7);
    w.walls = {{{-3, 0, 8.0f}, {3, 4, 8.4f}}};
    Script sc;
    sc.frames = 60 + taps * gap + 300;
    for (int i = 0; i < taps; ++i) sc.rbTaps.push_back(60 + i * gap);
    const Result r = Run(argv, w, sc);
    Check(!r.threw, std::string(name) + ": no exception (" + r.what + ")");
    if (std::getenv("WEBFIRE_TRACE"))
        for (size_t f = 55; f < r.animFrames.size(); f += 1) {
            std::printf("      f%zu:", f);
            for (const Result::AnimFrame::Inst& in : r.animFrames[f].inst) std::printf(" [L%d %08x w%.2f ph%.2f rt%.2f fl%x]", in.layer, in.cls, in.weight, in.phase, in.rate, in.flags);
            {
                const Result::AnimFrame& a = r.animFrames[f];
                std::printf(" | WR(%.4f %.4f %.4f) WL(%.4f %.4f %.4f)", a.wristR.x, a.wristR.y, a.wristR.z, a.wristL.x, a.wristL.y, a.wristL.z);
                std::printf(" | BR(%.4f %.4f %.4f) BL(%.4f %.4f %.4f)", a.wristRBody.x, a.wristRBody.y, a.wristRBody.z, a.wristLBody.x, a.wristLBody.y, a.wristLBody.z);
            }
            std::printf("\n");
        }
    const std::vector<Play> plays = Plays(r);
    {  // the plugin's status field: "-" before the first tap, the hand and the weight (R0.17 .. R1.00) in it
        bool right = false, left = false;
        for (const Result::AnimFrame& a : r.animFrames) right |= a.fireStatus.find('R') != std::string::npos, left |= a.fireStatus.find('L') != std::string::npos;
        Check(r.animFrames[10].fireStatus == "-" && right && left, std::string(name) + ": the status line's fire_anim= shows the hands (\"" + r.animFrames[10].fireStatus + "\" before the taps)");
    }
    std::string hands;
    for (const Play& p : plays) hands += p.hand ? 'R' : 'L';
    Check(int(plays.size()) == taps, std::string(name) + ": one fire animation per tap (" + std::to_string(plays.size()) + " instances: " + hands + ")");
    for (size_t i = 0; i < plays.size(); ++i) {
        const Play& p = plays[i];
        const int press = 60 + int(i) * gap;
        const std::string what = std::string(name) + ", tap " + std::to_string(i + 1) + ": ";
        std::printf("      %s, tap %zu (press %d): %s hand, Dual_Fire on layer %d, first shown on frame %d at weight %.2f, full on %d, gone after %d; the hand moves %.3f m\n", name, i + 1, press,
                    p.hand ? "right" : "left", p.layer, p.first, p.firstWeight, p.toFull, p.last, p.maxMove);
        Check(p.first >= press && p.first <= press + 10, what + "the fire animation is requested within 10 frames of the press (frame " + std::to_string(p.first) + ")");
        Check(p.layer == kLayer[p.hand], what + "on the animset's layer " + std::to_string(kLayer[p.hand]));
        Check(p.firstWeight < 0.5f && p.toFull - p.first >= 4, what + "it blends in over frames (weight " + std::to_string(p.firstWeight).substr(0, 4) + ", full after " + std::to_string(p.toFull - p.first) + " frames)");
        Check(p.maxRate > 1.05f && p.minRate < (gap >= 40 ? 0.5f : 0.8f), what + "its rate follows the state: the rest of the clip plays in PostFireDuration from the shot's time, fast at first, then slowing (" + std::to_string(p.minRate).substr(0, 4) + " .. " + std::to_string(p.maxRate).substr(0, 4) + ")");
        // the timers' rate: DefaultFireAnimTime over the fire time (both 0.0333 in the install) on the frames before the shot's time, where the weights then take the clock
        {
            float first = 0;
            for (const Result::AnimFrame::Inst& in : r.animFrames[size_t(p.first + 1)].inst)
                if (in.handle == p.handle) first = in.rate;
            Check(std::fabs(first - 1.0f) < 0.001f, what + "the clip plays at rate 1 until the shot's time (" + std::to_string(first).substr(0, 5) + ")");
        }
        Check(p.maxMove > 0.05f, what + "the web hand moves relative to the chest (" + std::to_string(p.maxMove).substr(0, 5) + " m)");
        // MSM2's OnExit with the next state of its own class (0x146ea70, a re-entry) keeps the animations of the old state: it is replaced by the next fire animation of
        // its hand, or released with the last state's exit. A hand's animation that is neither (L in R L R) stays on the graph at the end of its clip (port/state/weapon_firing_anim.cpp).
        bool replaced = i + 1 == plays.size();
        for (size_t k = i + 1; k < plays.size(); ++k) replaced |= plays[k].hand == p.hand;
        if (replaced) Check(p.last < int(r.animFrames.size()) - 1, what + "it is gone before the run ends: blended out, not left on the graph (last on frame " + std::to_string(p.last) + ")");
        else std::printf("      %s: left on the graph at the end of its clip (replaced by no later animation of its hand)\n", what.c_str());
        // A re-entry (the next tap's Firing state) keeps the old state's animation (0x146ea70 with the next state of its own class): it is at full weight when the next one starts.
        if (i + 1 < plays.size() && gap < 30) {  // (at 40 frames the state has run its length and let its animation go)
            float w = -1;
            for (const Result::AnimFrame::Inst& in : r.animFrames[size_t(plays[i + 1].first + 3)].inst)
                if (in.handle == p.handle) w = in.weight;
            Check(w > 0.99f, what + "the old animation is kept at full weight three frames into the next tap's (" + std::to_string(w).substr(0, 4) + ")");
        }
        if (i > 0) Check(p.hand != plays[i - 1].hand, what + "the hands take turns within the burst (" + hands + "; the takes' bursts: R L R, L R L)");
    }
    // The last instance's weight falls to 0 over several frames (the state's OnExit lets it go: a blend out).
    if (!plays.empty()) {
        const Play& p = plays.back();
        int down = 0;
        for (int f = p.first; f <= p.last; ++f)
            if (r.animFrames[size_t(f)].weightOf(kFire[p.hand]) < 0.999f && f > p.toFull) ++down;
        Check(down >= 4, std::string(name) + ": the last fire animation blends out over " + std::to_string(down) + " frames");
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: webfire_anim_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    {  // The fire event (0xf1e15095) is in the stance 0 fire clips (Fire_Right_Full at 0.1 s), read from the installed clips; the web shooter's Dual_Fire clips (stance 3) have none, so the timers
       // take HeroGadgetConfig's DefaultFireAnimTime for it (rate 1 at fire time = the shot's time) and no clip has an AllowEarlyTransitionEvent (the take's +0x184 is 1e30).
        GraphSwingAnim anim(argv[2], std::string(argv[3]), "peter");
        const float full = anim.eventRange(anim.heroGraph().Probe(0x73c7b0c2), 0xf1e15095);
        std::printf("      Fire_Right_Full: fire event at %.4f s\n", full);
        Check(std::fabs(full - 0.1f) < 0.002f, "the fire event's time in a clip that has one is read from the install (Fire_Right_Full: 0.1 s)");
        for (const uint32_t cls : kFire) {
            const msm2::animgraph::Instance* in = anim.heroGraph().ByHandle(anim.heroGraph().Request(cls, -1.0f));
            const float fire = anim.eventRange(*in, 0xf1e15095), early = anim.eventRange(*in, 0x3bff28c9);
            std::printf("      %08x: layer %d, %.4f s long, fire event %.5f, allow-early %.5f\n", cls, in->layer, in->duration, fire, early);
            Check(!(fire > 0.0f) && !(early > 0.0f), "the Dual_Fire clips have neither a fire event nor an early transition");
        }
    }
    Scene(argv, "RB x 3, 40 frames apart", 40, 3);
    Scene(argv, "RB x 3, 18 frames apart (the takes')", 18, 3);
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}
