#include "input_server.h"
#include <bit>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned offset=0){
    T value;std::memcpy(&value,reinterpret_cast<const void*>(p+offset),sizeof value);return value;
}
template<class T>void write(uint64_t p,unsigned offset,T value){
    std::memcpy(reinterpret_cast<void*>(p+offset),&value,sizeof value);
}
uint64_t entry(const InputUserHandleState& state,uint64_t index){
    if(index>=state.sharedEntries.size()||index>=state.objects.size())
        throw std::logic_error("input server user-handle storage required");
    return reinterpret_cast<uint64_t>(state.sharedEntries[index].data());
}
bool inTable(const InputUserHandleState& state,uint32_t index){
    return std::bit_cast<int32_t>(index)<state.count;
}
uint32_t indexOf(uint32_t handle){return (uint32_t(uint16_t(handle))-0x20u)>>1;}
bool generationMatches(uint64_t record,uint32_t handle){
    const auto generation=uint16_t(handle>>16);
    // Native generation0/ffff accept a truncated or special handle.
    return uint16_t(generation-1u)>0xfffdu||generation==read<uint16_t>(record,0x1a);
}
template<class F,class... A>decltype(auto) required(F& f,const char* name,A&&... args){
    if(!f)throw std::logic_error(name);return f(std::forward<A>(args)...);
}
void pair(uint64_t p,unsigned off,uint64_t value){
    write(p,off,std::array<uint64_t,2>{value,value});
}
}
uint32_t allocateInputUserHandle(uint64_t object,uint64_t shared,uint32_t type,
                                InputUserHandleState& state,InputUserHandleServices& services){
    std::array<uint64_t,2> locator{};
    if(shared){
        if(!services.sharedLocator)throw std::logic_error("input server shared locator required");
        locator=services.sharedLocator(shared);
    }
    const bool fresh=state.freeList==~uint64_t(0);
    const auto index=fresh?uint64_t(int64_t(state.count)):state.freeList;
    const auto record=entry(state,index);
    if(!state.currentThread)throw std::logic_error("input server current thread required");
    uint32_t generation=0x10000;
    if(fresh){state.count=std::bit_cast<int32_t>(uint32_t(state.count)+1u);}
    else{
        const auto prior=read<uint16_t>(record,0x1a);
        state.freeList=read<uint64_t>(record);
        generation=prior>0xfffd?0x10000:(uint32_t(prior)+1u)<<16;
    }
    write(record,0,locator[1]);
    write(record,8,read<uint32_t>(state.currentThread,0x90));
    write(record,0xc,read<uint32_t>(read<uint64_t>(state.currentThread,0x88),0x98));
    write(record,0x10,locator[0]);
    const auto typeAndGeneration=uint32_t(uint16_t(type))|generation;
    write(record,0x18,uint64_t(int64_t(std::bit_cast<int32_t>(typeAndGeneration))));
    state.objects[index]=object;
    return uint32_t((uint32_t(read<uint16_t>(record,0x1a))<<16)+uint32_t(index*2)+0x20u);
}
uint64_t inputUserObject(uint32_t handle,uint32_t type,const InputUserHandleState& state){
    const auto index=indexOf(handle);
    if(!inTable(state,index))return 0;
    const auto record=entry(state,index);
    if(!read<uint16_t>(record,0x18)||!generationMatches(record,handle)||
       read<uint16_t>(record,0x18)!=uint16_t(type))return 0;
    return state.objects[index];
}
uint32_t fullInputUserHandle(uint32_t handle,const InputUserHandleState& state){
    if(handle>>16)return handle;
    const auto index=(handle-0x20u)>>1;
    if(!inTable(state,index))return handle;
    const auto record=entry(state,index);
    if(!read<uint16_t>(record,0x18))return handle;
    return uint32_t((uint32_t(read<uint16_t>(record,0x1a))<<16)+uint32_t(index*2)+0x20u);
}
uint64_t freeInputUserHandle(uint32_t handle,InputUserHandleState& state){
    const auto index=indexOf(handle);
    if(inTable(state,index)){
        const auto record=entry(state,index);
        if(read<uint16_t>(record,0x18)&&generationMatches(record,handle)){
            const auto object=state.objects[index];state.objects[index]=0;
            const auto generation=uint32_t(read<uint16_t>(record,0x1a))<<16;
            write(record,0x18,uint64_t(int64_t(std::bit_cast<int32_t>(generation))));
            write(record,0,state.freeList);state.freeList=index;return object;
        }
    }
    state.error=0xc0000008;
    if(state.currentThread)write(state.currentThread,0x170,uint32_t(0xc0000008));
    return 0;
}
uint64_t createInputWindow(uint64_t parent,uint64_t owner,uint32_t atom,uint64_t instance,
                           uint64_t clientPointer,uint64_t& currentThread,
                           InputUserHandleState& handles,InputUserHandleServices& handleServices,
                           InputWindowServices& services){
    auto current=[&]{if(!currentThread)throw std::logic_error("input window current server thread required");return currentThread;};
    const auto desktop=required(services.threadDesktop,"input window desktop required",current(),uint32_t(2));
    if(!desktop)return 0;
    int32_t extraBytes;
    std::array<uint8_t,16> descriptor;
    const auto type=required(services.grabClass,"input window class registry required",read<uint64_t>(current(),0x88),atom,instance,extraBytes,descriptor);
    if(!type){required(services.releaseObject,"input window reference release required",desktop);return 0;}
    uint64_t window=0;
    auto fail=[&]{
        if(window){
            if(const auto handle=read<uint32_t>(window,0x88)){
                handles.currentThread=currentThread;freeInputUserHandle(handle,handles);write(window,0x88,uint32_t(0));
            }
            required(services.releaseObject,"input window reference release required",window);
        }
        required(services.releaseObject,"input window reference release required",desktop);
        required(services.releaseClass,"input window class reference release required",type);
        return uint64_t(0);
    };
    if(!parent){
        if(required(services.desktopClass,"input desktop class query required",type))parent=read<uint64_t>(desktop,0x78);
        else if(required(services.messageClass,"input message class query required",type)){
            if(read<uint64_t>(desktop,0x80))parent=read<uint64_t>(desktop,0x78);
        }else{
            parent=read<uint64_t>(desktop,0x78);
            if(!parent){
                handles.error=0xc0000022;
                if(currentThread)write(currentThread,0x170,uint32_t(0xc0000022));
                return fail();
            }
        }
    }
    if(parent&&read<uint64_t>(parent,0x98)!=desktop){
        handles.error=0xc0000022;
        if(currentThread)write(currentThread,0x170,uint32_t(0xc0000022));
        return fail();
    }
    window=required(services.allocateWindowObject,"input native window object allocation required");
    if(!window)return fail();
    write(window,0x48,parent?required(services.grabObject,"input window parent reference required",parent):uint64_t(0));
    write(window,0x50,owner?read<uint32_t>(owner,0x88):uint32_t(0));
    write(window,0xa0,type);write(window,0x110,clientPointer);write(window,0xa8,atom);
    write(window,0x90,std::array<uint64_t,2>{currentThread,desktop});
    pair(window,0xf0,0);pair(window,0x160,0);
    write(window,0x118,uint8_t((read<uint8_t>(window,0x118)&0xe0u)|1u));
    pair(window,0x58,window+0x58);pair(window,0x68,window+0x68);
    // Installed immutable empty_rect96f20 is four authored zero DWORDs.
    for(unsigned off:{0xe0,0xd0,0xc0,0xb0})write(window,off,std::array<uint32_t,4>{});
    write(window,0x100,uint64_t(0));write(window,0x108,uint64_t(0));
    write(window,0x128,uint32_t(0x60));
    for(unsigned off:{0x130,0x138,0x140,0x148,0x150})write(window,off,uint64_t(0));
    write(window,0x158,uint32_t(0));
    const auto shared=required(services.allocateShared,"input window shared allocation required",uint32_t(0x18));
    write(window,0x168,shared);if(!shared)return fail();
    const auto sequence=read<uint64_t>(shared-16);
    if(sequence&1)throw std::logic_error("input window shared writer active");
    write(shared-16,0,sequence+1);write(shared,0,descriptor);write(shared,0x10,uint32_t(0x12));
    if(read<uint64_t>(shared-16)!=sequence+1)throw std::logic_error("input window shared writer changed");
    write(shared-16,0,sequence+2);
    if(extraBytes){
        const auto memory=required(services.allocateMemory,"input window extra allocation required",int64_t(extraBytes));
        write(window,0x160,memory);if(!memory)return fail();
        if(extraBytes<0)throw std::logic_error("input window negative class extra size unsupported");
        std::memset(reinterpret_cast<void*>(memory),0,size_t(extraBytes));write(window,0x158,uint32_t(extraBytes));
    }
    handles.currentThread=currentThread;
    const auto handle=allocateInputUserHandle(window,read<uint64_t>(window,0x168),1,handles,handleServices);
    write(window,0x88,handle);if(!handle)return fail();write(window,0xac,handle);
    if(parent){
        const auto parentOwner=read<uint64_t>(parent,0x90);
        if(parentOwner&&parentOwner!=currentThread&&read<uint64_t>(parent,0x48)){
            if(!required(services.attachThreadInput,"input parent thread attachment required",current(),parentOwner))return fail();
        }else if(!read<uint64_t>(current(),0xc0)){
            if(!required(services.initializeThreadQueue,"input thread queue initialization required",current()))return fail();
        }
        const auto list=parent+0x68,link=window+0x78,next=read<uint64_t>(list);
        write(link,0,std::array<uint64_t,2>{next,list});write(next,8,link);write(list,0,link);
    }else{
        if(!read<uint64_t>(current(),0xc0)&&!required(services.initializeThreadQueue,"input thread queue initialization required",current()))return fail();
        pair(window,0x78,window+0x78);
        if(required(services.desktopClass,"input desktop class query required",type)){
            if(read<uint64_t>(desktop,0x78))throw std::logic_error("input desktop already owns a window");
            write(desktop,0x78,window);
            required(services.defaultDesktop,"input process default desktop provider required",read<uint64_t>(current(),0x88),desktop,read<uint32_t>(current(),0x240));
        }else{
            if(read<uint64_t>(desktop,0x80))throw std::logic_error("input desktop already owns a message window");
            write(desktop,0x80,window);
        }
    }
    write(current(),0x250,read<uint32_t>(currentThread,0x250)+1u);return window;
}
struct InputServerHandles::Storage {
    int32_t count=0;
    uint64_t freeList=~uint64_t(0);
    std::array<InputUserHandleEntry,capacity> entries{};
    std::array<uint64_t,capacity> objects{};
};
InputServerHandles::InputServerHandles():storage_(std::make_unique<Storage>()){}
InputServerHandles::~InputServerHandles()=default;
InputUserHandleState InputServerHandles::state(uint64_t currentThread,uint32_t& error){
    return {storage_->count,storage_->freeList,storage_->entries,storage_->objects,currentThread,error};
}
}
