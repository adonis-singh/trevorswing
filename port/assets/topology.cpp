// 31f35e0 CPU detection and 2a6ded0 thread topology.
#include "msm2/jobs.h"
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace msm2::jobs {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,uint64_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::logic_error("MSM2 job topology: "+what);}
// Category 5d39da0 "NxProcessorInfo" formats.
constexpr uint32_t kCustom=0x5d39d80,kChose=0x5d39db0,kInvalid=0x5d39de0,kNotCovered=0x5d39e30,kHybridRegular=0x5d39e60,
                   kMultiRegular=0x5d39ea8,kDefault=0x5d39ee0,kDone=0x5d39f00,kFailed=0x8397f10;
// OR into one of the cpu image's group-indexed qword arrays (the native index is unchecked).
void OrMask(CpuInfo& cpu,uint32_t base,uint64_t index,uint64_t mask) {
    const uint64_t at=base+index*8;
    if(at+8>sizeof cpu.b)Stop("31f35e0 writes group/L3 index "+std::to_string(index)+" past the image (c1c4b60+"+std::to_string(at)+")");
    Write(cpu.b,at,Read<uint64_t>(cpu.b,at)|mask);
}
void Fallback(CpuInfo& cpu,TopologyServices& services) {  // 31f3570 / 31f380b
    services.Log(kFailed,0);
    Write(cpu.b,8,services.HardwareConcurrency());
    Write(cpu.b,0xc,services.HardwareConcurrency());
    Write<uint64_t>(cpu.b,0x10,0);
    Write<uint16_t>(cpu.b,0x18,0);
    Write<uint32_t>(cpu.b,0x1c,0);
    Write<uint8_t>(cpu.b,0x2a,0);
}
bool Query(uint32_t relation,std::vector<uint8_t>& records,TopologyServices& services) {
    uint32_t length=0;
    services.ProcessorInformation(relation,nullptr,length);
    records.assign(length,0);
    return services.ProcessorInformation(relation,records.data(),length);
}
}  // namespace

