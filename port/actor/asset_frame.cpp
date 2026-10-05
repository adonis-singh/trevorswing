// 295e980 and its callees; see asset_frame.h.
#include "msm2/asset_frame.h"
#include "msm2/bitmap.h"
#include "msm2/qsort.h"
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint8_t* At(uint64_t p) {return reinterpret_cast<uint8_t*>(uintptr_t(p));}
uint8_t* At(const void* p,size_t offset) {return const_cast<uint8_t*>(static_cast<const uint8_t*>(p))+offset;}
void* Virtual(const void* manager,size_t slot) {return Read<void*>(Read<void*>(manager),slot);}
[[noreturn]] void Stop(const std::string& what) {throw std::logic_error("MSM2 asset frame requires "+what);}
// SSE scalar max/min: the second operand when the first does not compare greater/less (NaN, equal).
float Max(float a,float b) {return a>b?a:b;}
float Min(float a,float b) {return a<b?a:b;}
// The record's index in the manager's records (+40 base, +48 stride, +70 highest): -1 outside, as the DIV paths do.
int64_t Index(const void* manager,const void* record,UidMapServices& services) {
    const int64_t delta=std::bit_cast<int64_t>(uintptr_t(record)-Read<uint64_t>(manager,0x40));
    if(delta<0)return -1;
    const uint64_t stride=Read<uint64_t>(manager,0x48);
    const int64_t extent=int64_t(int32_t(Read<int32_t>(manager,0x70)+1))*std::bit_cast<int64_t>(stride);
    if(delta>=extent)return -1;
    if(!stride)services.DivisionFault();
    return int64_t(uint64_t(delta)/stride);
}
uint8_t* Record(const void* manager,uint64_t index) {
    return At(Read<uint64_t>(manager,0x40)+index*Read<uint64_t>(manager,0x48));
}
// Inline 3093c20 lookups of the frame: 0 when the id is 0 or absent.
uint8_t* Lookup(void* manager,uint64_t id,UidMapServices& services) {
    if(!id)return nullptr;
    const auto* slot=static_cast<const uint32_t*>(FindUidMap(At(manager,8),id,services));
    if(!slot)return nullptr;
    return Record(manager,*slot);
}
}

