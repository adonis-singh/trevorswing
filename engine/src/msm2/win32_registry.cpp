// The registry of the MSM2 program platform: a tree of keys as Wine's server keeps them (names case-insensitive,
// subkeys and values ordered by their upper-cased names, values raw {type, bytes}), holding
//   - engine/config/msm2-machine.reg (Wine's .reg format, keys relative to HKLM: the display adapter's and monitor's
//     device tree, classes and interfaces, from the user's prefix: tools/msm2/machine_reg.py),
//   - the platform settings file's keys (Win32Registry::Load: the game's HKCU key, HKLM software keys),
//   - what Wine makes from the host at startup (HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0's
//     ProcessorNameString, the CPUID brand string; dlls/ntdll/unix/registry.c).
// HKLM\System\CurrentControlSet is Wine's link to ControlSet001. Writes under the game's key go back to the settings
// file (Win32Registry::SetValue). The API follows Wine's kernelbase (dlls/kernelbase/registry.c) over that tree.
#include "win32.h"
#include <cpuid.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
using U16=std::u16string;
U16 Upper(const U16& s) {U16 r=s;for(char16_t& c:r)if(c>=u'a'&&c<=u'z')c=char16_t(c-u'a'+u'A');return r;}
U16 Widen(const std::string& s) {U16 r;for(char c:s) {if(uint8_t(c)>=0x80)Stop("a non-ASCII registry name");r+=char16_t(uint8_t(c));}return r;}
std::string Narrow(const U16& s) {std::string r;for(char16_t c:s) {if(c>=0x80)Stop("a non-ASCII registry string for an ANSI call");r+=char(c);}return r;}
U16 WideArg(uint64_t p) {U16 s;if(!p)return s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
U16 AnsiArg(uint64_t p) {U16 s;if(!p)return s;for(char ch;(ch=Rd<char>(p))!=0;++p) {if(uint8_t(ch)>=0x80)Stop("a non-ASCII ANSI registry name");s+=char16_t(uint8_t(ch));}return s;}
bool IsString(uint32_t type) {return type==1||type==2||type==7;}  // REG_SZ, REG_EXPAND_SZ, REG_MULTI_SZ

struct Value {U16 name;uint32_t type=0;std::vector<uint8_t> data;};
struct Key {
    U16 name;
    std::map<U16,std::unique_ptr<Key>> subkeys;  // by upper-cased name
    std::map<U16,Value> values;                  // by upper-cased name
    std::string path;                            // "HKLM\\..." for the settings file
    Key* parent=nullptr;bool deleted=false;
    Key* sub(const U16& n) {auto it=subkeys.find(Upper(n));return it==subkeys.end()?nullptr:it->second.get();}
    Key* make(const U16& n,const std::string& base) {
        auto& slot=subkeys[Upper(n)];
        if(!slot) {slot=std::make_unique<Key>();slot->name=n;slot->path=base+"\\"+Narrow(n);slot->parent=this;}
        return slot.get();
    }
};
std::vector<U16> Tokens(const U16& path) {  // the Wine server's get_path_token: empty tokens skipped
    std::vector<U16> out;U16 t;
    for(char16_t c:path) {if(c==u'\\') {if(!t.empty())out.push_back(t);t.clear();}else t+=c;}
    if(!t.empty())out.push_back(t);
    return out;
}
bool GameKey(const std::string& path) {
    auto lower=[](std::string x){for(char& c:x)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return x;};
    const std::string game="hkcu\\software\\insomniac games\\marvel's spider-man 2";
    const std::string p=lower(path);
    return p==game||p.rfind(game+"\\",0)==0;
}
struct Registry {
    std::mutex mutex;
    Key hkcu,hklm,hku;
    Win32Registry* settings=nullptr;
    std::map<uint64_t,Key*> handles;
    uint64_t next=0x2000;
    Registry() {hkcu.path="HKCU";hklm.path="HKLM";hku.path="HKU";}
    Key* root(uint64_t h) {
        switch(uint32_t(h)) {
        case 0x80000001u: return &hkcu;
        case 0x80000002u: return &hklm;
        case 0x80000003u: return &hku;
        case 0x80000000u: return walk(&hklm,Tokens(u"Software\\Classes"),true);  // HKCR: the machine classes
        default: return nullptr;
        }
    }
    bool predefined(uint64_t h) {return (h>=0x80000000ull&&h<0x80000010ull)||(h>=0xffffffff80000000ull&&h<0xffffffff80000010ull);}
    Key* key(uint64_t h) {
        if(predefined(h))return root(h);
        auto it=handles.find(h);
        return it==handles.end()?nullptr:it->second;
    }
    // A path below `from`, following HKLM\System\CurrentControlSet -> ControlSet001; null when missing (create:
    // made).
    Key* walk(Key* from,const std::vector<U16>& tokens,bool create) {
        Key* k=from;
        for(size_t i=0;i<tokens.size();++i) {
            U16 t=tokens[i];
            if(Upper(t)==u"CURRENTCONTROLSET"&&k==hklm.sub(u"System"))t=u"ControlSet001";
            Key* n=k->sub(t);
            if(!n) {if(!create)return nullptr;n=k->make(t,k->path);}
            k=n;
        }
        return k;
    }
    uint64_t open(Key* k) {const uint64_t h=next+=4;handles[h]=k;return h;}
    std::vector<std::unique_ptr<Key>> deletedKeys;  // keys deleted while handles may still refer to them
    // The server's delete_key: a key with subkeys, or a root, cannot be deleted (STATUS_ACCESS_DENIED).
    uint32_t remove(Key* k) {
        if(!k->parent||!k->subkeys.empty())return 5;
        if(GameKey(k->path))Stop("deleting a key under the game's key");
        auto it=k->parent->subkeys.find(Upper(k->name));
        deletedKeys.push_back(std::move(it->second));k->parent->subkeys.erase(it);
        k->deleted=true;
        return 0;
    }
    void load(Win32Registry& s);
};
Registry& R() {static Registry r;return r;}

// Wine's .reg text (load_registry_file / load_value in server/registry.c): "[key] ...", '"name"=' or '@=' with a
// string, dword:, hex:, hex(type):, str(type):; a trailing backslash continues the line.
void LoadRegFile(Registry& r,Key& base,const std::string& file) {
    std::ifstream f(file);
    if(!f)Stop("the registry file "+file);
    std::vector<std::string> lines;
    for(std::string l;std::getline(f,l);) {
        if(!lines.empty()&&!lines.back().empty()&&lines.back().back()=='\\'&&lines.back()[0]!='[') {
            size_t s=0;while(s<l.size()&&(l[s]==' '||l[s]=='\t'))++s;
            lines.back().pop_back();lines.back()+=l.substr(s);
            continue;
        }
        lines.push_back(l);
    }
    auto unescape=[](const std::string& s,size_t& i)->U16 {  // after the opening quote, to the closing one
        U16 out;
        while(i<s.size()&&s[i]!='"') {
            if(s[i]=='\\'&&i+1<s.size()) {
                const char e=s[++i];
                if(e=='n')out+=u'\n';else if(e=='r')out+=u'\r';else if(e=='t')out+=u'\t';else if(e=='0')out+=u'\0';
                else if(e=='x') {unsigned v=0;size_t k=i+1;while(k<s.size()&&isxdigit(uint8_t(s[k])))v=v*16+unsigned(std::stoi(std::string(1,s[k++]),nullptr,16));out+=char16_t(v);i=k-1;}
                else out+=char16_t(uint8_t(e));
            } else out+=char16_t(uint8_t(s[i]));
            ++i;
        }
        ++i;
        return out;
    };
    auto bytes=[](const std::string& s,size_t i) {
        std::vector<uint8_t> out;
        while(i<s.size()) {
            while(i<s.size()&&(s[i]==','||s[i]==' '))++i;
            if(i+1>=s.size()||!isxdigit(uint8_t(s[i])))break;
            out.push_back(uint8_t(std::stoi(s.substr(i,2),nullptr,16)));i+=2;
        }
        return out;
    };
    auto stringBytes=[](const U16& v) {std::vector<uint8_t> d((v.size()+1)*2,0);std::memcpy(d.data(),v.data(),v.size()*2);return d;};
    Key* k=nullptr;
    for(const std::string& l:lines) {
        if(l.empty()||l[0]==';'||l[0]=='#'||l.rfind("WINE REGISTRY",0)==0)continue;
        if(l[0]=='[') {
            size_t i=1;U16 name;
            while(i<l.size()&&l[i]!=']') {
                if(l[i]=='\\'&&i+1<l.size()&&l[i+1]=='\\') {name+=u'\\';i+=2;continue;}
                name+=char16_t(uint8_t(l[i]));++i;
            }
            k=r.walk(&base,Tokens(name),true);
            continue;
        }
        if(!k)Stop("a value before any key in "+file);
        size_t i=0;U16 name;
        if(l[0]=='@')i=1;
        else if(l[0]=='"') {i=1;name=unescape(l,i);}
        else Stop("a registry line "+l);
        if(i>=l.size()||l[i]!='=')Stop("a registry line "+l);
        ++i;
        Value v;v.name=name;
        if(l[i]=='"') {++i;v.type=1;v.data=stringBytes(unescape(l,i));}
        else if(l.compare(i,6,"dword:")==0) {v.type=4;const uint32_t d=uint32_t(std::stoul(l.substr(i+6),nullptr,16));v.data.resize(4);std::memcpy(v.data.data(),&d,4);}
        else if(l.compare(i,4,"hex:")==0) {v.type=3;v.data=bytes(l,i+4);}
        else if(l.compare(i,4,"hex(")==0) {const size_t e=l.find("):",i);v.type=uint32_t(std::stoul(l.substr(i+4,e-i-4),nullptr,16));v.data=bytes(l,e+2);}
        else if(l.compare(i,4,"str(")==0) {
            const size_t e=l.find("):",i);v.type=uint32_t(std::stoul(l.substr(i+4,e-i-4),nullptr,16));
            size_t q=e+3;U16 text=unescape(l,q);v.data=stringBytes(text);
        }
        else Stop("a registry value "+l);
        k->values[Upper(name)]=std::move(v);
    }
}
void Registry::load(Win32Registry& s) {
    settings=&s;
    LoadRegFile(*this,hklm,TSE_MSM2_MACHINE_REG);
    LoadRegFile(*this,hkcu,TSE_MSM2_USER_REG);
    s.Load([&](const std::string& path){(void)walk(path.rfind("HKLM\\",0)==0?&hklm:&hkcu,Tokens(Widen(path.substr(5))),true);},
           [&](const std::string& path,const std::string& name,uint32_t type,const std::vector<uint8_t>& data) {
               Key* k=walk(path.rfind("HKLM\\",0)==0?&hklm:&hkcu,Tokens(Widen(path.substr(5))),true);
               k->values[Upper(Widen(name))]=Value{Widen(name),type,data};
           });
    // the host processor's brand string, as Wine's create_hardware_registry_keys writes it
    Key* cpu=walk(&hklm,Tokens(u"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"),true);
    uint32_t b[12];
    for(uint32_t k=0;k<3;++k)__cpuid(0x80000002+k,b[4*k],b[4*k+1],b[4*k+2],b[4*k+3]);
    const char* brand=reinterpret_cast<const char*>(b);
    U16 text=Widen(std::string(brand,strnlen(brand,48)));
    std::vector<uint8_t> d((text.size()+1)*2,0);std::memcpy(d.data(),text.data(),text.size()*2);
    cpu->values[u"PROCESSORNAMESTRING"]=Value{u"ProcessorNameString",1,d};
}
Registry& Loaded(Win32Call& c) {
    Registry& r=R();
    if(!r.settings)r.load(c.win.registry());
    return r;
}

// RegQueryValueExW over a found value (Wine: copies the bytes; a string without its NUL gets one when it fits)
uint32_t QueryW(const Value& v,uint64_t type,uint64_t data,uint64_t count) {
    if(type)Wr<uint32_t>(type,v.type);
    if(!data) {if(count)Wr<uint32_t>(count,uint32_t(v.data.size()));return 0;}
    const uint32_t cap=Rd<uint32_t>(count);
    Wr<uint32_t>(count,uint32_t(v.data.size()));
    if(v.data.size()>cap)return 234;  // ERROR_MORE_DATA
    std::memcpy(reinterpret_cast<void*>(data),v.data.data(),v.data.size());
    if(IsString(v.type)&&v.data.size()+2<=cap&&v.data.size()>=2&&Rd<char16_t>(data+v.data.size()-2))Wr<char16_t>(data+v.data.size(),0);
    return 0;
}
// RegQueryValueExA: strings as the ANSI code page (ASCII here); the size is the ANSI length
uint32_t QueryA(const Value& v,uint64_t type,uint64_t data,uint64_t count) {
    const uint32_t cap=count?Rd<uint32_t>(count):0;
    if(type)Wr<uint32_t>(type,v.type);
    if(!IsString(v.type))return QueryW(v,0,data,count);
    std::string a;
    for(size_t i=0;i+1<v.data.size();i+=2) {const char16_t ch=char16_t(v.data[i]|v.data[i+1]<<8);if(ch>=0x80)Stop("a non-ASCII registry string for an ANSI call");a+=char(ch);}
    if(count)Wr<uint32_t>(count,uint32_t(a.size()));
    if(!data)return 0;
    if(a.size()>cap)return 234;
    std::memcpy(reinterpret_cast<void*>(data),a.data(),a.size());
    if(a.size()<cap&&!a.empty()&&a.back())Wr<char>(data+a.size(),0);
    return 0;
}
}  // namespace

