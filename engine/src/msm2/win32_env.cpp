// The process environment of the MSM2 program platform: the variables a Proton prefix gives the game (user
// steamuser, C: the program's drive), case-insensitive names as Windows has them.
#include "win32.h"
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
std::u16string WideAt(uint64_t p) {std::u16string s;if(!p)return s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
std::u16string U(const std::string& s) {return std::u16string(s.begin(),s.end());}
std::string Upper(const std::u16string& w) {std::string s;for(char16_t c:w)s+=char(c>=u'a'&&c<=u'z'?c-u'a'+u'A':c);return s;}
const std::map<std::string,std::u16string>& Environment() {
    static const std::map<std::string,std::u16string> env{
        {"ALLUSERSPROFILE",u"C:\\ProgramData"},{"APPDATA",u"C:\\users\\steamuser\\AppData\\Roaming"},
        {"COMMONPROGRAMFILES",u"C:\\Program Files\\Common Files"},{"COMPUTERNAME",u"DESKTOP"},
        {"COMSPEC",u"C:\\windows\\system32\\cmd.exe"},{"HOMEDRIVE",u"C:"},{"HOMEPATH",u"\\users\\steamuser"},
        {"LOCALAPPDATA",u"C:\\users\\steamuser\\AppData\\Local"},
        {"NUMBER_OF_PROCESSORS",U(std::to_string(std::thread::hardware_concurrency()))},{"OS",u"Windows_NT"},
        {"PROCESSOR_ARCHITECTURE",u"AMD64"},{"PROGRAMDATA",u"C:\\ProgramData"},{"PROGRAMFILES",u"C:\\Program Files"},
        {"PROGRAMFILES(X86)",u"C:\\Program Files (x86)"},{"PUBLIC",u"C:\\users\\Public"},{"SYSTEMDRIVE",u"C:"},
        {"SYSTEMROOT",u"C:\\windows"},{"TEMP",u"C:\\users\\steamuser\\AppData\\Local\\Temp"},
        {"TMP",u"C:\\users\\steamuser\\AppData\\Local\\Temp"},{"USERNAME",u"steamuser"},
        {"USERPROFILE",u"C:\\users\\steamuser"},{"WINDIR",u"C:\\windows"}};
    return env;
}
}  // namespace

void RegisterWin32Environment(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    // GetUserNameA/W: Proton's advapi32 answers "steamuser" (ERROR_INSUFFICIENT_BUFFER with the size when it does
    // not fit with its NUL), the user of the prefix's C:\users\steamuser
    h["advapi32.dll!GetUserNameA"]=[](Win32Call& c){
        const uint64_t size=c.arg(1);uint32_t n;std::memcpy(&n,reinterpret_cast<const void*>(size),4);
        const uint32_t need=10;std::memcpy(reinterpret_cast<void*>(size),&need,4);
        if(n<need) {c.win.setLastError(122);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(0)),"steamuser",10);c.ret(1);};
    h["advapi32.dll!GetUserNameW"]=[](Win32Call& c){
        const uint64_t size=c.arg(1);uint32_t n;std::memcpy(&n,reinterpret_cast<const void*>(size),4);
        const uint32_t need=10;std::memcpy(reinterpret_cast<void*>(size),&need,4);
        if(n<need) {c.win.setLastError(122);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(0)),u"steamuser",20);c.ret(1);};
    K("GetEnvironmentVariableW",[](Win32Call& c){
        const auto& env=Environment();auto it=env.find(Upper(WideAt(c.arg(0))));
        if(it==env.end()) {c.win.setLastError(203);c.ret(0);return;}
        const std::u16string& v=it->second;const uint32_t cap=uint32_t(c.arg(2));
        if(v.size()+1>cap) {c.ret(uint32_t(v.size()+1));return;}
        for(size_t i=0;i<=v.size();++i)Wr<char16_t>(c.arg(1)+2*i,i<v.size()?v[i]:0);
        c.ret(uint32_t(v.size()));});
    // the environment block "NAME=value\0...\0" (a copy each call; Free* releases it)
    K("GetEnvironmentStringsW",[](Win32Call& c){
        std::u16string block;
        for(auto& [name,value]:Environment()) {block+=U(name)+u"="+value;block.push_back(0);}
        block.push_back(0);
        const uint64_t p=c.win.hostAlloc(2*block.size());
        for(size_t i=0;i<block.size();++i)Wr<char16_t>(p+2*i,block[i]);
        c.ret(p);});
    K("GetEnvironmentStringsA",[](Win32Call& c){
        std::string block;
        for(auto& [name,value]:Environment()) {
            block+=name+"=";
            for(char16_t ch:value) {if(ch>=0x80)throw std::runtime_error("MSM2 program: a non-ASCII environment value");block+=char(ch);}
            block.push_back(0);
        }
        block.push_back(0);
        const uint64_t p=c.win.hostAlloc(block.size());
        std::memcpy(reinterpret_cast<void*>(p),block.data(),block.size());
        c.ret(p);});
    K("FreeEnvironmentStringsW",[](Win32Call& c){c.win.hostFree(c.arg(0));c.ret(1);});
    K("FreeEnvironmentStringsA",[](Win32Call& c){c.win.hostFree(c.arg(0));c.ret(1);});
    K("ExpandEnvironmentStringsW",[](Win32Call& c){
        const std::u16string in=WideAt(c.arg(0));std::u16string out;
        for(size_t i=0;i<in.size();) {
            if(in[i]==u'%') {
                const size_t end=in.find(u'%',i+1);
                if(end!=std::u16string::npos) {
                    const auto& env=Environment();auto it=env.find(Upper(in.substr(i+1,end-i-1)));
                    if(it!=env.end()) {out+=it->second;i=end+1;continue;}
                    out+=in.substr(i,end-i);i=end;continue;
                }
            }
            out+=in[i++];
        }
        const uint32_t cap=uint32_t(c.arg(2));
        if(c.arg(1)&&out.size()+1<=cap)for(size_t i=0;i<=out.size();++i)Wr<char16_t>(c.arg(1)+2*i,i<out.size()?out[i]:0);
        c.ret(uint32_t(out.size()+1));});
}
}  // namespace tse
