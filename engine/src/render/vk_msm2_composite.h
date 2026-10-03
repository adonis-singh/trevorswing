// Same-device native hero composition. Surface wrappers can borrow the renderer's persistent images (no ownership).
#pragma once
#include "vk_programs.h"
namespace tse::vk {
// After skin/G-buffer/deferred lighting, before world fog/post effects. Hardware depth must share a projection;
// copy worldDepth to hero G-buffer depth before drawing with HeroTargets::preserveDepth, then compose HDR here.
void compositeHero(Programs& gpu, Programs::Surface& nativeHdr, Programs::Surface& nativeDepth,
                   Programs::Surface& worldHdr, Programs::Surface& worldDepth, bool reversedDepth = false);
}  // namespace tse::vk
