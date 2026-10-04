// Actual four-container settings startup; original full-startup comparison follows the runtime gate.
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2_heap.h"
#include "msm2/settings_source.h"
#include "msm2/assets.h"
#include "msm2/strings.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
}
int main() {
    try {
        const std::string gameDir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        tse::Msm2SettingsHost host(gameDir);
        Require(host.initializeSettings(),host.settings().parseFailure().c_str());
        auto& actual=host.settings();
        msm2::assets::SettingsSource source(host.image());
        const std::array<const char*,7> fields{"DynamicHeapTemplate","DDLHeapTemplate","AssetHeapTemplate","PhysicsHeapTemplate",
            "ComponentHeapTemplate","SoundBanksHeapTemplate","SoundHeapTemplate"};
        uint64_t budgets=0;
        for(const auto* field:fields) {
            const auto* heap=source.allocatorHeapTemplate(actual.allocator(),field);
            budgets+=actual.budget(static_cast<const char*>(msm2::RelativeData(heap)))!=0;
        }
        Require(actual.actorCapacity()>0 && actual.actorAssetCapacity()>0 && budgets,"actual Actor settings contain no usable capacities/budgets");
        std::printf("Actual Actor settings startup: full%zuB/capacities%d,%d/Limits%d/nonzero budgets%llu/notices%llu;real mode1 heap+OS synchronization+cold installed contexts,original comparison pending\n",
            source.text().size(),actual.actorCapacity(),actual.actorAssetCapacity(),Read<int32_t>(actual.memory().b+8),
            (unsigned long long)budgets,(unsigned long long)actual.warningCount());
    } catch(const std::exception& error) {
        std::fprintf(stderr,"settings startup failure: %s\n",error.what());return 1;
    }
}
