// The asset managers' vf0 initializers (msm2::actor::InitializeAssetManager) against the intact originals: each
// manager is built by its native static initializer on the exe's own .data image, then the native vf0 and the port run
// from the same bytes with the same capacity. 2af4460 (permanent allocations, injected failures), 2af3ee0 (name
// deletes) and 2961000 (Acquire) are recorders; 2960ce0 and the rest run intact. Compared: the manager image, every
// allocation, the module statics the initializer writes, the call log and the result.
#include "msm2/asset_managers.h"
#include "pe.h"
#include <algorithm>
#include <cstdio>
#include <tuple>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
using namespace msm2::actor;
namespace {
uint64_t checks=0,rng=0x4d616e6167657273ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool v,const std::string& r){++checks;if(!v)throw std::runtime_error(r);}
ts::PeImage* exe;
alignas(64) std::vector<uint8_t> arena(1<<24);uint64_t front=0;
std::vector<std::string> events;int failAt=-1,allocations=0;
std::string Where(const void* p){
    const auto a=uintptr_t(p);
    if(a>=uintptr_t(arena.data())&&a<uintptr_t(arena.data())+arena.size())return "a+"+std::to_string(a-uintptr_t(arena.data()));
    if(a>=exe->base&&a<exe->base+exe->size)return "x+"+std::to_string(a-exe->base);
    return std::to_string(a);
}
MSABI void* NAlloc(uint64_t bytes,uint64_t alignment,const char* purpose){
    events.push_back("alloc "+std::to_string(bytes)+" "+std::to_string(alignment)+" "+(purpose?purpose:"<null>"));
    if(allocations++==failAt)return nullptr;
    if(bytes>0x100000)return nullptr;  // beyond the arena: an allocator failure (negative capacities wrap here)
    const uint64_t a=alignment?alignment:16;front=(front+a-1)&~(a-1);
    void* p=arena.data()+front;front+=bytes?bytes:1;
    for(uint64_t i=0;i<bytes;++i)static_cast<uint8_t*>(p)[i]=uint8_t(Random());
    return p;
}
MSABI void NDelete(void* p){events.push_back("delete "+Where(p));}
uint64_t acquireAnswer=0;
MSABI void* NAcquire(void* m,uint64_t id,void* consumer,const char* description,void* parent,const char* origin,int32_t policy){
    events.push_back("acquire "+Where(m)+" "+std::to_string(id)+" "+Where(consumer)+" "+Where(description)+" "+Where(parent)+" "+Where(origin)+" "+std::to_string(policy));
    return reinterpret_cast<void*>(acquireAnswer);
}
MSABI uint8_t NSection(void* s,uint32_t spin){events.push_back("section "+Where(s)+" "+std::to_string(spin));return 1;}
MSABI void NFree(void* a,void* b){events.push_back("free "+Where(a)+" "+Where(b));}
struct Port final : AssetManagerInitServices {
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("division");}
    void* AllocateAssetStorage(uint64_t b,uint32_t a,const char* p) override {return NAlloc(b,a,p);}
    void DeleteName(void* p) override {NDelete(p);}
    const char* Text(uint32_t rva) override {return reinterpret_cast<const char*>(exe->at(rva));}
    void* Identity(uint32_t rva) override {return exe->at(rva);}
    uint8_t* Global(uint32_t rva,uint32_t) override {return exe->at(rva);}
    void* Acquire(void* m,uint64_t id,void* c,const char* d,void* p,const char* o,int32_t pol) override {return NAcquire(m,id,c,d,p,o,pol);}
    bool InitializeSection(void* s,uint32_t spin) override {return NSection(s,spin);}
    void FreeHeap(void* a,void* b) override {NFree(a,b);}
} port;
MSABI int32_t NAtexit(void*){return 0;}
// The vf0s ported so far.
const std::vector<uint32_t> kPorted{0x2a76610,0x2db6fa0,0x2a086e0,0x2e35330,0x2d54560,0x29b2dc0,0x28f82f0,0x2bc1590,0x2982fa0,0x2aebd80};
// Globals each vf0 writes besides the manager and its allocations.
const std::map<uint32_t,std::vector<std::pair<uint32_t,uint32_t>>> kGlobals{{0x29b2dc0,{{0xbae3990,0x180}}},
    {0x28f82f0,{{0xba9ecf0,0x120},{0xba9ee10,0x148},{0xa0160e4,4}}},{0x2aebd80,{{0xbd51680,0x100}}}};
}  // namespace

