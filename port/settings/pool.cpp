#include "msm2/pool.h"
#include <bit>
#include <cstring>

namespace msm2::pool {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
int32_t Signed(uint32_t n) {return std::bit_cast<int32_t>(n);}
uint8_t* At(uint64_t address) {return reinterpret_cast<uint8_t*>(uintptr_t(address));}
uint64_t Address(const void* p) {return uintptr_t(p);}
uint64_t Divide(uint64_t value,uint64_t denominator,Env& env) {
    if(!denominator)env.DivisionFault();return value/denominator;
}
uint8_t* Node(const Header& h,uint32_t index) {
    return At(Read<uint64_t>(h.b,0x78)+uint64_t(int64_t(Signed(index*Read<uint32_t>(h.b,0x80)))));
}
uint32_t NodeIndex(const Header& h,const void* node,Env& env) {
    return uint32_t(Divide(Address(node)-Read<uint64_t>(h.b,0x78),Read<uint32_t>(h.b,0x80),env));
}
//31326a0: inserts without clearing the node's retained previous field.
void Insert(Header& h,uint8_t* node,Env& env) {
    const int64_t category=int64_t(Read<int32_t>(node,8));
    const uint32_t index=NodeIndex(h,node,env),previous=Read<uint32_t>(h.b,0x98+category*4);
    Write(node,0,previous);Write(h.b,0x98+category*4,index);
    if(previous!=UINT32_MAX)Write(Node(h,previous),4,index);
}
//3132b30: unlink preserves the removed node's own next/previous words.
void Remove(Header& h,uint8_t* node,Env& env) {
    const uint32_t prior=Read<uint32_t>(node,4),next=Read<uint32_t>(node,0);
    const int64_t category=int64_t(Read<int32_t>(node,8));
    if(prior!=UINT32_MAX)Write(Node(h,prior),0,next);
    else {
        const uint64_t index=Divide(Address(node)-Read<uint64_t>(h.b,0x78),Read<uint32_t>(h.b,0x80),env);
        if(uint64_t(int64_t(Read<int32_t>(h.b,0x98+category*4)))==index)Write(h.b,0x98+category*4,next);
    }
    if(next!=UINT32_MAX)Write(Node(h,next),4,prior);
}
}
void ResetFreeList(void* list) {std::memset(list,0,0x28);}
void InitializeFreeList(void* list,void* base,uint32_t capacity,uint32_t stride,Env& env) {
    Write(list,8,base);Write(list,0x10,stride);Write(list,0x14,capacity);
    (void)env.ThreadId(); //Native call is retained although its result is discarded.
    Write(list,0,uint64_t(0));Write(list,0x18,uint64_t(0));Write(list,0x20,uint64_t(0));
}
void* AllocateFreeList(void* list,Env& env) {
    if(Read<uint64_t>(list,0x20)) {
        const uint32_t thread=env.ThreadId();
        if(Read<uint64_t>(list,0x20)!=thread)return nullptr;
    }
    if(void* head=Read<void*>(list,0)) {
        const auto next=Read<void*>(head);
        Write(list,0x18,Read<uint32_t>(list,0x18)+1);Write(list,0,next);return head;
    }
    const auto next=Read<uint32_t>(list,0x1c);
    if(next>=Read<uint32_t>(list,0x14))return nullptr;
    void* result=At(Read<uint64_t>(list,8)+uint64_t(next*Read<uint32_t>(list,0x10)));
    Write(list,0x18,Read<uint32_t>(list,0x18)+1);Write(list,0x1c,next+1);return result;
}
void ReleaseFreeList(void* list,void* allocation,Env& env) {
    if(Read<uint64_t>(list,0x20)) {
        const uint32_t thread=env.ThreadId();
        if(Read<uint64_t>(list,0x20)!=thread)return;
    }
    Write(list,0x18,Read<uint32_t>(list,0x18)-1);
    const uint64_t base=Read<uint64_t>(list,8),pointer=Address(allocation);
    if(base>pointer || pointer>=base+uint64_t(Read<uint32_t>(list,0x14))*Read<uint32_t>(list,0x10))return;
    Write(allocation,0,Read<uint64_t>(list,0));Write(list,0,allocation);
}
void Reset(Header& h) {std::memset(h.b,0,0x98);std::memset(h.b+0x98,0xff,0x80);}
void Initialize(Header& h,uint64_t bytes,const uint16_t* sizes,int64_t count,uint32_t exponent,
                const char* name,uint32_t flags,const uint64_t& granularity,Env& env) {
    Reset(h);
    const uint32_t block=uint32_t(1)<<(exponent&31);
    const uint64_t mask=~uint64_t(block-1);
    uint64_t blocks=Divide((bytes-1+block)&mask,block,env);
    blocks-=Divide((block-1+((blocks*0x38+0x3f)&~uint64_t(0x3f)))&mask,block,env);
    const uint64_t metadata=(blocks*0x38+0x3f)&~uint64_t(0x3f);
    const uint64_t total=(metadata-1+uint64_t(block)*blocks+granularity)&~(granularity-1);
    const uint32_t pageFlags=flags&0x4000?2:flags&0x8000?1:flags&0x10000?3:0;
    void* backing=settings::AllocateMemoryPages(granularity,Divide(total,granularity,env),pageFlags,name,env);
    Write(h.b,0,backing);Write(h.b,8,uint32_t(total));Write(h.b,0xc,uint32_t(1));
    Write(h.b,0x10,block);Write(h.b,0x14,exponent);
    InitializeFreeList(h.b+0x70,backing,uint32_t(blocks),0x38,env);
    for(uint32_t i=0;uint64_t(int64_t(Signed(i)))<blocks;++i) {
        auto* node=Node(h,i);Write(node,0,UINT64_MAX);Write(node,8,uint32_t(INT32_MAX));ResetFreeList(node+0x10);
    }
    Write(h.b,0x18,Address(backing)+metadata);
    for(uint64_t i=0;i<uint64_t(count);++i) {
        const uint16_t size=Read<uint16_t>(sizes,i*2);Write(h.b,0x28+i*2,size);
        const int64_t maximum=Read<int64_t>(h.b,0x20);
        Write(h.b,0x20,uint64_t(int64_t(maximum>size?int32_t(maximum):size)));
    }
    Write(h.b,0x68,uint32_t(count));
}
void Destroy(Header& h,Env& env) {
    if(Read<uint32_t>(h.b,0xc) && Read<void*>(h.b)) {
        (void)settings::ReleaseMemoryPages(Read<void*>(h.b),env);
        Write(h.b,0,uint64_t(0));Write(h.b,0xc,uint32_t(0));
    }
    Reset(h);
}
void* Allocate(Header& h,uint64_t bytes,Env& env) {
    if(bytes>Read<uint64_t>(h.b,0x20))return nullptr;
    uint32_t category=0;
    int32_t count=Read<int32_t>(h.b,0x68);
    while(count>0) {
        const uint32_t half=uint32_t(count)>>1,index=half+category;
        if(Read<uint16_t>(h.b,0x28+uint64_t(int64_t(Signed(index)))*2)<bytes) {
            category=index+1;count=Signed(uint32_t(count)-half-1);
        } else count=int32_t(half);
    }
    if(category==UINT32_MAX)return nullptr;
    uint32_t head=Read<uint32_t>(h.b,0x98+uint64_t(int64_t(Signed(category)))*4);
    if(head==UINT32_MAX) {
        auto* node=static_cast<uint8_t*>(AllocateFreeList(h.b+0x70,env));
        if(!node) {Write(h.b,0x6c,Read<uint32_t>(h.b,0x6c)+1);return nullptr;}
        const auto size=Read<uint16_t>(h.b,0x28+uint64_t(int64_t(Signed(category)))*2);
        const auto slots=Divide(Read<uint32_t>(h.b,0x10),size,env);
        const auto index=NodeIndex(h,node,env);
        void* data=At(Read<uint64_t>(h.b,0x18)+(uint64_t(int64_t(Signed(index)))<<(Read<uint32_t>(h.b,0x14)&63)));
        Write(node,0,UINT64_MAX);Write(node,8,category);
        InitializeFreeList(node+0x10,data,uint32_t(slots),size,env);Insert(h,node,env);
        head=Read<uint32_t>(h.b,0x98+uint64_t(int64_t(Signed(category)))*4);
    }
    auto* node=Node(h,head);
    void* result=AllocateFreeList(node+0x10,env);
    if(Read<uint32_t>(node,0x28)==Read<uint32_t>(node,0x24))Remove(h,node,env);
    return result;
}
bool Free(Header& h,void* allocation,Env& env) {
    const uint64_t offset=Address(allocation)-Read<uint64_t>(h.b,0x18);
    const uint32_t exponent=Read<uint32_t>(h.b,0x14);
    if(offset>=uint64_t(Read<uint32_t>(h.b,0x84)<<(exponent&31)))return false;
    auto* node=Node(h,uint32_t(offset>>(exponent&63)));
    if(Read<uint32_t>(node,8)==INT32_MAX)return false;
    const uint32_t capacity=Read<uint32_t>(node,0x24),used=Read<uint32_t>(node,0x28);
    ReleaseFreeList(node+0x10,allocation,env);
    if(used==capacity)Insert(h,node,env);
    else if(!Read<uint32_t>(node,0x28)) {
        Remove(h,node,env);Write(node,0,UINT64_MAX);Write(node,8,uint32_t(INT32_MAX));
        ResetFreeList(node+0x10);ReleaseFreeList(h.b+0x70,node,env);
    }
    return true;
}
uint64_t Size(const Header& h,const void* allocation) {
    const uint64_t offset=Address(allocation)-Read<uint64_t>(h.b,0x18);
    const uint32_t exponent=Read<uint32_t>(h.b,0x14);
    if(offset>=uint64_t(Read<uint32_t>(h.b,0x84)<<(exponent&31)))return 0;
    const auto* node=Node(h,uint32_t(offset>>(exponent&63)));
    const int32_t category=Read<int32_t>(node,8);
    if(category==INT32_MAX)return 0;
    return Read<uint16_t>(h.b,0x28+uint64_t(int64_t(category))*2);
}
} //namespace msm2::pool