void DetectCpu(CpuInfo& cpu,TopologyServices& services) {
    if(cpu.b[0x2a])return;
    uint32_t r[4];
    services.Cpuid(0,0,r);
    Write(cpu.b,0x2e,r[1]);Write(cpu.b,0x32,r[3]);Write(cpu.b,0x36,r[2]);
    std::memset(cpu.b+0xb0,0,0x100);
    uint32_t bits=0x20;
    std::vector<uint8_t> records;
    if(!Query(4,records,services)) {Fallback(cpu,services);return;}
    for(size_t at=0;at<records.size();at+=Read<uint32_t>(records.data(),at+4)) {
        const uint8_t* record=records.data()+at;
        const uint16_t groups=Read<uint16_t>(record,0xa);
        Write<uint32_t>(cpu.b,4,groups);
        // The original copies record+8..+0x50 to its stack and walks GroupInfo[] there: only GroupInfo[0] is inside it.
        if(groups>1)Stop("31f35e0 reads processor group 1+ from its 0x48-byte stack copy of the group record (more than one group)");
        for(uint16_t g=0;g<groups;++g) {
            OrMask(cpu,0x170,g,Read<uint64_t>(record,0x20+g*0x30+0x28));
            if(record[0x20+g*0x30+1]>0x20)bits=0x40;
        }
    }
    records.clear();
    if(!Query(0,records,services)) {Fallback(cpu,services);return;}
    for(size_t at=0;at<records.size();at+=Read<uint32_t>(records.data(),at+4)) {
        const uint8_t* record=records.data()+at;
        Write(cpu.b,0xc,Read<uint32_t>(cpu.b,0xc)+1);
        if(record[8]==1)cpu.b[0x19]=1;
        const uint8_t efficiency=record[9];
        if(efficiency) {Write(cpu.b,0x10,Read<uint32_t>(cpu.b,0x10)+1);cpu.b[0x18]=1;}
        else Write(cpu.b,0x14,Read<uint32_t>(cpu.b,0x14)+1);
        const uint64_t mask=Read<uint64_t>(record,0x20);
        const uint16_t group=Read<uint16_t>(record,0x28);
        bool first=false;
        uint64_t bit=1;
        for(uint32_t i=0;i<bits;++i,bit=std::rotl(bit,1)) {
            if(!(mask&bit))continue;
            OrMask(cpu,efficiency?0xf0:0x130,group,mask);
            Write(cpu.b,8,Read<uint32_t>(cpu.b,8)+1);
            if(!first&&cpu.b[0x19]) {OrMask(cpu,0xb0,group,bit);first=true;}
        }
    }
    records.clear();
    if(!Query(2,records,services)) {Fallback(cpu,services);return;}
    for(size_t at=0;at<records.size();at+=Read<uint32_t>(records.data(),at+4)) {
        const uint8_t* record=records.data()+at;
        if(record[8]!=3)continue;
        const uint32_t index=Read<uint32_t>(cpu.b,0x1c);
        const uint64_t slot=0x70+uint64_t(index)*8;
        if(slot+8>sizeof cpu.b)Stop("31f35e0 L3 index "+std::to_string(index)+" past the image");
        Write(cpu.b,slot,Read<uint64_t>(record,0x28));
        Write(cpu.b,0x1c,index+1);
    }
    services.Cpuid(0x80000000u,0,r);
    if(r[0]>=0x80000005u) {
        for(uint32_t i=0;i<3;++i) {
            services.Cpuid(0x80000002u+i,0,r);
            Write(cpu.b,0x3b+i*16,r[0]);Write(cpu.b,0x3f+i*16,r[1]);Write(cpu.b,0x43+i*16,r[2]);Write(cpu.b,0x47+i*16,r[3]);
        }
        cpu.b[0x6b]=0;
    }
    services.Cpuid(1,0,r);
    const int32_t a=int32_t(r[0]);
    const int32_t family=(a>>8)&0xf;
    if(family==0xf) {
        Write<int32_t>(cpu.b,0x20,uint8_t(a>>20)+family);
        Write<int32_t>(cpu.b,0x24,(((a>>16)&0xf)<<4)+((a>>4)&0xf));
    } else {
        Write<int32_t>(cpu.b,0x20,family);
        if(family==6)Write<int32_t>(cpu.b,0x24,(((a>>16)&0xf)<<4)+((a>>4)&0xf));
        else Write<int32_t>(cpu.b,0x24,(a>>4)&0xf);
    }
    services.Cpuid(1,0,r);
    const uint8_t avx=(r[2]>>28)&1;
    services.Cpuid(1,0,r);
    const uint8_t f16c=(r[2]>>29)&1;
    cpu.b[0x2b]=avx;cpu.b[0x2c]=f16c;
    services.Cpuid(7,0,r);
    const uint8_t avx2=(r[1]>>5)&1;
    cpu.b[0x2d]=avx2;
    if(!avx)services.MissingCpuFeature(0x8397ca8,true);
    if(!avx2)services.MissingCpuFeature(0x8397cd8,true);
    if(!cpu.b[0x2c])services.MissingCpuFeature(0x8397d08,false);
    cpu.b[0x2a]=1;
}

