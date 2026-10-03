#include "tse/world_process.h"
#include <bit>
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::traffic {

namespace {
#include "lifted/population_count.inc"
}
void PopulationPedCount(LiftCpu& cpu) {fd8d160::lift_d8d160(cpu);}

void InitializeEntityCallbacks(LiftCpu& cpu) {
    // fed200..fed273 stores descending16-byte rows, leaving deferred pointer4454570 untouched.
    cpu.x[0]=simd::setzero_ps();
    for(unsigned row=16;row-- >0;)st128(G(0x4454470)+16*row,cpu.x[0]);
}

void RegisterEntityCallback(LiftCpu& cpu) {
    // fed280..fed2bf uses uint32 decrement +SWAR popcount, including zero/non-power masks.
    cpu.g[0]=std::popcount(uint32_t(uint32_t(cpu.g[1])-1));
    cpu.g[1]=G(0x4454470);
    wr<uint64_t>(cpu.g[1]+8*cpu.g[0],cpu.g[2]);
}

void WorldProcess(uint64_t rsp, WorldServices& services) {
    // c4fde0 sub rsp,28; each non-tail call pushes its own return address below that reservation.
    const auto call = [&](uint64_t target, uint32_t returnRva, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) {
        wr<uint64_t>(rsp - 0x30, G(returnRva));
        services.call(rsp - 0x30, target, a, b, c);
    };
    if (rd<uint8_t>(G(0x3d7a591))) {
        call(G(0xc4ff50), 0xc4fdf6);
        call(G(0xc50940), 0xc4fdfb);
        if (rd<uint8_t>(G(0x42e6b5d))) {
            const auto kind = rd<uint32_t>(G(0x42e6b60));
            if (kind == 0) call(G(0xc3f010), 0xc4fe1f, G(0x42e6b50));
            else if (kind == 1) {
                const auto object = rd<uint64_t>(G(0x42e6b90));
                if (object && rd<uint8_t>(object + 0x28) == 3)
                    call(G(0xc3f950), 0xc4fe3f, G(0x42e6b50));
            }
        }
        call(G(0xd8cc60), 0xc4fe44);
        call(G(0xc50bf0), 0xc4fe49);
        call(G(0x1409300), 0xc4fe4e);
        call(G(0x135da20), 0xc4fe53);
        call(G(0x136a580), 0xc4fe58);
        // c4fe58..c4fe90: encoded pool, rotate order differs from the ped/intelligence pool encodings.
        (void)rd<uint8_t>(G(0x42e4220));
        const auto key = std::rotl(rd<uint64_t>(G(0x42e4230)), 28);
        auto pool = rd<uint64_t>(G(0x42e4228)) ^ key;
        pool = ~std::rotl(std::rotl(pool, int(key & 31) + 4), 32);
        if (!(rd<uint8_t>(G(0x42e4220)) & 1)) pool = 0;
        call(G(0x15a420), 0xc4fea6, pool, G(0xc1fa70), 0);
        call(G(0xf4ff60), 0xc4feb2, G(0x4426e10));
        if (rd<uint8_t>(G(0x42e2c10)))
            call(rd<uint64_t>(rd<uint64_t>(G(0x42e2c00)) + 0x18), 0xc4fecc, G(0x42e2c00));
        if (rd<uint8_t>(G(0x42e2d90)))
            call(rd<uint64_t>(rd<uint64_t>(G(0x42e2d80)) + 0x18), 0xc4fee6, G(0x42e2d80));
        call(G(0x112cef0), 0xc4feeb);
        call(G(0x1a72ef0), 0xc4fef0);
        call(G(0x12c5d30), 0xc4fef5);
        call(G(0x1027a40), 0xc4fefa);
        call(G(0x1f90), 0xc4feff);
        call(G(0x1f90), 0xc4ff04);
        call(G(0x3d6200), 0xc4ff09);
    }
    if (!rd<uint8_t>(G(0x2e9e7d1))) {
        call(G(0x941fb0), 0xc4ff17);
        call(G(0x3101e0), 0xc4ff23, G(0x2ed3ec0));
    }
    call(G(0x2aade0), 0xc4ff28);
    // Native re-reads this gate; a callback may have changed it since entry.
    if (rd<uint8_t>(G(0x3d7a591))) {
        call(G(0x1f90), 0xc4ff3d, G(0x2fa2d00));
        call(G(0x11192d0), 0xc4ff42);
    }
    services.call(rsp, G(0x135ec40));
}

void WorldControl(uint64_t rsp, ControlServices& services) {
    // Six saved registers and a 16d8-byte local area; callees' return slots are at entry rsp-1710.
    const uint64_t local = rsp - 0x1708;
    const auto call = [&](uint32_t target, uint32_t after, uint64_t a=0, uint64_t b=0,
                          uint64_t c=0, uint64_t d=0, uint32_t x=0) {
        wr<uint64_t>(local-8,G(after));
        return services.call(local-8,G(target),a,b,c,d,x);
    };
    const auto special = rd<uint8_t>(G(0x42e8e00));
    wr<uint8_t>(G(0x42e8e00),0);
    if (rd<uint8_t>(G(0x2e97414)) | rd<uint8_t>(G(0x2e97415)) |
        rd<uint8_t>(G(0x2e97416)) | rd<uint8_t>(G(0x2e97417))) {
        call(0xc7fa50,0xc50c37);
        if (!special) return;
        call(0x15ccbe0,0xc50c4b,G(0x47a06f0));
        wr<uint8_t>(G(0x47a2a10),1); wr<uint32_t>(G(0x28fb300),0);
        call(0x15de6b0,0xc50c69,0,0,0,0,rd<uint32_t>(G(0x2e97274)));
        call(0xfed690,0xc50c75,4);
        call(0xfed690,0xc50c81,0x8000);
        call(0x15cb280,0xc50c86);
        call(0xfed690,0xc50c92,8);
        wr<uint8_t>(G(0x47a2a10),0); wr<uint32_t>(G(0x28fb300),0xfffffffe);
        services.call(rsp,G(0x1178bc0));
        return;
    }
    call(0xc7fd50,0xc50cbc); call(0x1167f50,0xc50cc1); call(0xd4a3e0,0xc50cc6); call(0xc7fad0,0xc50ccb);
    if (const auto p=rd<uint64_t>(G(0x42eb650))) call(0x18d0,0xc50cdc,p);
    wr<uint64_t>(G(0x42eb650),0); wr<uint32_t>(G(0x42eb658),0);
    if (const auto p=rd<uint64_t>(G(0x42eb660))) call(0x18d0,0xc50d02,p);
    wr<uint64_t>(G(0x42eb660),0); wr<uint32_t>(G(0x42eb668),0);
    call(0x15ccbe0,0xc50d23,G(0x47a06f0));
    wr<uint8_t>(G(0x47a2a10),1); wr<uint32_t>(G(0x28fb300),0);
    call(0x15de6b0,0xc50d41,0,0,0,0,rd<uint32_t>(G(0x2e97274)));
    call(0xfed690,0xc50d4d,4); call(0xfed690,0xc50d59,0x8000);
    call(0xc801c0,0xc50d5e); call(0xd5f640,0xc50d63);
    call(0xd7bb70,0xc50d73,rd<uint64_t>(rd<uint64_t>(G(0x434a958))+8));
    // c50d86 is native memset, followed by eight zeroed XMM rows (registered reference slots).
    liftMemset(local+0x6d0,0,0x1000); liftMemset(local+0x20,0,0x80);
    const auto priorFlag=rd<uint8_t>(G(0x28bab54)); wr<uint8_t>(G(0x28bab54),0);
    wr<uint64_t>(local+0xa0,local+0x6d0); wr<uint32_t>(local+0xa8,0);
    wr<uint64_t>(local+0xb0,local+0x20); wr<uint32_t>(local+0xb8,0);
    wr<uint8_t>(rd<uint64_t>(G(0x4ef0468))+0xc0,1);
    call(0x117f8f0,0xc50e0d,1); call(0x1b485a0,0xc50e12); call(0xeb9130,0xc50e17);
    call(0xfed690,0xc50e2c,0x40,local+0xa0);
    call(0x17c6950,0xc50e38,rd<uint64_t>(G(0x47bf9c8)));
    call(0xfed690,0xc50e45,0x4000,local+0xa0);
    call(0xc7fbf0,0xc50e4d,local+0xa0);
    call(0xf7a350,0xc50e52); call(0xeb91e0,0xc50e57);
    wr<uint8_t>(rd<uint64_t>(G(0x4ef0468))+0xc0,0);
    call(0x1a0f2a0,0xc50e71,rd<uint64_t>(G(0x47d95e0)));
    call(0x1a5bb20,0xc50e76); call(0x18c9940,0xc50e7b); call(0x1761f40,0xc50e80);
    call(0x10aef90,0xc50e85); call(0x15cb280,0xc50e8a); call(0xfed690,0xc50e96,8);
    wr<uint8_t>(G(0x47a2a10),0); wr<uint32_t>(G(0x28fb300),0xfffffffe);
    call(0x1178bc0,0xc50eac); call(0x117f8f0,0xc50eb6,2);
    const auto count=rd<int32_t>(local+0xa8), refs=rd<int32_t>(local+0xb8);
    wr<uint8_t>(G(0x28bab54),1);
    for (int64_t i=0;i<count;++i) if (const auto p=rd<uint64_t>(local+0x6d0+8*i)) call(0xc4b5a0,0xc50efa,p);
    wr<uint8_t>(G(0x28bab54),0);
    for (int64_t i=0;i<refs;++i) if (const auto p=rd<uint64_t>(local+0x20+8*i)) call(0xfed410,0xc50f2f,p,0xffffffff,0);
    wr<uint8_t>(G(0x28bab54),priorFlag);
    call(0x1eb1e80,0xc50f3d);
    const auto flags=simd::comi_ss(simd::setzero_ps(),simd::set_ss(rd<float>(G(0x3d38918))));
    wr<uint8_t>(G(0x4efab80),!(rd<uint8_t>(G(0x3d38914))&0x40) || (flags.zf && !flags.pf));
    call(0x1f90,0xc50f66); call(0x1049720,0xc50f6b);
    if (rd<uint32_t>(G(0x3e31acc))==2) {
        if (const auto p=call(0x275c00,0xc50f80,G(0x2e977e0))) {
            call(0x1003730,0xc50f9e,rd<uint64_t>(G(0x4454660)),p,G(0x2e98380));
            call(0x1ef6480,0xc50fa6,p);
        }
    }
    wr<uint8_t>(G(0x4361571),0);
    if (rd<uint32_t>(G(0x3e31acc))!=2) call(0xf03510,0xc50fc6);
    call(0x1d93a50,0xc50fcb);
    if (!rd<uint8_t>(G(0x28efec8))) call(0x13bf4f0,0xc50fd9);
    call(0xd64e40,0xc50fde);
    const auto phase=rd<uint32_t>(G(0x2e9722c))&7;
    if (phase==1) call(0xc807f0,0xc50ffa);
    else if (phase==3) {
        st128(local+0xc0,ld128(G(0x2628600)));
        const auto n=int32_t(call(0x1168aa0,0xc51030,rd<uint64_t>(G(0x435f760)),local+0xc0,local+0xd0,0xc0));
        if (n>0) {
            const auto wrapper=rd<uint64_t>(G(0x435f240));
            for (int64_t i=0;i<n;++i) {
                const auto manager=rd<uint64_t>(wrapper);
                const auto buckets=rd<uint16_t>(manager+0x88);
                if (!buckets) continue;
                const auto component=rd<uint64_t>(local+0xd0+8*i), vehicle=component-0x1310;
                const auto table=rd<uint64_t>(manager+0x80);
                auto entry=rd<uint64_t>(table+8ull*(uint32_t(vehicle)%buckets));
                while (entry && rd<uint64_t>(entry)!=vehicle) entry=rd<uint64_t>(entry+0x18);
                if (entry && (!(rd<uint8_t>(component-0x1188)&1) || !rd<uint8_t>(component-0x66e)))
                    call(0xc81690,0xc5104b,vehicle);
            }
        }
    } else call(0xc808d0,0xc510b9);
    const auto selected=call(0xc80a30,0xc510be);
    const auto entity=selected?rd<uint64_t>(selected+0x20):0;
    wr<uint64_t>(G(0x42ebd10),entity?entity+0x298:0);
    const auto factory=rd<uint64_t>(G(0x434a958));
    const auto ped=factory?rd<uint64_t>(factory+8):0;
    if (ped) {
        const auto info=rd<uint64_t>(ped+0x10a8);
        wr<uint32_t>(G(0x42ebd18),info?rd<uint32_t>(info+0x8e8):0);
        const auto state=rd<uint32_t>(ped+0x1098);
        wr<int32_t>(G(0x42ebd1c),int32_t(state<<21)>>29);
        wr<int32_t>(G(0x42ebd20),int32_t(state<<18)>>29);
        wr<uint32_t>(G(0x42ebd24),rd<uint32_t>(ped+0x280));
        wr<uint32_t>(G(0x42ebd28),rd<uint32_t>(ped+0x284));
    } else {
        for (uint32_t r=0x42ebd18;r<=0x42ebd28;r+=4) wr<uint32_t>(G(r),0);
    }
    constexpr uint32_t returns[]={0xc51369,0xc5134c,0xc5132f,0xc51312,0xc512f5,0xc512d8,0xc512bb,0xc5129e,
        0xc51281,0xc51264,0xc51247,0xc5122a,0xc5120a,0xc511e4,0xc511be,0xc51198};
    for (int i=15;i>=0;--i) {
        const auto slot=local+0x20+8*i;
        if (const auto p=rd<uint64_t>(slot)) call(0x33580,returns[i],p,slot);
        // The last +20 slot is not cleared by native c51369; preserve that residue too.
        if (i) wr<uint64_t>(slot,0);
    }
    for (int i=511;i>=0;--i) {
        const auto slot=local+0x6d0+8*i;
        if (const auto p=rd<uint64_t>(slot)) call(0x33580,0xc513a3,p,slot);
        wr<uint64_t>(slot,0);
    }
}

void PausedWorldControl(uint64_t rsp, ControlServices& services) {
    // c7fa50 savesRSI/reserves20 bytes; calls atentryRsp-30, final104ac00 is a tail onoriginalentryRsp.
    const auto call=[&](uint32_t target,uint32_t after,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint32_t x=0) {
        wr<uint64_t>(rsp-0x30,G(after));return services.call(rsp-0x30,G(target),a,b,c,0,x);
    };
    call(0xfed690,0xc7fa61,0x10,0);
    if(rd<uint32_t>(G(0x3e31acc))!=2)return;
    if(const auto object=call(0x275c00,0xc7fa76,G(0x2e977e0))) {
        call(0x1003730,0xc7fa94,rd<uint64_t>(G(0x4454660)),object,G(0x2e98380));
        call(0x1ef6480,0xc7fa9c,object);
    }
    call(0x104abc0,0xc7faa4,0,0,0,0);
    call(0x787720,0xc7fab4,rd<uint64_t>(rd<uint64_t>(G(0x434a958))+8));
    services.call(rsp,G(0x104ac00),0x10);
}

void PopulationCycleUpdate(uint64_t rsp, ControlServices& services) {
    // d8cc60: three saved registers and30-byte locals; position atentryRsp-28, callee slotentryRsp-50.
    const auto position=rsp-0x28;
    const auto call=[&](uint32_t target,uint32_t after,uint64_t a=0,uint64_t b=0) {
        wr<uint64_t>(rsp-0x50,G(after));
        return services.call(rsp-0x50,G(target),a,b);
    };
    const auto prior0=rd<uint32_t>(G(0x43528c0)),prior1=rd<uint32_t>(G(0x43528c4));
    const auto priorType=rd<uint32_t>(G(0x28c44cc));
    wr<uint32_t>(G(0x43528c4),0);
    wr<int32_t>(G(0x43528c0),rd<int32_t>(G(0x4712880))/2); // native signed division truncates towardzero
    if(rd<uint8_t>(G(0x42e6b30)))st128(position,ld128(G(0x42e6b00)));
    else call(0xc3ea80,0xd8ccc0,G(0x42e6ad0),position);
    call(0xd8d250,0xd8ccca,position);
    const auto type=rd<uint32_t>(G(0x28c44cc));
    if(rd<uint8_t>(G(0x28c44c8)) || prior0!=rd<uint32_t>(G(0x43528c0)) ||
       prior1!=rd<uint32_t>(G(0x43528c4)) || priorType!=type) {
        call(0x4c3b70,0xd8ccfe,G(0x3d73f80),uint8_t(priorType!=type));
        call(0xf14730,0xd8cd03);
        wr<uint8_t>(G(0x28c44c8),0);
    }
    call(0xd8cd20,0xd8cd0f);
    call(0xd8d160,0xd8cd14);
}

void UpdateEntities(uint64_t rsp, uint32_t mask, uint64_t context, ControlServices& services) {
    // fed690's scalar bit count indexes the callback table by popcount(mask-1), including mask0 -> slot32.
    const auto target=rd<uint64_t>(G(0x4454470)+8ull*std::popcount(mask-1));
    // fed6e0: six saved registers,18 locals; rbp=entryRsp-38, local removal descriptor at rbp-8.
    uint64_t current=rsp-0x48;
    const auto descriptor=rsp-0x40;
    wr<uint32_t>(rsp-0x38,0);wr<uint64_t>(descriptor,0);
    const auto tls=[] {
        return rd<uint64_t>(rd<uint64_t>((uint64_t)::tse::nativeTeb()+0x58)+8ull*rd<uint32_t>(G(0x2e97518)));
    };
    const auto call=[&](uint64_t fn,uint32_t after,uint64_t a=0,uint64_t b=0,uint64_t c=0) {
        wr<uint64_t>(current-0x28,G(after));
        return services.call(current-0x28,fn,a,b,c);
    };
    if (!rd<uint8_t>(tls()+0x638)) call(G(0x241a7bc),0xfed72d);
    if (rd<uint8_t>(tls()+0x590)&1) {
        current-=0x30c0;
        wr<uint64_t>(descriptor,current);
        wr<uint32_t>(rsp-0x38,0x06180000); // u16 count0, u16 capacity1560 (0x30c0/8)
        wr<uint64_t>(G(0x4454570),descriptor);
    }
    auto count=rd<int32_t>(G(0x4454468));
    for (int64_t i=0;i<count;++i) {
        const auto entry=G(0x444b230)+24*i;
        if (rd<uint32_t>(entry+8)&mask) {
            call(target,0xfed7b1,rd<uint64_t>(entry),context);
            count=rd<int32_t>(G(0x4454468)); // native reload only after an actual callback
        }
    }
    if (!rd<uint8_t>(tls()+0x638)) call(G(0x241a7bc),0xfed7e2);
    if (rd<uint8_t>(tls()+0x590)&1) {
        const auto pending=rd<uint64_t>(G(0x4454570));
        wr<uint64_t>(G(0x4454570),0);
        const auto removals=rd<uint16_t>(pending+8);
        for (uint64_t i=0;i<removals;++i)
            call(G(0xfed410),0xfed835,rd<uint64_t>(rd<uint64_t>(pending)+8*i),0,0);
    }
}

void PopulationPost(uint64_t rsp, ControlServices& services) {
    // f03520 reloads the shared completion counter after every wait service.
    while (rd<uint32_t>(G(0x43df970))) {
        wr<uint64_t>(rsp-0x30,G(0xf03531));
        services.call(rsp-0x30,G(0x1387e0),0);
    }
    wr<uint64_t>(rsp-0x30,G(0xf03538));
    services.call(rsp-0x30,G(0xf03640));
    const auto now=rd<uint32_t>(G(0x2e97268)), last=rd<uint32_t>(G(0x439d808));
    const bool reset=rd<uint8_t>(G(0x439d8c0)) || now<last || now>uint32_t(last+1000);
    if (reset) wr<uint32_t>(G(0x439d808),now);
    const auto count=rd<uint32_t>(G(0x439d940));
    if (!count) return;
    // f035f9's four-wide stores and f03592's remainder touch precisely entry+3 for every3c-byte entry.
    if (reset) for (uint64_t i=0;i<count;++i) wr<uint8_t>(G(0x439d983)+0x3c*i,0);
    wr<uint64_t>(G(0x43df8d0),G(0x43df978));
    wr<uint32_t>(G(0x43df978),1);
    wr<uint8_t>(G(0x43df974),1);
    services.call(rsp,G(0x141f70),G(0x43df8d0)); // original tail jump, original return slot
}

void PopulationResults(uint64_t rsp, ControlServices& services) {
    // f03640 saves8 GPRs and38 local bytes; callbacks' pushed return slots are entryRsp-80.
    const auto call=[&](uint64_t target,uint32_t after,uint64_t a) {
        wr<uint64_t>(rsp-0x80,G(after));return services.call(rsp-0x80,target,a);
    };
    wr<uint32_t>(G(0x439d75c),0);st128(G(0x439d8e0),simd::setzero_ps());
    wr<uint32_t>(G(0x439d760),0);wr<uint32_t>(G(0x439d764),0);wr<uint16_t>(G(0x439d968),0);
    const auto wrapper=rd<uint64_t>(G(0x435f240));
    const auto initial=rd<uint32_t>(rd<uint64_t>(wrapper)+0x10);
    if (!initial) return;
    uint64_t remaining=uint64_t(int64_t(int32_t(initial)));
    do {
        const auto prior=remaining;--remaining;
        const auto manager=rd<uint64_t>(wrapper); // callbacks may replace the manager or shrink its live count
        if (int64_t(prior)>int64_t(rd<int32_t>(manager+0x10))) continue;
        const auto bitmap=rd<uint64_t>(manager+0x38);
        if (!(rd<uint32_t>(bitmap+((remaining>>3)&0x1ffffffc))&(1u<<(uint32_t(remaining)&31)))) continue;
        const auto slots=rd<uint64_t>(manager+8);
        if (!slots) continue;
        const auto vehicle=rd<uint64_t>(slots+remaining*rd<uint64_t>(manager+0x20));
        if (!vehicle) continue;
        if (rd<uint8_t>(vehicle+0x98b)&0x20) {
            wr<uint32_t>(G(0x439d75c),rd<uint32_t>(G(0x439d75c))+1);continue;
        }
        const auto state=rd<uint32_t>(vehicle+0xc28);
        const auto type=rd<uint16_t>(vehicle+0xd8)&7;
        const bool excluded=state>13 || (state<=10 && ((0x702u>>state)&1)) ||
            int8_t(rd<uint8_t>(vehicle+0x969))<0 || (rd<uint16_t>(vehicle+0xda)&0xe)==6 || type==3 || !type;
        if (excluded) wr<uint8_t>(vehicle+0x984,rd<uint8_t>(vehicle+0x984)&0x7f);
        else {
            wr<uint8_t>(vehicle+0x984,rd<uint8_t>(vehicle+0x984)|0x80);
            const auto results=rd<uint64_t>(G(0x439d960));
            const auto count=rd<uint16_t>(G(0x439d968));wr<uint16_t>(G(0x439d968),uint16_t(count+1));
            const auto row=results+48ull*count;
            wr<float>(row+0x20,crtAtan2f(rd<float>(vehicle+0x64),rd<float>(vehicle+0x74)));
            st128(row,ld128(vehicle+0x90));st128(row+0x10,ld128(vehicle+0xb40));
            wr<uint32_t>(row+0x28,rd<uint16_t>(rd<uint64_t>(vehicle+0x20)+0x6c));
            const auto velocity=call(rd<uint64_t>(rd<uint64_t>(vehicle)+0x388),0xf037f1,vehicle);
            const auto x=simd::set_ss(rd<float>(velocity)),y=simd::set_ss(rd<float>(velocity+4));
            const auto speed=simd::add_ss(simd::mul_ss(x,x),simd::mul_ss(y,y));
            wr<float>(row+0x24,lane0(speed));
            const auto compare=simd::comi_ss(simd::set_ss(rd<float>(G(0x247b2e8))),speed);
            if (!compare.cf && !compare.zf) {
                wr<uint32_t>(G(0x439d760),rd<uint32_t>(G(0x439d760))+1);
                st128(G(0x439d8e0),simd::add_ps(ld128(row),ld128(G(0x439d8e0))));
            }
        }
        if (uint8_t(call(G(0xf69bd0),0xf03745,rd<uint64_t>(vehicle+0xc10))))
            wr<uint32_t>(G(0x439d764),rd<uint32_t>(G(0x439d764))+1);
    } while (uint32_t(remaining));
    const auto count=rd<int32_t>(G(0x439d760));
    if (count>0) {
        const auto n=simd::set1_ps(simd::cvtss_f32(simd::cvtsi32_ss(simd::setzero_ps(),count)));
        const auto reciprocal=simd::rcp_ps(n);
        const auto corrected=simd::add_ps(simd::mul_ps(simd::sub_ps(ld128(G(0x247b490)),simd::mul_ps(n,reciprocal)),reciprocal),reciprocal);
        st128(G(0x439d8e0),simd::mul_ps(corrected,ld128(G(0x439d8e0))));
    }
}

}  // namespace tse::traffic
