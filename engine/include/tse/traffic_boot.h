// Full native traffic services backed by the retained boot dispatcher. No captured state or fixture services.
#pragma once
#include "tse/traffic.h"

namespace tse::traffic {
class BootTrafficServices final : public TrafficServices {
public:
    void call(LiftCpu& cpu, uint64_t target, bool import) final;
};

// Register the existing population worker bodies before boot creates native jobs. The supplied native
// services must outlive this scope. Join all guest workers before destruction; active removal is rejected.
class BootPopulationJobs {
public:
    explicit BootPopulationJobs(TrafficServices& services);
    ~BootPopulationJobs();
    BootPopulationJobs(const BootPopulationJobs&) = delete;
    BootPopulationJobs& operator=(const BootPopulationJobs&) = delete;
private:
    TrafficServiceScope services_;
};
} // namespace tse::traffic
