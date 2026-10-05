// The CRT functions engine/tools/lift.py translates inline (its CRT table: memcpy/memmove/memset with Wine's register
// and stack effects, string functions, Wine's float math, qsort): handlers for the exe's own machine code, doing what
// the translation does, so native and translated runs match. Calls of them are not platform calls in the log.
#include "win32.h"
#include <cmath>
#include <cstring>

namespace tse {
using namespace msm2::lifted::code;
void RegisterWin32CrtInline(std::map<std::string,Win32Handler>& h) {
    const char* vcr="vcruntime140.dll!";
    const char* str="api-ms-win-crt-string-l1-1-0.dll!";
    const char* math="api-ms-win-crt-math-l1-1-0.dll!";
    auto H=[&](std::string dll,const char* name,Win32Handler f) {h[dll+name]=std::move(f);};
    H(vcr,"memcpy",[](Win32Call& c){liftCrtMemmove(c.c,c.entryRsp);});
    H(vcr,"memmove",[](Win32Call& c){liftCrtMemmove(c.c,c.entryRsp);});
    H(vcr,"memset",[](Win32Call& c){liftCrtMemset(c.c,c.entryRsp);});
    H(vcr,"strstr",[](Win32Call& c){c.ret(liftStrstr(c.arg(0),c.arg(1)));});
    H(str,"strncpy",[](Win32Call& c){c.ret(liftStrncpy(c.arg(0),c.arg(1),c.arg(2)));});
    H(str,"_stricmp",[](Win32Call& c){c.ret(liftStricmp(c.arg(0),c.arg(1)));});
    H(str,"tolower",[](Win32Call& c){c.ret(liftTolower(c.arg(0)));});
    H(str,"strcmp",[](Win32Call& c){c.ret(liftStrcmp(c.arg(0),c.arg(1)));});
    H("api-ms-win-crt-stdio-l1-1-0.dll!","__stdio_common_vsprintf",[](Win32Call& c){
        c.ret(liftVsprintf(c.arg(1),c.arg(2),c.arg(3),c.arg(5)));});
    auto F1=[&](const char* name,float (*f)(float)) {h[std::string(math)+name]=[f](Win32Call& c){c.retFloat(f(c.argFloat(0)));};};
    F1("tanhf",crtTanhf);F1("sinf",crtSinf);F1("cosf",crtCosf);F1("expf",crtExpf);F1("logf",crtLogf);F1("tanf",crtTanf);
    F1("asinf",crtAsinf);F1("acosf",crtAcosf);F1("atanf",crtAtanf);
    H(math,"powf",[](Win32Call& c){c.retFloat(crtPowf(c.argFloat(0),c.argFloat(1)));});
    H(math,"atan2f",[](Win32Call& c){c.retFloat(crtAtan2f(c.argFloat(0),c.argFloat(1)));});
    H(math,"fmodf",[](Win32Call& c){c.retFloat(std::fmod(c.argFloat(0),c.argFloat(1)));});
    H(math,"modff",[](Win32Call& c){c.retFloat(liftModff(c.argFloat(0),c.arg(1)));});
    H(math,"sqrtf",[](Win32Call& c){c.c.x[0]=simd::sqrt_ss(c.c.x[0]);});
    H("api-ms-win-crt-utility-l1-1-0.dll!","qsort",[](Win32Call& c){
        const uint64_t cmp=c.arg(3),rsp=c.entryRsp;
        liftQsort(c.arg(0),c.arg(1),c.arg(2),[&](uint64_t a,uint64_t b){return static_cast<int32_t>(c.win.callback(rsp,cmp,{a,b}));});});
}
// The names above: not platform calls (the translation runs them inline).
bool Win32InlineCrt(const std::string& name) {
    const size_t bang=name.find('!');
    const std::string f=bang==std::string::npos?name:name.substr(bang+1);
    static const char* names[]={"memcpy","memmove","memset","strstr","strncpy","_stricmp","tolower","strcmp",
        "__stdio_common_vsprintf","tanhf","sinf","cosf","expf","logf","tanf","asinf","acosf","atanf","powf","atan2f",
        "fmodf","modff","sqrtf","qsort"};
    for(const char* n:names)if(f==n)return true;
    return false;
}
}  // namespace tse