bool InitializeTopology(TopologyState& s,TopologyServices& services) {
    uint8_t* const g=s.scheduler.b;
    services.HardwareConcurrency();  // 2a6def6: result unused
    DetectCpu(s.cpu,services);
    services.Log(kCustom,Read<int32_t>(g,0x2c));
    uint64_t reserved=3;   // r14
    uint32_t minimum=4;    // r13
    constexpr uint32_t kMaximum=16;
    const uint8_t* const c=s.cpu.b;
    auto Override=[&](uint32_t n) {
        Write(g,0,n);
        const uint64_t ov=s.workerOverride;
        if(ov) {const uint64_t limited=ov<kMaximum?ov:kMaximum;n=uint32_t(limited>2?limited:2);Write(g,0,n);}
        return n;
    };
    auto Default=[&](bool fromMode0) {
        if(!fromMode0) {
            services.Log(kDefault,0);
            const uint32_t hc=services.HardwareConcurrency();
            if(hc>minimum)minimum=hc;
        }
        const uint32_t n=minimum-2<kMaximum?minimum-2:kMaximum;
        return Override(n);
    };
    uint64_t rsi=0,rbp=0,r15=0;
    uint32_t n=0;
    bool affinity=false;
    if(c[0x2a]!=1)n=Default(false);
    else {
        int32_t mode=Read<int32_t>(g,0x2c);
        if(mode==1) {
            Write<int32_t>(g,0x2c,2);
            if(Read<uint32_t>(c,8)<8)Write<int32_t>(g,0x2c,0);
            else if(c[0x18]) {if(Read<uint32_t>(c,0x1c)==1)Write<int32_t>(g,0x2c,3);}
            else if(Read<uint32_t>(c,0x1c)>1)Write<int32_t>(g,0x2c,4);
            services.Log(kChose,Read<int32_t>(g,0x2c));
            mode=Read<int32_t>(g,0x2c);
        }
        if(mode==0) {
            const uint32_t logical=Read<uint32_t>(c,8);
            if(logical>minimum)minimum=logical;
            n=Default(true);
        } else if(mode==2) {
            if(c[0x19])reserved=0xf;
            const uint32_t limit=Read<uint32_t>(c,8)-2u;
            n=Override(limit<kMaximum?limit:kMaximum);
            uint64_t bit=1;
            for(uint64_t k=uint64_t(n)+2;k;--k) {rsi|=bit;bit=std::rotl(bit,1);}
            rbp=(rsi<<(std::popcount(reserved)&63))&Read<uint64_t>(c,0x70);
            r15=rbp;
            affinity=true;
        } else if(mode==3) {
            if(!c[0x18]) {services.Log(kHybridRegular,0);n=Default(false);}
            else {
                bool invalid=false;
                uint32_t cores=Read<uint32_t>(c,0x10);
                if(c[0x19]) {reserved=0xf;cores=cores*2-2;}
                const uint32_t limit=cores-2u;
                n=Override(limit<kMaximum?limit:kMaximum);
                r15=Read<uint64_t>(c,0x130);
                rsi=~r15&Read<uint64_t>(c,0x170);
                rbp=~reserved&rsi;
                if(!(reserved&rsi)) {services.Log(kInvalid,0);invalid=true;}
                if(Read<uint32_t>(c,0x1c)>1) {services.Log(kNotCovered,0);n=Default(false);}
                else if(invalid)n=Default(false);
                else affinity=true;
            }
        } else if(mode==4) {
            const uint32_t l3=Read<uint32_t>(c,0x1c);
            if(l3<=1) {services.Log(kMultiRegular,0);n=Default(false);}
            else {
                if(c[0x19])reserved=0xf;
                const uint64_t first=Read<uint64_t>(c,0x70),second=Read<uint64_t>(c,0x78);
                const uint32_t count=uint32_t(std::popcount(first))-4u+uint32_t(std::popcount(second));
                n=Override(count<kMaximum?count:kMaximum);
                rsi=first|second;
                rbp=~reserved&rsi;
                r15=(rbp<<((std::popcount(rbp)>>1)&63))&second;
                if(l3>2)r15=Read<uint64_t>(c,0x80);
                if(reserved&first)affinity=true;
                else {services.Log(kInvalid,0);n=Default(false);}
            }
        } else n=Default(false);
    }
    if(affinity) {
        uint8_t* a=s.affinity.b;
        Write(a,0,uint32_t(reserved));Write(a,4,uint32_t(reserved));
        Write(a,8,uint32_t(rsi));Write(a,0xc,uint32_t(rbp));Write(a,0x10,uint32_t(r15));
        for(uint32_t o=0x1c;o<=0x34;o+=4)Write(a,o,uint32_t(r15));
        services.Log(kDone,0);
        n=Read<uint32_t>(g,0);
    }
    Write(g,4,n*2);
    Write(g,8,n+2);
    Write(g,0x10,n+1);
    Write(g,0xc,n);
    const uint32_t gated=1u<<(n&31),main=1u<<((n+1)&31);
    Write(g,0x24,gated);
    Write(g,0x28,main);
    uint32_t workers=0;
    Write(g,0x14,workers);
    for(uint32_t i=0;i<n;++i) {workers|=1u<<(i&31);Write(g,0x14,workers);}
    Write(g,0x18,workers|main);
    Write(g,0x20,workers|main|gated);
    Write(g,0x1c,workers|gated);
    return true;
}
}  // namespace msm2::jobs
