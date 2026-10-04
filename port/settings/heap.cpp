#include "msm2/settings.h"
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) { T v;std::memcpy(&v,p,sizeof v);return v; }
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
}

bool InitializeHeap(Heap& heap,void* memory,uint64_t bytes,const char* name,uint32_t flags,
                    uint64_t alignment,void* parent,int32_t mode,const HeapState& state,HeapEnv& env) {
    //312cc79..ca8: reserve is optional and precedes the live mode0 configuration read.
    uint64_t reserve=0;
    const uint8_t* type=state.types[mode?mode:1];
    if(type)if(void* callback=Read<void*>(type+0x48))
        reserve=(env.Reserve(callback,parent)+0xffffu)&~uint64_t(0xffffu);
    Write(heap.b+0x4d8,alignment);
    Write<uint64_t>(heap.b+0x48,0);Write<uint64_t>(heap.b+0x50,0);Write<uint64_t>(heap.b+0x58,0);
    if(!mode) {
        if(state.limitedMode && !memory) {
            mode=4;flags&=~uint32_t(0x40);
            //312cce9..cef: signed64 cap followed by unconditional signed32 extension.
            if(std::bit_cast<int64_t>(bytes)>0x100000)bytes=0x100000;
            bytes=uint64_t(int64_t(std::bit_cast<int32_t>(uint32_t(bytes))));
        } else mode=1;
    }
    std::memset(heap.b+0xd8,0,0x400);
    Write(heap.b+0x38,name);Write(heap.b+0x60,mode);Write(heap.b+0x64,flags);
    Write(heap.b,state.types[mode]);
    const uint32_t lowAlignment=std::bit_cast<int64_t>(alignment)>8?uint32_t(alignment):8;
    Write(heap.b+0x40,uint64_t(int64_t(std::bit_cast<int32_t>(lowAlignment))));
    if(flags&0x40)env.CriticalSection(heap.b+8,0x50,"Unnamed Critical Section",true);
    else Write<uint64_t>(heap.b+0x4e0,env.ThreadId());
    //312cd67: platform initialization may replace the backend. Its vf0 is mandatory.
    type=Read<const uint8_t*>(heap.b);
    if(!env.Initialize(Read<void*>(type),heap,memory,bytes,0,reserve,alignment))return false;
    Write(heap.b+0x70,memory);
    if(!memory) {
        std::array<uint8_t,72> snapshot{};
        type=Read<const uint8_t*>(heap.b);
        if(type)if(void* callback=Read<void*>(type+0x58))env.Snapshot(callback,heap,snapshot);
        Write(heap.b+0x70,Read<uint64_t>(snapshot.data()));
    }
    Write(heap.b+0x78,bytes);
    return true;
}
}  //namespace msm2::settings
