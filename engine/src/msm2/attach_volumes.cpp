#include "attach_volumes.h"

#include <cstring>
#include <stdexcept>

namespace tse {

Msm2AttachVolumes::Msm2AttachVolumes(Module& module, const std::string& tsvolPath) {
    volumes_.load(tsvolPath);
    const uint64_t db = reinterpret_cast<uint64_t>(module.at(kDatabase));
    uint32_t frame;
    std::memcpy(&frame, module.at(kFrame), 4);
    for (uint32_t i = 0; i < volumes_.count(); ++i) {
        const tsvol::Record& r = volumes_.records()[i];
        const uint64_t slot = module.call(kInsert, {db, reinterpret_cast<uint64_t>(&r),
                                                    reinterpret_cast<uint64_t>(r.center), frame});
        if (slot != i)
            throw std::runtime_error("attach volume " + std::to_string(i) + " went to slot " + std::to_string(slot) +
                                     " of the SwingHintVolume database (0xffff: full or not initialized)");
    }
}

}  // namespace tse
