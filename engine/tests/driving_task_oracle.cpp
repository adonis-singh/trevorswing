// Full native AA/AD post callbacks vs lift: return values and every task/vehicle byte, signed seat counts,
// absent/present/duplicate occupants, null vehicle and all flag patterns. No native callees are replaced.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include "../../tests/math/pe.h"
#include "tse/vehicle_driving.h"

namespace {
uint64_t imageBase;
template<class T> void put(void* dst, T value) { std::memcpy(dst,&value,sizeof value); }
[[noreturn]] void unresolved(const char* what) { std::fprintf(stderr,"driving_task_oracle: %s\n",what); std::exit(2); }
}
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t address) { return address-imageBase; }
[[noreturn]] void liftBadTarget(uint64_t, uint64_t) { unresolved("untranslated call"); }
[[noreturn]] void liftUnreached(uint64_t) { unresolved("untranslated path"); }

int main(int argc,char** argv) {
    if(argc<2||argc>3)return 2;
    auto image=pe::map(argv[1]); imageBase=image.base;
    using Fn=uint32_t(__attribute__((ms_abi)) *)(void*);
    auto aa=reinterpret_cast<Fn>(image.va(0x16df240));
    auto ad=reinterpret_cast<Fn>(image.va(0x16d5ba0));
    uint64_t cases=argc==3?std::strtoull(argv[2],nullptr,10):200000;
    if(!cases)return 2;
    alignas(16) std::array<uint8_t,0x330> task,port,original;
    alignas(16) std::array<uint8_t,0x2000> vehicle,vehicleBefore;
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const uint64_t rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x1000+8);
    std::mt19937_64 rng(0x16df24016d5ba0ull);
    uint64_t checks=0,bad=0,nulls=0,negative=0,present=0,absent=0;
    auto check=[&](bool okay,uint64_t i,const char* what) {
        ++checks;
        if(!okay && bad++<10) std::printf("case%llu %s differs\n",(unsigned long long)i,what);
    };
    for(uint64_t i=0;i<cases;++i) {
        for(auto& b:task)b=uint8_t(rng());
        // Cycling through every flag byte covers both removed-bit states with all neighboring bits.
        task[0x274]=uint8_t(i); port=task;
        auto er=aa(task.data()); auto pr=tse::veh::drivingAAPost(rsp,(uint64_t)port.data());
        check(er==pr,i,"AA return"); check(task==port,i,"AA task");
        for(auto& b:vehicle)b=uint8_t(rng());
        int8_t count=int8_t(i);
        vehicle[0xca0]=uint8_t(count);
        uint64_t ped=(rng()%16)*0x10;
        for(unsigned j=0;j<127;++j) put(vehicle.data()+0xca8+8*j,(rng()%16)*0x10);
        if(count>0 && i%3==0) put(vehicle.data()+0xca8+(rng()%unsigned(count))*8,ped);
        if(count>0 && i%3==1) ped=0x400;  // absent from all slots
        put(task.data()+0x10,ped);
        uint64_t veh=i%5==0?0:(uint64_t)vehicle.data(); put(task.data()+0x120,veh);
        if(!veh)++nulls;
        else if(count<=0)++negative;
        else {
            bool found=false;
            for(unsigned j=0;j<unsigned(count);++j) {
                uint64_t occupant;std::memcpy(&occupant,vehicle.data()+0xca8+8*j,8);
                found|=occupant==ped;
            }
            if(found)++present; else ++absent;
        }
        port=task; vehicleBefore=vehicle;
        er=ad(task.data()); original=task;
        check(vehicle==vehicleBefore,i,"AD native vehicle");
        pr=tse::veh::drivingADPost(rsp,(uint64_t)port.data());
        check(er==pr,i,"AD return"); check(original==port,i,"AD task");
        check(vehicle==vehicleBefore,i,"AD port vehicle");
    }
    std::printf("AA/AD post %llu cases/%llu checks/%llu mismatches; null%llu nonpositive%llu present%llu absent%llu: %s\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)bad,
        (unsigned long long)nulls,(unsigned long long)negative,(unsigned long long)present,(unsigned long long)absent,bad?"FAIL":"PASS");
    return bad?1:0;
}