bool AssetManagerPending(const void* manager) {
    return (Read<uint16_t>(manager,0xc0)|Read<uint16_t>(manager,0xa8))!=0;
}
bool AssetManagerReloadable(const void* manager) {return (Read<uint8_t>(manager,0x78)>>2)&1;}
void SettleAssetManager(void* manager) {
    if(!((Read<uint8_t>(manager,0x78)>>5)&1))return;
    uint32_t lowest=0xffffffff;
    const int64_t highest=Read<int32_t>(manager,0x70);
    if(highest>=0) {
        const uint8_t* sequences=At(Read<uint64_t>(manager,0x88));
        for(int64_t i=0;i<=highest;++i) {
            const uint32_t value=Read<uint32_t>(sequences,size_t(i)*4);
            lowest=lowest<value?lowest:value;
        }
    }
    Write(manager,0x104,lowest);
    Write(manager,0x78,uint16_t(Read<uint16_t>(manager,0x78)&0xffdf));
}
const char* PathExtension(const char* path) {
    if(!path)return nullptr;
    const char* found=nullptr;
    for(const char* p=path;*p;++p) {
        if(*p=='\\'||*p=='/')found=nullptr;
        if(*p=='.')found=p;
    }
    return found;
}
bool RequeueAssetRecord(void* manager,void* record,UidMapServices& services) {
    if(uint8_t(Read<uint8_t>(record)-1)<=2)return false;
    const uint8_t kind=Read<uint8_t>(record,2)&0x7f;
    if(kind!=0xe&&kind!=0xb) {
        const char* name=Read<const char*>(record,0x10);
        if(!name||!PathExtension(name))return false;
    }
    Write(record,3,uint8_t(Read<uint8_t>(record,3)|2));
    QueueAssetRecord(manager,record,services);
    return true;
}
void FailQueuedAssetRecord(void* manager,void* record,uint32_t index,AssetFailQueueServices& services) {
    services.FailBuild(Virtual(manager,0xe8),manager,record);
    const int64_t position=Index(manager,record,services);
    const uint16_t count=Read<uint16_t>(manager,0xf0);
    if(int32_t(count)<Read<int32_t>(manager,0x68)) {
        Write(At(Read<uint64_t>(manager,0xe8)+uint64_t(count)*2),0,uint16_t(position<0?0xffff:position));
        Write(manager,0xf0,uint16_t(count+1));
    }
    Write<uint8_t>(record,0,5);
    Write(At(Read<uint64_t>(manager,0x88)+uint64_t(index)*4),0,uint32_t(0xffffffff));
    Write(manager,0x78,uint16_t(Read<uint16_t>(manager,0x78)|0x20));
}
void DeferAssetRelease(void* manager,void* record,UidMapServices& services) {
    const int64_t position=Index(manager,record,services);
    const uint8_t flags=Read<uint8_t>(record,3);
    if(flags&0x40||flags&0x10)return;
    const uint16_t count=Read<uint16_t>(manager,0xe2);
    const int32_t capacity=Read<int32_t>(manager,0x68);
    if(int32_t(count)>=capacity)return;
    const int32_t slot=(int32_t(Read<uint16_t>(manager,0xe0))+int32_t(count))%capacity;
    Write(At(Read<uint64_t>(manager,0xd8)+uint64_t(int64_t(slot))*2),0,uint16_t(position<0?0xffff:position));
    Write(manager,0xe2,uint16_t(count+1));
    Write(record,3,uint8_t(Read<uint8_t>(record,3)|0x40));
}
void DropPendingAssetRecord(void* manager,void* record,UidMapServices& services) {
    const int64_t position=Index(manager,record,services);
    const uint16_t index=uint16_t(position<0?0xffff:position);
    const uint16_t count=Read<uint16_t>(manager,0xc0);
    uint8_t* list=At(Read<uint64_t>(manager,0xb8));
    for(uint16_t i=0;i<count;++i) {
        if(Read<uint16_t>(list,size_t(i)*2)!=index)continue;
        if(!record)Stop("a record for the pending entry 295f6a0 matched (native null dereference)");
        if(Read<uint8_t>(record)!=4)Write<uint8_t>(record,0,6);
        std::memmove(list+size_t(i)*2,list+size_t(i)*2+2,size_t(uint32_t(count-uint32_t(i)-1))*2);
        Write(manager,0xc0,uint16_t(Read<uint16_t>(manager,0xc0)+0xffff));
        return;
    }
    const uint16_t active=Read<uint16_t>(manager,0xa8);
    if(active)Write(manager,0xa8,uint16_t(active-1));
}
void CompactPendingAssetRecords(void* manager) {
    uint16_t count=Read<uint16_t>(manager,0xc0);
    if(!count)return;
    for(uint32_t i=0;i<count;) {
        uint8_t* list=At(Read<uint64_t>(manager,0xb8));
        if(Read<uint8_t>(Record(manager,Read<uint16_t>(list,size_t(i)*2)))==0) {
            count=uint16_t(count+0xffff);
            Write(list,size_t(i)*2,Read<uint16_t>(list,size_t(count)*2));
        } else ++i;
    }
    Write(manager,0xc0,count);
}
PendingAssetRecords& GatherPendingAssetRecords(void* manager,PendingAssetRecords& out,scratch::Header* allocator,
                                               AssetScratchServices& services) {
    out.records=static_cast<void**>(services.AllocateFrom(allocator,uint64_t(Read<uint16_t>(manager,0xc0))*8,8));
    out.ids=static_cast<uint64_t*>(services.AllocateFrom(allocator,uint64_t(Read<uint16_t>(manager,0xc0))*8,8));
    out.count=0;
    for(int32_t i=0;i<int32_t(Read<uint16_t>(manager,0xc0));++i) {
        uint8_t* record=Record(manager,Read<uint16_t>(At(Read<uint64_t>(manager,0xb8)),size_t(i)*2));
        if(Read<uint8_t>(record)<=1)continue;
        const int32_t n=out.count;
        Write(out.records,size_t(n)*8,record);
        out.count=n+1;
        Write(out.ids,size_t(n)*8,Read<uint64_t>(record,8));
    }
    return out;
}
uint32_t MarkAssetDependency(int32_t index,uint64_t* visited,const int32_t* first,const int32_t* chains,
                             const int32_t* edges,int32_t chainBase,int32_t depth) {
    const int64_t word=int64_t(index)>>6;
    const uint64_t bit=uint64_t(1)<<(index&0x3f);
    if(visited[word]&bit)return 0;
    visited[word]|=bit;
    int32_t at=first[index];
    uint32_t marked=1;
    if(at<0)return marked;
    const int32_t next=depth-1;
    if(next<=0)return marked;
    for(;;) {
        const int32_t edge=edges[at++];
        if(edge>=0) {marked+=MarkAssetDependency(edge,visited,first,chains,edges,chainBase,next);continue;}
        if(edge==-1)break;
        at=chains[int64_t(int32_t(uint32_t(edge)&0x7fffffff)+chainBase)];
        if(at<=0)break;
    }
    return marked;
}
AssetDependencies& QueryAssetDependencies(AssetDependencies& out,const void* catalogue,const uint64_t* ids,int32_t count,
                                          int32_t chainBase,scratch::Header* allocator,uint8_t all,
                                          AssetScratchServices& scratchServices,UidMapServices& services) {
    const uint32_t entries=Read<uint32_t>(catalogue,0);
    if(!entries||uint32_t(chainBase)>7) {out={0,nullptr,nullptr};return out;}
    const uint64_t words=(uint64_t(entries)+0x3f)>>6;
    auto* visited=static_cast<uint64_t*>(scratchServices.AllocateFrom(allocator,words*8,8));
    std::memset(visited,0,words*8);
    int32_t total=0;
    for(int32_t i=0;i<count;++i) {
        const uint64_t index=AssetNameIndex(Read<const void*>(catalogue,8),8,Read<uint32_t>(catalogue,0),ids[i],services);
        if(index==~uint64_t(0))continue;
        total+=int32_t(MarkAssetDependency(int32_t(index),visited,Read<const int32_t*>(catalogue,0x18),
            Read<const int32_t*>(catalogue,0x28),Read<const int32_t*>(catalogue,0x20),chainBase,all?0x7fffffff:2));
    }
    out.count=total;
    if(!total) {out.ids=nullptr;out.kinds=nullptr;return out;}
    out.ids=static_cast<int64_t*>(scratchServices.AllocateFrom(allocator,uint64_t(int64_t(total))*8,4));
    out.kinds=static_cast<int8_t*>(scratchServices.AllocateFrom(allocator,uint64_t(int64_t(total)),1));
    const auto* keys=Read<const uint64_t*>(catalogue,8);
    const auto* kinds=Read<const int8_t*>(catalogue,0x10);
    uint64_t written=0;
    for(uint64_t w=0;w<words;++w) {
        uint64_t bits=visited[w];
        while(bits) {
            const int32_t index=int32_t(w*64)+std::countr_zero(bits);
            out.ids[written]=int64_t(keys[index]);out.kinds[written]=kinds[index];++written;
            bits&=bits-1;
        }
    }
    return out;
}
void AcquireAssetDependency(void* manager,uint64_t assetId,const uint32_t& sequence,AssetDependencyServices& services) {
    if(assetId) {
        if(const auto* slot=static_cast<const uint32_t*>(FindUidMap(At(manager,8),assetId,services))) {
            const uint64_t stride=Read<uint64_t>(manager,0x48);
            const uint64_t offset=uint64_t(*slot)*stride;
            uint8_t* record=At(Read<uint64_t>(manager,0x40)+offset);
            if(record) {
                int64_t index=-1;
                if(std::bit_cast<int64_t>(offset)>=0&&
                   std::bit_cast<int64_t>(offset)<int64_t(int32_t(Read<int32_t>(manager,0x70)+1))*std::bit_cast<int64_t>(stride)) {
                    if(!stride)services.DivisionFault();
                    index=int64_t(int32_t(uint32_t(offset/stride)));
                }
                uint8_t* sequences=At(Read<uint64_t>(manager,0x90));
                if(Read<uint32_t>(sequences+index*4)==0xffffffff) {
                    if(Read<int32_t>(record,4)<=0)services.Activate(Virtual(manager,0xb8),manager,record,1);
                    Write(record,4,Read<int32_t>(record,4)+1);
                    Write(record,3,uint8_t(Read<uint8_t>(record,3)&0xfa));
                }
                Write(At(Read<uint64_t>(manager,0x90))+index*4,0,sequence);
                return;
            }
        }
    }
    auto* record=static_cast<uint8_t*>(services.Create(manager,assetId));
    if(!record)return;
    const int64_t index=Index(manager,record,services);
    if(uint8_t(Read<uint8_t>(record)-1)<=1) {
        Write(At(Read<uint64_t>(manager,0x88))+int64_t(int32_t(index))*4,0,uint32_t(0xffffffff));
        Write(At(Read<uint64_t>(manager,0x90))+int64_t(int32_t(index))*4,0,sequence);
    }
    QueueAssetRecord(manager,record,services);
}
void RetireAssetLoadJobs(void* manager,AssetJobServices& services) {
    const uint32_t count=Read<uint16_t>(manager,0x100);
    if(!count)return;
    int32_t current=int32_t(count)-1;
    for(int64_t k=int64_t(count)-1;k>=0;--k,--current) {
        uint8_t* job=At(Read<uint64_t>(manager,0xf8)+uint64_t(k)*0xe8);
        const uint16_t index=Read<uint16_t>(job,0xe2);
        uint8_t* record=Record(manager,index);
        const uint8_t status=services.Status(Virtual(manager,0x90),manager,record);
        if(status==3)continue;
        if(status==4)CompleteAssetRecord(manager,record,index,Read<uint8_t>(job,0xe4)&1,services);
        else {
            services.ReleaseLoadJob(Virtual(manager,0x28),manager,job);
            services.FailRecord(Virtual(manager,0x88),manager,record,Read<uint16_t>(job,0xe2));
        }
        const uint32_t live=Read<uint16_t>(manager,0x100);
        if(current!=int32_t(live)-1) {
            uint8_t* jobs=At(Read<uint64_t>(manager,0xf8));
            uint8_t* last=jobs-0xe8+uint64_t(live)*0xe8;
            uint8_t* slot=jobs+uint64_t(k)*0xe8;
            CopyAssetLoadJob(slot,last);
            for(size_t offset:{size_t(0xb0),size_t(0xc8)}) {
                Write(slot,offset,Read<std::array<uint8_t,16>>(last,offset));
                Write(slot,offset+16,Read<uint64_t>(last,offset+16));
            }
            Write(slot,0xe0,Read<uint8_t>(last,0xe0));
            Write(slot,0xe2,Read<uint16_t>(last,0xe2));
            Write(slot,0xe4,Read<uint8_t>(last,0xe4));
        }
        Write(manager,0x100,uint16_t(Read<uint16_t>(manager,0x100)+0xffff));
    }
}
bool ProcessDeferredAssetReleases(void* manager,const AssetTimer& timer,float budget,AssetReleaseServices& services) {
    const uint32_t count=Read<uint16_t>(manager,0xe2);
    for(uint32_t left=count;left;--left) {
        const uint16_t head=Read<uint16_t>(manager,0xe0);
        uint8_t* record=Record(manager,Read<uint16_t>(At(Read<uint64_t>(manager,0xd8)),size_t(head)*2));
        Write(record,3,uint8_t(Read<uint8_t>(record,3)&0xbf));
        Write(manager,0xe0,uint16_t(head+1));
        Write(manager,0xe2,uint16_t(Read<uint16_t>(manager,0xe2)+0xffff));
        if(int32_t(Read<uint16_t>(manager,0xe0))>=Read<int32_t>(manager,0x68))Write<uint16_t>(manager,0xe0,0);
        const uint8_t flags=Read<uint8_t>(record,3);
        if(flags&1) {DeferAssetRelease(manager,record,services);continue;}
        if(flags&4)RemoveAssetRecord(manager,record,services);
        else if(Read<int32_t>(record,4)<=0)CancelAssetRecord(manager,record,services);
        const int64_t now=services.Counter();
        if(double(now-timer.start)>double(budget)*timer.frequency)return true;
    }
    return false;
}
void ReleaseUnreferencedAssetRecords(void* manager,uint32_t sequence,const uint32_t& debugReferenceCounts,
                                     AssetSweepServices& services) {
    const int64_t highest=Read<int32_t>(manager,0x70);
    if(highest<0)return;
    for(int64_t i=0;i<=highest;++i) {
        uint8_t* sequences=At(Read<uint64_t>(manager,0x90));
        if(Read<uint32_t>(sequences,size_t(i)*4)>=sequence)continue;
        Write(sequences,size_t(i)*4,uint32_t(0xffffffff));
        ReleaseAsset(manager,Record(manager,uint64_t(i)),debugReferenceCounts,services);
    }
}
bool PostAssetMessage(const char* path,uint32_t value,uint64_t assetId,uint64_t packed,const AssetPostState& state,
                      AssetPostServices& services) {
    void* ring=At(state.commitBuffer,size_t(state.workerBucket)*0x68);
    auto* message=static_cast<uint8_t*>(ring::Reserve(ring,0x38,nullptr,1,services));
    if(!message)return false;
    Write<uint32_t>(message,0,2);
    const int64_t now=services.Counter();
    Write(message,8,double(now)/services.Frequency());
    Write(message,0x18,path);Write(message,0x20,value);Write(message,0x24,assetId);Write(message,0x2c,packed);
    ring::Commit(At(state.commitBuffer,size_t(state.workerBucket)*0x68),0x38,services);
    return true;
}
bool PostAssetRecord(void* manager,void* record,const char* path,uint32_t value,const AssetPostState& state,
                     AssetFlushServices& services) {
    Write(record,3,uint8_t(Read<uint8_t>(record,3)|2));
    // {manager+7a, record flags&3f, 0, stack byte, record index}: native byte 3 is uninitialized stack; it is 0 here.
    const int64_t index=Index(manager,record,services);
    const uint64_t packed=uint64_t(Read<uint8_t>(manager,0x7a))|uint64_t(Read<uint8_t>(record,0x18)&0x3f)<<8|
                          uint64_t(uint32_t(index<0?0xffffffff:uint32_t(index)))<<32;
    if(!PostAssetMessage(path,value,Read<uint64_t>(record,8),packed,state,services))return false;
    Write(manager,0xa8,uint16_t(Read<uint16_t>(manager,0xa8)+1));
    return true;
}
void FlushAssetCompletions(AssetCompletions& list,void* const* registered,int32_t count,const uint64_t& debugHeap,
                           const AssetPostState& state,AssetFlushServices& services) {
    uint8_t* b=list.b;
    if(!Read<int32_t>(b,0x3c000))return;
    services.Lock(b+0x3c008);
    int32_t processed=0;
    uint8_t* entry=b;
    while(processed<Read<int32_t>(b,0x3c000)) {
        uint8_t* record=nullptr;void* manager=nullptr;
        const int32_t kind=Read<int32_t>(entry,0x14);
        const uint64_t id=Read<uint64_t>(entry,8);
        if(kind>=0) {
            if(id&&!registered[kind])Stop("a registered manager for completion entry kind "+std::to_string(kind)+" (native null dereference)");
            record=Lookup(registered[kind],id,services);
            manager=registered[Read<int32_t>(entry,0x14)];
        } else {
            for(int32_t j=0;j<count;++j) {
                if(id&&!registered[j])Stop("every manager registered for a kindless completion entry (native null dereference)");
                record=Lookup(registered[j],id,services);
                if(record) {Write(entry,0x14,j);manager=registered[j];break;}
            }
        }
        bool remove=false;
        if(record&&services.Accepts(Virtual(manager,0x58),manager,record)) {
            const uint8_t state0=Read<uint8_t>(record);
            const uint8_t busy=services.Busy(Virtual(manager,0x50),manager,record);
            if(uint8_t(state0-2)<=1||Read<uint8_t>(record,3)&0x22||busy) {++processed;entry+=0x18;continue;}
            const char* path=Read<const char*>(entry,0);
            if(path) {
                if(!PostAssetRecord(manager,record,path,Read<uint32_t>(entry,0x10),state,services)) {++processed;entry+=0x18;continue;}
            } else services.Requeue(Virtual(manager,0x60),manager,record);
            remove=true;
        }
        if(!remove&&debugHeap)Stop("the debug heap c1b1790 (312c2f0) for a completion entry's path");
        const int32_t n=Read<int32_t>(b,0x3c000);
        uint8_t* last=b+int64_t(n)*0x18-0x18;
        std::memcpy(entry,last,0x18);
        Write<uint64_t>(last,8,0);Write<uint64_t>(last,0,0);Write<uint32_t>(last,0x10,0);Write<uint32_t>(last,0x14,0xffffffff);
        Write(b,0x3c000,n-1);
    }
    services.Unlock(b+0x3c008);
}
bool VersionLabelCurrent(const uint64_t& label,const void* const* labels) {
    const uint64_t value=label;
    const uint64_t tag=value>>60;
    if(!tag)return true;
    if(tag==1)return false;
    constexpr uint64_t mask=0x0fffffffffffffffull,half=0x0800000000000000ull;
    const uint64_t current=Read<uint64_t>(labels[tag])&mask,wanted=value&mask;
    if(current==wanted)return true;
    if(current<wanted)return wanted-current>half;
    return current-wanted<half;
}
bool PopReadyAssetJob(void*& job,AssetLoaderData& loader,const void* const* labels,ring::Services& services) {
    if(Read<uint64_t>(loader.b,0x118))ring::Release(loader.b+0x70,0xb0,services);
    job=ring::Peek(loader.b+0x70,0xb0,0,services);
    if(job) {
        const uint64_t label=Read<uint64_t>(job,8);
        if(!VersionLabelCurrent(label,labels))job=nullptr;
    }
    Write(loader.b,0x118,job);
    return job!=nullptr;
}
void AcquireLocalizationAsset(void* manager,LocalizationServices& services) {
    if(Read<uint64_t>(manager,0x118))return;
    void* record=services.Acquire(manager,services.LocalizationPath(),nullptr,nullptr,"Localization Manager",0);
    Write(manager,0x118,record?record:At(manager,0x130));
}
void UpdateLocalizationManager(void* manager,LocalizationUpdateServices& services) {
    const int32_t state=Read<int32_t>(manager,0x12c);
    if(state==2) {Write<int32_t>(manager,0x12c,3);AcquireLocalizationAsset(manager,services.Localization());}
    else if(state==3) {if(!services.Pending(Virtual(manager,0x78),manager))Write<int32_t>(manager,0x12c,4);}
    else if(state==4)Write<int32_t>(manager,0x12c,0);
}
bool ErasePointerKey(void* map,uint64_t key) {
    if(!key)return false;
    auto* keys=Read<uint64_t*>(map,0);
    if(!keys)return false;
    auto hash=[](uint64_t k) {const uint64_t h=k*0x9e3779b1ull;return uint32_t(h>>32)^uint32_t(h);};
    uint32_t capacity=Read<uint32_t>(map,0x14);
    int32_t slot=int32_t(hash(key)%capacity);
    while(keys[slot]!=key) {
        if(!keys[slot])return false;
        const int32_t next=slot+1;slot=next>=int32_t(capacity)?next-int32_t(capacity):next;
    }
    keys[slot]=0;
    const uint32_t stride=Read<uint32_t>(map,0x20);
    std::memset(At(Read<uint64_t>(map,8)+uint32_t(stride*uint32_t(slot))),0,stride);
    int32_t size=Read<int32_t>(map,0x14);
    Write(map,0x10,Read<int32_t>(map,0x10)-1);
    int32_t at=(slot+1)%size;
    keys=Read<uint64_t*>(map,0);
    while(keys[at]) {
        const uint64_t moved=keys[at];
        const uint32_t home=hash(moved)%uint32_t(Read<int32_t>(map,0x14));
        if(int32_t(home)!=at) {
            uint8_t* source=At(Read<uint64_t>(map,8)+uint32_t(uint32_t(at)*Read<uint32_t>(map,0x20)));
            keys[at]=0;
            const int64_t live=Read<int32_t>(map,0x14);
            keys=Read<uint64_t*>(map,0);
            int32_t target=-1;
            for(int64_t i=home;i<live;++i)if(!keys[i]||keys[i]==moved) {target=int32_t(i);break;}
            if(target<0)for(int64_t i=0;i<int64_t(home);++i)if(!keys[i]||keys[i]==moved) {target=int32_t(i);break;}
            keys[target]=moved;
            const uint32_t width=Read<uint32_t>(map,0x20);
            std::memcpy(At(Read<uint64_t>(map,8)+uint32_t(width*uint32_t(target))),source,width);
            keys=Read<uint64_t*>(map,0);
        }
        size=Read<int32_t>(map,0x14);
        const int32_t next=at+1;at=next>=size?next-size:next;
    }
    return true;
}
void PurgeStaleFileHandles(void* map,uint32_t frame,AssetScratchServices& services) {
    scratch::Scope scope;
    services.BeginScratch(scope);
    auto* stale=static_cast<uint64_t*>(services.AllocateCurrent(uint64_t(int64_t(Read<int32_t>(map,0x10)))*8,0,0));
    uint64_t found=0;
    if(Read<uint64_t>(map,0)&&Read<uint64_t>(map,8)) {
        const int64_t capacity=Read<int32_t>(map,0x14);
        for(int64_t i=0;i<capacity;++i) {
            const uint64_t key=Read<uint64_t>(At(Read<uint64_t>(map,0)),size_t(i)*8);
            if(!key)continue;
            if(uint32_t(Read<uint32_t>(At(Read<uint64_t>(map,8)),size_t(i)*0x24)+1)>=frame)continue;
            stale[found++]=key;
        }
    }
    for(uint64_t i=0;i<found;++i)ErasePointerKey(map,stale[i]);
    services.EndScratch(scope);
}
void UpdateZoneConfig(void* zone) {
    if(Read<int32_t>(zone,0x3bc)<0)Stop("the Zone config apply 2e39cf0 (Config manager 9f0c520 lookup, 29d93c0)");
    if(Read<int32_t>(zone,0x2a8)>0)Stop("the Zone handle list release 2e39cf0 (2a6eb60/2cf4620)");
    Write<int32_t>(zone,0x2a8,0);
}
float FrameTimeAverage(const float* ring,int32_t count,int32_t cursor,int32_t size) {
    const int32_t n=int64_t(count)<int64_t(size)?count:size;
    int64_t index=cursor;
    float sum=ring[index];
    for(int32_t k=1;k<n;++k) {index=(index>0?index:size)-1;sum+=ring[index];}
    return sum/Max(float(n),1.0f);
}
float TargetFrameTime(const FrameTimingState& timing,const FrameTimingConstants& k,DisplayServices& services) {
    const float average=FrameTimeAverage(timing.history,8,timing.cursor,8);
    const float floor=Max(timing.fixedFrameTime,k.minimum);
    uint8_t settings[0x10c];
    std::memcpy(settings,services.DisplaySettings(),sizeof settings);
    const uint32_t limit=Read<uint32_t>(settings,0x38);
    // 31faa30 is asked twice: once as the test, once for the divisor.
    if(limit&&services.RefreshRate(settings)) {
        const uint32_t refresh=services.RefreshRate(settings);
        return Min(Max(Max(float(limit)/float(refresh),average),floor),k.maximum);
    }
    return Min(Max(floor,average),k.maximum);
}
float LoadingFrameScale(float value,const FrameTimingState& timing,const FrameTimingConstants& frame,
                        const LoadingScaleConstants& k,DisplayServices& services) {
    if(timing.fixedFrameTime>0.0f)return k.fixed;
    return Min(Max(TargetFrameTime(timing,frame,services),k.minimum),k.maximum)*value;
}

