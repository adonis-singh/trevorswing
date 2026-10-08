#include "input_objects.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input object provider required");return f(std::forward<A>(a)...);
}
uint64_t address(std::array<uint64_t,2>& head){return reinterpret_cast<uint64_t>(head.data());}
void check(bool value,const char* message){if(!value)throw std::logic_error(message);}
void unlink(uint64_t link){
    const auto next=read<uint64_t>(link),previous=read<uint64_t>(link,8);
    write(next,8,previous);write(previous,0,read<uint64_t>(link));
}
void error(InputObjectState& state,uint32_t value){state.error=value;if(state.currentThread)write(state.currentThread,0x170,value);}
}
uint64_t allocateInputMemory(uint64_t bytes,InputObjectState& state,InputObjectServices& services){
    const auto p=call(services.allocate,bytes);
    if(p)std::memset(reinterpret_cast<void*>(p),0x55,bytes);else error(state,0xc0000017);
    return p;
}
uint64_t allocateInputObject(uint64_t ops,InputObjectState& state,InputObjectServices& services){
    check(ops!=0,"input object actual ops required");
    const auto p=allocateInputMemory(read<uint64_t>(ops),state,services);if(!p)return 0;
    write(p,0x20,std::array<uint64_t,2>{});write(p,0,uint64_t(1));
    write(p,0x30,uint8_t(read<uint8_t>(p,0x30)&0xfeu));
    write(p,0x18,p+0x10);write(p,8,std::array<uint64_t,2>{ops,p+0x10});
    write(p,0x38,state.objects[0]);write(p,0x40,address(state.objects));
    state.objects[0]=p+0x38;write(read<uint64_t>(p,0x38),8,p+0x38);
    const auto type=read<uint64_t>(ops,8);
    write(type,0x28,read<uint32_t>(type,0x28)+1u);
    write(type,0x30,std::max(read<uint32_t>(type,0x30),read<uint32_t>(type,0x28)));
    return p;
}
uint64_t grabInputObject(uint64_t p){
    const auto refs=read<uint32_t>(p);
    check(refs<=0x7ffffffeu,"input object reference overflow");write(p,0,refs+1u);return p;
}
void releaseInputObject(uint64_t p,InputObjectServices& services){
    auto refs=read<uint32_t>(p);check(refs!=0,"input object empty reference");write(p,0,--refs);if(refs)return;
    check(read<uint32_t>(p,4)==0,"input object live handles at destruction");
    check(read<uint64_t>(p,0x10)==p+0x10,"input object live waiters at destruction");
    call(services.freeKernelObjects,p);call(services.unlinkNamedObject,p);
    call(services.destroy,read<uint64_t>(read<uint64_t>(p,8),0xa0),p);
    call(services.free,read<uint64_t>(p,0x28));
    const auto type=read<uint64_t>(read<uint64_t>(p,8),8);
    write(type,0x28,read<uint32_t>(type,0x28)-1u);unlink(p+0x38);call(services.free,p);
}
void freeInputKernelObjects(uint64_t p,InputObjectCleanupServices& services){
    const auto getter=read<uint64_t>(read<uint64_t>(p,8),0x90);
    // Native25370 returns zero; every other virtual requires its actual provider.
    const auto head=getter==0x25370?uint64_t(0):call(services.kernelList,getter,p);
    if(!head)return;auto entry=read<uint64_t>(head);
    while(entry&&entry!=head){
        check(read<uint32_t>(entry-8)==0,"input kernel object live references");
        const auto client=read<uint64_t>(entry-0x18);
        check(services.irpOps!=0,"input kernel actual IRP ops required");
        const auto irp=call(services.allocateObject,services.irpOps);
        if(irp){
            write(irp,0x68,std::array<uint64_t,2>{});write(irp,0x78,uint64_t(0));
            std::array<uint8_t,32> packet{};const uint32_t type=8;
            std::memcpy(packet.data(),&type,4);std::memcpy(packet.data()+8,&client,8);
            write(irp,0x80,packet);write(irp,0xa0,uint64_t(0));write(irp,0xa8,uint32_t(0));write(irp,0xb0,uint64_t(0));
            call(services.queueIrp,read<uint64_t>(entry-0x20),irp,uint64_t(0));call(services.releaseObject,irp);
        }
        unlink(entry);call(services.removeTree,read<uint64_t>(entry-0x20)+0x78,entry+0x10);
        call(services.freeMemory,entry-0x20);entry=read<uint64_t>(head);
    }
}
void unlinkInputNamedObject(uint64_t p,InputObjectCleanupServices& services){
    const auto name=read<uint64_t>(p,0x20);if(!name)return;
    const auto ops=read<uint64_t>(p,8);write(p,0x20,uint64_t(0));
    const auto function=read<uint64_t>(ops,0x80);
    if(function==0x3d060)unlink(name);else call(services.unlinkName,function,p,name);
    if(const auto parent=read<uint64_t>(name,0x18))call(services.releaseObject,parent);
    call(services.freeMemory,name);
}
uint64_t allocateInputShared(uint64_t bytes,InputSharedState& state,InputSharedServices& services){
    const auto size=std::max(uint64_t(0x220),bytes)+0x30;
    uint64_t block=state.freeBlocks[0];const auto freeHead=address(state.freeBlocks);
    while(block!=freeHead){
        const auto available=read<uint64_t>(block,0x18);
        if((size==0x250&&available==0x250)||(size>0x250&&available>=size))break;
        block=read<uint64_t>(block);
    }
    if(block!=freeHead)unlink(block);
    else{
        auto region=state.blocks[0];const auto head=address(state.blocks);
        while(region!=head){
            const auto length=read<uint64_t>(region,0x28),used=read<uint64_t>(region,0x20);
            if(size<length&&used<length-size)break;
            region=read<uint64_t>(region);
        }
        if(region==head){
            check(state.mapping!=0,"input shared actual mapping required");
            const auto old=read<uint64_t>(state.mapping,0x48);
            const auto requested=std::max(old+std::max(uint64_t(0x10000),size),(old*3u)>>1);
            const auto grown=(requested+state.pageMask)&~state.pageMask;
            check(grown>old,"input shared mapping growth overflow");
            const auto fd=call(services.unixFd,read<uint64_t>(state.mapping,0x58));
            if(call(services.writeZero,fd,grown)==-1){call(services.fileError);return 0;}
            call(services.truncate,fd,grown); // Native ignores this return.
            region=call(services.allocateMemory,uint64_t(0x30));if(!region)return 0;
            const auto memory=call(services.map,fd,old,grown-old);
            if(memory==~uint64_t(0)){call(services.fileError);call(services.freeMemory,region);return 0;}
            write(region,0x10,memory);write(region,0x20,uint64_t(0));write(region,0x18,old);write(region,0x28,grown-old);
            write(state.mapping,0x48,grown);write(region,0,head);write(region,8,state.blocks[1]);
            write(state.blocks[1],0,region);state.blocks[1]=region;
        }
        const auto used=read<uint64_t>(region,0x20);
        block=read<uint64_t>(region,0x10)+used;
        write(block,0x10,std::array<uint64_t,2>{used+read<uint64_t>(region,0x18)+0x20,size});
        write(region,0x20,used+size);
    }
    const auto sequence=read<uint64_t>(block,0x20);
    check(!(sequence&1u),"input shared allocation odd sequence");write(block,0x20,sequence+1u);
    const auto payload=block+0x30;std::memset(reinterpret_cast<void*>(payload),0x55,bytes);
    write(block,0x28,++state.nextId);
    check(read<uint64_t>(block,0x20)==sequence+1u,"input shared allocation concurrent write");write(block,0x20,sequence+2u);
    return payload;
}
void freeInputShared(uint64_t payload,InputSharedState& state){
    const auto size=read<uint64_t>(payload-0x18)-0x30;
    const auto sequence=read<uint64_t>(payload-0x10);
    check(!(sequence&1u),"input shared free odd sequence");write(payload-0x10,0,sequence+1u);
    std::memset(reinterpret_cast<void*>(payload),0xfe,size);write(payload-8,0,uint64_t(0));
    check(read<uint64_t>(payload-0x10)==sequence+1u,"input shared free concurrent write");write(payload-0x10,0,sequence+2u);
    const auto block=payload-0x30;write(block,0,address(state.freeBlocks));write(block,8,state.freeBlocks[1]);
    write(state.freeBlocks[1],0,block);state.freeBlocks[1]=block;
}
std::array<uint64_t,2> inputSharedLocator(uint64_t payload){
    return {read<uint64_t>(payload-8),read<uint64_t>(payload-0x20)};
}
uint64_t createInputSessionMapping(uint64_t root,uint64_t name,uint32_t attributes,uint64_t descriptor,
                                    uint64_t pageMask,uint64_t mappingOps,uint64_t mappingFdOps,
                                    InputObjectState& state,InputSessionMappingServices& services){
    auto bytes=(uint64_t(0x143d00)+pageMask)&~pageMask;
    const auto p=call(services.namedObject,root,mappingOps,name,attributes,descriptor);if(!p)return 0;
    const auto status=state.currentThread?read<uint32_t>(state.currentThread,0x170):state.error;
    if(status==0x40000000)return p;
    write(p,0x48,bytes);write(p,0x58,uint64_t(0));write(p,0xd0,uint64_t(0));write(p,0xd8,uint32_t(0));
    write(p,0xc0,std::array<uint64_t,2>{});write(p,0x50,uint32_t(0x08000000));
    // Native mapping file granularity is4096 even when host pages differ.
    bytes=(bytes+0xfff)&~uint64_t(0xfff);write(p,0x48,bytes);
    const auto fd=call(services.temporaryFile,bytes);
    if(fd==-1){call(services.releaseObject,p);return 0;}
    const auto object=call(services.anonymousFd,mappingFdOps,fd,p,uint32_t(0x20));write(p,0x58,object);
    if(!object){call(services.releaseObject,p);return 0;}
    call(services.allowFdCaching,object);return p;
}
InputObjectStorage::InputObjectStorage(){
    for(auto* head:{&objects_,&blocks_,&freeBlocks_})*head={address(*head),address(*head)};
}
InputObjectState InputObjectStorage::objects(uint64_t& current,uint32_t& error){return {objects_,current,error};}
InputSharedState InputObjectStorage::shared(uint64_t& mapping,uint64_t pageMask){return {blocks_,freeBlocks_,nextId_,mapping,pageMask};}
InputObjectTypes::InputObjectTypes(){
    // Installed process_ops b5340/thread b67e0/window b6ba0/desktop b6c60/mapping b4680.
    ops_={{
        {0x2c8,0,0x3ef60,0,0,0,0,0x3cfb0,0x3cfe0,0x3ee60,0x3eb60,0x3f190,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x3e870,0x3d0b0,0x3f5d0},
        {0x298,0,0x63100,0,0,0,0,0x3cfb0,0x3cfe0,0x630e0,0x63030,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x62940,0x3d0b0,0x62f90},
        {0x170,0,0x80390,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x25370,0x3d0b0,0x7feb0},
        {0x158,0,0x87960,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x3d1f0,0x87990,0x3d060,0x3d080,0x25370,0x877e0,0x87db0},
        {0xe0,0,0x36290,0x3cf70,0,0,0,0x3cfb0,0x360f0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x3d1f0,0x27ee0,0x3d060,0x3d080,0x25370,0x3d0b0,0x36230},
        {0x50,0,0x28bf0,0x645e0,0x64600,0x28b60,0x28b40,0x28ba0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x3d1f0,0x27ee0,0x3d060,0x3d080,0x25370,0x3d0b0,0x3d0c0},
        {0x120,0,0x29ed0,0,0,0,0,0x3cfb0,0x3cfe0,0x29e10,0x3d010,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x25370,0x3d0b0,0x2a160},
        {0x68,0,0x31580,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x25370,0x3d0b0,0x31680},
        // Installed inproc_sync_ops b4140 and atom_table_ops b2340 share no_type b79c0.
        {0x60,0,0x348a0,0x3cf70,0,0,0,0x34f50,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x3d1f0,0x27ee0,0x3d060,0x3d080,0x25370,0x3d0b0,0x348d0},
        {0x20178,0,0x1b290,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x25370,0x3d0b0,0x1b240},
        // Native WindowStation b6d20 and Token b6ae0 keep their distinct type counters.
        {0xa8,0,0x87930,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x87890,0x27ee0,0x3d060,0x3d080,0x25370,0x877d0,0x87830},
        {0xb8,0,0x68330,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x68320,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x68290,0x3d0b0,0x68370},
        // Installed directory_ops b37e0/directory_type b7600, separate live counters.
        {0x50,0,0x27ad0,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x279b0,0x27ee0,0x3d060,0x3d080,0x25370,0x3d0b0,0x27f40},
        // Native object_type_ops b38a0 shares the live Type descriptor.
        {0x48,0,0x27af0,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3d0e0,0x3d1f0,0x27ee0,0x3d060,0x3d080,0x25370,0x3d0b0,0x3d0c0},
        // Native inode_ops b3c60/file device_ops b3d20 share live no_type counters.
        {0x98,0,0x29f40,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x25370,0x3d0b0,0x2a090},
        {0x178,0,0x29fa0,0x3cf70,0,0,0,0x3cfb0,0x3cfe0,0x3d2e0,0x3d010,0x3d050,0x3e1b0,0x3e580,0x3d1f0,0x3e590,0,0x3d080,0x25370,0x3d0b0,0x2ab90}}};
    types_={{
        {0,0,14,0,2097151,132112,134122,1183745,2097151,0,0,0,0,0},
        {0,0,12,0,2097151,131144,132151,1185792,2097151,0,0,0,0,0},
        {0,0,0,0,983040,131072,131072,131072,983040,0,0,0,0,0},
        {0,0,14,0,983551,131137,131262,131328,983551,0,0,0,0,0},
        {0,0,14,0,2031647,131077,131074,131080,983071,0,0,0,0,0},
        {0,0,26,0,983935,131843,131100,131168,983935,0,0,0,0,0},
        {0,0,10,0,2032127,131098,131552,131077,983551,0,0,0,0,0},
        {0,0,18,0,983055,131075,131084,131075,983055,0,0,0,0,0},
        {0,0,8,0,2031617,131072,131072,131072,983041,0,0,0,0,0},
        {0,0,24,0,983041,131073,131072,131073,983041,0,0,0,0,0},
        {0,0,6,0,2031679,131076,131083,1179648,2031679,0,0,0,0,0},
        {0,0,22,0,2031631,131073,131074,1179648,2031631,0,0,0,0,0},
        {0,0,10,0,2031619,131073,131074,1179648,2031619,0,0,0,0,0},
        {0,0,12,0,2031617,131073,131072,1179648,2031617,0,0,0,0,0},
        {0,0,18,0,2031619,131073,131074,1179648,2031619,0,0,0,0,0},
        {0,0,10,0,2031619,131073,131074,1179648,2031619,0,0,0,0,0},
        {0,0,20,0,2031619,131073,131074,131072,983043,0,0,0,0,0},
        {0,0,12,0,2032127,1179785,1179926,1179808,2032127,0,0,0,0,0},
        {0,0,24,0,2031619,131073,131074,1179648,2031619,0,0,0,0,0},
        {0,0,8,0,2032127,1179785,1179926,1179808,2032127,0,0,0,0,0},
        {0,0,6,0,2031679,131097,131078,131129,983103,0,0,0,0,0},
        {0,0,28,0,983043,131073,131074,131072,983043,0,0,0,0,0},
        {0,0,38,0,983043,131073,131074,131072,983043,0,0,0,0,0}}};
    const char16_t* names[]={u"Process",u"Thread",nullptr,u"Desktop",u"Section",u"WindowStation",u"Token",u"Directory",u"Type",u"SymbolicLink",u"Job",u"DebugObject",u"Event",u"Mutant",u"Semaphore",u"Timer",u"KeyedEvent",u"Device",u"IoCompletion",u"File",u"Key",u"UserApcReserve",u"IoCompletionReserve"};
    for(unsigned i=0;i<types_.size();++i){
        const auto name=reinterpret_cast<uint64_t>(names[i]);std::memcpy(types_[i].data(),&name,8);
    }
    constexpr unsigned typeIndex[]={0,1,2,3,4,2,2,2,2,2,5,6,7,8,2,2};
    for(unsigned i=0;i<ops_.size();++i)ops_[i][1]=reinterpret_cast<uint64_t>(types_[typeIndex[i]].data());
}
uint64_t InputObjectTypes::ops(InputObjectKind kind){return reinterpret_cast<uint64_t>(ops_.at(unsigned(kind)).data());}
std::array<uint64_t,22> InputObjectTypes::namedTypes(){
    // Native init_directories b3720 ordered table; existing descriptors are aliased.
    constexpr unsigned indices[]={8,7,9,6,10,0,1,11,12,13,14,15,16,5,3,17,18,19,4,20,21,22};
    std::array<uint64_t,22> result{};for(unsigned i=0;i<result.size();++i)result[i]=reinterpret_cast<uint64_t>(types_[indices[i]].data());return result;
}
}
