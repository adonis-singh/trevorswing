#include "msm2_permanent.h"
#include <stdexcept>

namespace tse {
Msm2Permanent::Msm2Permanent(msm2::settings::LinearHeap& header,
                           const msm2::settings::LinearHeapState& pages,Msm2Memory& memory)
    :header_(header),pages_(pages),memory_(memory) {}
Msm2Permanent::~Msm2Permanent() {Destroy();}
bool Msm2Permanent::Initialize(const char* name) {
    if(initialized_)throw std::logic_error("MSM2 permanent allocator is already initialized");
    if(!name)throw std::logic_error("MSM2 permanent allocator requires its installed name");
    // 2af3fcb..2af3ff2: exact first startup tuple; no configurable reserve or committed seed.
    initialized_=msm2::settings::InitializeLinearHeap(header_,0x7fc00000,0,0,8,name,nullptr,0,1,pages_,memory_);
    return initialized_;
}
void* Msm2Permanent::Allocate(uint64_t bytes,uint64_t alignment,const char* label) {
    if(!initialized_)throw std::logic_error("MSM2 permanent allocation requires InitAllocator");
    return msm2::settings::AllocateLinearHeap(header_,bytes,alignment,label,pages_,memory_);
}
void Msm2Permanent::Destroy() {
    if(initialized_) {
        msm2::settings::DestroyLinearHeap(header_,pages_,memory_);
        initialized_=false;
    }
}
} // namespace tse
