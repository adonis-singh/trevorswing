// The asset frame's static objects against the intact originals: the Zone manager's static constructor 283b00 and
// its atexit destructor 5291230, and the file-handle map's static constructor 2600c0. Each native run starts from
// the installed .data bytes with random bytes poked in; the port runs on a copy of the same starting bytes.
// Also the Localization manager's placement 2adbb50 (vf22 2adc0f0) over random DAT1 buffers.
#include "msm2/actor.h"
#include "msm2/asset_frame.h"
#include "msm2/asset_managers.h"
#include "msm2/asset_startup.h"
#include <algorithm>
#include "pe.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
using namespace msm2::actor;
namespace {
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x5a6f6e6553746174ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool v,const std::string& r){++checks;if(!v)throw std::runtime_error(r);}
ts::PeImage* exe;
std::vector<std::pair<uint64_t,uint64_t>> registered;  // atexit callback rva, image rva of the object
MSABI int32_t NAtexit(void* callback){registered.push_back({uint64_t(uintptr_t(callback))-exe->base,0});return int32_t(Random()%3)-1;}
struct Recorder final : ActorAssetManagerStaticServices {
    std::vector<std::pair<uint64_t,void*>> calls;int32_t result=0;
    int32_t RegisterDestructor(void* callback,void* manager) override {calls.push_back({uint64_t(uintptr_t(callback)),manager});return result;}
};
}  // namespace