int main(int argc,char** argv){
    try{
        const std::string home=std::getenv("HOME");
        auto image=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        image.patch_jump(0x50678b8,reinterpret_cast<void*>(NAtexit));
        image.patch_jump(0x2af4460,reinterpret_cast<void*>(NAlloc));
        image.patch_jump(0x2af3ee0,reinterpret_cast<void*>(NDelete));
        image.patch_jump(0x2961000,reinterpret_cast<void*>(NAcquire));
        image.patch_jump(0x3083310,reinterpret_cast<void*>(NSection));
        image.patch_jump(0x312c2f0,reinterpret_cast<void*>(NFree));
        std::vector<uint32_t> only;for(int i=1;i<argc;++i)only.push_back(uint32_t(std::stoul(argv[i],nullptr,16)));
        constexpr uint32_t kWindow=0x1100;
        uint64_t roots=0,failures=0;
        for(const auto& st:kAssetManagerStatics){
            const uint32_t vf0=uint32_t(image.ref<uint64_t>(st.vtable)-image.base);
            if(!only.empty()&&std::find(only.begin(),only.end(),vf0)==only.end())continue;
            if(std::find(kPorted.begin(),kPorted.end(),vf0)==kPorted.end())continue;
            uint8_t* m=image.at(st.rva);
            reinterpret_cast<void(MSABI*)()>(image.at(st.initializer))();
            const std::vector<uint8_t> constructed(m,m+kWindow);
            std::vector<std::vector<uint8_t>> globals;
            auto g=kGlobals.find(vf0);
            if(g!=kGlobals.end())for(auto [rva,n]:g->second)globals.emplace_back(image.at(rva),image.at(rva)+n);
            auto snapshotGlobals=[&]{std::vector<uint8_t> out;if(g!=kGlobals.end())for(auto [rva,n]:g->second)out.insert(out.end(),image.at(rva),image.at(rva)+n);return out;};
            auto restoreGlobals=[&]{if(g!=kGlobals.end()){size_t k=0;for(auto [rva,n]:g->second)std::memcpy(image.at(rva),globals[k++].data(),n);}};
            for(int trial=0;trial<300;++trial){
                const int32_t capacity=int32_t(Random()%7)-(trial%31==0?1:0);
                const int fail=Random()%4==0?int(Random()%4):-1;
                acquireAnswer=Random()%3?uintptr_t(arena.data()+0x800000+Random()%0x1000):0;
                const uint64_t seed=Random();
                auto run=[&](bool native){
                    std::memcpy(m,constructed.data(),kWindow);restoreGlobals();
                    front=0;rng=seed;events.clear();failAt=fail;allocations=0;
                    std::memset(arena.data(),0,0x200000);
                    bool r;
                    if(native)r=reinterpret_cast<uint8_t(MSABI*)(void*,int32_t)>(image.at(vf0))(m,capacity)!=0;
                    else r=InitializeAssetManager(vf0,m,capacity,port);
                    return std::make_tuple(r,std::vector<uint8_t>(m,m+kWindow),std::vector<uint8_t>(arena.begin(),arena.begin()+0x200000),snapshotGlobals(),events);
                };
                const auto a=run(true);const auto b=run(false);
                if(std::get<4>(a)!=std::get<4>(b)){const auto& e1=std::get<4>(a);const auto& e2=std::get<4>(b);size_t i=0;
                    while(i<e1.size()&&i<e2.size()&&e1[i]==e2[i])++i;
                    throw std::runtime_error("vf0 "+std::to_string(vf0)+" event "+std::to_string(i)+" native '"+(i<e1.size()?e1[i]:"<end>")+"' port '"+(i<e2.size()?e2[i]:"<end>")+"'");}
                Require(std::get<0>(a)==std::get<0>(b),"vf0 "+std::to_string(vf0)+" result");
                for(int k:{1,2,3}){
                    const auto& x=k==1?std::get<1>(a):k==2?std::get<2>(a):std::get<3>(a);
                    const auto& y=k==1?std::get<1>(b):k==2?std::get<2>(b):std::get<3>(b);
                    if(x!=y){size_t i=0;while(x[i]==y[i])++i;
                        char buf[160];std::snprintf(buf,sizeof buf,"vf0 %x %s byte +%zx native %02x port %02x",vf0,k==1?"manager":k==2?"arena":"globals",i,x[i],y[i]);
                        throw std::runtime_error(buf);}
                    ++checks;
                }
                ++roots;failures+=fail>=0;
            }
            std::memcpy(m,constructed.data(),kWindow);restoreGlobals();
            std::printf("  vf0 %x (kind %d): 300 roots\n",vf0,st.kind);
        }
        std::printf("asset managers: %llu vf0 roots (%llu with an injected allocation failure), %llu checks, 0 differences\n",
            (unsigned long long)roots,(unsigned long long)failures,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"asset managers: %s\n",e.what());return 1;}
}