namespace {
int ComparePriority(const void* a,const void* b) {
    const int64_t d=int64_t(Read<int32_t>(a))-int64_t(Read<int32_t>(b));
    return d<0?-1:d>0?1:0;
}
// 295e540: gather every registered manager's pending records, acquire their catalogue dependencies, submit.
void UpdatePendingLoads(AssetFrameState& s,AssetFrameServices& services) {
    AssetScratchServices& scratchServices=static_cast<AssetDependencyServices&>(services);
    UidMapServices& maps=static_cast<AssetDependencyServices&>(services);
    scratch::Scope outer;
    scratchServices.BeginScratch(outer);
    uint32_t total=0;
    for(int i=0;i<25;++i)if(s.registered[i])total+=Read<uint16_t>(s.registered[i],0xc0);
    if(total) {
        auto* others=static_cast<uint64_t*>(scratchServices.AllocateScratch(uint64_t(total)*8,0,0));
        auto* all=static_cast<uint64_t*>(scratchServices.AllocateScratch(uint64_t(total)*8,0,0));
        uint32_t allCount=0,otherCount=0;
        for(int64_t i=0;i<25;++i) {
            if(!s.registered[i])continue;
            scratch::Scope inner;
            scratchServices.BeginScratch(inner);
            scratch::Header* allocator=scratchServices.ThreadScratch();
            PendingAssetRecords pending;
            GatherPendingAssetRecords(s.registered[i],pending,allocator,scratchServices);
            const int32_t n=pending.count;
            std::memcpy(all+allCount,pending.ids,size_t(int64_t(n))*8);
            allCount+=uint32_t(n);
            if(i!=1) {std::memcpy(others+otherCount,pending.ids,size_t(int64_t(n))*8);otherCount+=uint32_t(n);}
            else for(int32_t j=0;j<n;++j) {
                const auto* record=static_cast<const uint8_t*>(pending.records[j]);
                if(!((Read<uint8_t>(record,0x42)>>1)&1))others[otherCount++]=Read<uint64_t>(record,8);
            }
            scratchServices.EndScratch(inner);
        }
        if(allCount) {
            if(otherCount) {
                const int32_t chain=s.dependencyChain;
                scratch::Header* allocator=scratchServices.ThreadScratch();
                AssetDependencies found;
                QueryAssetDependencies(found,s.catalogue,others,int32_t(otherCount),chain,allocator,1,scratchServices,maps);
                for(int64_t k=0;k<found.count;++k) {
                    const int8_t kind=found.kinds[k];
                    if(int32_t(uint64_t(found.ids[k])>>32)<0&&kind<0x19)
                        AcquireAssetDependency(s.registered[kind],uint64_t(found.ids[k]),s.sequence,services);
                }
            }
            services.UpdateLoads();
            scratchServices.EndScratch(outer);
            return;
        }
    }
    for(int i=0;i<25;++i)if(s.registered[i])CompactPendingAssetRecords(s.registered[i]);
    scratchServices.EndScratch(outer);
}
}

