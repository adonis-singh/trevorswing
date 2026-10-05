#include "msm2/file_system.h"
#include "msm2/actor.h"
#include "msm2/assets.h"
#include "msm2/qsort.h"
#include "msm2/strings.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace msm2::fs {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,uint64_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
[[noreturn]] void Required(const char* what) {throw std::logic_error(std::string("MSM2 FileSystem requires ")+what);}
int64_t Signed(uint64_t v) {return std::bit_cast<int64_t>(v);}
uint8_t* Field(void* p,uint64_t offset) {return static_cast<uint8_t*>(p)+offset;}
// 3085f70 over paths shorter than its capacity; a truncated native result is not reproduced.
void Format(char* destination,uint64_t capacity,const char* format,const char* first,const char* second=nullptr) {
    const int written=second?std::snprintf(destination,capacity,format,first,second):std::snprintf(destination,capacity,format,first);
    if(written<0||uint64_t(written)>=capacity)Required("an untruncated 3085f70 path");
}
// 2a42d20/2a42ae0: the TOC path from the override 9f0d868 or Engine+0x58, under the module directory when relative.
void TocPath(char* path,const FileSystemHeaps& heaps,const FileSystemInputs& in,FileSystemServices& services) {
    std::memset(path,0,0x200);
    const char* setting=Read<const char*>(heaps.b,8);
    if(!setting)setting=static_cast<const char*>(RelativeData(in.engine.b+0x58));
    if(!IsAbsolutePath(setting))ConcatenateBounded(path,0x200,services.ModuleDirectory(),{"/"});
    AppendBounded(path,0x200,setting);
}
// 2a40cd0 with the 2a42820 allocator: 3131670(heap,size,0x10,"Archive TOC").
void* ReadArchiveToc(const char* path,settings::LinearHeap& heap,FileSystemServices& services) {
    const int64_t file=services.OpenFile(path);
    if(file==-1)return nullptr;
    services.FileSize(file);
    uint8_t header[8]{};
    services.ReadFile(file,header,8);
    const uint32_t magic=Read<uint32_t>(header),bytes=Read<uint32_t>(header,4);
    if(magic==0x34e89035) {
        services.SeekFile(file,8);
        void* toc=services.AllocateHeap(heap,bytes,0x10,"Archive TOC");
        if(!toc)Required("the Archive TOC allocation 2a40d58 reads into without a check");
        services.ReadFile(file,toc,bytes);
        services.CloseFile(file);
        msm2::actor::PrepareAssetData(toc);
        return toc;
    }
    if(magic==0x77af12af)Required("the compressed archive TOC reader 3086e80");
    services.CloseFile(file);
    return nullptr;
}
}  // namespace

