#include "input_token.h"
#include <algorithm>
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
    write(token,0xa0,a.primary);write(token,0xa4,a.session);
    write(token,0xb0,a.primary?uint32_t(-1):a.impersonation);write(token,0xb4,a.elevation);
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
uint64_t createInputAdminToken(uint32_t primary,uint32_t impersonation,uint32_t elevation,uint32_t session,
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
    const auto token=createInputToken({primary,session,user,address(groups),8,address(privileges),21,dacl,0,4,impersonation,elevation},state,services);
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
namespace {
int32_t validAcl(uint64_t p,uint32_t bytes){
    if(bytes<=7)return 0;
    auto remaining=std::min(bytes,uint32_t(0xffff))-8u;const auto count=read<uint16_t>(p,4);p+=8;
    for(uint32_t i=0;i<count;++i){
        if(remaining<=7)return 0;
        const auto size=read<uint16_t>(p,2);if(remaining<size)return 0;
        const auto type=read<uint8_t>(p);remaining-=size;
        if(type>3&&type!=0x11)return 0;
        const auto sidSize=uint32_t(size)-8u;
        if(sidSize<=7||uint64_t(sidSize)<8u+uint64_t(read<uint8_t>(p,9))*4u)return 0;
        p+=size;
    }
    return 1;
}
void objectError(InputObjectState& state,uint32_t value){state.error=value;if(state.currentThread)write(state.currentThread,0x170,value);}
// Installed68b20 caches sizing/revision before allocation, then rereads live entries for copying.
uint64_t replaceLabels(uint64_t old,uint64_t incoming,InputObjectState& state,InputObjectServices& services){
    uint8_t revision=2;uint32_t bytes=8,count=0;
    auto measure=[&](uint64_t acl,bool labels){
        if(!acl)return;revision=std::max(revision,read<uint8_t>(acl));const auto entries=read<uint16_t>(acl,4);auto p=acl+8;
        for(uint32_t i=0;i<entries;++i){
            const auto size=read<uint16_t>(p,2);
            if((read<uint8_t>(p)==0x11)==labels){++count;bytes+=size;}p+=size;
        }
    };
    measure(old,false);measure(incoming,true);
    if(bytes>0xffff){objectError(state,0xc0000077);return 0;}
    const auto result=allocateInputMemory(bytes,state,services);if(!result)return 0;
    write(result,0,revision);write(result,1,uint8_t(0));write(result,2,uint32_t(uint16_t(bytes)|(count<<16)));write(result,6,uint16_t(0));
    auto output=result+8;
    auto copy=[&](uint64_t acl,bool labels){
        if(!acl)return;const auto entries=read<uint16_t>(acl,4);auto p=acl+8;
        for(uint32_t i=0;i<entries;++i){
            const auto size=read<uint16_t>(p,2);
            if((read<uint8_t>(p)==0x11)==labels&&size){std::memcpy(reinterpret_cast<void*>(output),reinterpret_cast<void*>(p),size);output+=size;}
            p+=size;
        }
    };
    copy(old,false);copy(incoming,true);return result;
}
uint64_t mergeDescriptor(uint64_t input,uint64_t old,uint32_t information,uint64_t token,
                         InputObjectState& state,InputObjectServices& services){
    auto inputControl=read<uint32_t>(input);auto control=inputControl&~uint32_t(0x8000);
    uint32_t ownerBytes=0,groupBytes=0,saclBytes=0,daclBytes=0;
    uint64_t owner=0,group=0,sacl=0,dacl=0,temporary=0;
    if((information&1)&&(ownerBytes=read<uint32_t>(input,4)))owner=input+0x14;
    else if(old&&(ownerBytes=read<uint32_t>(old,4)))owner=old+0x14;
    else if(token){owner=read<uint64_t>(token,0x90);ownerBytes=uint32_t(sidBytes(owner));}
    if((information&2)&&(groupBytes=read<uint32_t>(input,8)))group=input+0x14+read<uint32_t>(input,4);
    else if(old&&(groupBytes=read<uint32_t>(old,8)))group=old+0x14+read<uint32_t>(old,4);
    else if(token){group=read<uint64_t>(token,0x98);groupBytes=uint32_t(sidBytes(group));}
    saclBytes=read<uint32_t>(input,0xc);
    if(saclBytes)sacl=input+0x14+uint64_t(read<uint32_t>(input,4))+read<uint32_t>(input,8);
    if((information&8)&&(inputControl&0x10))control|=0x10;
    else if((information&0x10)&&(inputControl&0x10)){
        uint64_t oldAcl=0;
        if(old&&(read<uint32_t>(old)&0x10)&&read<uint32_t>(old,0xc))oldAcl=old+0x14+uint64_t(read<uint32_t>(old,4))+read<uint32_t>(old,8);
        temporary=replaceLabels(oldAcl,sacl,state,services);if(!temporary)return 0;
        sacl=temporary;saclBytes=read<uint16_t>(temporary,2);control|=0x10;
        // Original3e063 reloads input flags after the label allocator/provider.
        inputControl=read<uint32_t>(input);
    }else if(old&&(read<uint32_t>(old)&0x10)){
        saclBytes=read<uint32_t>(old,0xc);sacl=saclBytes?old+0x14+uint64_t(read<uint32_t>(old,4))+read<uint32_t>(old,8):0;control|=0x10;
    }else{sacl=0;saclBytes=0;}
    if((information&4)&&(inputControl&4)){
        daclBytes=read<uint32_t>(input,0x10);
        if(daclBytes)dacl=input+0x14+uint64_t(read<uint32_t>(input,4))+read<uint32_t>(input,8)+read<uint32_t>(input,0xc);
        control|=4;
    }else if(old&&(read<uint32_t>(old)&4)){
        daclBytes=read<uint32_t>(old,0x10);
        if(daclBytes)dacl=old+0x14+uint64_t(read<uint32_t>(old,4))+read<uint32_t>(old,8)+read<uint32_t>(old,0xc);
        control|=4;
    }else if(token){dacl=read<uint64_t>(token,0xa8);daclBytes=read<uint16_t>(dacl,2);control|=4;}
    const auto bytes=uint64_t(0x14)+ownerBytes+groupBytes+saclBytes+daclBytes;
    const auto result=allocateInputMemory(bytes,state,services);
    if(!result){call(services.free,temporary);return 0;}
    write(result,0x10,daclBytes);write(result,0,std::array<uint32_t,4>{control,ownerBytes,groupBytes,saclBytes});
    auto output=result+0x14;
    for(auto [p,size]:{std::pair{owner,ownerBytes},std::pair{group,groupBytes},std::pair{sacl,saclBytes},std::pair{dacl,daclBytes}}){
        if(size){std::memcpy(reinterpret_cast<void*>(output),reinterpret_cast<void*>(p),size);output+=size;}
    }
    call(services.free,temporary);return result;
}
}
uint64_t mergeInputSecurityDescriptor(uint64_t descriptor,uint64_t previous,uint32_t information,uint64_t token,
                                     InputObjectState& state,InputObjectServices& services){
    return mergeDescriptor(descriptor,previous,information,token,state,services);
}
int32_t validInputSecurityDescriptor(uint64_t p,uint32_t bytes){
    if(bytes<=0x13)return 0;
    const auto owner=read<uint32_t>(p,4);if(owner>0x403)return 0;
    const auto ownerEnd=uint64_t(owner)+0x14;if(bytes<ownerEnd)return 0;
    if(owner&&(owner<=7||uint64_t(owner)<sidBytes(p+0x14)))return 0;
    const auto group=read<uint32_t>(p,8);if(group>0x403)return 0;
    const auto groupEnd=ownerEnd+group;if(bytes<groupEnd)return 0;
    if(group&&(group<=7||uint64_t(group)<sidBytes(p+ownerEnd)))return 0;
    const auto sacl=read<uint32_t>(p,0xc);if(sacl>0xfffe)return 0;
    const auto saclEnd=groupEnd+sacl;if(bytes<saclEnd)return 0;
    if(sacl&&!validAcl(p+groupEnd,sacl))return 0;
    const auto dacl=read<uint32_t>(p,0x10);if(dacl>0xfffe||uint64_t(bytes)<saclEnd+dacl)return 0;
    return dacl?validAcl(p+saclEnd,dacl):1;
}
int32_t setInputSecurityDefaults(uint64_t object,uint64_t descriptor,uint32_t information,uint64_t token,
                                InputObjectState& state,InputObjectServices& services){
    if(!information)return 1;
    const auto result=mergeDescriptor(descriptor,read<uint64_t>(object,0x28),information,token,state,services);if(!result)return 0;
    call(services.free,read<uint64_t>(object,0x28));write(object,0x28,result);return 1;
}
uint64_t inputTokenKernelObjectList(uint64_t token){return token+0x48;}
uint32_t inputTokenSessionId(uint64_t token){return read<uint32_t>(token,0xa4);}
void destroyInputToken(uint64_t token,uint64_t ops,InputObjectServices& services){
    if(read<uint64_t>(token,8)!=ops)throw std::logic_error("input token obj->ops == &token_ops");
    call(services.free,read<uint64_t>(token,0x88));
    for(const auto offset:{0x68u,0x78u}){
        const auto head=token+offset;auto p=read<uint64_t>(head),next=read<uint64_t>(p);
        while(p!=head){
            const auto previous=read<uint64_t>(p,8);write(next,8,previous);write(previous,0,read<uint64_t>(p));
            call(services.free,p);p=next;next=read<uint64_t>(next);
        }
    }
    call(services.free,read<uint64_t>(token,0xa8));
}
}