bool Win32RegQuery(Win32Call& c,uint64_t root,const std::u16string& path,const std::u16string& name,uint32_t& type,
                   std::vector<uint8_t>& data) {
    Registry& r=Loaded(c);
    std::lock_guard<std::mutex> lock(r.mutex);
    Key* k=r.walk(r.root(root),Tokens(path),false);
    if(!k)return false;
    auto it=k->values.find(Upper(name));
    if(it==k->values.end())return false;
    type=it->second.type;data=it->second.data;
    return true;
}
std::vector<std::u16string> Win32RegEnumKeys(Win32Call& c,uint64_t root,const std::u16string& path) {
    Registry& r=Loaded(c);
    std::lock_guard<std::mutex> lock(r.mutex);
    std::vector<std::u16string> out;
    Key* k=r.walk(r.root(root),Tokens(path),false);
    if(!k)return out;
    for(auto& [upper,sub]:k->subkeys)out.push_back(sub->name);
    return out;
}
void Win32RegSet(Win32Call& c,uint64_t root,const std::u16string& path,const std::u16string& name,uint32_t type,
                 const std::vector<uint8_t>& data) {
    Registry& r=Loaded(c);
    std::lock_guard<std::mutex> lock(r.mutex);
    Key* k=r.walk(r.root(root),Tokens(path),true);
    if(GameKey(k->path))Stop("Win32RegSet under the game's key");
    k->values[Upper(name)]=Value{name,type,data};
}

