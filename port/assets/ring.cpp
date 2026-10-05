#include "msm2/ring.h"
#include <cstring>

namespace msm2::ring {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,uint64_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint8_t* At(void* p,uint64_t offset) {return static_cast<uint8_t*>(p)+offset;}
void Largest(void* ring,uint32_t bytes) {
    const uint32_t largest=Read<uint32_t>(ring,0x1c);
    Write(ring,0x1c,largest>bytes?largest:bytes);
}
// The readable extent from `read` (wrapped to 0 past the wrap end), limited by the used count.
uint32_t Available(const void* ring,uint32_t& read) {
    const uint32_t used=Read<uint32_t>(ring,0xc);
    read=Read<uint32_t>(ring,8);
    const uint64_t header=Read<uint64_t>(ring,0);
    const uint32_t write=uint32_t(header),wrapEnd=uint32_t(header>>32);
    if(read>write&&read>=wrapEnd)read=0;
    const uint32_t extent=write<read?wrapEnd-read:write-read;
    return extent<used?extent:used;
}
}  // namespace
void Initialize(void* ring,void* memory,uint32_t bytes,Services& services) {
    Write(ring,0x18,bytes);
    Write<uint32_t>(ring,8,0);Write<uint32_t>(ring,0xc,0);
    Write(ring,0,uint64_t(bytes)<<32);
    Write<uint64_t>(ring,0x1c,0);
    Write(ring,0x10,memory);
    services.InitializeSection(At(ring,0x28),0x50);
    services.InitializeCondition(At(ring,0x58));
    services.InitializeCondition(At(ring,0x60));
}
void* Reserve(void* ring,uint32_t bytes,int64_t* waited,uint8_t wait,Services& services) {
    void* section=At(ring,0x28);
    services.Lock(section);
    Largest(ring,bytes);
    const uint32_t size=Read<uint32_t>(ring,0x18);
    void* result=nullptr;
    if(bytes<=size>>1) {
        auto* base=Read<uint8_t*>(ring,0x10);
        for(;;) {
            const uint64_t header=Read<uint64_t>(ring,0);
            const uint32_t read=Read<uint32_t>(ring,8);
            uint32_t write=uint32_t(header),wrapEnd=uint32_t(header>>32);
            uint64_t end=uint32_t(write+bytes);
            bool fits=false;
            if(write>=read) {
                if(end<=size)fits=true;
                else {wrapEnd=write;write=0;end=bytes;}
            }
            if(!fits&&end<read)fits=true;
            if(fits) {
                Write(ring,0,(uint64_t(wrapEnd)<<32)|write);
                result=base+write;
                break;
            }
            if(!wait) {
                if(waited)*waited=-1;
                break;
            }
            if(waited) {
                const int64_t before=services.Counter();
                services.Sleep(At(ring,0x58),section);
                const int64_t after=services.Counter();
                *waited+=after-before;
            } else services.Sleep(At(ring,0x58),section);
            if(!Read<uint32_t>(ring,0x18))break;
        }
    }
    services.Unlock(section);
    return result;
}
void Commit(void* ring,uint32_t bytes,Services& services) {
    services.Lock(At(ring,0x28));
    const uint64_t header=Read<uint64_t>(ring,0);
    const uint32_t write=uint32_t(header)+bytes,wrapEnd=uint32_t(header>>32);
    Write(ring,0,(uint64_t(wrapEnd>write?wrapEnd:write)<<32)|write);
    Write(ring,0xc,Read<uint32_t>(ring,0xc)+bytes);
    const uint32_t used=Read<uint32_t>(ring,0xc),peak=Read<uint32_t>(ring,0x20);
    Write(ring,0x20,used>peak?used:peak);
    services.Unlock(At(ring,0x28));
    services.Wake(At(ring,0x60));
}
uint8_t Read(void* ring,void* destination,uint32_t bytes,Services& services) {
    void* section=At(ring,0x28);
    services.Lock(section);
    Largest(ring,bytes);
    if(bytes<=Read<uint32_t>(ring,0x18)>>1) {
        auto* base=Read<uint8_t*>(ring,0x10);
        for(;;) {
            uint32_t read;
            const uint32_t available=Available(ring,read);
            if(uint64_t(int64_t(int32_t(available)))>=bytes) {
                Write(ring,8,read);
                if(!(base+read))break;
                std::memcpy(destination,base+read,bytes);
                Write(ring,0xc,Read<uint32_t>(ring,0xc)-bytes);
                Write(ring,8,Read<uint32_t>(ring,8)+bytes);
                services.Unlock(section);
                services.Wake(At(ring,0x58));
                return 1;
            }
            services.Sleep(At(ring,0x60),section);
            if(!Read<uint32_t>(ring,0x18))break;
        }
    }
    services.Unlock(section);
    return 0;
}
void* Peek(void* ring,uint32_t bytes,uint8_t wait,Services& services) {
    void* section=At(ring,0x28);
    services.Lock(section);
    Largest(ring,bytes);
    void* result=nullptr;
    if(bytes<=Read<uint32_t>(ring,0x18)>>1) {
        auto* base=Read<uint8_t*>(ring,0x10);
        for(;;) {
            uint32_t read;
            const uint32_t available=Available(ring,read);
            if(uint64_t(int64_t(int32_t(available)))<bytes) {
                if(!wait)break;
                services.Sleep(At(ring,0x60),section);
                if(!Read<uint32_t>(ring,0x18))break;
                continue;
            }
            Write(ring,8,read);
            result=base+read;
            break;
        }
    }
    services.Unlock(section);
    return result;
}
void Release(void* ring,uint32_t bytes,Services& services) {
    services.Lock(At(ring,0x28));
    const uint32_t used=Read<uint32_t>(ring,0xc);
    Write(ring,0xc,used<bytes?0u:used-bytes);
    Write(ring,8,Read<uint32_t>(ring,8)+bytes);
    services.Unlock(At(ring,0x28));
    services.Wake(At(ring,0x58));
}
void* Allocate(void* ring,uint32_t bytes,uint8_t wait,Services& services) {
    void* section=At(ring,0x28);
    services.Lock(section);
    Largest(ring,bytes);
    const uint32_t size=Read<uint32_t>(ring,0x18);
    uint8_t* result=nullptr;
    if(bytes<=size>>1) {
        auto* base=Read<uint8_t*>(ring,0x10);
        for(;;) {
            const uint64_t header=Read<uint64_t>(ring,0);
            const uint32_t read=Read<uint32_t>(ring,8);
            uint32_t write=uint32_t(header),wrapEnd=uint32_t(header>>32);
            uint64_t end=uint32_t(write+bytes);
            bool fits=false;
            if(write>=read) {
                if(end<=size)fits=true;
                else {wrapEnd=write;write=0;end=bytes;}
            }
            if(!fits&&end<read)fits=true;
            if(fits) {
                Write(ring,0,(uint64_t(wrapEnd)<<32)|write);
                result=base+write;
                if(result) {
                    const uint32_t next=write+bytes;
                    Write(ring,0,(uint64_t(wrapEnd>next?wrapEnd:next)<<32)|next);
                }
                break;
            }
            if(!wait)break;
            services.Sleep(At(ring,0x58),section);
            if(!Read<uint32_t>(ring,0x18))break;
        }
    }
    services.Unlock(section);
    return result;
}
void Publish(void* ring,uint32_t bytes,Services& services) {
    services.Lock(At(ring,0x28));
    const uint32_t peak=Read<uint32_t>(ring,0x20);
    Write(ring,0xc,Read<uint32_t>(ring,0xc)+bytes);
    const uint32_t used=Read<uint32_t>(ring,0xc);
    Write(ring,0x20,used>peak?used:peak);
    services.Unlock(At(ring,0x28));
    services.Wake(At(ring,0x60));
}
uint64_t Readable(const void* ring) {
    uint32_t read;
    const uint32_t used=Read<uint32_t>(ring,0xc);
    const uint64_t header=Read<uint64_t>(ring,0);
    read=Read<uint32_t>(ring,8);
    const uint32_t write=uint32_t(header),wrapEnd=uint32_t(header>>32);
    if(write<read&&wrapEnd<=read)read=0;
    const uint32_t extent=write<read?wrapEnd-read:write-read;
    const uint32_t half=Read<uint32_t>(ring,0x18)>>1;
    const uint32_t limit=extent<half?extent:half;
    return int64_t(int32_t(limit))<int64_t(uint64_t(used))?uint64_t(limit):uint64_t(used);
}
}  // namespace msm2::ring
