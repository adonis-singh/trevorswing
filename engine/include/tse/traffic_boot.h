// Full native traffic services backed by the retained boot dispatcher. No captured state or fixture services.
#pragma once
#include "tse/traffic.h"

namespace tse::traffic {
class BootTrafficServices final : public TrafficServices {
public:
    void call(LiftCpu& cpu, uint64_t target, bool import) final;
};
} // namespace tse::traffic
