#include "wingsmodel.h"

#include <stdexcept>
#include <string>

#include "natives.h"

namespace msm2host {

void WingsModel::frame(int ped, bool shown) {
    if (ENTITY::GET_ENTITY_MODEL(ped) != kModel) return;
    if (ped != ped_) {
        const int n = PED::GET_NUMBER_OF_PED_DRAWABLE_VARIATIONS(ped, kComponent);
        if (n != kDrawable + 1)
            throw std::runtime_error("player ped has " + std::to_string(n) + " task drawables, the web wings are drawable " +
                                     std::to_string(kDrawable) + " (trevorswing pack, anim/pack.py)");
        PED::SET_PED_PRELOAD_VARIATION_DATA(ped, kComponent, kDrawable, 0);
        ped_ = ped;
        shown_ = false;
    }
    if (shown == shown_) return;
    if (shown) {
        restore_[0] = PED::GET_PED_DRAWABLE_VARIATION(ped, kComponent);
        restore_[1] = PED::GET_PED_TEXTURE_VARIATION(ped, kComponent);
        restore_[2] = PED::GET_PED_PALETTE_VARIATION(ped, kComponent);
        PED::SET_PED_COMPONENT_VARIATION(ped, kComponent, kDrawable, 0, 0);
    } else {
        PED::SET_PED_COMPONENT_VARIATION(ped, kComponent, restore_[0], restore_[1], restore_[2]);
    }
    shown_ = shown;
}

}  // namespace msm2host
