// Locale and geography of the MSM2 program platform: the user's Windows locale as Proton derives it from the host
// (LANG en_GB.UTF-8 on adipc -> en-GB, LCID 0809, geo GB 242; the user's prefix registry agrees). Only the queries the
// program makes are answered; any other stops naming it.
#include "win32.h"
#include "wine_nls.h"
#include "win32_resources.h"
#include "../game/msm2_module_image.h"
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <vector>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::u16string WideAt(uint64_t p) {std::u16string s;if(!p)return s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
// LCType (without LOCALE_NOUSEROVERRIDE / LOCALE_RETURN_NUMBER) -> en-GB value (Wine's nls data for en-GB)
const std::map<uint32_t,std::string>& Values() {
    static const std::map<uint32_t,std::string> v{
        {0x0001,"0809"},            // LOCALE_ILANGUAGE
        {0x0002,"English (United Kingdom)"},  // LOCALE_SLANGUAGE
        {0x0003,"ENG"},             // LOCALE_SABBREVLANGNAME
        {0x0005,"44"},              // LOCALE_ICOUNTRY
        {0x0006,"United Kingdom"},  // LOCALE_SCOUNTRY
        {0x0007,"GBR"},             // LOCALE_SABBREVCTRYNAME
        {0x0059,"en"},              // LOCALE_SISO639LANGNAME
        {0x005a,"GB"},              // LOCALE_SISO3166CTRYNAME
        {0x005c,"en-GB"},           // LOCALE_SNAME
        {0x0067,"eng"},             // LOCALE_SISO639LANGNAME2
        {0x0068,"GBR"},             // LOCALE_SISO3166CTRYNAME2
        {0x005b,"242"},             // LOCALE_IGEOID (as text)
    };
    return v;
}
std::string Value(uint32_t type) {
    const auto& v=Values();
    auto it=v.find(type&0x0fffffff&~0x80000000u);
    if(it==v.end()) {char b[64];std::snprintf(b,sizeof b,"locale information type %#x",type);Stop(b);}
    return it->second;
}
uint32_t NumberValue(uint32_t type) {
    switch(type&0xffff) {
    case 0x0001: return 0x0809;
    case 0x005b: return 242;
    default: {char b[64];std::snprintf(b,sizeof b,"numeric locale information type %#x",type);Stop(b);}
    }
}
bool UserLocale(uint32_t lcid) {return lcid==0x400||lcid==0x800||lcid==0x809||lcid==0;}
}  // namespace

