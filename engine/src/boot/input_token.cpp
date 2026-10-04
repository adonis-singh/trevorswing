#include "input_token.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input token provider required");return f(std::forward<A>(a)...);
}
template<class T>uint64_t address(T& v){return reinterpret_cast<uint64_t>(&v);}
uint64_t sidBytes(uint64_t p){return 8u+uint64_t(read<uint8_t>(p,1))*4u;}
void append(uint64_t node,uint64_t head){
    write(node,0,head);const auto previous=read<uint64_t>(head,8);
    write(node,8,previous);write(previous,0,node);write(head,8,node);
}
// Installed memdup3d430 calls raw malloc, not mem_alloc's0x55 fill.
uint64_t duplicate(uint64_t p,uint64_t bytes,InputTokenState& state,InputTokenServices& services){
    const auto copy=call(services.objects.allocate,bytes);
    if(copy)std::memcpy(reinterpret_cast<void*>(copy),reinterpret_cast<void*>(p),bytes);
    else{state.objects.error=0xc0000017;if(state.objects.currentThread)write(state.objects.currentThread,0x170,state.objects.error);}
    return copy;
}
template<size_t N>std::array<uint8_t,8+N*4> sid(uint8_t authority,std::array<uint32_t,N> values){
    std::array<uint8_t,8+N*4> result{};result[0]=1;result[1]=N;result[7]=authority;
    std::memcpy(result.data()+8,values.data(),N*4);return result;
}
// Installed immutable SID definitions964a0..96800; local user's four final subauthorities are mutable.
const auto anonymousSid=sid(5,std::array<uint32_t,1>{7});
const auto worldSid=sid(1,std::array<uint32_t,1>{0});
const auto localSid=sid(2,std::array<uint32_t,1>{0});
const auto interactiveSid=sid(5,std::array<uint32_t,1>{4});
const auto authenticatedSid=sid(5,std::array<uint32_t,1>{11});
const auto domainSid=sid(5,std::array<uint32_t,5>{21,0,0,0,513});
const auto highSid=sid(16,std::array<uint32_t,1>{0x3000});
}
InputTokenStorage::InputTokenStorage():localUserSid_(sid(5,std::array<uint32_t,5>{21,0,0,0,1000})){}
InputTokenState InputTokenStorage::state(uint64_t ops,InputObjectState objects){return {previousLuid_,localUserSid_,ops,objects};}
uint64_t createInputDefaultDacl(InputTokenState& state,InputTokenServices& services){
    const auto p=allocateInputMemory(0x40,state.objects,services.objects);if(!p)return 0;
    // Installed vectors94660/94670 overlap at output+30; preserve both native stores.
    const std::array<uint32_t,4> first{0x501,0x05000000,21,0},second{0,0,0,0x201};
    write(p,0,uint64_t(0x200400002));write(p,0x24,first);
    write(p,8,uint64_t(0x1000000000140000));write(p,0x10,uint64_t(0x0500000000000101));
    write(p,0x18,uint32_t(0x12));write(p,0x1c,uint64_t(0x1000000000240000));write(p,0x30,second);return p;
}
uint64_t createInputToken(InputTokenRequest a,InputTokenState& state,InputTokenServices& services){
    const auto token=allocateInputObject(state.ops,state.objects,services.objects);if(!token)return 0;
    const auto low=uint32_t(state.previousLuid);
    state.previousLuid=(state.previousLuid&0xffffffff00000000ULL)|uint32_t(low+1u);write(token,0x58,state.previousLuid);
    if(a.modifiedId)write(token,0x60,read<uint64_t>(a.modifiedId));
    else{state.previousLuid=(state.previousLuid&0xffffffff00000000ULL)|uint32_t(low+2u);write(token,0x60,state.previousLuid);}
    write(token,0xa8,uint64_t(0));write(token,0x68,std::array<uint64_t,2>{token+0x68,token+0x68});
    write(token,0x78,std::array<uint64_t,2>{token+0x78,token+0x78});write(token,0x98,uint64_t(0));
    write(token,0x48,std::array<uint64_t,2>{token+0x48,token+0x48});
    write(token,0xa0,a.primary);write(token,0xa4,a.impersonation);
    write(token,0xb0,a.primary?uint32_t(-1):a.session);write(token,0xb4,a.elevation);
    const auto user=duplicate(a.userSid,sidBytes(a.userSid),state,services);write(token,0x88,user);
    if(!user){releaseInputObject(token,services.objects);return 0;}
    for(uint32_t i=0;i<a.groupCount;++i,a.groups+=16){
        const auto node=allocateInputMemory(0x1cu+uint64_t(read<uint8_t>(read<uint64_t>(a.groups),1))*4u,state.objects,services.objects);
        if(!node){releaseInputObject(token,services.objects);return 0;}
        const auto source=read<uint64_t>(a.groups);write(node,0x10,read<uint32_t>(a.groups,8));
        std::memcpy(reinterpret_cast<void*>(node+0x14),reinterpret_cast<void*>(source),sidBytes(source));append(node,token+0x78);
        if(i==a.primaryGroup)write(token,0x90,std::array<uint64_t,2>{node+0x14,node+0x14});
    }
    if(a.privilegeCount){
        const auto end=a.privileges+uint64_t(a.privilegeCount)*12u;
        do{
            const auto enabled=read<uint32_t>(a.privileges,8)&2u,lo=read<uint32_t>(a.privileges),hi=read<uint32_t>(a.privileges,4);
            const auto node=allocateInputMemory(0x20,state.objects,services.objects);
            if(!node){releaseInputObject(token,services.objects);return 0;}
            const auto flags=read<uint8_t>(node,0x18);write(node,0x10,lo);write(node,0x14,hi);a.privileges+=12;
            write(node,0x18,uint8_t((flags&0xfcu)|(enabled>>1)|enabled));append(node,token+0x68);
        }while(a.privileges!=end);
    }
    if(a.defaultDacl){
        const auto copy=duplicate(a.defaultDacl,read<uint16_t>(a.defaultDacl,2),state,services);write(token,0xa8,copy);
        if(!copy){releaseInputObject(token,services.objects);return 0;}
    }
    return token;
}
int32_t assignInputTokenLabel(uint64_t token,uint64_t source,InputTokenState& state,InputTokenServices& services){
    const auto length=sidBytes(source),bytes=length+0x24,aclLength=length+0x10;
    const auto p=allocateInputMemory(bytes,state.objects,services.objects);if(!p)return 0;
    write(p,0xc,uint32_t(aclLength));write(p,0,uint64_t(0x10));write(p,8,uint32_t(0));write(p,0x10,uint32_t(0));write(p,0x14,uint16_t(2));
    const auto copied=sidBytes(source);write(p,0x1c,uint16_t(0x11));write(p,0x16,uint16_t(aclLength));
    write(p,0x18,uint32_t(1));write(p,0x1e,uint16_t(copied+8));write(p,0x20,uint32_t(1));
    std::memcpy(reinterpret_cast<void*>(p+0x24),reinterpret_cast<void*>(source),copied);
    if(!call(services.validDescriptor,p,uint32_t(bytes)))throw std::logic_error("input token sd_is_valid( sd, sd_size )");
    const auto result=call(services.setDescriptor,token,p,uint32_t(0x10),token);call(services.objects.free,p);return result;
}
uint64_t createInputAdminToken(uint32_t primary,uint32_t session,uint32_t elevation,uint32_t impersonation,
                              InputTokenState& state,InputTokenServices& services){
    auto administrators=sid(5,std::array<uint32_t,2>{32,544}),users=sid(5,std::array<uint32_t,2>{32,545});
    auto logon=sid(5,std::array<uint32_t,3>{5,0,0});
    const auto uid=call(services.userId);
    const auto user=uid==call(services.userId)?address(state.localUserSid):address(anonymousSid);
    const auto dacl=createInputDefaultDacl(state,services);
    struct Group{uint64_t sid;uint32_t attributes,padding;};
    std::array<Group,8> groups{{{address(worldSid),7,0},{address(localSid),7,0},{address(interactiveSid),7,0},
        {address(authenticatedSid),7,0},{address(domainSid),15,0},{address(administrators),15,0},{address(users),7,0},{address(logon),0xc0000007,0}}};
    struct Privilege{uint32_t low,high,attributes;};
    // Installed admin stack writes694cd..696a2, including four enabled entries.
    constexpr uint32_t ids[]={23,7,8,17,18,12,19,24,9,20,22,11,13,14,10,15,5,25,28,29,30};
    std::array<Privilege,21> privileges;
    for(unsigned i=0;i<privileges.size();++i)privileges[i]={ids[i],0,(ids[i]==23||ids[i]==10||ids[i]==29||ids[i]==30)?2u:0u};
    const auto token=createInputToken({primary,impersonation,user,address(groups),8,address(privileges),21,dacl,0,4,session,elevation},state,services);
    // Native69715 dereferences the returned token even on allocation failure.
    if(!read<uint64_t>(token,0x98))throw std::logic_error("input token token->primary_group");
    if(!assignInputTokenLabel(token,address(highSid),state,services)){releaseInputObject(token,services.objects);return 0;}
    call(services.objects.free,dacl);return token;
}
void initializeInputUserSid(InputTokenState& state,InputTokenServices& services){
    const auto file=call(services.openFile,"/etc/machine-id","r");
    bool readFailure=false;
    if(file){
        std::array<char,17> text;const auto count=call(services.readFile,text.data(),uint64_t(1),uint64_t(16),file);
        call(services.closeFile,file);
        if(count==16){
            text[16]=0;const auto value=call(services.parseUnsigned,text.data(),static_cast<char**>(nullptr),int32_t(16));
            write(address(state.localUserSid),0xc,uint32_t(value>>32));write(address(state.localUserSid),0x10,uint32_t(value));
            const auto uid=call(services.userId);write(address(state.localUserSid),0x14,uid);return;
        }
        readFailure=true;
    }
    const auto number=call(services.errorNumber);const auto message=call(services.errorString,number);
    call(services.logError,readFailure?"Failed to read /etc/machine-id, error %s.\n":"Failed to open /etc/machine-id, error %s.\n",message);
}
}
