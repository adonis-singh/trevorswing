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
uint8_t Rd8(uint64_t p) {uint8_t v;std::memcpy(&v,reinterpret_cast<const void*>(p),1);return v;}
struct Calls {
    Msm2Program& p;
    uint64_t base;
    const Msm2StepObserver* observer=nullptr;
    bool trace=std::getenv("TSE_MSM2_ENGINE_TRACE")!=nullptr;  // each step's rva on stderr
    uint64_t call(uint32_t rva,std::initializer_list<uint64_t> args={}) const {
        if(trace)std::fprintf(stderr,"[engine init] %x\n",rva);
        const uint64_t r=p.call(rva,args);
        observed(rva,args.size()?*args.begin():0);
        return r;
    }
    void observed(uint32_t rva,uint64_t rcx) const {if(observer&&*observer)(*observer)(rva,rcx);}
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

// The users system 9f97f00 as engine init's 2db8c50(c10f9c8) -> 2dba720 leaves it, built by the Game from 2dba720's own
// steps in its order: 2dba720 is never called (it starts with Steam 372770/372330 and the PSN PC SDK 43a4f00/43a5fb0;
// decision 2026-10-05). Left out of it: the distribution platform query (372770/372330, natively 1: Steam), the PSN PC
// SDK's init, its stack-local request tables and callback registrations (43a4f00, 43a5fb0, 43a47d0, 43a4ec0), and the
// Steam branch after the session slot (372330 then the platform object's vf30). One local user, user 0 (users+488).
// Checked against the shipped game's users system at game init 374b30 (tools/msm2/engine_init_oracle.py).
bool UsersSystem(const Calls& c) {
    const uint64_t users=c.a(0x9f97f00),user0=users+0x488;
    constexpr uint8_t kSteam=1;  // 2dba720's esi: the distribution platform 372330 answers natively (1: Steam)
    // 2db8ba0: the users' reset (2db9020) and each user's input mapping (29dd190 over the settings c145098..c1450ab)
    if(!c.ok(0x2db8ba0,{users}))return false;
    // the users system's own event handler 2dbb1f0 with context 0 in the first free slot (2dbaaea..2dbab64; 2db8e80
    // is the same registration): slot 2 after the two engine-init handlers (2bb1730, 2bafe90)
    if(c.call(0x2db8e80,{users,c.a(0x2dbb1f0),0})!=2)throw std::runtime_error("MSM2 users system: handler 2dbb1f0 not in slot 2");
    c.call(0x2a2dd80,{c.a(0x9f0d4c0),kSteam});
    // the session slot (2dbab80..2dbabc5): 4 with the setting c1450ac, else the first free slot of c95c000[0..3]
    const uint8_t fixed=c.read<uint8_t>(0xc1450ac);
    c.write<uint8_t>(0x9f97f00+0x148c,fixed);
    if(fixed)c.write<uint32_t>(0x9f97f00+0x1488,4);
    else {
        uint32_t slot=0;
        while(slot<4&&c.read<uint8_t>(0xc95c000+slot))++slot;
        if(slot<4) {c.write<uint8_t>(0xc95c000+slot,1);c.write<uint32_t>(0x9f97f00+0x1488,slot);}
    }
    c.write<uint8_t>(0x9f97f00+0x148d,0);
    // user 0 signed in (2dbb3e0: id and name through the platform's Steam user, "Player.<n>.<slot>") and added (2db9290)
    c.call(0x2dbb3e0,{users,user0});
    c.call(0x2db9290,{users,user0,1,0});
    uint32_t state;std::memcpy(&state,reinterpret_cast<const void*>(user0+0x394),4);
    if(!(state>>1&1)&&!c.call(0x2db8260,{users,user0,2})&&c.call(0x2db7c90,{users,user0,2}))c.call(0x2db9270,{user0,8});
    return true;
}

// 2a6b420's body, its calls in its order, with its tests of the settings (Engine/Render/Physics containers in the
// module's data) and its two stores. In place of 2db8c50(c10f9c8) at 2a6b794 (the users system's initialiser 2dba720,
// which runs Steam and the PSN PC SDK) the Game builds the users system (UsersSystem above). Left out:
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
    if(!UsersSystem(c))return false;
    if(!c.ok(0x2b3c420,{c.a(0xbd564c0),c.read<uint32_t>(0xc144bc4),c.read<uint32_t>(0xc144bc8)}))return false;
    if(!c.ok(0x2ce9f90,{c.a(0xc0bd340)}))return false;
    if(!c.ok(0x2bc54b0,{c.a(0x9f47170)}))return false;
    if(!c.ok(0x2bc7010,{c.a(0x9f47270)}))return false;
    if(!c.ok(0x28b2ad0))return false;
    c.call(0x2d2c090);  // Sound::Initialize (Wwise; its audio thread's output is the platform's WASAPI boundary)
    c.call(0x2adce30);
    c.call(0x2a2efb0,{c.a(0xbb50dc8)});
    c.call(0x2add590);
    // The UI init (2a479b0, left out above) pushes the UI's input context bd13070 onto each user's input stack: COGUI's
    // 436c1e0 -> 2a48b00 (MSM2's own code: 29dbe90 per user, no cohtml). The users' input stacks are read by game init
    // and the Actor path (29dd3a0, 29dfcf0, 29e05b0 on user+8 +24c..+270), so the Game runs this step where the UI init
    // runs (2a6b857, after 2add590: rendering and c143620 set).
    if(c.read<uint8_t>(0xc143620)&&c.read<uint8_t>(0xc144400))c.call(0x2a48b00);
    double interval=0;  // xmm1 of 2dad300: 52f5cb8 / 2c82a80(c0b28b0) in single precision, as a double; 0 without rendering
    uint8_t rendering=c.read<uint8_t>(0xc144400);
    if(rendering) {
        if(c.read<uint8_t>(0xc143620))rendering=c.read<uint8_t>(0xc144400);
        if(rendering) {
            const uint64_t none[4]={0,0,0,0};
            uint64_t xmm0;
            if(c.trace)std::fprintf(stderr,"[engine init] 2c82a80\n");
            program.call(0x2c82a80,{c.a(0xc0b28b0)},none,&xmm0);
            c.observed(0x2c82a80,c.a(0xc0b28b0));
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
        c.observed(0x2dad300,c.a(0xc10e640));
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
bool Msm2EngineInit(Msm2Program& program,const Msm2StepObserver& observer) {
    const Calls c{program,program.moduleBase(),&observer};
    const uint64_t app=program.application();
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
    // Game init's systems (35073b0 -> 2d74d50, each system's vf1) include the PSN universal data system (UDSSystem,
    // 2bbd110): it registers its users-event handler (2bb21a0: 2bb22f0 through 2db8e80), then asks Steam for the
    // distribution platform (372770/372330) and initialises the PSN PC SDK's NpUniversalDataSystem (43b43a0). PSN and
    // Steam are never run (scope decision): the Game runs its registration and leaves it as on its failure path
    // (+260 stays 0, so nothing later calls the PSN SDK through it). The shipped game logs no failure here.
    program.win32().setHook(0x2bbd110,[](Win32Call& h){h.win.callback(h.entryRsp,h.win.moduleBase()+0x2bb21a0,{h.arg(0)});});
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
void Msm2RunnerPostInit(Msm2Program& program) {
    const Calls c{program,program.moduleBase()};
    if(!c.read<uint8_t>(0xc144400))return;
    for(uint32_t i=0;i<4;++i) {
        const uint64_t input=c.call(0x2db88b0,{c.a(0xc10f9c8),i})+8;  // user i's input object
        c.call(0x29dbe90,{input,c.a(0xc1de6e0)});
        c.call(0x29dbf60,{input,i|0x40000,0});
        c.call(0x29dbf60,{input,i|0x50000,0});
        c.call(0x29dbf60,{input,((c.read<uint32_t>(0xc279b80)+i)&0xffff)|0x30000,i?2u:1u});
        c.call(0x29e0590,{input,c.read<uint64_t>(0xc1de710),c.a(0x839d508)});
    }
}

bool Msm2EngineFrame(Msm2Program& program) {
    const Calls c{program,program.moduleBase()};
    const uint64_t app=program.application();
    if(Rd8(app+0x8ac)) {
        const uint64_t world=c.call(0x2cde290);
        int32_t state=0;uint16_t pending=0;
        if(world) {std::memcpy(&state,reinterpret_cast<const void*>(world+0x98),4);std::memcpy(&pending,reinterpret_cast<const void*>(world+0x5c),2);}
        if(!world||(state<=1&&!pending)) {c.write<uint32_t>(0xc1b108c,1);return false;}
    }
    c.call(0x2af6620,{app});
    c.call(0x3073a80);
    // a frame limit from the settings (c142c24, c142c28 frames) asks the application to quit
    if(c.read<uint8_t>(0xc142c24)&&c.read<uint64_t>(0xbae7c78)>=c.read<uint32_t>(0xc142c28)&&!Rd8(app+0x8ac)) {
        const uint8_t one=1;const uint32_t zero=0;
        std::memcpy(reinterpret_cast<void*>(app+0x8ac),&one,1);std::memcpy(reinterpret_cast<void*>(app+0x8a8),&zero,4);
    }
    return true;
}

void Msm2SkipMovies(Msm2Program& program) {
    program.win32().setHook(0x2b69d50,[](Win32Call& h){
        const uint64_t slot=h.arg(1);
        const uint32_t none=0xffff;  // 2b69d7a's 0, then 2b6a253's word 0xffff
        std::memcpy(reinterpret_cast<void*>(slot),&none,4);
        h.ret(slot);
    });
    program.win32().setHook(0x2b69250,[](Win32Call& h){
        if(uint16_t(h.arg(1))!=0xffff)throw std::runtime_error("MSM2 movie player: the status of a slot it never opened");
        h.ret(3);
    });
}

int32_t Msm2GameMode(Msm2Program& program) {
    int32_t mode;std::memcpy(&mode,reinterpret_cast<const void*>(program.application()+0x900),4);
    return mode;
}

bool Msm2Continue(Msm2Program& program) {
    const Calls c{program,program.moduleBase()};
    if(Msm2GameMode(program)!=4)return false;
    const uint64_t save=c.a(0xb6c2a08);
    int32_t state;uint16_t queued;
    std::memcpy(&state,reinterpret_cast<const void*>(save+0x98),4);std::memcpy(&queued,reinterpret_cast<const void*>(save+0x5c),2);
    if(state!=1||queued)return false;  // the save system's slot scan (requests from the lobby) still running
    // the handler's first steps (d1a990..d1a9b3): the frontend's 4371c70 (the title UI, not run: Coherent UI is left
    // out), c337e0 on 9bd4b0, and the request time b69b7a8 = the game time c10e6f8 (GameLoadSystem's Gameplay state
    // 0x16 starts the unload when it sees it)
    c.call(0xc337e0,{c.a(0x9bd4b0)});
    c.write<uint64_t>(0xb69b7a8,c.read<uint64_t>(0xc10e6f8));
    const uint32_t slots=uint32_t(c.call(0x1614d70,{save}));
    if(slots==0)throw std::runtime_error("MSM2 Continue: no save slot in the program's save folder");
    if(slots!=1)throw std::runtime_error("MSM2 Continue: "+std::to_string(slots)+" save slots (the menu's choice of the latest, d1ae60, is not ported)");
    const uint64_t frame=program.callerFrame();
    const int32_t slot=int32_t(c.call(0x1614d30,{save})),alt=-1;
    std::memcpy(reinterpret_cast<void*>(frame),&slot,4);std::memcpy(reinterpret_cast<void*>(frame+8),&alt,4);
    const uint64_t info=c.call(0x1614d60,{save,frame});
    if(!c.read<uint8_t>(uint32_t(info+0x30-program.moduleBase())))throw std::runtime_error("MSM2 Continue: slot "+std::to_string(slot)+" has no save");
    if(uint32_t(c.call(0x14d34f0))!=uint32_t(c.call(0x3074690)))
        throw std::runtime_error("MSM2 Continue: the save's language differs (the menu's reload path 152af30/34cbcc0 is not ported)");
    std::fprintf(stderr,"MSM2 Continue: load slot %d\n",slot);
    c.call(0x16154f0,{save,frame,0,frame+8,0x80,uint64_t(int64_t(-1))});
    return true;
}
}  // namespace tse
