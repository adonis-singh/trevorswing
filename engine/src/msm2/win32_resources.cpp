// PE resources as Wine's ntdll finds them (see win32_resources.h).
#include "win32_resources.h"
#include "../game/msm2_module_image.h"
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace tse {
namespace {
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
// find_entry_by_id: the directory (an offset from the root) entry with this id whose kind matches, as an offset.
bool EntryById(const ResourceImage& r,uint32_t dir,uint16_t id,bool wantDir,uint32_t& out) {
    const uint32_t named=ResourceAt<uint16_t>(r,r.root+dir+12),ids=ResourceAt<uint16_t>(r,r.root+dir+14);
    int min=int(named),max=int(named+ids)-1;
    while(min<=max) {
        const int pos=(min+max)/2;
        const uint32_t e=r.root+dir+16+8*uint32_t(pos);
        const uint16_t eid=ResourceAt<uint16_t>(r,e);
        if(eid==id) {
            const uint32_t data=ResourceAt<uint32_t>(r,e+4);
            if(bool(data>>31)==wantDir) {out=data&0x7fffffffu;return true;}
            return false;
        }
        if(eid>id)max=pos-1;else min=pos+1;
    }
    return false;
}
// find_entry_by_name: binary search of the named entries (wcsncmp over the entry's length, then equal lengths).
bool EntryByName(const ResourceImage& r,uint32_t dir,const std::u16string& name,bool wantDir,uint32_t& out) {
    int min=0,max=int(ResourceAt<uint16_t>(r,r.root+dir+12))-1;
    while(min<=max) {
        const int pos=(min+max)/2;
        const uint32_t e=r.root+dir+16+8*uint32_t(pos);
        const uint32_t str=r.root+(ResourceAt<uint32_t>(r,e)&0x7fffffffu);
        const uint16_t len=ResourceAt<uint16_t>(r,str);
        int res=0;
        for(uint16_t i=0;i<len&&!res;++i) {
            const char16_t a=i<name.size()?name[i]:0,b=ResourceAt<char16_t>(r,str+2+2*i);
            if(a!=b)res=a<b?-1:1;
            if(!a)break;
        }
        if(!res&&name.size()==len) {
            const uint32_t data=ResourceAt<uint32_t>(r,e+4);
            if(bool(data>>31)==wantDir) {out=data&0x7fffffffu;return true;}
            return false;
        }
        if(res<0)max=pos-1;else min=pos+1;
    }
    return false;
}
uint32_t FindLanguage(const ResourceImage& r,uint32_t name,uint16_t lang,uint32_t& dataEntry) {
    uint32_t data=0;
    std::vector<uint16_t> list;
    auto push=[&](uint16_t l){for(uint16_t x:list)if(x==l)return;list.push_back(l);};
    push(lang);push(uint16_t(lang&0x3ff));push(0);
    if((lang&0x3ff)==0) {
        if((lang>>10)!=2) {push(0x809);push(0x809);push(0x9);}  // unless SUBLANG_SYS_DEFAULT
        push(0x809);push(0x9);push(0x409);
    }
    bool found=false;
    for(uint16_t l:list)if(EntryById(r,name,l,false,data)) {found=true;break;}
    if(!found) {
        if((lang&0x3ff)!=0)return kStatusResourceLangNotFound;
        const uint32_t count=uint32_t(ResourceAt<uint16_t>(r,r.root+name+12))+ResourceAt<uint16_t>(r,r.root+name+14);
        for(uint32_t i=0;i<count&&!found;++i) {  // find_first_entry
            const uint32_t d=ResourceAt<uint32_t>(r,r.root+name+16+8*i+4);
            if(!(d>>31)) {data=d&0x7fffffffu;found=true;}
        }
        if(!found)return kStatusResourceLangNotFound;
    }
    dataEntry=r.root+data;
    return 0;
}
}  // namespace

uint32_t FindResourceEntry(const ResourceImage& r,uint16_t typeId,const std::u16string& nameStr,uint16_t lang,uint32_t& dataEntry) {
    if(!r.root)return kStatusResourceDataNotFound;
    uint32_t type,name;
    if(!EntryById(r,0,typeId,true,type))return kStatusResourceTypeNotFound;
    if(!EntryByName(r,type,nameStr,true,name))return kStatusResourceNameNotFound;
    return FindLanguage(r,name,lang,dataEntry);
}

uint32_t ResourceDosError(uint32_t status) {
    switch(status) {
    case kStatusResourceDataNotFound: return 1812;
    case kStatusResourceTypeNotFound: return 1813;
    case kStatusResourceNameNotFound: return 1814;
    case kStatusResourceLangNotFound: return 1815;
    case kStatusMessageNotFound: return 317;  // ERROR_MR_MID_NOT_FOUND
    }
    Stop("an NT status without a Win32 error here");
}

uint32_t FindResourceEntry(const ResourceImage& r,uint16_t typeId,uint16_t nameId,uint16_t lang,uint32_t& dataEntry) {
    if(!r.root)return kStatusResourceDataNotFound;
    uint32_t type,name;
    if(!EntryById(r,0,typeId,true,type))return kStatusResourceTypeNotFound;
    if(!EntryById(r,type,nameId,true,name))return kStatusResourceNameNotFound;
    return FindLanguage(r,name,lang,dataEntry);
}

const ResourceImage& WineDllResources(const std::string& dll) {
    static std::mutex mutex;static std::map<std::string,std::unique_ptr<std::pair<std::vector<uint8_t>,ResourceImage>>> files;
    std::lock_guard<std::mutex> lock(mutex);
    auto& slot=files[dll];
    if(slot)return slot->second;
    slot=std::make_unique<std::pair<std::vector<uint8_t>,ResourceImage>>();
    std::vector<uint8_t>& file=slot->first;
    std::ifstream f(std::string(TSE_WINE_DLL_DIR)+"/"+dll,std::ios::binary);
    if(!f)Stop("Wine's "+dll+" is not in TSE_WINE_DLL_DIR");
    file.assign(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
    const uint8_t* b=file.data();
    auto rd32=[b](size_t o){uint32_t v;std::memcpy(&v,b+o,4);return v;};
    auto rd16=[b](size_t o){uint16_t v;std::memcpy(&v,b+o,2);return v;};
    const size_t nt=rd32(0x3c),opt=nt+24,sections=opt+rd16(nt+20);
    const uint32_t count=rd16(nt+6);
    slot->second.root=rd32(opt+112+8*2);
    slot->second.at=[b,sections,count,rd32,dll](uint32_t rva)->const uint8_t*{
        for(uint32_t i=0;i<count;++i) {
            const size_t s=sections+40*i;
            const uint32_t va=rd32(s+12),size=rd32(s+16),raw=rd32(s+20);
            if(rva>=va&&rva-va<size)return b+raw+(rva-va);
        }
        Stop("an RVA outside "+dll+"'s sections");};
    return slot->second;
}

ResourceImage ProgramResources(Win32Call& c) {
    const uint8_t* m=c.win.image().base();
    uint32_t nt,root;std::memcpy(&nt,m+0x3c,4);std::memcpy(&root,m+nt+24+112+8*2,4);
    return {[m](uint32_t rva){return m+rva;},root};
}
}  // namespace tse
