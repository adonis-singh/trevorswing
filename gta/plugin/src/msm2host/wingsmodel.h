// MSM2's web wings on Trevor: the drawable player_two_trevorswing/task_000_u of the trevorswing pack (Peter's
// hero_spiderman_webwings mesh skinned to Trevor's bones, its web texture with alpha under ped_alpha;
// gta/plugin/tools/webwings.py, anim/pack.py) worn as his component 9 (task) while the traversal shows MSM2's wings
// mesh (Output::wings: 0.3 s after the deploy, hidden on MSM2's exit timing). The drawable is preloaded as soon as the
// ped is seen and stays preloaded, so the swap never waits on streaming.
#pragma once

namespace msm2host {

class WingsModel {
 public:
    static constexpr int kComponent = 9;  // task
    // player_two's task drawables: task_000_u..task_007_u in streamedpeds_players.rpf, then the pack's.
    static constexpr int kDrawable = 8;
    static constexpr unsigned kModel = 0x9B810FA2;  // player_two: the pack adds the wings to Trevor's variations only
    // Every tick: wears the wings while shown, puts the component's previous drawable back when not. Michael and
    // Franklin have no wings drawable.
    void frame(int ped, bool shown);

 private:
    int ped_ = 0;
    bool shown_ = false;
    int restore_[3]{};  // drawable, texture, palette worn before the wings
};

}  // namespace msm2host
