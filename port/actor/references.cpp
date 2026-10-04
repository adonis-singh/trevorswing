#include "msm2/actor.h"
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
bool BundleId(uint64_t id) {return (id>>56)==0xe0;}
}
//2964f50: bundle references hold only their authored id; other kinds retain manager+record+live id.
bool PlaceAssetReference(void* reference,uint64_t id,const char* name,uint32_t kind,
                         void* parent,void* origin,const AssetReferenceState& state,AssetReferenceServices& services) {
    auto* out=static_cast<uint8_t*>(reference);
    if(BundleId(id)) {
        void* bundle=state.bundleRecord;
        if(bundle && *static_cast<const uint8_t*>(bundle)==4) {
            if(void* entry=services.BundleEntry(bundle,uint32_t(id))) {
                if(services.AcquireBundle(entry,name,parent,origin)) {
                    Write(out+0x10,id);Write<uint64_t>(out+8,0);Write<uint64_t>(out,0);
                    return true;
                }
            }
        }
    } else if(id>>63) {
        void* manager=services.ManagerByKind(kind);
        if(manager && manager!=state.excludedManagers[0] && manager!=state.excludedManagers[1]) {
            if(void* record=services.AcquireRecord(manager,id,name,parent,origin)) {
                Write(out+8,record);Write(out,manager);
                Write(out+0x10,Read<uint64_t>(static_cast<const uint8_t*>(record)+8));
                return true;
            }
        }
    }
    Write<uint64_t>(out+0x10,0);Write<uint64_t>(out+8,0);Write<uint64_t>(out,0);
    return false;
}
void DestroyAssetReference(void* reference,const AssetReferenceState& state,AssetReferenceServices& services) {
    auto* out=static_cast<uint8_t*>(reference);
    const uint64_t id=Read<uint64_t>(out+0x10);
    if(BundleId(id)) {
        void* bundle=state.bundleRecord;
        if(bundle && *static_cast<const uint8_t*>(bundle)==4)
            if(void* entry=services.BundleEntry(bundle,uint32_t(Read<uint64_t>(out+0x10))))services.ReleaseBundle(entry);
    } else if(void* manager=Read<void*>(out)) {
        if(void* record=Read<void*>(out+8)) {
            const uint64_t identity=Read<uint64_t>(out+0x10);
            if(Read<uint64_t>(static_cast<const uint8_t*>(record)+8)==identity)services.ReleaseRecord(manager,record);
        }
    }
    Write<uint64_t>(out,0);Write<uint64_t>(out+8,0);Write<uint64_t>(out+0x10,0);
}
}  //namespace msm2::actor