uint64_t ConcatenateBounded(char* destination,uint64_t capacity,const char* first,std::initializer_list<const char*> rest) {
    uint64_t length=0;
    if(first) {
        length=capacity-1;
        const uint64_t source=std::strlen(first);
        if(Signed(source)<Signed(length))length=source;
        std::memcpy(destination,first,length);
    }
    destination[length]=0;
    for(const char* piece:rest) {
        if(!piece)break;
        char* tail=destination+length;
        const uint64_t room=capacity-length;
        const uint64_t present=std::strlen(tail);
        uint64_t copy=room-present-1;
        const uint64_t source=std::strlen(piece);
        if(Signed(source)<Signed(copy))copy=source;
        if(copy) {
            if(Signed(copy)<0)Required("a nonnegative 3082180 append extent");
            std::memcpy(tail+present,piece,copy);
        }
        uint64_t end=room-1;
        if(Signed(copy+present)<Signed(end))end=copy+present;
        length+=end;
        tail[end]=0;
    }
    return length;
}
uint64_t AppendBounded(char* destination,uint64_t capacity,const char* source) {
    const uint64_t present=std::strlen(destination);
    uint64_t copy=capacity-present-1;
    const uint64_t length=std::strlen(source);
    if(Signed(length)<Signed(copy))copy=length;
    if(copy) {
        if(Signed(copy)<0)Required("a nonnegative 30820f0 append extent");
        std::memcpy(destination+present,source,copy);
    }
    uint64_t end=capacity-1;
    if(Signed(copy+present)<Signed(end))end=copy+present;
    destination[end]=0;
    return end;
}
uint64_t NormalizePath(char* path) {
    char* out=path;const char* in=path;uint64_t written=0;
    for(;;) {
        char c=*in++;
        if(c=='/')c='\\';
        else if(c!='\\') {
            if(!c)break;
            *out++=c;++written;continue;
        }
        if(written>1&&out[-1]=='\\') {out[-1]=c;++written;continue;}
        *out++=c;++written;
    }
    *out=0;
    return uint64_t(out-path);
}
void ParentPath(const char* path,char* destination,uint64_t capacity) {
    const char* end=nullptr;
    if(path) {
        end=path;bool separator=true;
        for(const char* p=path;*p;++p) {
            const bool now=*p=='\\'||*p=='/';
            if(!now&&separator)end=p;
            separator=now;
        }
        while(end>path&&(end[-1]=='\\'||end[-1]=='/'))--end;
    }
    uint64_t written=0;
    if(capacity-1==0) {destination[0]=0;return;}
    for(const char* p=path;p!=end;) {
        destination[written++]=*p++;
        if(written>=capacity-1)break;
    }
    destination[written]=0;
}
bool IsAbsolutePath(const char* path) {
    if(!path||std::strlen(path)<2)return false;
    if(path[1]==':') {
        if(int8_t(path[0])<0)Required("an ASCII drive letter for CRT isalpha");
        const char c=path[0];
        if((c>='A'&&c<='Z')||(c>='a'&&c<='z'))return true;
    }
    return path[0]=='\\'&&path[1]=='\\';
}
void InitializeLinearHeapMemory(settings::LinearHeap& heap,void* memory,uint64_t bytes,uint64_t alignment,
                                const char* name,void* log,int32_t logCount) {
    uint32_t value=1;
    if(Signed(alignment)>1)value=uint32_t(alignment);
    --value;value|=value>>1;value|=value>>2;value|=value>>4;value|=value>>8;value|=value>>16;++value;
    Write(heap.b,0,name);Write(heap.b,8,memory);
    Write(heap.b,0x10,uint32_t(bytes));Write<uint32_t>(heap.b,0x14,0);
    Write(heap.b,0x18,uint32_t(bytes));Write<uint32_t>(heap.b,0x1c,0);
    Write(heap.b,0x20,value);Write<uint32_t>(heap.b,0x24,0);
    Write(heap.b,0x28,log);Write<uint32_t>(heap.b,0x30,0);
    Write(heap.b,0x34,logCount);Write<uint32_t>(heap.b,0x38,0);
}
bool ParseArchiveToc(void* toc,const void* dat1) {
    auto section=[&](uint32_t tag)->uint64_t {
        const uint8_t* header=msm2::assets::FindSectionHeader(dat1,tag);
        return header?uint64_t(Read<uint32_t>(header,4))+reinterpret_cast<uintptr_t>(dat1):0;
    };
    auto size=[&](uint32_t tag) {
        const uint8_t* header=msm2::assets::FindSectionHeader(dat1,tag);
        if(!header)Required("an archive TOC section 3099fa0 returns");
        return Read<uint32_t>(header,8);
    };
    Write(toc,0,section(0xede8ada9));Write(toc,8,section(0x506d7b8a));
    Write(toc,0x10,section(0xbf546e3e));Write(toc,0x18,section(0x36a6c8cc));
    Write(toc,0x20,section(0x65bcf461));Write(toc,0x28,section(0xc9fb9dda));
    Write(toc,0x30,section(0x62297090));Write(toc,0x40,section(0x398abff0));
    Write(toc,0x38,section(0x654bded9));
    Write(toc,0x48,size(0x398abff0)/0x42u);
    Write(toc,0x4c,size(0x506d7b8a)>>3);
    Write<uint32_t>(toc,0x50,0);
    if(Read<uint64_t>(toc,0x10))Write(toc,0x50,size(0xbf546e3e)>>3);
    return true;
}
void RegisterVersionLabel(VersionLabels& labels,uint64_t* label) {
    // 30c99c0 (its one-time registration call) is a leaf returning 0.
    if(!labels.b[0x60])labels.b[0x60]=1;
    const uint64_t index=*label>>60;
    if(index>1)Write(labels.b,index*8,label);
}
bool InitializeStreaming(StreamingData& stream,VersionLabels& labels,uint32_t files,uint64_t imageBase,StreamingServices& services) {
    void* system=services.CreateSystem();
    Write(stream.b,0x78,system);
    services.SetErrorCallback(imageBase+0x2a45ca0,1,nullptr);
    static constexpr StreamingServices::Queue queues[4]={{0x80,0x2000000,"Immediate"},{0x80,0x2000000,"High Priority"},
        {0x1000,0x2000000,"Normal Priority"},{0x2800,0xa000000,"Low Priority"}};
    for(uint64_t q=0;q<4;++q)Write(stream.b,0xd0+q*8,services.CreateQueue(Read<void*>(stream.b,0x78),queues[q]));
    void* ids=services.AllocatePermanent(uint64_t(files)*4,4,"StreamingFileSystem::s_FileIds");
    Write(stream.b,0x110,ids);
    if(!ids)return false;
    Write(stream.b,0x118,files);
    if(files)std::memset(ids,0,uint64_t(files)*4);
    for(uint32_t q=0;q<4;++q) {
        auto* label=static_cast<uint64_t*>(services.AllocateObject(8));
        if(label)*label=uint64_t(q+3)<<60;
        Write(stream.b,0xf0+uint64_t(q)*8,label);
        if(!label) {services.LabelFailure();return false;}
        RegisterVersionLabel(labels,label);
        Write(stream.b,0xb0+uint64_t(q)*8,uint64_t(q+3)<<60);
    }
    services.InitializeSection(Field(stream.b,0x80),0x50);
    return true;
}
bool OpenStreamingFile(StreamingData& stream,int32_t index,const char* path,StreamingServices& services) {
    if(uint32_t(index)>=Read<uint32_t>(stream.b,0x118))return false;
    // 30d0940: separators normalized into a 0x200 buffer, then UTF-8 -> UTF-16; 2a45c00 converts back to UTF-8.
    char local[0x200]{};
    char* out=local;uint64_t count=0;
    for(const char* in=path;;) {
        char c=*in++;
        if(c=='/')c='\\';
        if(c=='\\'&&count>1&&out[-1]=='\\')--out;
        *out++=c;
        if(!c)break;
        if(++count>=0x200)break;
    }
    for(const char* c=local;*c;++c)if(uint8_t(*c)>=0x80)Required("an ASCII archive path for the UTF-8/UTF-16 round trip");
    if(!local[0x1ff]&&std::strlen(local)>=0x1ff)Required("a terminated archive path");
    const uint32_t file=services.OpenIoFile(Read<void*>(stream.b,0x78),local);
    Write(Read<uint8_t*>(stream.b,0x110),uint64_t(uint32_t(index))*4,file);
    return file!=0;
}
uint64_t* EnqueueReads(uint64_t* version,uint32_t count,const void* records,uint8_t* events,uint8_t priority,
                       StreamingData& stream,const VersionLabels& labels,StreamingServices& services) {
    if(!count) {*version=0;return version;}
    const uint64_t slot=uint64_t(priority)*8;
    void* queue=Read<void*>(stream.b,0xd0+slot);
    void* section=Field(stream.b,0x80);
    services.Lock(section);
    for(uint32_t i=0;i<count;++i) {
        const auto* record=static_cast<const uint8_t*>(records)+uint64_t(i)*0x48;
        const uint64_t position=Read<uint64_t>(record,0x28);
        const uint32_t fileIndex=uint32_t(position>>32);
        if(fileIndex>Read<uint32_t>(stream.b,0x118)) {*version=0x1000000000000000ull;services.Unlock(section);return version;}
        if(fileIndex==Read<uint32_t>(stream.b,0x118))Required("a file index inside s_FileIds (2a45f11 reads one past)");
        const uint32_t file=Read<uint32_t>(Read<const uint8_t*>(stream.b,0x110),uint64_t(fileIndex)*4);
        const uint32_t offset=Read<uint32_t>(record,0x30)+uint32_t(position);
        const uint32_t bytes=Read<uint32_t>(record,0x38),kind=Read<uint32_t>(record,0x40);
        void* destination=Read<void*>(record,0);
        if(kind==0||kind==1)services.ReadMemory(queue,destination,file,offset,bytes,nullptr,kind==1);
        else if(kind==2)services.ReadObject(queue,destination,Read<uint32_t>(record,8),record+0xc,file,offset,bytes,nullptr);
        else if(kind==3)services.ReadObject(queue,destination,Read<uint32_t>(record,8),nullptr,file,offset,bytes,nullptr);
        else {*version=0x1000000000000000ull;services.Unlock(section);return version;}
    }
    const uint64_t current=Read<uint64_t>(stream.b,0xb0+slot);
    const uint64_t next=(current&0x0fffffffffffffffull)+1;
    Write(stream.b,0xb0+slot,((next^current)&0xf000000000000000ull)^next);
    const uint64_t index=*Read<const uint64_t*>(stream.b,0xf0+slot)>>60;
    void* label=Read<void*>(labels.b,index*8);
    services.Signal(queue,nullptr,label,Read<uint64_t>(stream.b,0xb0+slot));
    if(events)services.Signal(queue,Read<void*>(events,slot),events+0x20+slot,Read<uint64_t>(stream.b,0xb0+slot));
    *version=Read<uint64_t>(stream.b,0xb0+slot);
    services.Unlock(section);
    return version;
}
void SubmitReads(const StreamingData& stream,StreamingServices& services) {
    for(uint64_t q=0;q<4;++q)if(void* queue=Read<void*>(stream.b,0xd0+q*8))services.Submit(queue);
}
uint32_t WaitReads(uint8_t* events,uint64_t* version,uint8_t* bucket,uint32_t timeout,StreamingServices& services) {
    *version=0x1000000000000000ull;
    uint32_t milliseconds=0xffffffff;
    if(timeout) {milliseconds=timeout/1000;if(milliseconds<1)milliseconds=1;}
    const uint32_t result=services.WaitAny(reinterpret_cast<void* const*>(events),milliseconds);
    if(result==0x102)return 1;
    if(result>=4)return 3;
    *version=Read<uint64_t>(events,0x20+uint64_t(result)*8);
    *bucket=uint8_t(result);
    return 0;
}
bool OpenArchive(void* worker,int32_t index,FileSystemState& state,FileSystemServices& services) {
    const int64_t i=index;
    auto* handles=Read<uint8_t*>(worker,0x78);
    if(Read<uint32_t>(handles,i*4))return true;
    const char* base=Read<const char*>(Read<const uint8_t*>(worker,0x80),i*8);
    if(!base)base=reinterpret_cast<const char*>(Field(worker,0x348));
    char path[0x200];
    Format(path,0x200,"%s\\%s",base,reinterpret_cast<const char*>(Read<const uint8_t*>(worker,0x58)+i*0x42));
    NormalizePath(path);
    Write(Read<uint8_t*>(worker,0x78),i*4,services.OpenIoFile(Read<void*>(state.streaming.b,0x78),path));
    if(!Read<uint32_t>(Read<uint8_t*>(worker,0x78),i*4))return false;
    OpenStreamingFile(state.streaming,index,path,services);
    Write(Read<uint8_t*>(worker,0x70),i*8,services.IoFileBytes(Read<void*>(state.streaming.b,0x78),
                                                          Read<uint32_t>(Read<uint8_t*>(worker,0x78),i*4)));
    return Read<uint64_t>(Read<uint8_t*>(worker,0x70),i*8)!=0;
}
namespace {
constexpr uint64_t kVersionMask=0x0fffffffffffffffull,kHalf=0x0800000000000000ull;
}  // namespace
void SetReadStatus(void* read,uint32_t status,FileSystemState& state,FileSystemServices& services) {
    void* section=Field(state.data.b,0x68);
    services.Lock(section);
    Write(read,4,status);
    services.WakeAll(Field(state.data.b,0x98));
    services.Unlock(section);
}
bool ParseRequest(const void* request,uint32_t bytes,void* header,void* sections) {
    const auto* p=static_cast<const uint8_t*>(request);
    Write(header,0,Read<uint64_t>(p,0));
    const uint64_t count=Read<uint16_t>(p,4),strings=Read<uint16_t>(p,6);
    const bool extended=p[3]&1;
    if(count*0x10+strings*10+(extended?count:0)*0xc>uint64_t(bytes)-8)return false;
    const uint8_t* q=p+8;
    Write<const void*>(sections,0,count?q:nullptr);
    Write<const void*>(sections,8,count?q+count*8:nullptr);
    q+=count*0x10;
    if(!extended)Write<const void*>(sections,0x10,nullptr);
    else {Write<const void*>(sections,0x10,count?q:nullptr);q+=count*0xc;}
    Write<const void*>(sections,0x18,strings?q:nullptr);
    q+=strings*2;
    Write<const void*>(sections,0x20,strings?q:nullptr);
    return true;
}
namespace {
uint64_t RequestKey(const uint8_t* row) {
    return (((uint64_t(row[0x15])<<32)|Read<uint32_t>(row,4))<<31)|(Read<uint32_t>(row,8)>>1);
}
int CompareRequestRows(const void* a,const void* b) {  //2a427e0: the 64-bit difference's sign
    const int64_t d=int64_t(RequestKey(static_cast<const uint8_t*>(a))-RequestKey(static_cast<const uint8_t*>(b)));
    return d<0?-1:d>0?1:0;
}
}  // namespace
uint32_t ResolveAssetRequests(void* worker,const uint64_t* ids,const uint8_t* entries,int32_t count,FileSystemState& state,
                              const AssetIoState& io,FileSystemServices& services) {
    const auto* toc=static_cast<const uint8_t*>(worker)+0x18;
    const assets::ArchiveLookupTable table{Read<const void*>(toc,0),Read<const uint64_t*>(toc,8),Read<const void*>(toc,0x20)};
    uint32_t rows=0;
    for(int32_t i=0;i<count;++i) {
        const uint8_t* entry=entries+uint64_t(i)*8;
        const uint64_t id=ids[i];
        const int32_t primary=io.languages.primary;
        int32_t language=io.languages.secondary;
        const uint8_t* found=nullptr;
        if(entry[0]==0xe) {
            if(id==Read<uint64_t>(state.streaming.b,0))language=primary;
            found=static_cast<const uint8_t*>(assets::FindArchiveAsset(table,id,language,0,services));
        }
        if(!found) {
            found=static_cast<const uint8_t*>(assets::FindArchiveAsset(table,id,primary,0,services));
            if(found)language=uint8_t(primary);
            else {
                found=static_cast<const uint8_t*>(assets::FindArchiveAsset(table,id,language,0,services));
                if(!found) {
                    found=static_cast<const uint8_t*>(assets::FindArchiveAsset(table,id,0,0,services));
                    language&=~0xff;
                }
            }
        }
        if(found&&Read<int32_t>(found,0xc)!=-1) {
            const uint64_t position=Read<uint64_t>(found,4);
            if(!Read<int32_t>(Read<const uint8_t*>(worker,0x78),uint64_t(int64_t(int32_t(position)))*4))
                services.ArchiveOpen(worker,int32_t(position));
            uint8_t* row=io.requests+uint64_t(rows)*0x18;
            Write<uint32_t>(row,0,uint32_t(i));
            Write(row,4,position);
            Write(row,0xc,Read<uint32_t>(found,0));
            Write(row,0x10,Read<uint32_t>(found,0xc));
            row[0x14]=uint8_t(language);
            row[0x15]|=1;
            for(int k=0;k<7;++k)if(id==io.plainIds[k]) {row[0x15]&=0xfe;break;}
            ++rows;
            continue;
        }
        const uint32_t thread=services.CurrentThreadId();
        actor::LockLoadJobs(io.loader,thread,1,services,services);
        if(actor::ClaimLoadJob(io.loader,0,1,id,entry,entry[1],services))actor::PublishLoadJobs(io.loader,1,services);
        actor::UnlockLoadJobs(io.loader,services.CurrentThreadId(),services);
    }
    Qsort(io.requests,size_t(int64_t(int32_t(rows))),0x18,CompareRequestRows);
    return rows;
}
bool AssetTypeMatches(uint32_t type,uint8_t kind,const uint32_t* kindTypes) {
    return type==kindTypes[int8_t(kind)];
}
void HandleAssetRequest(void* worker,const uint8_t* message,FileSystemState& state,const AssetIoState& io,FileSystemServices& services) {
    Write(state.data.b,0xe0,Read<int32_t>(state.data.b,0xe0)+1);
    const auto* ids=Read<const uint64_t*>(message,0x10);
    const auto* entries=Read<const uint8_t*>(message,0x18);
    const uint32_t rows=ResolveAssetRequests(worker,ids,entries,Read<uint16_t>(message,0xc),state,io,services);
    // The read batch: 0x48-byte records (destination +0, archive position +28, offset within the asset +30, bytes
    // +38, compressed +40) and the job version slots they complete.
    std::vector<uint8_t> records(0x100*0x48);
    void* targets[0x100];
    uint32_t reads=0,readBytes=0,batchJobs=0,batchBytes=0,finished=0;
    const uint32_t thread=services.CurrentThreadId();
    actor::LockLoadJobs(io.loader,thread,1,services,services);
    auto enqueue=[&] {
        uint64_t version;
        EnqueueReads(&version,reads,records.data(),nullptr,3,state.streaming,state.labels,services);
        for(uint32_t k=0;k<reads;++k)Write(targets[k],0,version);
        actor::PublishLoadJobs(io.loader,finished,services);
        finished=0;reads=0;readBytes=0;
    };
    const uint8_t* headers=Read<const uint8_t*>(worker,0x50);
    for(uint32_t r=0;r<rows;++r) {
        const uint8_t* row=io.requests+uint64_t(r)*0x18;
        const uint32_t index=Read<uint32_t>(row,0);
        const uint8_t* entry=entries+uint64_t(index)*8;
        const uint8_t* header=headers+Read<uint32_t>(row,0x10);
        const uint8_t language=row[0x14];
        const uint64_t id=ids[index];
        auto* job=static_cast<uint8_t*>(actor::ClaimLoadJob(io.loader,1,0,id,entry,language,services));
        if(!job) {
            // 2a45940 (a RET) would log 5d35238 here.
            if(reads)enqueue();
            SubmitReads(state.streaming,services);
            batchJobs=0;batchBytes=0;
            job=static_cast<uint8_t*>(actor::ClaimLoadJob(io.loader,0,0,id,entry,language,services));
            if(!job)break;
        }
        if(!AssetTypeMatches(Read<uint32_t>(header,0),entry[0],io.kindTypes))Write<uint32_t>(job,0x10,7);
        else if(!services.LoadCallback(Read<uint64_t>(state.streaming.b,0x68),job,header,Read<void*>(state.streaming.b,0x70)))
            Write<uint32_t>(job,0x10,4);
        else {
            const uint64_t position=(uint64_t(Read<uint32_t>(row,4))<<32)|Read<uint32_t>(row,8);
            const int32_t buffers=Read<int32_t>(job,0x24);
            if(batchJobs+uint32_t(buffers)>0x7e||batchBytes>=0x6400000) {
                if(reads)enqueue();
                SubmitReads(state.streaming,services);
                batchJobs=0;batchBytes=0;
            } else if(reads+uint32_t(buffers)>=0x100||readBytes>=0x1000000)enqueue();
            // 307e610 keeps the batch's latest job version here; it only feeds 2a45e70's unused seventh argument.
            uint32_t offset=0;
            for(int32_t b=0;b<buffers;++b) {
                const uint8_t* buffer=Read<const uint8_t*>(job,0x28)+uint64_t(b)*0x18;
                const uint32_t bytes=Read<uint32_t>(buffer,8);
                if(!bytes)continue;
                uint8_t* record=records.data()+uint64_t(reads)*0x48;
                targets[reads]=job+8;
                ++reads;readBytes+=bytes;++batchJobs;batchBytes+=bytes;
                Write(record,0,Read<uint64_t>(buffer,0));
                Write(record,0x28,position);
                Write<uint64_t>(record,0x30,offset);
                Write<uint64_t>(record,0x38,bytes);
                Write<uint32_t>(record,0x40,buffer[0x10]!=0);
                offset+=bytes;
            }
        }
        ++finished;
    }
    if(batchJobs) {
        if(reads)enqueue();
        SubmitReads(state.streaming,services);
        batchJobs=0;batchBytes=0;
    }
    if(finished)actor::PublishLoadJobs(io.loader,finished,services);
    actor::UnlockLoadJobs(io.loader,services.CurrentThreadId(),services);
    SubmitReads(state.streaming,services);
    Write(state.data.b,0xe0,Read<int32_t>(state.data.b,0xe0)-1);
    SubmitReads(state.streaming,services);
}
void ReceiveMessage(uint8_t* message,void* ring,FileSystemServices& services) {
    Write<uint32_t>(message,0x38,0);message[0x4c]=0;Write<uint64_t>(message,0x58,0);Write<uint64_t>(message,0x40,0);
    Write<uint32_t>(message,0x48,0);Write<uint64_t>(message,0,0);Write<uint64_t>(message,0x50,0);Write<uint64_t>(message,8,0);
    std::memset(message+0x10,0,0x20);Write<uint64_t>(message,0x30,0);Write(message,0x60,ring);
    uint8_t header[0x18];
    if(!ring::Read(ring,header,0x18,services))return;
    const uint32_t type=Read<uint32_t>(header,0);
    Write(message,0x58,type);
    Write(message,0x48,Read<uint32_t>(header,4));
    Write(message,0x50,Read<uint64_t>(header,8));
    if(type!=1)return;
    const uint32_t count=Read<uint16_t>(header,0x14),bytes=Read<uint32_t>(header,0x10);
    Write(message,0x38,count);
    message[0x4c]=Read<uint16_t>(header,0x16)!=0;
    Write(message,0x5c,count*8+bytes);
    auto* data=static_cast<uint8_t*>(ring::Peek(ring,count*8+bytes,1,services));
    if(!data) {Write<uint32_t>(message,0x5c,0);return;}
    Write(message,0x40,data);
    ParseRequest(data+uint64_t(count)*8,bytes,message+8,message+0x10);
    Write(message,0,data+uint64_t(count)*8);
}
void FinishMessage(uint8_t* message,FileSystemServices& services) {
    if(!Read<uint32_t>(message,0x5c))return;
    ring::Release(Read<void*>(message,0x60),Read<uint32_t>(message,0x5c),services);
    Write<uint32_t>(message,0x5c,0);
    Write<uint64_t>(message,0x60,0);
}
void AssetIoThread(void* worker,FileSystemState&,FileSystemServices& services) {
    bool running=true;
    do {
        alignas(16) uint8_t message[0x68];
        ReceiveMessage(message,Read<void*>(worker,0x268),services);
        const uint32_t type=Read<uint32_t>(message,0x58);
        if(!type)running=false;
        else if(type==1)services.HandleAssetRequest(worker,message);
        FinishMessage(message,services);
    } while(running);
    services.ExitThread();
}
void LooseIoThread(void* worker,FileSystemState& state,const FileSystemInputs& in,FileSystemServices& services) {
    void* commands=Field(worker,0x2a0);
    for(;;) {
        if(in.engine.b[0x79]) {
            const void* command=ring::Peek(commands,0x28,1,services);
            if(!command)break;
            const uint32_t readable=uint32_t(ring::Readable(commands));
            bool stop=false;
            for(uint32_t bucket=0;bucket<4;++bucket)
                if(!services.DispatchReads(worker,uint8_t(bucket),command,readable/0x28))stop=true;
            ring::Release(commands,readable,services);
            if(stop)break;
            continue;
        }
        const auto* command=static_cast<const uint8_t*>(ring::Peek(commands,0x28,1,services));
        if(!command)break;
        void* read=Read<void*>(command,0);
        const uint64_t position=Read<uint64_t>(read,8);
        const uint32_t file=Read<uint32_t>(Read<const uint8_t*>(worker,0x78),(position>>32)*4);
        uint8_t done=0;
        if(file)done=services.LooseRead(Read<void*>(state.data.b,0xd8),Read<void*>(command,8),file,
                                        uint32_t(position)+Read<uint64_t>(command,0x10),Read<uint32_t>(command,0x18));
        SetReadStatus(read,done?3:0x8000000a,state,services);
        ring::Release(commands,0x28,services);
    }
    services.ExitThread();
}
bool ResolveReads(void* worker,uint8_t bucket,uint8_t completed,FileSystemState& state,FileSystemServices& services) {
    void* reads=Field(worker,0x88+uint64_t(bucket)*0x68);
    const uint64_t done=Read<uint64_t>(worker,0x228+uint64_t(bucket)*8)&kVersionMask;
    uint32_t readable=uint32_t(ring::Readable(reads));
    if(!readable)return Read<uint64_t>(reads,0x10)!=0;
    auto* record=static_cast<uint8_t*>(ring::Peek(reads,0x10,1,services));
    if(!record)return false;
    // `version` is no later than `done` on the 60-bit wrapping counter.
    auto reached=[&](uint64_t version) {
        return version==done||(version<done&&done-version<kHalf)||(version>done&&version-done>kHalf);
    };
    bool ready=record[8]==0xbb&&reached(Read<uint64_t>(worker,0x248+uint64_t(bucket)*8)&kVersionMask);
    bool pending=completed;
    for(;;) {
        if(!pending&&!ready)return true;
        uint32_t index=0;
        if(record[8]==0xcc) {
            const uint64_t marker=Read<uint64_t>(record,0),version=marker&kVersionMask;
            if(version!=done) {
                if(version<done) {if(done-version>kHalf)return true;}
                else if(version-done<kHalf)return true;
            }
            Write(worker,0x248+uint64_t(bucket)*8,marker);
            index=1;
        }
        const uint32_t records=readable>>4;
        uint64_t next=0x1000000000000000ull;
        bool marked=false;
        for(;index<records;++index) {
            const uint8_t* entry=record+uint64_t(index)*0x10;
            if(entry[8]==0xbb)SetReadStatus(Read<void*>(entry,0),3,state,services);
            else if(entry[8]==0xcc) {next=Read<uint64_t>(record,uint64_t(index)*0x10);marked=true;break;}
        }
        ring::Release(reads,index<<4,services);
        pending=false;
        if(marked&&uint8_t(next>>60)!=1) {
            const uint64_t version=next&kVersionMask;
            pending=version==done||(version<done&&done-version<kHalf)||(version>done&&version-done>kHalf);
        }
        ready=false;
        readable=uint32_t(ring::Readable(reads));
        if(!readable)continue;
        record=static_cast<uint8_t*>(ring::Peek(reads,0x10,1,services));
        if(!record)return false;
        ready=record[8]==0xbb;
    }
}
void ResolveIoThread(void* worker,FileSystemState& state,FileSystemServices& services) {
    for(;;) {
        uint64_t version=0;uint8_t bucket;
        const uint32_t result=WaitReads(Field(worker,0x308),&version,&bucket,100,services);
        if(result==2||result==3)break;
        if(!result) {
            Write(worker,0x228+uint64_t(bucket)*8,version);
            if(!ResolveReads(worker,bucket,1,state,services))break;
        }
        bool stop=false;
        for(uint32_t b=0;b<4&&!stop;++b) {
            const uint64_t dispatched=Read<uint64_t>(worker,0x248+uint64_t(b)*8)&kVersionMask;
            const uint64_t done=Read<uint64_t>(worker,0x228+uint64_t(b)*8)&kVersionMask;
            uint8_t completed;
            if(dispatched==done)completed=0;
            else if((dispatched<done&&done-dispatched<kHalf)||(dispatched>done&&dispatched-done>kHalf))completed=1;
            else continue;
            if(!ResolveReads(worker,uint8_t(b),completed,state,services))stop=true;
        }
        if(stop)break;
    }
    services.ExitThread();
}
const char* FindIgnoringCase(const char* text,const char* part) {
    const uint64_t length=std::strlen(text),wanted=std::strlen(part);
    if(length<wanted)return nullptr;
    auto lower=[](char c) {
        if(int8_t(c)<0)Required("ASCII text for CRT tolower in 3082af0");
        return c>='A'&&c<='Z'?char(c+32):c;
    };
    for(uint64_t start=0;start<=length-wanted;++start) {
        uint64_t k=0;
        while(k<wanted&&lower(text[start+k])==lower(part[k]))++k;
        if(k==wanted)return text+start;
    }
    return nullptr;
}
bool OpenLanguageArchive(void* worker,uint32_t language,FileSystemState& state,FileSystemServices& services) {
    const int64_t count=int32_t(Read<uint32_t>(worker,0x60));
    for(int64_t index=0;index<count;++index) {
        const char* archive=reinterpret_cast<const char*>(Read<const uint8_t*>(worker,0x58)+index*0x42);
        if(archive[0x40]||uint8_t(archive[0x41])!=language)continue;
        if(!archive[0]||!FindIgnoringCase(archive,"screenreader"))return OpenArchive(worker,int32_t(index),state,services);
    }
    return false;
}
uint64_t CommandRingBytes(const FileSystemInputs& in) {
    const auto* metadata=static_cast<const uint8_t*>(in.assetManagerMetadata);
    const uint32_t count=Read<uint16_t>(metadata,0x18);
    const auto* hashes=Read<const uint8_t*>(metadata,0x58);
    const auto* kinds=Read<const uint8_t*>(metadata,0x68);
    const auto* flags=Read<const uint8_t*>(metadata,0x70);
    const auto* offsets=Read<const uint8_t*>(metadata,0x88);
    const auto* types=Read<const uint8_t*>(metadata,0x90);
    uint32_t capacity=0;
    for(uint32_t field=0;field<count;++field) {
        if(kinds[field]!=0xd||flags[field]!=0||Read<uint32_t>(types,field*4)!=0xc48959d2)continue;
        const uint32_t hash=Read<uint32_t>(hashes,field*4);
        uint32_t index=0;
        while(index<count&&Read<uint32_t>(hashes,index*4)!=hash)++index;
        if(index==count)Required("the AssetTypeSettings field 2a41970 finds by name hash");
        capacity+=Read<uint32_t>(in.assetManager.b,Read<uint32_t>(offsets,index*4));
    }
    return (uint64_t(int64_t(int32_t(capacity)))<<5)+8;
}
void ArchiveBasePath(void* worker,const FileSystemHeaps& heaps,const FileSystemInputs& in,FileSystemServices& services) {
    char* base=reinterpret_cast<char*>(Field(worker,0x348));
    if(std::strlen(base))return;
    char path[0x200];
    TocPath(path,heaps,in,services);
    ParentPath(path,base,0x200);
}
bool ArchiveDebugPaths(void* worker,char* dag,uint64_t dagCapacity,char* names,uint64_t namesCapacity,
                       const FileSystemHeaps& heaps,const FileSystemInputs& in,FileSystemServices& services) {
    ArchiveBasePath(worker,heaps,in,services);
    Format(dag,dagCapacity,"%s\\dag",reinterpret_cast<const char*>(Field(worker,0x348)));
    Format(names,namesCapacity,"%sstr",dag);
    NormalizePath(dag);NormalizePath(names);
    return true;
}
void* CreateArchiveFileSystem(settings::LinearHeap& heap,FileSystemHeaps& heaps,const FileSystemInputs& in,
                              FileSystemServices& services) {
    char path[0x200];
    TocPath(path,heaps,in,services);
    void* toc=ReadArchiveToc(path,heap,services);
    void* worker=services.AllocateHeap(heap,kArchiveFileSystemBytes,0,"ArchiveFileSystem");
    if(!worker)Required("the 0x560-byte ArchiveFileSystem allocation 2a42ae0 writes without a check");
    Write<uint64_t>(worker,0,in.imageBase+0x5d34f20);
    Write(worker,0x10,toc);
    std::memset(Field(worker,0x18),0,0x58);
    for(uint64_t offset:{0x70,0x78,0x80})Write<uint64_t>(worker,offset,0);
    // 30830c0 clears five words, 30830b0 one: four dispatched-read rings and the command ring's sync fields.
    for(uint64_t base:{0xb0,0x118,0x180,0x1e8}) {
        std::memset(Field(worker,base),0,0x28);
        Write<uint64_t>(worker,base+0x30,0);Write<uint64_t>(worker,base+0x38,0);
    }
    std::memset(Field(worker,0x228),0,0x40);
    std::memset(Field(worker,0x270),0,0x28);
    std::memset(Field(worker,0x2c8),0,0x28);
    Write<uint64_t>(worker,0x2f8,0);Write<uint64_t>(worker,0x300,0);
    std::memset(Field(worker,0x348),0,0x200);
    return worker;
}
bool InitializeArchiveFileSystem(void* worker,FileSystemState& state,settings::LinearHeap& heap,const FileSystemInputs& in,
                                 FileSystemServices& services) {
    FileSystemData& data=state.data;const FileSystemHeaps& heaps=state.heaps;
    Write(state.streaming.b,0,in.dxIdentity);
    Write<void*>(worker,0x268,data.b);
    if(!Read<const void*>(worker,0x10))Required("a readable archive TOC; 2a40b50 dereferences a missing one");
    if(!ParseArchiveToc(Field(worker,0x18),Read<const void*>(worker,0x10)))return false;
    ArchiveBasePath(worker,heaps,in,services);
    const uint32_t archives=Read<uint32_t>(worker,0x60);
    const uint64_t count=archives;
    Write(worker,0x70,services.AllocateHeap(heap,count*8,8,"m_FileSizes"));
    Write(worker,0x78,services.AllocateHeap(heap,count*4,4,"m_FileHandlesSync"));
    Write(worker,0x80,services.AllocateHeap(heap,count*8,8,"m_FileBasePath"));
    for(int64_t i=0;i<int64_t(int32_t(archives));++i) {
        Write<uint64_t>(Read<void*>(worker,0x70),i*8,0);
        Write<uint32_t>(Read<void*>(worker,0x78),i*4,0);
        Write<uint64_t>(Read<void*>(worker,0x80),i*8,0);
    }
    InitializeStreaming(state.streaming,state.labels,archives,in.imageBase,services);
    const bool directStorage=in.engine.b[0x79]!=0;
    if(!directStorage)Write(data.b,0xd8,services.CreateQueue(Read<void*>(state.streaming.b,0x78),{0x80,0x2000000,"Loose reads"}));
    services.InitializeSection(Field(worker,0x270),0x50);
    const uint64_t commandBytes=uint64_t(int64_t(Read<int32_t>(in.assetManager.b,0x13c)))*0x30;
    void* commands=services.AllocateHeap(heap,commandBytes,0x40,"File System File Command Buffer");
    if(!commands)return false;
    ring::Initialize(Field(worker,0x2a0),commands,uint32_t(commandBytes),services);
    if(directStorage) {
        const uint64_t readBytes=uint64_t(int64_t(Read<int32_t>(in.assetManager.b,0x140)))<<4;
        for(uint32_t bucket=0;bucket<4;++bucket) {
            void* reads=services.AllocateHeap(heap,readBytes,0x40,"File System Dispatched Reads Buffer");
            if(!reads)return false;
            ring::Initialize(Field(worker,0x88+uint64_t(bucket)*0x68),reads,uint32_t(readBytes),services);
            Write<uint64_t>(worker,0x228+bucket*8,0x1000000000000000ull);
            Write<uint64_t>(worker,0x248+bucket*8,0x1000000000000000ull);
        }
    }
    Write<uint64_t>(worker,0x548,services.CreateThread(0x2a429e0,worker,0x20000,"Archive Asset IO"));
    Write<uint64_t>(worker,0x550,services.CreateThread(0x2a43ef0,worker,0x20000,"Archive Loose IO"));
    if(directStorage) {
        for(uint64_t event=0;event<4;++event)Write(worker,0x308+event*8,services.CreateEvent());
        Write<uint64_t>(worker,0x558,services.CreateThread(0x2a44730,worker,0x10000,"Archive Resolve IO"));
    }
    const int64_t total=int32_t(Read<uint32_t>(worker,0x60));
    for(int64_t index=0;index<total;++index) {
        const auto* archive=Read<const uint8_t*>(worker,0x58)+index*0x42;
        if(!archive[0x40]&&!archive[0x41])OpenArchive(worker,int32_t(index),state,services);
    }
    return true;
}
bool InitializeFileSystem(FileSystemState& state,const FileSystemInputs& in,FileSystemServices& services) {
    FileSystemData& data=state.data;FileSystemHeaps& heaps=state.heaps;
    Write(data.b,0xc8,in.dxIdentity);
    const uint64_t ringBytes=CommandRingBytes(in);
    if(in.assetManager.b[0x131])services.RingSize(uint32_t(ringBytes));
    auto& heap=*reinterpret_cast<settings::LinearHeap*>(Field(heaps.b,0x60));
    services.InitializeHeap(heap,services.Budget("FileSystem"),0x100000,0x100000,0,"FileSystem",1);
    Write<uint64_t>(heaps.b,0xa0,in.imageBase+0x2a41020);
    if(!services.InitializeSection(Field(data.b,0x68),0x50))return false;
    services.InitializeCondition(Field(data.b,0x98));
    uint8_t bucket=heaps.b[0];
    if(bucket)Required("worker bucket 0 (9f0d860); other buckets reuse a worker this startup never creates");
    if(!bucket) {
        Write(data.b,0xb8,CreateArchiveFileSystem(heap,heaps,in,services));
        bucket=heaps.b[0];
    }
    void* worker=Read<void*>(data.b,0xb8);
    if(!worker)return false;
    if(!bucket) {
        char dag[0x200]{},names[0x200]{};
        ArchiveDebugPaths(worker,dag,0x200,names,0x200,heaps,in,services);
        if(services.FileExists(names)) {
            const int64_t file=services.OpenFile(names);
            const int64_t bytes=services.FileSize(file);
            services.CloseFile(file);
            void* memory=services.AllocateMain(uint64_t(bytes),"Enough for debug asset path strings");
            InitializeLinearHeapMemory(*reinterpret_cast<settings::LinearHeap*>(Field(heaps.b,0xb0)),memory,
                                       uint64_t(bytes),0,"FileSystemDebug",nullptr,0);
            Write<uint64_t>(heaps.b,0xf0,in.imageBase+0x2a41030);
        }
    }
    void* commands=services.AllocateHeap(heap,ringBytes,0x40,"File System Asset Command Buffer");
    if(!commands)return false;
    bool initialized=false;
    if(Read<void*>(data.b,0xb8)) {
        ring::Initialize(data.b,commands,uint32_t(ringBytes),services);
        void* current=Read<void*>(data.b,0xb8);
        if(Read<uint64_t>(current,0)!=in.imageBase+0x5d34f20)Required("the ArchiveFileSystem vtable 5d34f20 for vf0");
        initialized=InitializeArchiveFileSystem(current,state,heap,in,services);
    }
    if(!initialized)return false;
    data.b[0xc0]=1;
    return true;
}
}  // namespace msm2::fs