int32_t ConstructZoneManager(void* zone,const ActorAssetManagerStatic& source,ActorAssetManagerStaticServices& services) {
    auto* z=static_cast<uint8_t*>(zone);
    ConstructUidMap(z+8);
    Write<uint64_t>(z,0x68,0);Write<uint32_t>(z,0x70,UINT32_MAX);Write<uint32_t>(z,0x74,0);
    std::memset(z+0x50,0,16);Write<uint64_t>(z,0x60,0);Write<uint16_t>(z,0x78,0);
    Write(z,0x108,source.immediate);Write(z,0x110,source.initializerSlot);Write(z,0,source.vtable);
    for(uint32_t at=0x260;at<=0x288;at+=8)Write<uint64_t>(z,at,0);
    Write<uint64_t>(z,0x2d0,0);Write<uint32_t>(z,0x2c8,0);Write<uint32_t>(z,0x2c2,0);Write<uint16_t>(z,0x2c0,0);
    Write<uint64_t>(z,0x2e8,0);Write<uint32_t>(z,0x2e0,0);Write<uint32_t>(z,0x2da,0);Write<uint16_t>(z,0x2d8,0);
    ConstructUidMap(z+0x310);
    Write<uint64_t>(z,0x378,0);Write<uint32_t>(z,0x380,UINT32_MAX);Write<uint32_t>(z,0x384,0);
    std::memset(z+0x360,0,16);Write<uint64_t>(z,0x370,0);Write<uint64_t>(z,0x348,0);Write<uint64_t>(z,0x388,0);
    bitmap::Init(z+0x360,0,nullptr);
    Write<uint64_t>(z,0x3a0,0);Write<uint64_t>(z,0x3a8,0);Write<uint64_t>(z,0x3b0,0);
    return services.RegisterDestructor(source.destructor,zone);
}
void DestroyZoneManager(void* zone,const void* baseVtable) {
    bitmap::Init(static_cast<uint8_t*>(zone)+0x360,0,nullptr);
    DestroyAssetManagerBase(zone,baseVtable);
}
void ConstructFileHandleMap(void* map) {
    ConstructUidMap(map);
    Write<uint32_t>(map,0x38,0);
}
void UpdateAssetFrame(uint8_t blocking,AssetFrameState& s,const AssetFrameConstants& k,AssetFrameServices& services) {
    UidMapServices& maps=static_cast<AssetFlushServices&>(services);
    ring::Services& rings=static_cast<AssetFlushServices&>(services);
    // 295ea30: manager priorities.
    uint8_t* table=s.priorities+8;
    uint32_t halved=0;
    for(int e=0;e<25;++e) {
        uint8_t* entry=table+e*8;
        void* manager=s.registered[Read<int8_t>(entry,4)];
        if(!manager)continue;
        int32_t value=Read<int32_t>(manager,0x68)-Read<int32_t>(manager,0x6c);
        const uint8_t flags=Read<uint8_t>(entry,5);
        Write(entry,0,value);
        if(!(flags&1)) {value>>=1;Write(entry,0,value);++halved;}
        Write(entry,5,uint8_t(flags&0xfe));
    }
    const float fraction=halved?float(halved)*k.priorityStep+s.budgetFraction:s.budgetFraction-k.priorityStep;
    Qsort(table,25,8,ComparePriority);
    const float floor=4>s.applicationPhase?0.0f:k.phaseFloor;
    s.budgetFraction=Min(Max(floor,fraction),k.one);
    const double frequency=services.Frequency();
    const AssetTimer timer{rings.Counter(),frequency};
    float scale=k.one;
    if(!(s.timing.fixedFrameTime>0.0f))
        scale=Min(Max(TargetFrameTime(s.timing,k.frame,services),k.scaleMinimum),k.scaleMaximum)*k.budgetScale;
    const float releaseMin=Read<float>(s.amortization,0x18),releaseMax=Read<float>(s.amortization,0x1c);
    const float budget=s.started?s.engineBudget:((releaseMax-releaseMin)*s.budgetFraction+releaseMin)*scale;
    for(int e=0;e<25;++e) {
        uint8_t* entry=table+e*8;
        void* manager=s.registered[Read<int8_t>(entry,4)];
        if(!manager)continue;
        Write<uint16_t>(manager,0xf0,0);
        services.Begin(Virtual(manager,0x10),manager);
        const bool out=ProcessDeferredAssetReleases(manager,timer,budget,services);
        services.End(Virtual(manager,0x18),manager);
        Write(entry,5,uint8_t((Read<uint8_t>(entry,5)&0xfe)|(out?0:1)));
        if(out)break;
    }
    float rest=0.0f;
    if(!s.started) {
        const int64_t now=rings.Counter();
        const float elapsed=float(double(now-timer.start)/frequency);
        rest=Max(scale*releaseMin-elapsed,0.0f);
    }
    const float extra=Read<uint8_t>(s.amortization,0x14)==0?0.0f:rest;
    if(!s.started) {
        const float lo=Read<float>(s.amortization,0xc),hi=Read<float>(s.amortization,0x10);
        const float window=(hi-lo)*s.budgetFraction+lo;
        s.completionBudget=LoadingFrameScale(k.completionScale,s.timing,k.frame,{k.one,k.scaleMinimum,k.scaleMaximum},services)
                           *window+extra;
    } else s.completionBudget=s.engineBudget;
    uint8_t reloading=1;
    const double completionFrequency=services.Frequency();
    s.completionStart=rings.Counter();
    s.completionFrequency=completionFrequency;
    bool any=false;
    for(;;) {
        const double limit=double(s.completionBudget);
        const int64_t now=rings.Counter();
        if(double(now-s.completionStart)>limit*s.completionFrequency&&any)break;
        void* job=nullptr;
        if(!PopReadyAssetJob(job,s.loader,s.versionLabels,rings))break;
        any=true;
        void* manager=s.registered[Read<int8_t>(job,0x20)];
        reloading|=services.Reloadable(Virtual(manager,0x70),manager);
        if(services.HandleLoad(manager,job,0,reloading))continue;
        if(Read<uint32_t>(job,0x10)!=1) {s.deferredJob=job;break;}
        DropPendingAssetRecord(manager,Lookup(manager,Read<uint64_t>(job,0x14),maps),maps);
        break;
    }
    for(int i=0;i<25;++i)if(s.registered[i])RetireAssetLoadJobs(s.registered[i],services);
    services.FlushJobQueue();
    if(s.configHandle)Stop("the Config bootstrap reload in 295ea30 (config handle baa0ea8)");
    if(!blocking)Stop("the non-blocking frame's manager updates (aa4e60/b21b40/aed6c0/aed4b0/d7ac60/da32c0)");
    if(!s.readsPending)services.SubmitReads();
    // 295f010.
    UpdateLocalizationManager(s.localization,services);
    PurgeStaleFileHandles(s.fileHandles,s.frame,static_cast<AssetDependencyServices&>(services));
    UpdateZoneConfig(s.zone);
    UpdatePendingLoads(s,services);
    FlushAssetCompletions(s.completions,s.registered,25,s.debugHeap,s.post,services);
    if(s.deferredJob) {
        services.WaitForRender();
        services.WaitIdle();
        void* job=s.deferredJob;
        auto record=[&](void* manager) {
            return reinterpret_cast<void*>(Read<uint64_t>(manager,0x40)
                   +uint64_t(int64_t(Read<int32_t>(job,0x1c))*Read<int64_t>(manager,0x48)));
        };
        do {
            void* manager=s.registered[Read<int8_t>(job,0x20)];
            const uint8_t reloadable=services.Reloadable(Virtual(manager,0x70),manager);
            if(services.HandleLoad(manager,job,1,reloadable)) {
                const uint8_t kind=Read<uint8_t>(job,0x20);
                if(kind==6) {
                    void* model=record(s.models);
                    services.ModelLoaded(s.models,model);
                    services.RenderModelLoaded(s.renderer,model);
                    services.ModelAssetLoaded(s.object9f16c90,Read<uint64_t>(job,0x14));
                } else if(kind==10)services.MaterialLoaded(s.materials,record(s.materials));
                else if(kind==23&&Read<uint32_t>(job,0x10)==0)services.RenderLoaded9f0d110(s.renderer,record(s.manager9f0d110));
            }
        } while(PopReadyAssetJob(job,s.loader,s.versionLabels,rings));
        s.deferredJob=nullptr;
    }
    Write<uint32_t>(s.priorities,0,0xffffffff);Write<uint32_t>(s.priorities,4,0xffffffff);
    uint32_t lowest=0xffffffff;
    for(int i=0;i<25;++i) {
        void* manager=s.registered[i];
        if(!manager)continue;
        services.Settle(Virtual(manager,0x48),manager);
        const uint32_t current=Read<uint32_t>(s.priorities,0),own=Read<uint32_t>(manager,0x104);
        lowest=current<own?current:own;
        Write(s.priorities,0,lowest);
    }
    const uint32_t zone=Read<uint32_t>(s.zone,0x298);
    uint32_t limit=lowest<zone?lowest:zone;
    Write(s.priorities,4,limit);
    for(int i=0;i<25;++i) {
        if(!s.registered[i])continue;
        ReleaseUnreferencedAssetRecords(s.registered[i],limit,s.debugReferenceCounts,services);
        limit=Read<uint32_t>(s.priorities,4);
    }
}
}  // namespace msm2::actor