int main(){
    try{
        const std::string home=std::getenv("HOME");
        auto image=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        image.patch_jump(0x50678b8,reinterpret_cast<void*>(NAtexit));
        uint8_t* zone=image.at(kZoneManagerRva);
        uint8_t* map=image.at(kFileHandleMapRva);
        const std::vector<uint8_t> installedZone(zone,zone+kZoneManagerBytes),installedMap(map,map+kFileHandleMapBytes);
        // The other 22 static asset managers: initializer (and the constructor it calls) and atexit destructor.
        uint64_t managerRoots=0;
        {
            constexpr uint32_t kWindow=0x1100;
            AssetManagerConstants constants{};std::memcpy(constants.modelDefaults.data(),image.at(0x5336fb0),16);
            constants.c108d70SubVtable=reinterpret_cast<void*>(image.base+0x82b66e0);
            for(const auto& st:kAssetManagerStatics){
                uint8_t* object=image.at(st.rva);
                const std::vector<uint8_t> installed(object,object+kWindow);
                for(int trial=0;trial<400;++trial){
                    const bool destroy=trial%2;
                    std::memcpy(object,installed.data(),kWindow);
                    for(int k=0;k<24;++k)object[Random()%kWindow]=uint8_t(Random());
                    std::vector<uint8_t> port(object,object+kWindow);
                    registered.clear();
                    if(!destroy){
                        const int32_t nativeResult=reinterpret_cast<int32_t(MSABI*)()>(image.at(st.initializer))();
                        Require(registered.size()==1&&registered[0].first==st.destructor,"initializer "+std::to_string(st.initializer)+" registers its destructor");
                        Recorder r;r.result=nativeResult;uint64_t slot=0;
                        const ActorAssetManagerStatic source{reinterpret_cast<void*>(image.base+st.vtable),reinterpret_cast<void*>(image.base+0x28a74a0),
                            reinterpret_cast<void*>(image.base+st.destructor),&slot};
                        Require(ConstructAssetManager(st,port.data(),source,constants,r)==nativeResult,"constructor result");
                        Require(r.calls.size()==1&&r.calls[0].first==image.base+st.destructor,"constructor registers its destructor");
                        std::memset(object+0x110,0,8);std::memset(port.data()+0x110,0,8);
                    } else {
                        reinterpret_cast<void(MSABI*)()>(image.at(st.destructor))();
                        DestroyAssetManager(st,port.data(),image.at(0x5d21080));
                    }
                    for(uint32_t i=0;i<kWindow;++i)if(object[i]!=port[i]){
                        char b[128];std::snprintf(b,sizeof b,"manager %x %s: byte +%x native %02x port %02x",st.rva,destroy?"destructor":"constructor",i,object[i],port[i]);
                        throw std::runtime_error(b);}
                    ++checks;++managerRoots;
                }
                std::memcpy(object,installed.data(),kWindow);
            }
        }
        // 2adbb50: DAT1 type, nine section lookups (3099fa0 over sorted 12-byte headers at +10), the record's +30..+77.
        uint64_t placed=0;
        for(int trial=0;trial<20000;++trial){
            constexpr uint32_t tags[9]{0xd540a903,0x6a58050,0xc43731b5,0xcd2cfe9,0xa4ea55b2,0xf80deeb4,0xb0653243,0x4d73cebd,0x70a382b8};
            alignas(16) std::vector<uint8_t> data(0x1000);for(auto& b:data)b=uint8_t(Random());
            std::vector<uint32_t> chosen;
            for(uint32_t t:tags)if(Random()%16)chosen.push_back(t);
            for(int k=int(Random()%4);k>0;--k)chosen.push_back(uint32_t(Random()));
            std::sort(chosen.begin(),chosen.end());chosen.erase(std::unique(chosen.begin(),chosen.end()),chosen.end());
            Write<uint32_t>(data.data(),4,Random()%8?0x97f26013u:uint32_t(Random()));
            Write<uint16_t>(data.data(),0xc,uint16_t(chosen.size()));
            for(size_t k=0;k<chosen.size();++k){
                Write<uint32_t>(data.data(),0x10+k*12,chosen[k]);
                Write<uint32_t>(data.data(),0x14+k*12,uint32_t(0x200+Random()%0xd00));
                Write<uint32_t>(data.data(),0x18+k*12,uint32_t(Random()%0x100));
            }
            std::vector<uint8_t> r1(0x78),r2;for(auto& b:r1)b=uint8_t(Random());r2=r1;
            const uint8_t a=reinterpret_cast<uint8_t(MSABI*)(void*,const void*)>(image.at(0x2adbb50))(r1.data(),data.data());
            const uint8_t b=PlaceLocalizationAsset(r2.data(),data.data());
            Require(a==b&&r1==r2,"2adbb50 trial "+std::to_string(trial));
            placed+=a;
        }
        for(int trial=0;trial<20000;++trial){
            const int op=trial%3;
            uint8_t* object=op==2?map:zone;const uint32_t bytes=op==2?kFileHandleMapBytes:kZoneManagerBytes;
            std::memcpy(object,(op==2?installedMap:installedZone).data(),bytes);
            for(int k=0;k<16;++k)object[Random()%bytes]=uint8_t(Random());
            std::vector<uint8_t> start(object,object+bytes),port=start;
            registered.clear();
            if(op==0){
                // 283b00 stores the address of its own stack slot at +110 (the initializer slot); the port takes the
                // caller's slot. Both are compared after masking that field.
                const int32_t nativeResult=reinterpret_cast<int32_t(MSABI*)()>(image.at(0x283b00))();
                Require(registered.size()==1&&registered[0].first==0x5291230,"283b00 registers 5291230");
                Recorder r;r.result=nativeResult;uint64_t slot=0;
                const ActorAssetManagerStatic source{reinterpret_cast<void*>(image.base+0x82bcc08),reinterpret_cast<void*>(image.base+0x28a74a0),
                    reinterpret_cast<void*>(image.base+0x5291230),&slot};
                const int32_t portResult=ConstructZoneManager(port.data(),source,r);
                Require(r.calls.size()==1&&r.calls[0].first==image.base+0x5291230&&r.calls[0].second==port.data(),"port registers 5291230");
                Require(portResult==nativeResult,"283b00 result");
                std::memset(object+0x110,0,8);std::memset(port.data()+0x110,0,8);
            } else if(op==1){
                reinterpret_cast<void(MSABI*)()>(image.at(0x5291230))();
                DestroyZoneManager(port.data(),image.at(0x5d21080));
            } else {
                reinterpret_cast<void(MSABI*)()>(image.at(0x2600c0))();
                Require(registered.size()==1&&registered[0].first==0x528ff80,"2600c0 registers 528ff80");
                ConstructFileHandleMap(port.data());
            }
            for(uint32_t i=0;i<bytes;++i)if(object[i]!=port[i]){
                char b[96];std::snprintf(b,sizeof b,"op %d: byte +%x native %02x port %02x",op,i,object[i],port[i]);throw std::runtime_error(b);}
            ++checks;
        }
        std::printf("asset statics: 20000 roots + %llu manager constructor/destructor roots + 20000 Localization placements (%llu placed), %llu checks, 0 differences\n",
            (unsigned long long)managerRoots,(unsigned long long)placed,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"asset statics: %s\n",e.what());return 1;}
}
