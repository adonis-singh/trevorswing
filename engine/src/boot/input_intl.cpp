#include "input_intl.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class F,class... A>decltype(auto) call(F& f,const char* required,A&&... a){
    if(!f)throw std::logic_error(required);return f(std::forward<A>(a)...);
}
// Native7e74f..7e8a6 computes the relative compiled data path componentwise.
uint64_t relativeDirectory(uint64_t executable,const InputIntlDefinitions& d,InputIntlServices& v){
    const char* from=d.binaryDirectory;const char* target=d.dataDirectory;
    if(!from||!target)throw std::logic_error("input intl installed directory metadata required");
    for(;;){
        while(*from=='/')++from;while(*target=='/')++target;
        const auto fEnd=std::strchr(from,'/'),tEnd=std::strchr(target,'/');
        const auto fSize=fEnd?size_t(fEnd-from):std::strlen(from),tSize=tEnd?size_t(tEnd-target):std::strlen(target);
        if(fSize!=tSize||std::memcmp(from,target,fSize))break;
        from+=fSize;target+=tSize;
        if(!*from)break;
    }
    while(*target=='/')++target;
    uint32_t parents=0;
    for(auto p=from;*p;){while(*p=='/')++p;if(!*p)break;++parents;while(*p&&*p!='/')++p;}
    const auto base=reinterpret_cast<const char*>(executable);
    const auto baseBytes=std::strlen(base),tailBytes=std::strlen(target);
    const auto output=call(v.allocate,"input intl heap producer required",uint64_t(baseBytes)+parents*3u+tailBytes+2u);
    std::memcpy(reinterpret_cast<void*>(output),base,baseBytes+1);
    auto p=reinterpret_cast<char*>(output)+baseBytes;
    for(uint32_t i=0;i<parents;++i){std::memcpy(p,"/..",4);p+=3;}
    if(*target){*p++='/';std::strcpy(p,target);}
    call(v.free,"input intl heap release required",executable);return output;
}
uint64_t executableDirectory(const InputIntlDefinitions& d,InputIntlServices& v){
    const auto executable=call(v.realPath,"input intl actual executable path required","/proc/self/exe");
    if(!executable)return 0;
    const auto path=reinterpret_cast<char*>(executable);const auto slash=std::strrchr(path,'/');
    if(!slash){call(v.free,"input intl heap release required",executable);return 0;}
    slash[1]=0;
    if(size_t(slash+1-path)>8&&std::strcmp(slash-7,"/server/")==0){
        std::memcpy(slash-7,"/nls",5);return executable;
    }
    return relativeDirectory(executable,d,v);
}
}
uint64_t loadInputIntlFile(const InputIntlDefinitions& defs,InputIntlState& state,InputIntlServices& v){
    uint32_t mode=0600;
    state.directories[0]=executableDirectory(defs,v);
    uint64_t path=0,object=0;
    for(auto directory:state.directories){
        if(!directory)continue;
        if(call(v.formatPath,"input intl path formatter required",path,reinterpret_cast<const char*>(directory))==-1)continue;
        const InputIntlOpenRequest request{0,reinterpret_cast<const char*>(path),defs.ntName,0,mode,1,7,0x60};
        object=call(v.openFd,"input intl native open_fd2c670 provider required",request);
        if(object)break;
        call(v.free,"input intl heap release required",path);
    }
    if(!object){call(v.missing,"input intl missing-file diagnostic required");throw std::logic_error("input intl fatal provider returned");}
    const auto fd=call(v.unixFd,"input intl actual FD descriptor required",object);
    readInputCaseMap(fd,reinterpret_cast<const char*>(path),state.caseMap,v.caseMap);
    call(v.free,"input intl heap release required",path);return object;
}
}