// The calling handler's platform for Wine's NLS code (its last error), and the NLS files it reads.
namespace {
thread_local Msm2Win32* nlsPlatform=nullptr;
struct Nls {
    explicit Nls(Win32Call& c) {
        nlsPlatform=&c.win;
        static std::once_flag once;
        std::call_once(once,[]{wine_nls_init(1252,850);});
    }
    ~Nls() {nlsPlatform=nullptr;}
};
}  // namespace
extern "C" const void* wine_nls_section(unsigned int type,unsigned int id) {
    static std::mutex mutex;static std::map<std::pair<unsigned,unsigned>,std::vector<char>> files;
    std::lock_guard<std::mutex> lock(mutex);
    auto it=files.find({type,id});
    if(it!=files.end())return it->second.empty()?nullptr:it->second.data();
    std::string name;
    if(type==11)name="c_"+std::to_string(id)+".nls";
    else if(type==9)name="sortdefault.nls";
    else throw std::runtime_error("MSM2 program: NLS section type "+std::to_string(type));
    std::ifstream f(std::string(TSE_WINE_NLS_DIR)+"/"+name,std::ios::binary);
    std::vector<char> data;
    if(f)data.assign(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
    return (files[{type,id}]=std::move(data)).empty()?nullptr:files[{type,id}].data();
}
// Message tables as Wine's ntdll (RtlFindMessage over win32_resources) and RtlFormatMessageEx.
namespace {
// RtlFindMessage(module, RT_MESSAGETABLE, lang, id): the entry's RVA, or the failing status.
uint32_t FindMessage(const ResourceImage& r,uint16_t lang,uint32_t id,uint32_t& entryRva) {
    uint32_t data;
    if(const uint32_t status=FindResourceEntry(r,11,1,lang,data))return status;
    const uint32_t table=ResourceAt<uint32_t>(r,data);  // IMAGE_RESOURCE_DATA_ENTRY.OffsetToData (an RVA)
    const uint32_t blocks=ResourceAt<uint32_t>(r,table);
    for(uint32_t i=0;i<blocks;++i) {
        const uint32_t b=table+4+12*i,low=ResourceAt<uint32_t>(r,b),high=ResourceAt<uint32_t>(r,b+4);
        if(id<low||id>high)continue;
        uint32_t e=table+ResourceAt<uint32_t>(r,b+8);
        for(uint32_t k=id-low;k>0;--k)e+=ResourceAt<uint16_t>(r,e);
        entryRva=e;return 0;
    }
    return kStatusMessageNotFound;
}
// RtlFormatMessageEx with ignore_inserts (inserts with arguments stop): the formatted text, or false when it
// overflows `size` bytes.
bool FormatMessageText(const char16_t* src,uint32_t width,bool ignoreInserts,std::u16string& out,size_t size) {
    const size_t limit=size/2;
    size_t line=0;long space=-1;
    auto add=[&](const char16_t* p,size_t n){if(out.size()+n>limit)return false;out.append(p,n);return true;};
    const char16_t crlf[]={u'\r',u'\n'},sp=u' ',tab=u'\t',cr=u'\r';
    for(;*src;++src) {
        bool ok=true;
        switch(*src) {
        case u'\r': if(src[1]==u'\n')++src; [[fallthrough]];
        case u'\n':
            if(!width) {ok=add(crlf,2);line=out.size();space=-1;break;}
            [[fallthrough]];
        case u' ': space=long(out.size());ok=add(&sp,1);break;
        case u'\t': if(space==long(out.size())-1)space=long(out.size());ok=add(&tab,1);break;
        case u'%':
            ++src;
            switch(*src) {
            case 0: Stop("FormatMessage text ending in %");
            case u't': if(!width) {ok=add(&tab,1);break;} [[fallthrough]];
            case u'n': ok=add(crlf,2);line=out.size();space=-1;break;
            case u'r': ok=add(&cr,1);line=out.size();space=-1;break;
            case u'0': while(src[1])++src;break;
            default:
                if(*src>=u'1'&&*src<=u'9'&&!ignoreInserts)Stop("FormatMessage inserts with arguments");
                ok=ignoreInserts?add(src-1,2):add(src,1);
            }
            break;
        default: ok=add(src,1);
        }
        if(!ok)return false;
        if(width&&out.size()-line>=width)Stop("FormatMessage line width wrapping");
    }
    const char16_t nul=0;
    return add(&nul,1);
}
}  // namespace
extern "C" void wine_nls_set_last_error(uint32_t error) {nlsPlatform->setLastError(error);}
extern "C" void wine_nls_stop(const char* what) {throw std::runtime_error(std::string("MSM2 program: ")+what);}

void RegisterWin32Locale(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    // Code pages and character types: Wine's kernelbase code (port/wine/nls) over GE-Proton's NLS tables; the
    // en-GB ANSI code page 1252 and OEM 850.
    K("GetACP",[](Win32Call& c){c.ret(1252);});
    K("GetOEMCP",[](Win32Call& c){c.ret(850);});
    K("IsValidCodePage",[](Win32Call& c){Nls nls(c);c.ret(uint32_t(wine_IsValidCodePage(uint32_t(c.arg(0)))));});
    K("GetCPInfo",[](Win32Call& c){Nls nls(c);c.ret(uint32_t(wine_GetCPInfo(uint32_t(c.arg(0)),reinterpret_cast<void*>(c.arg(1)))));});
    K("MultiByteToWideChar",[](Win32Call& c){  // (code page, flags, src, srclen, dst, dstlen)
        Nls nls(c);
        c.ret(uint32_t(wine_MultiByteToWideChar(uint32_t(c.arg(0)),uint32_t(c.arg(1)),reinterpret_cast<const char*>(c.arg(2)),
              int32_t(c.arg(3)),reinterpret_cast<uint16_t*>(c.arg(4)),int32_t(c.arg(5)))));});
    K("WideCharToMultiByte",[](Win32Call& c){  // (code page, flags, src, srclen, dst, dstlen, defchar, used)
        Nls nls(c);
        c.ret(uint32_t(wine_WideCharToMultiByte(uint32_t(c.arg(0)),uint32_t(c.arg(1)),reinterpret_cast<const uint16_t*>(c.arg(2)),
              int32_t(c.arg(3)),reinterpret_cast<char*>(c.arg(4)),int32_t(c.arg(5)),reinterpret_cast<const char*>(c.arg(6)),
              reinterpret_cast<int*>(c.arg(7)))));});
    // LCMapStringW(lcid, flags, src, srclen, dst, dstlen): Wine's case mapping (LCMAP_LOWERCASE 0x100 /
    // LCMAP_UPPERCASE 0x200) for the user's locale (or a default); other mappings stop.
    K("LCMapStringW",[](Win32Call& c){
        const uint32_t lcid=uint32_t(c.arg(0)),flags=uint32_t(c.arg(1))&~0x40000000u;  // LOCALE_USE_CP_ACP
        if(!UserLocale(lcid)&&lcid!=0x7f&&lcid!=0x800&&lcid!=0x400)throw std::runtime_error("MSM2 program: LCMapStringW locale "+std::to_string(lcid));
        if(flags!=0x100&&flags!=0x200)throw std::runtime_error("MSM2 program: LCMapStringW flags "+std::to_string(flags));
        Nls nls(c);
        c.ret(uint32_t(wine_LCMapCase(flags,reinterpret_cast<const uint16_t*>(c.arg(2)),int32_t(c.arg(3)),
              reinterpret_cast<uint16_t*>(c.arg(4)),int32_t(c.arg(5)))));});
    // FormatMessageA(flags, source, id, lang, buffer, size, args) as Wine's kernelbase: the message from the module's
    // message table (FORMAT_MESSAGE_FROM_HMODULE 0x800: the program's image) or Wine's kernelbase.dll (FROM_SYSTEM
    // 0x1000, a Win32 HRESULT folded to its code), RtlFormatMessage into 65536 bytes, then to the ANSI code page.
    // FROM_STRING, ALLOCATE_BUFFER, a module other than the program and ANSI message entries stop.
    K("FormatMessageA",[](Win32Call& c){
        const uint32_t flags=uint32_t(c.arg(0));
        uint32_t id=uint32_t(c.arg(2));
        const uint16_t lang=uint16_t(c.arg(3));
        const uint64_t buffer=c.arg(4);const uint32_t size=uint32_t(c.arg(5));
        if(flags&0x100)Stop("FormatMessageA with FORMAT_MESSAGE_ALLOCATE_BUFFER");
        if(flags&0x400)Stop("FormatMessageA with FORMAT_MESSAGE_FROM_STRING");
        if(size>=32768) {c.win.setLastError(87);c.ret(0);return;}
        uint32_t width=flags&0xff;if(width==0xff)width=~0u;
        uint32_t status=0xC000000D,entry=0;  // STATUS_INVALID_PARAMETER
        const ResourceImage* image=nullptr;ResourceImage program;const ResourceImage& kernelbase=WineDllResources("kernelbase.dll");
        if(flags&0x800) {
            if(c.arg(1)&&c.arg(1)!=c.win.moduleBase())Stop("FormatMessageA from a module other than the program");
            program=ProgramResources(c);
            if(!(status=FindMessage(program,lang,id,entry)))image=&program;
        }
        if(status&&(flags&0x1000)) {
            if((id>>30)==2&&((id>>16)&0x1fff)==7)id&=0xffff;
            if(!(status=FindMessage(kernelbase,lang,id,entry)))image=&kernelbase;
        }
        if(status) {c.win.setLastError(ResourceDosError(status));c.ret(0);return;}
        const uint16_t length=ResourceAt<uint16_t>(*image,entry),entryFlags=ResourceAt<uint16_t>(*image,entry+2);
        if(!(entryFlags&1))Stop("FormatMessageA of an ANSI message table entry");
        std::u16string text(reinterpret_cast<const char16_t*>(image->at(entry+4)),(length-4)/2);
        text.resize(std::char_traits<char16_t>::length(text.c_str()));
        std::u16string result;
        if(!FormatMessageText(text.c_str(),width,flags&0x200,result,65536)) {c.win.setLastError(122);c.ret(0);return;}
        Nls nls(c);
        const int len=wine_WideCharToMultiByte(0,0,reinterpret_cast<const uint16_t*>(result.data()),int(result.size()),nullptr,0,nullptr,nullptr);
        if(len<=1) {c.win.setLastError(1010);c.ret(0);return;}  // ERROR_NO_WORK_DONE
        if(uint32_t(len)>size) {c.win.setLastError(122);c.ret(0);return;}
        wine_WideCharToMultiByte(0,0,reinterpret_cast<const uint16_t*>(result.data()),int(result.size()),
            reinterpret_cast<char*>(buffer),int(size),nullptr,nullptr);
        c.ret(uint32_t(len-1));});
    // String comparison: Wine's CompareStringEx (port/wine/nls/wine_sort.c) with the sort get_language_sort picks
    // for the user's locale: HKLM\...\Nls\Sorting\Ids queried for "en-GB", then its parent "en", then the invariant
    // locale's "" (the key's default value), the first found GUID. Other locales stop.
    auto sortGuid=[](Win32Call& c)->std::vector<uint8_t> {
        static std::mutex m;static std::vector<uint8_t> guid;
        std::lock_guard<std::mutex> lock(m);
        if(!guid.empty())return guid;
        for(const char16_t* name:{u"en-GB",u"en",u""}) {
            uint32_t type;std::vector<uint8_t> v;
            if(!Win32RegQuery(c,0x80000002,u"System\\CurrentControlSet\\Control\\Nls\\Sorting\\Ids",name,type,v)||type!=1)continue;
            std::string t;for(size_t i=0;i+1<v.size()&&v[i];i+=2)t+=char(v[i]);
            unsigned d1,d2,d3,b[8];
            if(t.size()!=38||std::sscanf(t.c_str(),"{%8x-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x}",&d1,&d2,&d3,&b[0],&b[1],&b[2],&b[3],&b[4],&b[5],&b[6],&b[7])!=11)
                Stop("a sort id that is not a GUID");
            guid.resize(16);std::memcpy(&guid[0],&d1,4);uint16_t w2=uint16_t(d2),w3=uint16_t(d3);std::memcpy(&guid[4],&w2,2);std::memcpy(&guid[6],&w3,2);
            for(int i=0;i<8;++i)guid[8+i]=uint8_t(b[i]);
            return guid;
        }
        Stop("no sort for the user's locale");
    };
    auto compare=[sortGuid](Win32Call& c,uint32_t flags,uint64_t s1,int32_t l1,uint64_t s2,int32_t l2)->uint32_t {
        const std::vector<uint8_t> guid=sortGuid(c);
        Nls nls(c);
        return uint32_t(wine_CompareStringEx(guid.data(),flags,reinterpret_cast<const uint16_t*>(s1),l1,reinterpret_cast<const uint16_t*>(s2),l2));
    };
    auto userLcid=[](uint32_t lcid){return lcid==0x400||lcid==0x800||lcid==0||lcid==0xc00||lcid==0x1000||lcid==0x1400||lcid==0x809;};
    K("CompareStringW",[compare,userLcid](Win32Call& c){
        if(!userLcid(uint32_t(c.arg(0))))Stop("CompareStringW of locale "+std::to_string(uint32_t(c.arg(0))));
        c.ret(compare(c,uint32_t(c.arg(1)),c.arg(2),int32_t(c.arg(3)),c.arg(4),int32_t(c.arg(5))));});
    K("CompareStringEx",[compare](Win32Call& c){
        if(c.arg(0)&&WideAt(c.arg(0))!=u"en-GB")Stop("CompareStringEx of another locale");
        c.ret(compare(c,uint32_t(c.arg(1)),c.arg(2),int32_t(c.arg(3)),c.arg(4),int32_t(c.arg(5))));});
    // lstrcmpW / lstrcmpiW (kernelbase string.c): nulls order first, else CompareStringW(thread locale) - 2.
    auto lstrcmp=[compare](Win32Call& c,uint32_t flags) {
        const uint64_t a=c.arg(0),b=c.arg(1);
        if(!a&&!b) {c.ret(0);return;}
        if(!a) {c.ret(0xffffffffu);return;}
        if(!b) {c.ret(1);return;}
        c.ret(uint32_t(int32_t(compare(c,flags,a,-1,b,-1))-2));};
    K("lstrcmpW",[lstrcmp](Win32Call& c){lstrcmp(c,0);});
    K("lstrcmpiW",[lstrcmp](Win32Call& c){lstrcmp(c,1);});
    // CharLowerW/CharUpperW and the Buff forms (kernelbase string.c; user32 exports them): LCMapStringW(user
    // default, LCMAP_LOWERCASE / LCMAP_UPPERCASE) in place; a pointer below 0x10000 is one character.
    auto charCase=[](Win32Call& c,uint32_t flags,uint64_t str,int32_t len)->uint32_t {
        if(!str)return 0;
        Nls nls(c);
        return uint32_t(wine_LCMapCase(flags,reinterpret_cast<const uint16_t*>(str),len,reinterpret_cast<uint16_t*>(str),len));
    };
    auto charString=[charCase](Win32Call& c,uint32_t flags) {
        const uint64_t str=c.arg(0);
        if(str>>16) {int32_t n=0;while(Rd<char16_t>(str+2*uint64_t(n)))++n;charCase(c,flags,str,n);c.ret(str);return;}
        uint16_t ch=uint16_t(str);charCase(c,flags,uint64_t(uintptr_t(&ch)),1);c.ret(ch);};
    h["user32.dll!CharLowerW"]=[charString](Win32Call& c){charString(c,0x100);};
    h["user32.dll!CharUpperW"]=[charString](Win32Call& c){charString(c,0x200);};
    h["user32.dll!CharLowerBuffW"]=[charCase](Win32Call& c){c.ret(charCase(c,0x100,c.arg(0),int32_t(c.arg(1))));};
    h["user32.dll!CharUpperBuffW"]=[charCase](Win32Call& c){c.ret(charCase(c,0x200,c.arg(0),int32_t(c.arg(1))));};
    // the user's locale by name: en-GB (Wine's user locale here, LCID 0x809); the invariant locale "" is 0x7f
    K("GetUserDefaultLocaleName",[](Win32Call& c){  // (buffer, count): characters written with the NUL
        const std::u16string name=u"en-GB";
        if(int32_t(c.arg(1))<int32_t(name.size()+1)) {c.win.setLastError(122);c.ret(0);return;}
        for(size_t i=0;i<=name.size();++i)Wr<char16_t>(c.arg(0)+2*i,i<name.size()?name[i]:0);
        c.ret(uint32_t(name.size()+1));});
    auto localeName=[](uint64_t p){std::u16string s;if(!p)return s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;};
    K("LocaleNameToLCID",[localeName](Win32Call& c){
        const std::u16string name=localeName(c.arg(0));
        if(name==u"en-GB"||name==u"en-gb") {c.ret(0x809);return;}
        if(name.empty()) {c.ret(0x7f);return;}
        throw std::runtime_error("MSM2 program: LocaleNameToLCID of another locale");});
    K("IsValidLocaleName",[localeName](Win32Call& c){
        const std::u16string name=localeName(c.arg(0));
        if(name==u"en-GB"||name==u"en-gb"||name.empty()) {c.ret(1);return;}
        throw std::runtime_error("MSM2 program: IsValidLocaleName of another locale");});
    // LCMapStringEx(name, flags, src, srclen, dst, dstlen, version, reserved, handle): as LCMapStringW for the user's
    // locale (null name: LOCALE_NAME_USER_DEFAULT), the invariant one or en-GB; Wine's case tables do not depend on
    // the locale for LCMAP_LOWERCASE / LCMAP_UPPERCASE without LCMAP_LINGUISTIC_CASING. Other mappings stop.
    K("LCMapStringEx",[localeName](Win32Call& c){
        const std::u16string name=localeName(c.arg(0));
        if(c.arg(0)&&!name.empty()&&name!=u"en-GB"&&name!=u"en-gb")Stop("LCMapStringEx of locale "+std::string(name.begin(),name.end()));
        const uint32_t flags=uint32_t(c.arg(1));
        if(flags!=0x100&&flags!=0x200)Stop("LCMapStringEx flags "+std::to_string(flags));
        Nls nls(c);
        c.ret(uint32_t(wine_LCMapCase(flags,reinterpret_cast<const uint16_t*>(c.arg(2)),int32_t(c.arg(3)),
              reinterpret_cast<uint16_t*>(c.arg(4)),int32_t(c.arg(5)))));});
    K("GetStringTypeW",[](Win32Call& c){  // (type, src, count, chartype)
        Nls nls(c);
        c.ret(uint32_t(wine_GetStringTypeW(uint32_t(c.arg(0)),reinterpret_cast<const uint16_t*>(c.arg(1)),int32_t(c.arg(2)),
              reinterpret_cast<uint16_t*>(c.arg(3)))));});
    K("GetLocaleInfoA",[](Win32Call& c){
        const uint32_t lcid=uint32_t(c.arg(0)),type=uint32_t(c.arg(1));const int32_t cap=int32_t(c.arg(3));
        if(!UserLocale(lcid))Stop("GetLocaleInfoA of locale "+std::to_string(lcid));
        if(type&0x20000000) {  // LOCALE_RETURN_NUMBER: a DWORD
            if(cap<4) {c.win.setLastError(122);c.ret(0);return;}
            Wr<uint32_t>(c.arg(2),NumberValue(type));c.ret(4);return;
        }
        const std::string v=Value(type);
        if(cap==0) {c.ret(uint32_t(v.size()+1));return;}
        if(int32_t(v.size()+1)>cap) {c.win.setLastError(122);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(2)),v.c_str(),v.size()+1);c.ret(uint32_t(v.size()+1));});
    K("GetLocaleInfoW",[](Win32Call& c){
        const uint32_t lcid=uint32_t(c.arg(0)),type=uint32_t(c.arg(1));const int32_t cap=int32_t(c.arg(3));
        if(!UserLocale(lcid))Stop("GetLocaleInfoW of locale "+std::to_string(lcid));
        if(type&0x20000000) {
            if(cap<2) {c.win.setLastError(122);c.ret(0);return;}
            Wr<uint32_t>(c.arg(2),NumberValue(type));c.ret(2);return;
        }
        const std::string v=Value(type);
        if(cap==0) {c.ret(uint32_t(v.size()+1));return;}
        if(int32_t(v.size()+1)>cap) {c.win.setLastError(122);c.ret(0);return;}
        for(size_t i=0;i<=v.size();++i)Wr<char16_t>(c.arg(2)+2*i,i<v.size()?char16_t(v[i]):0);
        c.ret(uint32_t(v.size()+1));});
    K("GetLocaleInfoEx",[](Win32Call& c){
        const std::u16string name=WideAt(c.arg(0));
        if(!name.empty()&&name!=u"en-GB")Stop("GetLocaleInfoEx of a locale other than the user's");
        const uint32_t type=uint32_t(c.arg(1));const int32_t cap=int32_t(c.arg(3));
        if(type&0x20000000) {
            if(cap<2) {c.win.setLastError(122);c.ret(0);return;}
            Wr<uint32_t>(c.arg(2),NumberValue(type));c.ret(2);return;
        }
        const std::string v=Value(type);
        if(cap==0) {c.ret(uint32_t(v.size()+1));return;}
        if(int32_t(v.size()+1)>cap) {c.win.setLastError(122);c.ret(0);return;}
        for(size_t i=0;i<=v.size();++i)Wr<char16_t>(c.arg(2)+2*i,i<v.size()?char16_t(v[i]):0);
        c.ret(uint32_t(v.size()+1));});
    K("GetUserDefaultLCID",[](Win32Call& c){c.ret(0x809);});
    K("GetUserDefaultLangID",[](Win32Call& c){c.ret(0x809);});
    K("GetUserDefaultUILanguage",[](Win32Call& c){c.ret(0x809);});
    K("GetSystemDefaultLCID",[](Win32Call& c){c.ret(0x809);});
    K("GetUserGeoID",[](Win32Call& c){c.ret(242);});
    K("GetGeoInfoA",[](Win32Call& c){
        const uint32_t geo=uint32_t(c.arg(0)),type=uint32_t(c.arg(1));const int32_t cap=int32_t(c.arg(3));
        if(geo!=242)Stop("GetGeoInfoA of geo "+std::to_string(geo));
        std::string v;
        switch(type) {
        case 4: v="GB";break;      // GEO_ISO2
        case 5: v="GBR";break;     // GEO_ISO3
        case 8: v="826";break;     // GEO_ISO_UN_NUMBER
        default: Stop("GetGeoInfoA type "+std::to_string(type));
        }
        if(cap==0) {c.ret(uint32_t(v.size()+1));return;}
        if(int32_t(v.size()+1)>cap) {c.win.setLastError(122);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(2)),v.c_str(),v.size()+1);c.ret(uint32_t(v.size()+1));});
}
}  // namespace tse
