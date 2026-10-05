// version.dll of the MSM2 program platform: a file's VS_VERSIONINFO resource as Wine's version.dll answers
// (dlls/version/version.c): GetFileVersionInfoSizeW = resource size * 2 + 4 (room Windows keeps for ANSI conversions),
// GetFileVersionInfoW copies the resource and puts "FE2X" after it, VerQueryValueW walks the block tree.
#include "win32.h"
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
template<class T> T At(const std::vector<uint8_t>& d,uint64_t o) {
    if(o+sizeof(T)>d.size())throw std::runtime_error("MSM2 program: a version resource read past its file");
    T v;std::memcpy(&v,d.data()+o,sizeof v);return v;
}
std::u16string WideAt(uint64_t p) {std::u16string s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
// The first VS_VERSION_INFO (RT_VERSION 16, name 1) resource of the PE file at `path`; empty when it has none.
std::vector<uint8_t> VersionResource(const std::string& path) {
    std::ifstream f(path,std::ios::binary);
    if(!f)return {};
    const std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    if(d.size()<0x40||At<uint16_t>(d,0)!=0x5a4d)return {};
    const uint32_t nt=At<uint32_t>(d,0x3c);
    const uint16_t sections=At<uint16_t>(d,nt+6),optional=At<uint16_t>(d,nt+20);
    const uint64_t opt=nt+24;
    const uint32_t rsrc=At<uint32_t>(d,opt+112+2*8);
    if(!rsrc)return {};
    auto offset=[&](uint32_t rva)->uint64_t {
        for(uint16_t i=0;i<sections;++i) {
            const uint64_t s=opt+optional+uint64_t(i)*40;
            const uint32_t vs=At<uint32_t>(d,s+8),va=At<uint32_t>(d,s+12),rs=At<uint32_t>(d,s+16),raw=At<uint32_t>(d,s+20);
            if(rva>=va&&rva<va+std::max(vs,rs))return raw+(rva-va);
        }
        throw std::runtime_error("MSM2 program: a resource rva outside the file's sections");
    };
    const uint64_t root=offset(rsrc);
    // a directory's entry with integer id `id` (0: its first entry); the entry's offset field, or 0
    auto entry=[&](uint64_t dir,uint32_t id)->uint32_t {
        const uint16_t named=At<uint16_t>(d,dir+12),ids=At<uint16_t>(d,dir+14);
        for(uint32_t k=0;k<uint32_t(named)+ids;++k) {
            const uint64_t e=dir+16+uint64_t(k)*8;
            if(id==0||(!(At<uint32_t>(d,e)&0x80000000u)&&At<uint32_t>(d,e)==id))return At<uint32_t>(d,e+4);
        }
        return 0;
    };
    const uint32_t type=entry(root,16);
    if(!(type&0x80000000u))return {};
    const uint32_t name=entry(root+(type&0x7fffffffu),1);
    if(!(name&0x80000000u))return {};
    const uint32_t language=entry(root+(name&0x7fffffffu),0);
    if(!language||(language&0x80000000u))return {};
    const uint64_t data=root+language;
    const uint32_t rva=At<uint32_t>(d,data),bytes=At<uint32_t>(d,data+4);
    const uint64_t at=offset(rva);
    if(at+bytes>d.size())throw std::runtime_error("MSM2 program: a version resource past its file");
    return std::vector<uint8_t>(d.begin()+int64_t(at),d.begin()+int64_t(at+bytes));
}
std::string FileOf(Win32Call& c,uint64_t name) {return c.win.hostPath(WideAt(name));}
// Wine's VersionInfo32 tree: {WORD wLength, wValueLength, wType; WCHAR szKey[]; value (DWORD aligned); children}
uint64_t Align(uint64_t base,uint64_t p) {return base+((p-base+3)&~uint64_t(3));}
uint64_t KeyEnd(uint64_t block) {uint64_t p=block+6;while(Rd<char16_t>(p))p+=2;return p+2;}
uint64_t Value(uint64_t block) {return Align(block,KeyEnd(block));}
uint64_t Children(uint64_t block) {
    const uint64_t bytes=uint64_t(Rd<uint16_t>(block+2))*(Rd<uint16_t>(block+4)?2:1);
    return Value(block)+((bytes+3)&~uint64_t(3));
}
char16_t Lower(char16_t ch) {return ch>=u'A'&&ch<=u'Z'?char16_t(ch-u'A'+u'a'):ch;}
}  // namespace

void RegisterWin32Version(std::map<std::string,Win32Handler>& h) {
    auto V=[&](const char* name,Win32Handler f) {h[std::string("version.dll!")+name]=std::move(f);};
    V("GetFileVersionInfoSizeW",[](Win32Call& c){
        const auto r=VersionResource(FileOf(c,c.arg(0)));
        if(c.arg(1))Wr<uint32_t>(c.arg(1),0);
        if(r.empty()) {c.win.setLastError(1813);c.ret(0);return;}  // ERROR_RESOURCE_TYPE_NOT_FOUND
        if(Rd<uint16_t>(uint64_t(uintptr_t(r.data()))+4)>1)throw std::runtime_error("MSM2 program: a 16-bit version resource");
        c.win.setLastError(0);
        c.ret(uint32_t(r.size())*2+4);});
    V("GetFileVersionInfoW",[](Win32Call& c){  // (name, handle, size, data)
        const auto r=VersionResource(FileOf(c,c.arg(0)));
        if(r.empty()) {c.win.setLastError(1813);c.ret(0);return;}
        const uint64_t size=uint32_t(c.arg(2)),out=c.arg(3);
        std::memcpy(reinterpret_cast<void*>(out),r.data(),std::min<uint64_t>(size,r.size()));
        const uint16_t length=Rd<uint16_t>(uint64_t(uintptr_t(r.data())));
        if(size>=uint64_t(length)+4)std::memcpy(reinterpret_cast<void*>(out+length),"FE2X",4);
        else if(size>length)std::memcpy(reinterpret_cast<void*>(out+length),"FE2X",size-length);
        c.win.setLastError(0);
        c.ret(1);});
    V("VerQueryValueW",[](Win32Call& c){  // (block, sub-block path, value**, length*)
        uint64_t info=c.arg(0);
        const std::u16string path=WideAt(c.arg(1));
        size_t at=0;
        while(at<path.size()) {
            size_t slash=path.find(u'\\',at);
            if(slash==std::u16string::npos)slash=path.size();
            if(slash==at) {++at;continue;}
            const std::u16string key=path.substr(at,slash-at);
            uint64_t child=Children(info),found=0;
            const uint64_t end=info+Rd<uint16_t>(info);
            while(child<end&&Rd<uint16_t>(child)) {
                const uint64_t k=child+6;
                bool same=true;
                for(size_t i=0;i<key.size()&&same;++i)same=Lower(Rd<char16_t>(k+2*i))==Lower(key[i]);
                if(same&&Rd<char16_t>(k+2*key.size())==0) {found=child;break;}
                child=Align(info,child+Rd<uint16_t>(child));
            }
            if(!found) {c.win.setLastError(1813);c.ret(0);return;}
            info=found;at=slash;
        }
        Wr<uint64_t>(c.arg(2),Value(info));
        if(c.arg(3))Wr<uint32_t>(c.arg(3),Rd<uint16_t>(info+2));
        c.ret(1);});
}
}  // namespace tse
