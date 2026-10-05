#include "msm2_engine_init.h"
#include "msm2_program.h"
#include "../msm2/win32.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <initializer_list>

namespace tse {
namespace {
struct Calls {
    Msm2Program& p;
    uint64_t base;
    bool trace=std::getenv("TSE_MSM2_ENGINE_TRACE")!=nullptr;  // each step's rva on stderr
    uint64_t call(uint32_t rva,std::initializer_list<uint64_t> args={}) const {
        if(trace)std::fprintf(stderr,"[engine init] %x\n",rva);
        return p.call(rva,args);
    }
    template<class T> T read(uint32_t rva) const {T v;std::memcpy(&v,reinterpret_cast<const void*>(base+rva),sizeof v);return v;}
    template<class T> void write(uint32_t rva,T v) const {std::memcpy(reinterpret_cast<void*>(base+rva),&v,sizeof v);}
    uint64_t a(uint32_t rva) const {return base+rva;}
    // a call whose bool result (al) the caller tests
    bool ok(uint32_t rva,std::initializer_list<uint64_t> args={}) const {return uint8_t(call(rva,args))!=0;}
    // a virtual call through the object's vtable slot
    uint64_t callVirtual(uint64_t object,uint32_t slot,std::initializer_list<uint64_t> args) const {
        uint64_t vtable,fn;
        std::memcpy(&vtable,reinterpret_cast<const void*>(object),8);
        std::memcpy(&fn,reinterpret_cast<const void*>(vtable+slot),8);
        return call(uint32_t(fn-base),args);
    }
    bool okVirtual(uint64_t object,uint32_t slot,std::initializer_list<uint64_t> args) const {
        return uint8_t(callVirtual(object,slot,args))!=0;
    }
};

// 2a6b420's body, its calls in its order, with its tests of the settings (Engine/Render/Physics containers in the
// module's data) and its two stores. Left out:
// - 2db8c50(c10f9c8) at 2a6b794: the online/PSN services (9f97f00: 2dba720 -> scePsPcInitialize 0x43a5fb0, whose
//   Proton/Steam Deck check goes through the Steam module 0x450d730/0x450d9f0 into the protected layer). Out of scope
//   by decision (online/account/licensing).
// - Sound::Initialize 2d2c090 at 2a6b80b: the Wwise sound engine (memory/stream managers, SoundEngine::Init, its
//   audio thread opening the WASAPI output: CoCreateInstance(MMDeviceEnumerator) from 4dd1b4d), SoundEngineConfig and
//   a second reference to sound/banks/Events.wwiselookup. Audio is outside the Actor path's scope (loading, animation,
//   traversal, camera, rendering); the Actor path's admission gate baa0ee4 opens from WwiseLookupAssetManager's own
//   acquire of that asset (vf0 2d54560, run by 295dae0(0x1ff7fff)) and its vf22 2d54650, not from Sound::Initialize.
//   The sound state it writes (c0d64bc state byte, 9f6a5b8, 9f6ac20..38, c0d64c8/d8, the Sound objects 9f739a0,
//   9f73930, 9f73ce0, 9f740f0, c0d6680, c0dd150, c0db6f8, c0dbe30, c0dd460, c0de040, c0de690, c0dedc0, the host IP
//   string a018420) stays at its installed values, as after a run without sound.
// - the movie player 2b69520(9f16e80) at 2a6b831 (when c142bd4): Bink (decision: not translated; movies are out of
//   scope): BinkSetMemory/BinkSetSoundSystem through bink2w64.dll's delay-load imports, its WASAPI device
//   (CoCreateInstance(MMDeviceEnumerator) at 2b696fb) and the movie objects 9f16e80, bd57010, bd570d0, bd57190,
//   which only movie playback reads.
// - the UI system's init 2a479b0 at 2a6b857 (when c143620): Coherent UI (decision: not translated). It stores the
//   UI callbacks 2a47cb0/2a47c90 at c0b3698/c0b36a0 (read only by the cohtml glue at 348b303) and runs the UI
//   object's (bd103c8) init, which constructs cohtml's logging/system objects (cohtml.WindowsDesktop.dll).
bool EngineSubsystems(const Calls& c,Msm2Program& program) {
    // graphics Init: the Nixxes graphics object (3175ee0) vf4 3179b50 and vf6 317ac50(0, 2)
    uint64_t graphics=c.call(0x3175ee0);
    if(!c.okVirtual(graphics,0x20,{graphics})) {c.call(0x3175ae0);return false;}
    graphics=c.call(0x3175ee0);
    if(!c.okVirtual(graphics,0x30,{graphics,0,2})) {c.call(0x3175ae0);return false;}
    c.call(0x2a6b910);
    const uint64_t heap=c.call(0x30f7cc0,{c.a(0x52f5440)});
    if(!c.ok(0x2af4980,{heap,c.read<uint32_t>(0xc1430d0)}))return false;
    c.write<uint32_t>(0x9f5c1e4,c.read<uint32_t>(0xc144570));
    if(c.read<uint8_t>(0xc144400)) {
        if(!c.ok(0x2c7fff0,{c.a(0xbd24c80)}))return false;
        if(c.read<uint8_t>(0xc144400))c.call(0x2d9dca0);
    }
    if(!c.ok(0x2c7fcf0,{c.a(0xbd24c80)}))return false;
    if(!c.ok(0x2bbbb90))return false;
    if(const uint64_t object=c.call(0x2a41cb0,{uint64_t(c.read<uint8_t>(0xc142be8)==0)})) {
        const uint64_t scratch=c.call(0x2af4760);
        if(!c.call(0x2967670,{object,0,scratch}))c.call(0x307e3b0,{c.a(0x5d39b80)});
    }
    c.call(0x2a41390);
    if(c.read<uint8_t>(0xc143c98)) {
        if(!c.ok(0x2bf9610))return false;
        if(!c.ok(0x2bfd0d0,{c.a(0xbea8440)})||!c.ok(0x2a1bd50,{c.a(0x9f0d240),0x800})) {c.call(0x2a6bff0);return false;}
    }
    if(!c.ok(0x295dae0,{0x1ff7fff}))return false;
    if(c.read<uint8_t>(0xc144400)&&!c.ok(0x2ade4f0))return false;
    if(c.read<uint8_t>(0xc143c98)&&!c.ok(0x2bfdf00,{c.a(0xbea8440)}))return false;
    if(!c.ok(0x2e22b20))return false;
    if(c.read<uint8_t>(0xc144400)&&!c.ok(0x2a46b20,{c.a(0xbd0f0a0)}))return false;
    if(!c.ok(0x28b3930))return false;
    if(!c.ok(0x29b6d00))return false;
    if(!c.ok(0x2a3da20,{c.a(0xbb51c20)}))return false;
    if(!c.ok(0x2b643f0,{c.a(0x9f16c90)}))return false;
    if(!c.ok(0x29bfcc0,{c.a(0xbae4948)}))return false;
    c.call(0x29db890);
    {
        const uint32_t count=c.read<uint32_t>(0xc144c0c);
        const uint64_t heapRoot=c.call(0x2af3f90);
        c.call(0x29bc770,{c.a(0x9f017c0),heapRoot,c.read<uint32_t>(0xbb84df8),count,c.read<uint32_t>(0xc144c1c)});
    }
    c.call(0x2d68640);
    if(!c.ok(0x2c84420))return false;
    if(!c.ok(0x2cff1c0,{c.a(0xc0cf4e0),c.read<uint32_t>(0xc142b74)}))return false;
    if(!c.ok(0x2db31f0,{c.a(0xc10f9a0),c.a(0xbd24d40)}))return false;
    c.write<uint32_t>(0xc14379c,c.read<uint32_t>(0xc144c00));
    if(!c.ok(0x2b84a50))return false;
    if(c.read<uint8_t>(0xc143804)) {
        if(!c.ok(0x2babf50,{c.a(0x9f16fb0),c.read<uint32_t>(0xc1437f8)}))return false;
        if(c.read<uint8_t>(0xc143804)) {
            if(!c.ok(0x2ba6290,{c.a(0xbe10ff0)}))return false;
            if(c.read<uint8_t>(0xc143804)&&!c.ok(0x2bae9e0,{c.a(0xbe11030)}))return false;
        }
    }
    {
        // three 0x18-byte copies on the caller's frame (2a6b420's rsp+0x70 / +0x50 / +0x30): bd24d48, bd24d60, bd24d78
        const uint64_t frame=program.callerFrame();
        std::memcpy(reinterpret_cast<void*>(frame+0x40),reinterpret_cast<const void*>(c.a(0xbd24d48)),0x18);
        std::memcpy(reinterpret_cast<void*>(frame+0x20),reinterpret_cast<const void*>(c.a(0xbd24d60)),0x18);
        std::memcpy(reinterpret_cast<void*>(frame),reinterpret_cast<const void*>(c.a(0xbd24d78)),0x18);
        if(!c.ok(0x2a249e0,{frame+0x40,frame+0x20,frame}))return false;
    }
    if(!c.ok(0x2b3c420,{c.a(0xbd564c0),c.read<uint32_t>(0xc144bc4),c.read<uint32_t>(0xc144bc8)}))return false;
    if(!c.ok(0x2ce9f90,{c.a(0xc0bd340)}))return false;
    if(!c.ok(0x2bc54b0,{c.a(0x9f47170)}))return false;
    if(!c.ok(0x2bc7010,{c.a(0x9f47270)}))return false;
    if(!c.ok(0x28b2ad0))return false;
    c.call(0x2adce30);
    c.call(0x2a2efb0,{c.a(0xbb50dc8)});
    c.call(0x2add590);
    double interval=0;  // xmm1 of 2dad300: 52f5cb8 / 2c82a80(c0b28b0) in single precision, as a double; 0 without rendering
    uint8_t rendering=c.read<uint8_t>(0xc144400);
    if(rendering) {
        if(c.read<uint8_t>(0xc143620))rendering=c.read<uint8_t>(0xc144400);
        if(rendering) {
            const uint64_t none[4]={0,0,0,0};
            uint64_t xmm0;
            if(c.trace)std::fprintf(stderr,"[engine init] 2c82a80\n");
            program.call(0x2c82a80,{c.a(0xc0b28b0)},none,&xmm0);
            float rate,numerator=c.read<float>(0x52f5cb8);
            std::memcpy(&rate,&xmm0,4);
            interval=double(numerator/rate);
        }
    }
    {
        const uint32_t edi=c.read<uint8_t>(0xc142be1)?c.read<uint32_t>(0xc142be4):0;
        uint64_t xmm[4]={0,0,0,0},xmm0;
        std::memcpy(&xmm[1],&interval,8);
        if(c.trace)std::fprintf(stderr,"[engine init] 2dad300\n");
        program.call(0x2dad300,{c.a(0xc10e640),0,c.read<uint8_t>(0xc142be0),edi},xmm,&xmm0);
    }
    c.call(0x296f8a0);
    if(!c.ok(0x2da6dc0,{c.a(0xc10a2d0),c.read<uint32_t>(0xc143180)}))return false;
    c.call(0x2c274f0);
    c.call(0x3073aa0);
    c.call(0x2d9d8e0);
    c.call(0x2d9d840);
    c.call(0x30c99b0);
    return true;
}
}  // namespace

// The engine-init phase, application vf1 373cb0 -> 35070e0: 2af6040, 2af6060 (2a6b420 above and its tail), its calls
// and stores in its order on the application object (the phase's rcx). Left out:
// - 2dbc1b0 at 2af60bb: the startup movies (the Bink player 9f16e80: 2b69310/2b6a5b0, the graphics vf f0 query), out
//   of scope with the movie player (above).
bool Msm2EngineInit(Msm2Program& program) {
    const Calls c{program,program.moduleBase()};
    const uint64_t app=program.application();
    // The users system 9f97f00 (2db8c50 -> 2dba720, left out above with the PSN step it starts with) is read through
    // 2db8460 (its primary user: vf 0x50 / 0x48 / 0x30); uninitialised, those return users in zeroed storage. The first
    // read stops here instead of faulting in its caller.
    program.win32().setHook(0x2db8460,[](Win32Call&) {
        throw std::runtime_error("MSM2 program: the users system 9f97f00 is read (2db8460) but not initialised: its "
                                 "initialiser 2dba720 starts with Steam 372770/372330 and the PSN PC SDK 43a4f00/43a5fb0, "
                                 "left out by decision");
    });
    if(!c.ok(0x2af6040,{app}))return false;
    c.write<uint64_t>(0xc22aa80,app);
    // 2af6060(app, c22aa90)
    if(!EngineSubsystems(c,program)) {c.call(0x307e3b0,{c.a(0x5d452e8)});return false;}
    {
        const uint64_t frame=program.callerFrame();  // 2af6060's locals rsp+0x48 / rsp+0x40
        c.call(0x2a24db0,{frame+8,0});
        c.call(0x2a25000,{frame,0});
        uint32_t local;std::memcpy(&local,reinterpret_cast<const void*>(frame),4);
        c.call(0x2a24d90,{frame+8,local});
    }
    c.call(0x2c82be0,{c.a(0xc0b28b0)});
    c.call(0x2d0fce0);
    {uint32_t one=1;std::memcpy(reinterpret_cast<void*>(app+0x89c),&one,4);}
    return true;
}

// The rest of 35070e0 after 2af6060 (the application's game init), then 373cb0's tail.
bool Msm2GameInit(Msm2Program& program) {
    const Calls c{program,program.moduleBase()};
    const uint64_t app=program.application();
    c.call(0x30ca080,{c.call(0x30c9e80)});
    c.call(0x30cdb80,{c.a(0xc19cd70),c.call(0x2af3e00)});
    const int64_t language=int32_t(c.call(0x3074be0));
    uint64_t name=0;
    bool found=false;
    for(uint32_t i=0;i<c.read<uint32_t>(0xc1439c8);++i) {
        const uint64_t entry=c.call(0x2fe7260,{c.a(0xc143980),i});
        uint32_t id;
        if(!entry||(std::memcpy(&id,reinterpret_cast<const void*>(entry+0x10),4),int32_t(id)!=int32_t(language)))continue;
        name=c.call(0x3098730,{entry});
        found=name!=0;
        break;
    }
    if(!found) {
        if(language!=-1) {
            const uint64_t table=c.read<uint64_t>(0xa023eb0);
            uint64_t names;std::memcpy(&names,reinterpret_cast<const void*>(table+0x28),8);
            std::memcpy(&name,reinterpret_cast<const void*>(names+8*uint64_t(language)),8);
        } else name=c.call(0x3098730,{c.a(0xc1439b0)});
    }
    c.write<uint64_t>(0xc19cda8,name);
    if(!c.okVirtual(app,0xe8,{app}))return false;
    c.callVirtual(app,0xf0,{app});
    c.call(0x307a6e0);
    c.call(0x2add1e0,{c.call(0x2add4f0),0,c.a(0xa18cc50),0});
    c.call(0x2add1e0,{c.call(0x2add4f0),1,c.a(0xa18cc60),1});
    if(!c.read<uint8_t>(0xc144400)) {c.write<uint32_t>(0xc0b2900,2);c.write<uint32_t>(0x9f5c368,1);}
    else c.write<uint8_t>(0xbf53b30,1);
    if(!c.ok(0x367bd10,{c.a(0xc248780)}))return false;
    if(!c.ok(0x327c9b0,{c.a(0xc1e3dc8)}))return false;
    c.call(0x3278ac0);
    c.call(0x2af3960,{c.read<uint8_t>(0xc142f11)});
    c.callVirtual(app,0xf8,{app});
    c.call(0x2be8bc0,{c.read<uint64_t>(0x9fb1b28)});
    {uint8_t zero=0;std::memcpy(reinterpret_cast<void*>(app+0x910),&zero,1);}
    c.callVirtual(app,0x10,{app});
    {
        const uint32_t b=uint32_t(c.call(0x3074b00)),a=uint32_t(c.call(0x3074be0));
        const uint32_t r=uint32_t(c.callVirtual(app,0xd0,{app,a,b}));
        std::memcpy(reinterpret_cast<void*>(app+0x918),&r,4);
    }
    {
        const uint32_t b=uint32_t(c.call(0x3074b00)),a=uint32_t(c.call(0x3074be0));
        const uint32_t r=uint32_t(c.callVirtual(app,0xc8,{app,a,b}));
        std::memcpy(reinterpret_cast<void*>(app+0x914),&r,4);
    }
    // 373cb0's tail
    c.call(0x3676910,{app+0x920,0});
    c.call(0x1477860);
    return true;
}
}  // namespace tse