void RegisterWin32Registry(std::map<std::string,Win32Handler>& h) {
    auto A=[&](const char* name,Win32Handler f) {
        h[std::string("advapi32.dll!")+name]=f;
        h[std::string("kernelbase.dll!")+name]=std::move(f);  // Wine's advapi32 forwards these to kernelbase
    };
    // RegOpenKeyExW/A(key, subkey, options, access, result)
    auto openKey=[](Win32Call& c,const U16& sub,uint64_t out) {
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if(!out) {c.ret(87);return;}
        Key* base=r.key(c.arg(0));
        if(!base) {c.ret(6);return;}
        Key* k=r.walk(base,Tokens(sub),false);
        if(!k) {Wr<uint64_t>(out,0);c.ret(2);return;}
        Wr<uint64_t>(out,r.open(k));c.ret(0);
    };
    A("RegOpenKeyExW",[openKey](Win32Call& c){openKey(c,WideArg(c.arg(1)),c.arg(4));});
    A("RegOpenKeyExA",[openKey](Win32Call& c){openKey(c,AnsiArg(c.arg(1)),c.arg(4));});
    A("RegOpenKeyW",[openKey](Win32Call& c){  // a null or empty name: the same key
        if(!c.arg(2)) {c.ret(87);return;}
        if(!c.arg(1)||!Rd<char16_t>(c.arg(1))) {Wr<uint64_t>(c.arg(2),c.arg(0));c.ret(0);return;}
        openKey(c,WideArg(c.arg(1)),c.arg(2));});
    // RegCreateKeyExW/A(key, subkey, reserved, class, options, access, security, result, disposition)
    auto createKey=[](Win32Call& c,const U16& sub,uint64_t out,uint64_t disposition) {
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if(!out) {c.ret(998);return;}  // ERROR_NOACCESS (Wine writes through it)
        Key* base=r.key(c.arg(0));
        if(!base) {c.ret(6);return;}
        Key* existing=r.walk(base,Tokens(sub),false);
        Key* k=existing?existing:r.walk(base,Tokens(sub),true);
        if(!existing&&GameKey(k->path))r.settings->CreateKey(k->path);
        Wr<uint64_t>(out,r.open(k));
        if(disposition)Wr<uint32_t>(disposition,existing?2:1);  // REG_OPENED_EXISTING_KEY / REG_CREATED_NEW_KEY
        c.ret(0);
    };
    A("RegCreateKeyExW",[createKey](Win32Call& c){createKey(c,WideArg(c.arg(1)),c.arg(7),c.arg(8));});
    A("RegCreateKeyExA",[createKey](Win32Call& c){createKey(c,AnsiArg(c.arg(1)),c.arg(7),c.arg(8));});
    A("RegCreateKeyW",[createKey](Win32Call& c){createKey(c,WideArg(c.arg(1)),c.arg(2),0);});  // (key, subkey, result)
    A("RegCloseKey",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if(r.predefined(c.arg(0))) {c.ret(0);return;}
        c.ret(r.handles.erase(c.arg(0))?0:6);});
    // RegQueryValueExW/A(key, name, reserved, type, data, count)
    auto query=[](Win32Call& c,const U16& name,bool wide) {
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if((c.arg(4)&&!c.arg(5))||c.arg(2)) {c.ret(87);return;}
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        if(!wide&&c.arg(3))Wr<uint32_t>(c.arg(3),0);  // REG_NONE first, as Wine's A call
        auto it=k->values.find(Upper(name));
        if(it==k->values.end()) {if(!c.arg(4)&&c.arg(5))Wr<uint32_t>(c.arg(5),0);c.ret(2);return;}
        c.ret(wide?QueryW(it->second,c.arg(3),c.arg(4),c.arg(5)):QueryA(it->second,c.arg(3),c.arg(4),c.arg(5)));
    };
    A("RegQueryValueExW",[query](Win32Call& c){query(c,WideArg(c.arg(1)),true);});
    A("RegQueryValueExA",[query](Win32Call& c){query(c,AnsiArg(c.arg(1)),false);});
    // RegGetValueW/A(key, subkey, value, flags, type, data, size): RRF_RT_* type filter; strings get their NUL;
    // REG_EXPAND_SZ only with RRF_NOEXPAND here (expansion stops)
    auto getValue=[](Win32Call& c,const U16& sub,const U16& name,bool wide) {
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        const uint32_t flags=uint32_t(c.arg(3));
        const uint64_t type=c.arg(4),data=c.arg(5),size=Rd<uint64_t>(c.entryRsp+8+8*6);
        if(data&&!size) {c.ret(87);return;}
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        if(!sub.empty()&&!(k=r.walk(k,Tokens(sub),false))) {c.ret(2);return;}
        auto it=k->values.find(Upper(name));
        if(it==k->values.end()) {c.ret(2);return;}
        Value v=it->second;
        if(v.type==2&&!(flags&0x10000000))Stop("RegGetValue of a REG_EXPAND_SZ to expand");
        const uint32_t allowed=flags&0xffff;
        const bool ok=(allowed==0xffff)||(allowed&(1u<<v.type))||((allowed&0x18)==0x18&&v.type==11);
        if(!ok) {if(data&&size)std::memset(reinterpret_cast<void*>(data),0,Rd<uint32_t>(size));c.ret(1630);return;}  // ERROR_UNSUPPORTED_TYPE
        if(IsString(v.type)&&(v.data.size()<2||v.data[v.data.size()-1]||v.data[v.data.size()-2])) {v.data.push_back(0);v.data.push_back(0);}
        c.ret(wide?QueryW(v,type,data,size):QueryA(v,type,data,size));
    };
    A("RegGetValueW",[getValue](Win32Call& c){getValue(c,WideArg(c.arg(1)),WideArg(c.arg(2)),true);});
    A("RegGetValueA",[getValue](Win32Call& c){getValue(c,AnsiArg(c.arg(1)),AnsiArg(c.arg(2)),false);});
    // RegSetValueExW/A(key, name, reserved, type, data, size)
    auto setValue=[](Win32Call& c,const U16& name,bool wide) {
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        const uint32_t type=uint32_t(c.arg(3));
        const auto* p=reinterpret_cast<const uint8_t*>(c.arg(4));
        std::vector<uint8_t> data(p,p+uint32_t(Rd<uint64_t>(c.entryRsp+8+8*5)));
        if(!wide&&IsString(type)) {  // ANSI text: to UTF-16 (ASCII)
            std::vector<uint8_t> w;
            for(uint8_t ch:data) {if(ch>=0x80)Stop("a non-ASCII ANSI registry string");w.push_back(ch);w.push_back(0);}
            data=w;
        }
        k->values[Upper(name)]=Value{name,type,data};
        if(GameKey(k->path))r.settings->SetValue(k->path,Narrow(name),type,data);
        c.ret(0);
    };
    A("RegSetValueExW",[setValue](Win32Call& c){setValue(c,WideArg(c.arg(1)),true);});
    A("RegSetValueExA",[setValue](Win32Call& c){setValue(c,AnsiArg(c.arg(1)),false);});
    // RegEnumKeyExW(key, index, name, name chars*, reserved, class, class chars*, filetime)
    A("RegEnumKeyExW",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if(c.arg(4)) {c.ret(87);return;}
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        const uint32_t index=uint32_t(c.arg(1));
        if(index>=k->subkeys.size()) {c.ret(259);return;}  // ERROR_NO_MORE_ITEMS
        auto it=k->subkeys.begin();std::advance(it,index);
        const U16& name=it->second->name;
        const uint64_t out=c.arg(2),len=c.arg(3),cls=c.arg(5),clsLen=Rd<uint64_t>(c.entryRsp+8+8*6),ft=Rd<uint64_t>(c.entryRsp+8+8*7);
        if(ft)Wr<uint64_t>(ft,0);
        if(name.size()>=Rd<uint32_t>(len)||(cls&&clsLen&&0>=Rd<uint32_t>(clsLen))) {c.ret(234);return;}
        Wr<uint32_t>(len,uint32_t(name.size()));
        for(size_t i=0;i<name.size();++i)Wr<char16_t>(out+2*i,name[i]);
        Wr<char16_t>(out+2*name.size(),0);
        if(clsLen) {Wr<uint32_t>(clsLen,0);if(cls)Wr<char16_t>(cls,0);}
        c.ret(0);});
    // RegEnumValueW(key, index, name, name chars*, reserved, type*, data, data bytes*)
    A("RegEnumValueW",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if(c.arg(4)) {c.ret(87);return;}
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        const uint32_t index=uint32_t(c.arg(1));
        if(index>=k->values.size()) {c.ret(259);return;}
        auto it=k->values.begin();std::advance(it,index);
        const Value& v=it->second;
        const uint64_t out=c.arg(2),len=c.arg(3),type=Rd<uint64_t>(c.entryRsp+8+8*5),data=Rd<uint64_t>(c.entryRsp+8+8*6),
                       count=Rd<uint64_t>(c.entryRsp+8+8*7);
        if(data&&!count) {c.ret(87);return;}
        if(v.name.size()>=Rd<uint32_t>(len)) {c.ret(234);return;}
        if(data&&v.data.size()>Rd<uint32_t>(count)) {Wr<uint32_t>(count,uint32_t(v.data.size()));c.ret(234);return;}
        Wr<uint32_t>(len,uint32_t(v.name.size()));
        for(size_t i=0;i<v.name.size();++i)Wr<char16_t>(out+2*i,v.name[i]);
        Wr<char16_t>(out+2*v.name.size(),0);
        if(type)Wr<uint32_t>(type,v.type);
        if(data)std::memcpy(reinterpret_cast<void*>(data),v.data.data(),v.data.size());
        if(count)Wr<uint32_t>(count,uint32_t(v.data.size()));
        c.ret(0);});
    // RegQueryInfoKeyW(key, class, class chars*, reserved, subkeys*, max subkey name*, max class*, values*,
    //                  max value name*, max value data*, security*, last write*)
    A("RegQueryInfoKeyW",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        auto arg=[&](int i){return Rd<uint64_t>(c.entryRsp+8+8*uint64_t(i));};
        uint32_t maxSub=0,maxName=0,maxData=0;
        for(auto& [n,s]:k->subkeys)maxSub=std::max<uint32_t>(maxSub,uint32_t(s->name.size()));
        for(auto& [n,v]:k->values) {maxName=std::max<uint32_t>(maxName,uint32_t(v.name.size()));maxData=std::max<uint32_t>(maxData,uint32_t(v.data.size()));}
        if(c.arg(1)) {if(c.arg(2)&&!Rd<uint32_t>(c.arg(2))) {c.ret(234);return;}Wr<char16_t>(c.arg(1),0);}
        if(c.arg(2))Wr<uint32_t>(c.arg(2),0);
        if(arg(4))Wr<uint32_t>(arg(4),uint32_t(k->subkeys.size()));
        if(arg(5))Wr<uint32_t>(arg(5),maxSub);
        if(arg(6))Wr<uint32_t>(arg(6),0);
        if(arg(7))Wr<uint32_t>(arg(7),uint32_t(k->values.size()));
        if(arg(8))Wr<uint32_t>(arg(8),maxName);
        if(arg(9))Wr<uint32_t>(arg(9),maxData);
        if(arg(10))Wr<uint32_t>(arg(10),0);
        if(arg(11))Wr<uint64_t>(arg(11),0);
        c.ret(0);});
    // RegDeleteKeyW(key, subkey) (kernelbase RegDeleteKeyExW): "" deletes the key itself, else the opened subkey;
    // NtDeleteKey refuses a key with subkeys (ERROR_ACCESS_DENIED).
    A("RegDeleteKeyW",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        if(!c.arg(1)) {c.ret(87);return;}
        Key* base=r.key(c.arg(0));
        if(!base) {c.ret(6);return;}
        if(base->deleted)Stop("an operation on a deleted registry key");
        const U16 sub=WideArg(c.arg(1));
        Key* k=sub.empty()?base:r.walk(base,Tokens(sub),false);
        if(!k) {c.ret(2);return;}
        c.ret(r.remove(k));});
    // RegDeleteTreeW(key, subkey) (kernelbase): the subkeys deleted recursively, then the named subkey itself, or,
    // without a subkey name, the key's values.
    A("RegDeleteTreeW",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        Key* base=r.key(c.arg(0));
        if(!base) {c.ret(6);return;}
        if(base->deleted)Stop("an operation on a deleted registry key");
        const U16 sub=c.arg(1)?WideArg(c.arg(1)):U16();
        Key* k=sub.empty()?base:r.walk(base,Tokens(sub),false);
        if(!k) {c.ret(2);return;}
        std::function<uint32_t(Key*)> tree=[&](Key* key)->uint32_t {
            while(!key->subkeys.empty()) {
                Key* child=key->subkeys.begin()->second.get();
                if(const uint32_t e=tree(child))return e;
                if(const uint32_t e=r.remove(child))return e;
            }
            return 0;
        };
        if(const uint32_t e=tree(k)) {c.ret(e);return;}
        if(!sub.empty()) {c.ret(r.remove(k));return;}
        if(GameKey(k->path)&&!k->values.empty())Stop("deleting values of the game's key");
        k->values.clear();
        c.ret(0);});
    A("RegDeleteValueW",[](Win32Call& c){
        Registry& r=Loaded(c);std::lock_guard<std::mutex> l(r.mutex);
        Key* k=r.key(c.arg(0));
        if(!k) {c.ret(6);return;}
        if(GameKey(k->path))Stop("a registry value deleted under the game's key");
        c.ret(k->values.erase(Upper(WideArg(c.arg(1))))?0:2);});
}
}  // namespace tse
