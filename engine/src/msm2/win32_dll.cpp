// DLLs the program loads as Windows code, translated (port/lifted module.sh): Wine's builtin msvcp140.dll, as the
// shipped game runs under GE-Proton. The image is mapped into the process (relocated), its imports bound to the
// platform's handlers (thunks in its import table), its exports the exe's imports of it (the exe's import table
// holds their addresses, data exports included; calls run the translation), and its DllMain runs before the exe's
// entry point (process attach) and around each thread (thread attach/detach unless DisableThreadLibraryCalls).
#include "win32.h"
#include "../game/msm2_process.h"
#include <cstring>
#include <fstream>
#include <sys/mman.h>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace tse {
namespace {
template<class T> T At(const uint8_t* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Put(uint8_t* p,T v) {std::memcpy(p,&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::string Lower(std::string s) {for(char& ch:s)if(ch>='A'&&ch<='Z')ch=char(ch-'A'+'a');return s;}
std::string Hex(uint64_t v) {char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}

// The translated module's view of the platform: its own imports and hooks, everything else the program's.
struct ModulePlatform final : msm2::lifted::Platform {
    Msm2Win32& w;
    Msm2Win32::PeModule& m;
    ModulePlatform(Msm2Win32& win,Msm2Win32::PeModule& module):w(win),m(module) {}
    void Import(msm2::lifted::Cpu& c,uint32_t slot,uint64_t entryRsp) override {
        auto it=m.imports.find(slot);
        if(it==m.imports.end())Stop(m.name+": import slot "+Hex(slot)+" outside its import table");
        w.callHandler(it->second,c,entryRsp);
    }
    void Hook(msm2::lifted::Cpu& c,uint32_t rva,uint64_t entryRsp) override {w.callHandler(m.name+"!"+Hex(rva),c,entryRsp);}
    uint8_t* Teb() override {return w.Teb();}
    bool Foreign(msm2::lifted::Cpu& c,uint64_t site,uint64_t address) override {
        // the exe's code (a virtual function of a class the exe derives), then any other module or the platform;
        // an address of this module its translation does not hold is no function of it
        if(address>=m.base&&address-m.base<m.bytes)
            Stop(m.name+": a call at "+Hex(site)+" to "+Hex(address-m.base)+", not a function of its translation");
        if(address>=w.moduleBase()&&address-w.moduleBase()<w.image().bytes()) {
            msm2::lifted::Program().Call(c,uint32_t(address-w.moduleBase()));
            return true;
        }
        return w.Foreign(c,site,address);
    }
    void Cpuid(uint64_t* g) override {w.Cpuid(g);}
    uint64_t Rdtsc() override {return w.Rdtsc();}
    [[noreturn]] void BadTarget(uint64_t site,uint64_t address) override {
        Stop(m.name+": a call at "+Hex(site)+" to "+Hex(address)+" outside its translation");
    }
};
}  // namespace

uint64_t Msm2Win32::PeModule::exportAddress(const std::string& symbol) const {
    auto it=exports.find(symbol);
    return it==exports.end()?0:base+it->second;
}

Msm2Win32::PeModule& Msm2Win32::loadPeModule(const std::string& name,const std::string& pePath,const std::string& libPath) {
    std::ifstream f(pePath,std::ios::binary);
    if(!f)Stop("the DLL "+pePath);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    const uint8_t* d=file.data();
    const uint32_t nt=At<uint32_t>(d+0x3c);
    const uint16_t sections=At<uint16_t>(d+nt+6),optional=At<uint16_t>(d+nt+20);
    const uint8_t* opt=d+nt+24;
    const uint64_t preferred=At<uint64_t>(opt+24);
    const uint32_t imageBytes=At<uint32_t>(opt+56),headerBytes=At<uint32_t>(opt+60);
    auto dir=[&](int k){return std::pair<uint32_t,uint32_t>(At<uint32_t>(opt+112+8*k),At<uint32_t>(opt+112+8*k+4));};
    auto module=std::make_unique<PeModule>();
    PeModule& m=*module;
    m.name=Lower(name);
    m.bytes=imageBytes;
    m.entry=At<uint32_t>(opt+16);
    uint8_t* image=process().allocate(imageBytes,0x10000);
    m.base=uint64_t(uintptr_t(image));
    std::memcpy(image,d,headerBytes);
    for(uint16_t i=0;i<sections;++i) {
        const uint8_t* s=d+nt+24+optional+40*i;
        const uint32_t vs=At<uint32_t>(s+8),va=At<uint32_t>(s+12),rs=At<uint32_t>(s+16),raw=At<uint32_t>(s+20);
        std::memcpy(image+va,d+raw,std::min(vs?vs:rs,rs));
    }
    // base relocations (DIR64)
    const uint64_t delta=m.base-preferred;
    for(auto [rva,size]=dir(5);size;) {
        const uint32_t page=At<uint32_t>(image+rva),block=At<uint32_t>(image+rva+4);
        for(uint32_t k=8;k<block;k+=2) {
            const uint16_t e=At<uint16_t>(image+rva+k);
            if((e>>12)==10)Put<uint64_t>(image+page+(e&0xfff),At<uint64_t>(image+page+(e&0xfff))+delta);
            else if(e>>12)Stop(m.name+": base relocation type "+std::to_string(e>>12));
        }
        rva+=block;size-=block;
    }
    // exports (name -> rva; a forwarder "dll.name" names a platform handler)
    if(auto [rva,size]=dir(0);size) {
        const uint8_t* e=image+rva;
        const uint32_t functions=At<uint32_t>(e+28),names=At<uint32_t>(e+32),ordinals=At<uint32_t>(e+36),count=At<uint32_t>(e+24);
        for(uint32_t i=0;i<count;++i) {
            const std::string symbol=reinterpret_cast<const char*>(image+At<uint32_t>(image+names+4*i));
            const uint32_t target=At<uint32_t>(image+functions+4*At<uint16_t>(image+ordinals+2*i));
            if(target>=rva&&target<rva+size) {
                const std::string forward=reinterpret_cast<const char*>(image+target);
                const size_t dot=forward.find('.');
                m.forwards[symbol]=Lower(forward.substr(0,dot))+".dll!"+forward.substr(dot+1);
            } else m.exports[symbol]=target;
        }
    }
    // imports: each slot the platform's thunk for "dll!name"
    for(uint32_t at=dir(1).first;;at+=20) {
        const uint32_t ilt=At<uint32_t>(image+at),dllName=At<uint32_t>(image+at+12),iat=At<uint32_t>(image+at+16);
        if(!ilt&&!dllName)break;
        const std::string dll=Lower(reinterpret_cast<const char*>(image+dllName));
        for(uint32_t k=0;;++k) {
            const uint64_t e=At<uint64_t>(image+ilt+8*k);
            if(!e)break;
            const std::string symbol=(e>>63)?dll+"#"+std::to_string(e&0xffff):dll+"!"+reinterpret_cast<const char*>(image+uint32_t(e)+2);
            m.imports.emplace(iat+8*k,symbol);
            Put<uint64_t>(image+iat+8*k,bindImport(symbol));
        }
    }
    if(options().native) {  // the oracle's reference: the DLL's own machine code
        if(mprotect(image,imageBytes,PROT_READ|PROT_WRITE|PROT_EXEC))Stop(m.name+": an executable image");
        return addPeModule(std::move(module));
    }
    m.library=std::make_unique<msm2::lifted::Library>(libPath);
    m.platform=std::make_unique<ModulePlatform>(*this,m);
    m.library->Bind(*m.platform,m.base);
    return addPeModule(std::move(module));
}
}  // namespace tse
