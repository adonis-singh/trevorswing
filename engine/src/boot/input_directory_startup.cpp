#include "input_directory_startup.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,const char* required,A&&... a){
    if(!f)throw std::logic_error(required);return f(std::forward<A>(a)...);
}
uint32_t error(InputDirectoryState& s){auto& o=s.handles.objects;return o.currentThread?read<uint32_t>(o.currentThread,0x170):o.error;}
// Installed af1b0..af440: exact UTF16 policy records, not captured namespace objects.
const std::array<InputUnicodeString,42>& names(){
    static const char16_t* text[]={u"Session",u"Local",u"Global",u"WindowStations",u"Windows",u"DosDevices",u"BNOLINKS",u"Sessions",u"BaseNamedObjects",u"__wine_session",u"__wine_user_shared_data",u"NlsSectionLANG_INTL",u"CritSecOutOfMemoryEvent",u"LowMemoryCondition",u"LowPagedPoolCondition",u"LowNonPagedPoolCondition",u"HighMemoryCondition",u"HighPagedPoolCondition",u"HighNonPagedPoolCondition",u"\\Device\\ConDrv\\Console",u"CON",u"\\Device\\ConDrv\\CurrentOut",u"CONOUT$",u"\\Device\\ConDrv\\CurrentIn",u"CONIN$",u"MAILSLOT",u"PIPE",u"NUL",u"Global",u"GLOBALROOT",u"DosDevices",u"Afd",u"ConDrv",u"Null",u"MailSlot",u"NamedPipe",u"NLS",u"??",u"KernelObjects",u"ObjectTypes",u"Device",u"Driver"};
    static const std::array<InputUnicodeString,42> values=[](){
        constexpr uint32_t bytes[]={14,10,12,28,14,20,16,16,32,28,46,38,46,36,42,48,38,44,50,44,6,50,14,48,12,16,8,6,12,20,20,6,12,8,16,18,6,4,26,22,12,12};
        std::array<InputUnicodeString,42> result{};for(unsigned i=0;i<result.size();++i)result[i]={reinterpret_cast<uint64_t>(text[i]),bytes[i]};return result;
    }();return values;
}
}
InputDirectoryStartupDefinitions::InputDirectoryStartupDefinitions(InputObjectTypes& types):types(types.namedTypes()),objectTypeOps(types.ops(InputObjectKind::ObjectType)){}
const InputUnicodeString& InputDirectoryStartupDefinitions::name(uint32_t source)const{
    if(source<0xaf1b0||source>0xaf440||(source-0xaf1b0)%16)throw std::logic_error("input directory actual name source required");
    return names()[(source-0xaf1b0)/16];
}
uint64_t createInputNamespace(uint32_t buckets,InputObjectState& state,InputObjectServices& services){
    const auto bytes=uint64_t(buckets-1u)*16+0x18;
    const auto result=allocateInputMemory(bytes,state,services);if(!result)return 0;
    write(result,0,buckets);for(uint64_t i=0;i<buckets;++i){const auto head=result+8+i*16;write(head,0,std::array<uint64_t,2>{head,head});}return result;
}
uint64_t createInputDirectory(uint64_t root,const InputUnicodeString* name,uint32_t attributes,
                              uint32_t buckets,uint64_t descriptor,InputDirectoryState& state,InputDirectoryCreationServices& services){
    const auto result=call(services.namedObject,"input directory named-object producer required",root,state.directoryOps,name,attributes,descriptor);
    if(!result)return 0;
    if(error(state)!=0x40000000){
        const auto ns=createInputNamespace(buckets,state.handles.objects,services.objects);write(result,0x48,ns);
        if(!ns){releaseInputObject(result,services.objects);return 0;}
    }
    return result;
}
void initializeInputDirectories(uint64_t intlFd,const InputDirectoryStartupDefinitions& defs,
                                InputDirectoryStartupState& state,InputDirectoryStartupServices& v){
    auto& s=state.directory;auto& objects=v.creation.objects;
    auto name=[&](uint32_t source)->const InputUnicodeString&{return defs.name(source);};
    auto directory=[&](uint64_t root,uint32_t source){return createInputDirectory(root,&name(source),16,7,0,s,v.creation);};
    auto release=[&](uint64_t object){releaseInputObject(object,objects);};
    auto device=[&](uint64_t source,uint64_t root,uint32_t text,std::string_view path={}){
        return call(v.device,"input directory device producer required",source,root,name(text),uint32_t(16),uint64_t(0),path);};
    s.rootDirectory=createInputDirectory(0,nullptr,16,7,0,s,v.creation);
    const auto driver=directory(s.rootDirectory,0xaf440);
    const auto devices=directory(s.rootDirectory,0xaf430);
    state.typesDirectory=directory(s.rootDirectory,0xaf420);
    const auto kernel=directory(s.rootDirectory,0xaf410);
    const auto global=directory(s.rootDirectory,0xaf400);
    const auto nls=directory(s.rootDirectory,0xaf3f0);
    const auto pipe=device(0x3c650,devices,0xaf3e0);
    const auto mailslot=device(0x35a80,devices,0xaf3d0);
    const auto nullDevice=device(0x269b0,devices,0xaf3c0,"/dev/null");
    release(device(0x228d0,devices,0xaf3b0));release(device(0x61640,devices,0xaf3a0));
    call(v.session,"input directory session producer required",uint32_t(0));
    call(v.session,"input directory session producer required",uint32_t(1));
    for(uint32_t i=0;i<22;++i){
        const auto type=defs.types[i];if(!type)throw std::logic_error("input directory live type producer required");
        const auto object=call(v.creation.namedObject,"input directory named-object producer required",state.typesDirectory,
            defs.objectTypeOps,reinterpret_cast<const InputUnicodeString*>(type),uint32_t(16),uint64_t(0));
        if(object)write(type,0x24,i);release(object);
    }
    auto objectLink=[&](uint64_t root,uint32_t text,uint64_t target){
        release(call(v.objectLink,"input directory object-link producer required",root,name(text),uint32_t(16),target,uint64_t(0)));};
    objectLink(s.rootDirectory,0xaf390,global);
    release(call(v.rootLink,"input directory root-link producer required",global,name(0xaf380),uint32_t(16),uint64_t(0)));
    objectLink(global,0xaf370,global);objectLink(global,0xaf360,nullDevice);objectLink(global,0xaf350,pipe);objectLink(global,0xaf340,mailslot);
    for(uint32_t text:{0xaf330u,0xaf310u,0xaf2f0u})
        release(call(v.pathLink,"input directory path-link producer required",global,name(text),uint32_t(16),name(text-16),uint64_t(0)));
    for(uint32_t text=0xaf280;text<0xaf2e0;text+=16)
        release(call(v.event,"input directory event producer required",kernel,name(text),uint32_t(16),uint32_t(1),uint32_t(0),uint64_t(0)));
    release(call(v.keyedEvent,"input directory keyed-event producer required",kernel,name(0xaf270),uint32_t(16),uint64_t(0)));
    release(call(v.fdMapping,"input directory intl mapping producer required",nls,name(0xaf260),intlFd,uint32_t(16),uint64_t(0)));
    release(call(v.userMapping,"input directory user mapping producer required",kernel,name(0xaf250),uint32_t(16),uint64_t(0)));
    release(intlFd);
    const auto session=call(v.sessionMapping,"input directory session mapping producer required",kernel,name(0xaf240),uint32_t(16),uint64_t(0));
    call(v.setSessionMapping,"input directory session mapping setter required",session);release(session);
    auto atoms=call(v.createAtoms,"input directory atom producer required");call(v.setGlobalAtoms,"input directory global-atom setter required",atoms);release(atoms);
    atoms=call(v.createAtoms,"input directory atom producer required");call(v.setUserAtoms,"input directory user-atom setter required",atoms);release(atoms);
    release(pipe);release(mailslot);release(nullDevice);release(s.rootDirectory);release(driver);release(devices);
    release(state.typesDirectory);release(kernel);release(nls);release(global);
}
}
