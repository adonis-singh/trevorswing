#include "msm2_host_cpu.h"
#include <cstdio>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace tse {
namespace {
template<class T> T Read(const uint8_t* p,size_t offset) {T v;std::memcpy(&v,p+offset,sizeof v);return v;}
template<class T> void Write(uint8_t* p,size_t offset,T v) {std::memcpy(p+offset,&v,sizeof v);}
[[noreturn]] void Required(const std::string& what) {throw std::runtime_error("MSM2 host processor information requires "+what);}
constexpr uint32_t kCore=0,kNuma=1,kCache=2,kPackage=3,kGroup=4;
constexpr uint32_t kProcessorSize=8+0x28,kCacheSize=8+0x30,kNumaSize=8+0x28,kGroupSize=8+0x48;
// sysfs_parse_bitmap: comma-separated 32-bit hex words, most significant first.
bool ParseBitmap(const char* name,uint64_t& mask) {
    FILE* f=std::fopen(name,"r");
    if(!f)return false;
    while(!std::feof(f)) {
        unsigned int r;char op;
        if(!std::fscanf(f,"%x%c ",&r,&op))break;
        mask=(mask<<32)+r;
    }
    std::fclose(f);
    return true;
}
struct Builder {
    std::vector<uint8_t> ex;
    std::vector<uint32_t> performance;  // performance_cores: bit per CPU, empty without /sys/devices/cpu_core/cpus
    uint8_t* Add(uint32_t relation,uint32_t size) {
        const size_t at=ex.size();
        ex.resize(at+size,0);
        Write(ex.data(),at,relation);Write(ex.data(),at+4,size);
        return ex.data()+at;
    }
    // logical_proc_info_ex_add_by_id (ids are found by Reserved[1], a byte).
    void AddById(uint32_t relation,uint32_t id,uint64_t mask) {
        for(size_t at=0;at<ex.size();at+=Read<uint32_t>(ex.data(),at+4)) {
            uint8_t* r=ex.data()+at;
            if(Read<uint32_t>(r,0)!=relation||r[8+3]!=uint8_t(id))continue;
            if(relation==kPackage) {Write(r,0x20,Read<uint64_t>(r,0x20)|mask);return;}
            if(relation==kCore)return;
        }
        uint8_t* r=Add(relation,kProcessorSize);
        r[8]=relation==kCore&&__builtin_popcountll(mask)>1?1:0;  // LTP_PC_SMT
        r[9]=relation==kCore&&id/32<performance.size()?uint8_t((performance[id/32]>>(id%32))&1):0;
        Write<uint16_t>(r,0x1e,1);
        Write(r,0x20,mask);
        Write<uint16_t>(r,0x28,0);
        r[8+2]=0;r[8+3]=uint8_t(id);
    }
    void AddCache(uint64_t mask,uint8_t level,uint8_t associativity,uint16_t line,uint32_t size,uint32_t type) {
        for(size_t at=0;at<ex.size();at+=Read<uint32_t>(ex.data(),at+4)) {
            const uint8_t* r=ex.data()+at;
            if(Read<uint32_t>(r,0)==kCache&&Read<uint64_t>(r,0x28)==mask&&r[8]==level&&Read<uint32_t>(r,0x10)==type)return;
        }
        uint8_t* r=Add(kCache,kCacheSize);
        r[8]=level;r[9]=associativity;Write(r,0xa,line);Write(r,0xc,size);Write(r,0x10,type);
        Write(r,0x28,mask);Write<uint16_t>(r,0x30,0);
    }
    void AddNuma(uint64_t mask,uint32_t node) {
        uint8_t* r=Add(kNuma,kNumaSize);
        Write(r,8,node);Write(r,0x20,mask);Write<uint16_t>(r,0x28,0);
    }
    void AddGroup(uint32_t cpus,uint64_t mask) {
        uint8_t* r=Add(kGroup,kGroupSize);
        Write<uint16_t>(r,8,1);Write<uint16_t>(r,0xa,1);
        r[0x20]=uint8_t(cpus);r[0x21]=uint8_t(cpus);Write(r,0x48,mask);
    }
};
void FillPerformanceCores(std::vector<uint32_t>& cores) {  // fill_performance_core_info
    FILE* f=std::fopen("/sys/devices/cpu_core/cpus","r");
    if(!f)return;
    cores.assign(16,0);
    char op=',';
    while(!std::feof(f)&&op==',') {
        unsigned int begin,end;
        if(!std::fscanf(f,"%u %c ",&begin,&op))break;
        if(op=='-')std::fscanf(f,"%u %c ",&end,&op);
        else end=begin;
        for(unsigned int i=begin;i<=end;++i) {
            if(i/32>=cores.size())cores.resize(cores.size()*2,0);
            cores[i/32]|=1u<<(i%32);
        }
    }
    std::fclose(f);
}
std::vector<uint8_t> Build() {  // create_logical_proc_info, Linux
    Builder b;
    FillPerformanceCores(b.performance);
    FILE* list=std::fopen("/sys/devices/system/cpu/online","r");
    if(!list)Required("/sys/devices/system/cpu/online (ntdll returns STATUS_NOT_IMPLEMENTED without it)");
    uint64_t all=0;
    char name[4096];
    while(!std::feof(list)) {
        unsigned int begin,end;char op;
        if(!std::fscanf(list,"%u%c ",&begin,&op))break;
        if(op=='-')std::fscanf(list,"%u%c ",&end,&op);
        else end=begin;
        for(unsigned int i=begin;i<=end;++i) {
            if(i>64)break;
            unsigned int r=0;
            std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/topology/%s",i,"physical_package_id");
            if(FILE* f=std::fopen(name,"r")) {std::fscanf(f,"%u",&r);std::fclose(f);}
            else r=0;
            b.AddById(kPackage,r,uint64_t(1)<<i);
            uint64_t threads=0;
            std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/topology/%s",i,"thread_siblings");
            if(!ParseBitmap(name,threads))threads=uint64_t(1)<<i;
            all|=threads;
            int core=0;
            std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/topology/%s",i,"thread_siblings_list");
            if(FILE* f=std::fopen(name,"r")) {char c;std::fscanf(f,"%d%c",&core,&c);std::fclose(f);}
            else core=int(i);
            b.AddById(kCore,uint32_t(core),threads);
            for(unsigned int j=0;j<4;++j) {
                uint8_t level=0,associativity=8;uint16_t line=64;uint32_t size=64*1024,type=0;  // CacheUnified
                uint64_t mask=0;
                std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/cache/index%u/%s",i,j,"shared_cpu_map");
                if(!ParseBitmap(name,mask))continue;
                std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/cache/index%u/%s",i,j,"level");
                FILE* f=std::fopen(name,"r");
                if(!f)continue;
                std::fscanf(f,"%u",&r);std::fclose(f);
                level=uint8_t(r);
                std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/cache/index%u/%s",i,j,"ways_of_associativity");
                if((f=std::fopen(name,"r"))) {std::fscanf(f,"%u",&r);std::fclose(f);associativity=uint8_t(r);}
                std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/cache/index%u/%s",i,j,"coherency_line_size");
                if((f=std::fopen(name,"r"))) {std::fscanf(f,"%u",&r);std::fclose(f);line=uint16_t(r);}
                std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/cache/index%u/%s",i,j,"size");
                if((f=std::fopen(name,"r"))) {char op2=0;std::fscanf(f,"%u%c",&r,&op2);std::fclose(f);size=op2=='K'?r*1024:r;}
                std::snprintf(name,sizeof name,"/sys/devices/system/cpu/cpu%u/cache/index%u/%s",i,j,"type");
                if((f=std::fopen(name,"r"))) {
                    char text[4096]{};std::fscanf(f,"%4095s",text);std::fclose(f);
                    if(!std::memcmp(text,"Data",5))type=2;  // CacheData
                    else if(!std::memcmp(text,"Instruction",11))type=1;  // CacheInstruction
                    else type=0;
                }
                b.AddCache(mask,level,associativity,line,size,type);
            }
        }
    }
    std::fclose(list);
    const uint32_t cpus=uint32_t(__builtin_popcountll(all));
    if(FILE* nodes=std::fopen("/sys/devices/system/node/online","r")) {
        while(!std::feof(nodes)) {
            unsigned int begin,end;char op;
            if(!std::fscanf(nodes,"%u%c ",&begin,&op))break;
            if(op=='-')std::fscanf(nodes,"%u%c ",&end,&op);
            else end=begin;
            for(unsigned int i=begin;i<=end;++i) {
                uint64_t mask=0;
                std::snprintf(name,sizeof name,"/sys/devices/system/node/node%u/cpumap",i);
                if(!ParseBitmap(name,mask))continue;
                b.AddNuma(mask,i);
            }
        }
        std::fclose(nodes);
    } else b.AddNuma(all,0);
    b.AddGroup(cpus,all);
    return b.ex;
}
}  // namespace

const std::vector<uint8_t>& HostProcessorRecords() {
    static const std::vector<uint8_t> records=Build();
    return records;
}
bool HostProcessorInformation(uint32_t relation,void* buffer,uint32_t& length) {
    const std::vector<uint8_t>& all=HostProcessorRecords();
    uint32_t used=0;
    for(size_t at=0;at<all.size();at+=Read<uint32_t>(all.data(),at+4)) {
        const uint32_t size=Read<uint32_t>(all.data(),at+4);
        if(relation!=0xffff&&Read<uint32_t>(all.data(),at)!=relation)continue;
        if(used+size<=length)std::memcpy(static_cast<uint8_t*>(buffer)+used,all.data()+at,size);
        used+=size;
    }
    // NtQuerySystemInformationEx: success when the size covers every record (STATUS_INFO_LENGTH_MISMATCH
    // otherwise, which kernelbase reports as FALSE); the required length is returned either way.
    const bool fits=length>=used;
    length=used;
    return fits;
}
uint32_t HostProcessorCount() {
    static const uint32_t count=[] {const long n=sysconf(_SC_NPROCESSORS_ONLN);return uint32_t(n<1?1:n);}();
    return count;
}
}  // namespace tse
