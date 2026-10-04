// Native fed690/fed6e0 with controlled callback/TLS-init/removal boundaries, using one real guest stack.
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <unistd.h>
#include <array>
#include <algorithm>
#include <string>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "../src/core/lifted/teb.h"
#include "tse/world_frame.h"
#include "tse/traffic.h"
#include "../src/core/lifted/runtime.h"
#include "../src/boot/boot.h"
#include "tse/world_boot.h"
#include "tse/ambient_audio.h"
#include "gta_dump.h"
#include "../src/boot/protection.h"
#include "../../tests/boot/protection_clock.h"
#include "../../tests/boot/protection_imports.h"
#include <memory>

extern "C" {
uint64_t entityNativeTarget=0,entityStackRsp=0,entityHostRsp=0;
uint64_t entityEntryReturnOffset=0,entityZoneTarget=0;
void entityZoneEntryBridge();
LiftCpu entityInputCpu{},entityOutputCpu{};
LiftCpu cycleServiceCpu{};
uint64_t cycleServiceSavedR11=0,cycleServiceTagAddress=0;
void cycleNativeService();void cycleNativeServiceBody();
struct alignas(16) EntityLeafEvent {LiftCpu cpu;uint64_t target;};
static_assert(sizeof(EntityLeafEvent)==400);
// Composed d8cb20 -> d902b0 -> d90100 emits more than 64 mandatory service calls.
std::array<EntityLeafEvent,256> entityLeafEvents{};
static_assert(entityLeafEvents.size()==256); // Keep the native logging bound below in sync.
uint64_t entityLeafCursor=0,entityLeafSavedR11=0,entityLeafTagAddress=0;
uint32_t entityLeafZeroTag=0;
uint64_t entityLeafSettings=0,entityLeafPlayer=0;
uint64_t entityLeafCalls=0,entityLeafReturn=0,entityLeafTouch=0;
uint64_t entityLeafCount=0,entityLeafCountAt=0;uint32_t entityLeafNewCount=0;
uint32_t entityLeafCountTag=0xe14fa0,entityLeafCountWidth=4;
uint64_t entityLeafLink=0,entityLeafLinkAt=0,entityLeafNewLink=0;
uint64_t entityLeafReturns=0;
uint64_t entityLeafMerge=0,entityLeafHeapHeader=0,entityLeafHeapNode=0;uint32_t entityLeafMergedCapacity=0;
uint16_t entityLeafHandleIndex=0;uint32_t entityLeafHandleToken=0;
uint64_t entityLeafPath=0;uint32_t entityLeafParseStatus=0;
uint64_t entityLeafTLSInit=0;uint32_t entityLeafTLSValue=0,entityLeafTLSClear=0;
uint64_t entityLeafPopulationLists=0,entityLeafPopulationStatus=0;
uint64_t entityLeafParsedPopulationLists=0;
alignas(16) std::array<uint32_t,4> entityLeafVector{};
void entityNativeLeaf();
static_assert(offsetof(LiftCpu,g)==256&&sizeof(LiftCpu)==384);
void entityCpuInvoke();
void __attribute__((ms_abi)) entityNativeRoot(uint32_t,uint64_t);
void __attribute__((ms_abi)) entityNativeCall();
uint64_t __attribute__((ms_abi)) entityNativeBody(uint64_t,uint64_t,uint64_t,uint64_t);
}
asm(".text\n"
    "entityNativeRoot:\n mov %rsp,entityHostRsp(%rip)\n mov entityStackRsp(%rip),%rsp\n"
    " lea entityNativeDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *entityNativeTarget(%rip)\n"
    "entityNativeDone:\n mov entityHostRsp(%rip),%rsp\n ret\n"
    "entityNativeCall:\n mov %rsp,%r9\n jmp entityNativeBody\n");
asm(".text\n.global entityZoneEntryBridge\nentityZoneEntryBridge:\n lea -0x48(%rsp),%rsp\n jmp *entityZoneTarget(%rip)\n");
asm(R"ASM(
.text
.global entityCpuInvoke
entityCpuInvoke:
push %rbx
push %rbp
push %r12
push %r13
push %r14
push %r15
mov %rsp,entityHostRsp(%rip)
movdqu entityInputCpu+0(%rip),%xmm0
movdqu entityInputCpu+16(%rip),%xmm1
movdqu entityInputCpu+32(%rip),%xmm2
movdqu entityInputCpu+48(%rip),%xmm3
movdqu entityInputCpu+64(%rip),%xmm4
movdqu entityInputCpu+80(%rip),%xmm5
movdqu entityInputCpu+96(%rip),%xmm6
movdqu entityInputCpu+112(%rip),%xmm7
movdqu entityInputCpu+128(%rip),%xmm8
movdqu entityInputCpu+144(%rip),%xmm9
movdqu entityInputCpu+160(%rip),%xmm10
movdqu entityInputCpu+176(%rip),%xmm11
movdqu entityInputCpu+192(%rip),%xmm12
movdqu entityInputCpu+208(%rip),%xmm13
movdqu entityInputCpu+224(%rip),%xmm14
movdqu entityInputCpu+240(%rip),%xmm15
mov entityInputCpu+256(%rip),%rax
mov entityInputCpu+264(%rip),%rcx
mov entityInputCpu+272(%rip),%rdx
mov entityInputCpu+280(%rip),%rbx
mov entityInputCpu+288(%rip),%rsp
mov entityInputCpu+296(%rip),%rbp
mov entityInputCpu+304(%rip),%rsi
mov entityInputCpu+312(%rip),%rdi
mov entityInputCpu+320(%rip),%r8
mov entityInputCpu+328(%rip),%r9
mov entityInputCpu+336(%rip),%r10
mov entityInputCpu+344(%rip),%r11
mov entityInputCpu+352(%rip),%r12
mov entityInputCpu+360(%rip),%r13
mov entityInputCpu+368(%rip),%r14
mov entityInputCpu+376(%rip),%r15
add entityEntryReturnOffset(%rip),%rsp
add $8,%rsp
call *entityNativeTarget(%rip)
movdqu %xmm0,entityOutputCpu+0(%rip)
movdqu %xmm1,entityOutputCpu+16(%rip)
movdqu %xmm2,entityOutputCpu+32(%rip)
movdqu %xmm3,entityOutputCpu+48(%rip)
movdqu %xmm4,entityOutputCpu+64(%rip)
movdqu %xmm5,entityOutputCpu+80(%rip)
movdqu %xmm6,entityOutputCpu+96(%rip)
movdqu %xmm7,entityOutputCpu+112(%rip)
movdqu %xmm8,entityOutputCpu+128(%rip)
movdqu %xmm9,entityOutputCpu+144(%rip)
movdqu %xmm10,entityOutputCpu+160(%rip)
movdqu %xmm11,entityOutputCpu+176(%rip)
movdqu %xmm12,entityOutputCpu+192(%rip)
movdqu %xmm13,entityOutputCpu+208(%rip)
movdqu %xmm14,entityOutputCpu+224(%rip)
movdqu %xmm15,entityOutputCpu+240(%rip)
mov %rax,entityOutputCpu+256(%rip)
mov %rcx,entityOutputCpu+264(%rip)
mov %rdx,entityOutputCpu+272(%rip)
mov %rbx,entityOutputCpu+280(%rip)
mov %rsp,entityOutputCpu+288(%rip)
mov %rbp,entityOutputCpu+296(%rip)
mov %rsi,entityOutputCpu+304(%rip)
mov %rdi,entityOutputCpu+312(%rip)
mov %r8,entityOutputCpu+320(%rip)
mov %r9,entityOutputCpu+328(%rip)
mov %r10,entityOutputCpu+336(%rip)
mov %r11,entityOutputCpu+344(%rip)
mov %r12,entityOutputCpu+352(%rip)
mov %r13,entityOutputCpu+360(%rip)
mov %r14,entityOutputCpu+368(%rip)
mov %r15,entityOutputCpu+376(%rip)
mov entityHostRsp(%rip),%rsp
pop %r15
pop %r14
pop %r13
pop %r12
pop %rbp
pop %rbx
ret
)ASM");
asm(R"ASM(
.text
.global entityNativeLeaf
entityNativeLeaf:
cmpq $256,entityLeafCalls(%rip)
jb 1f
ud2
1:
mov %r11,entityLeafSavedR11(%rip)
mov entityLeafCursor(%rip),%r11
movdqu %xmm0,0(%r11)
movdqu %xmm1,16(%r11)
movdqu %xmm2,32(%r11)
movdqu %xmm3,48(%r11)
movdqu %xmm4,64(%r11)
movdqu %xmm5,80(%r11)
movdqu %xmm6,96(%r11)
movdqu %xmm7,112(%r11)
movdqu %xmm8,128(%r11)
movdqu %xmm9,144(%r11)
movdqu %xmm10,160(%r11)
movdqu %xmm11,176(%r11)
movdqu %xmm12,192(%r11)
movdqu %xmm13,208(%r11)
movdqu %xmm14,224(%r11)
movdqu %xmm15,240(%r11)
mov %rax,256(%r11)
mov %rcx,264(%r11)
mov %rdx,272(%r11)
mov %rbx,280(%r11)
mov %rsp,288(%r11)
mov %rbp,296(%r11)
mov %rsi,304(%r11)
mov %rdi,312(%r11)
mov %r8,320(%r11)
mov %r9,328(%r11)
mov %r10,336(%r11)
mov %r12,352(%r11)
mov %r13,360(%r11)
mov %r14,368(%r11)
mov %r15,376(%r11)
mov entityLeafSavedR11(%rip),%rax
mov %rax,344(%r11)
mov entityLeafTagAddress(%rip),%rax
mov (%rax),%eax
mov %rax,384(%r11)
add $400,%r11
mov %r11,entityLeafCursor(%rip)
incq entityLeafCalls(%rip)
mov entityLeafSavedR11(%rip),%r11
mov entityLeafTouch(%rip),%rax
movb $0x3e,(%rax)
mov entityLeafTagAddress(%rip),%rax
mov (%rax),%eax
cmp entityLeafCountTag(%rip),%eax
jne entityNativeCountDone
mov entityLeafCount(%rip),%rax
test %rax,%rax
je entityNativeCountDone
mov entityLeafCalls(%rip),%rax
cmp entityLeafCountAt(%rip),%rax
jne entityNativeCountDone
mov entityLeafCount(%rip),%rax
mov entityLeafNewCount(%rip),%r11d
cmpl $2,entityLeafCountWidth(%rip)
je entityNativeCountWord
mov %r11d,(%rax)
jmp entityNativeCountRestore
entityNativeCountWord:
mov %r11w,(%rax)
entityNativeCountRestore:
mov entityLeafSavedR11(%rip),%r11
entityNativeCountDone:
mov entityLeafTagAddress(%rip),%rax
cmpl $0x15a180,(%rax)
jne entityNativeMergeDone
mov entityLeafMerge(%rip),%rax
test %rax,%rax
je entityNativeMergeDone
movw $1,0x18(%rax)
mov 0x10(%rax),%rax
mov entityLeafMergedCapacity(%rip),%r11d
mov %r11d,4(%rax)
mov entityLeafSavedR11(%rip),%r11
entityNativeMergeDone:
mov entityLeafLink(%rip),%rax
test %rax,%rax
je entityNativeLinkDone
mov entityLeafCalls(%rip),%rax
cmp entityLeafLinkAt(%rip),%rax
jne entityNativeLinkDone
mov entityLeafLink(%rip),%rax
mov entityLeafNewLink(%rip),%r11
mov %r11,(%rax)
mov entityLeafSavedR11(%rip),%r11
entityNativeLinkDone:
mov entityLeafTagAddress(%rip),%rax
cmpl $0x93b6e0,(%rax)
jne entityNativeHandleWriteCheck
movzwl entityLeafHandleIndex(%rip),%r11d
mov %r11w,(%r8)
mov entityLeafHandleToken(%rip),%r11d
mov %r11d,(%r9)
jmp entityNativeHandleDone
entityNativeHandleWriteCheck:
cmpl $0x93f550,(%rax)
jne entityNativeHandleDone
mov entityLeafHandleToken(%rip),%r11d
mov %r11w,2(%rcx)
entityNativeHandleDone:
mov entityLeafTagAddress(%rip),%rax
cmpl $0x102020,(%rax)
jne entityNativeParserStatus
mov entityLeafPath(%rip),%r11
mov %r11,(%rdx)
movb $0,8(%rdx)
jmp entityNativeParserDone
entityNativeParserStatus:
cmpl $0x938dc0,(%rax)
jne entityNativeParserDone
mov entityLeafParseStatus(%rip),%r11d
mov %r11b,0x10(%r9)
mov entityLeafParsedPopulationLists(%rip),%rax
test %rax,%rax
je entityNativeParserDone
mov (%r9),%r11
movdqu 0(%rax),%xmm0
movdqu %xmm0,0(%r11)
movdqu 16(%rax),%xmm0
movdqu %xmm0,16(%r11)
movdqu 32(%rax),%xmm0
movdqu %xmm0,32(%r11)
entityNativeParserDone:
mov entityLeafPopulationLists(%rip),%rax
test %rax,%rax
je entityNativePopulationDone
mov entityLeafTagAddress(%rip),%r11
cmpl $0xac68a0,(%r11)
jne entityNativePopulationDone
mov %rax,%r11
mov 0x28(%rsp),%rax
movdqu 0(%r11),%xmm0
movdqu %xmm0,0(%rax)
movdqu 16(%r11),%xmm0
movdqu %xmm0,16(%rax)
movdqu 32(%r11),%xmm0
movdqu %xmm0,32(%rax)
entityNativePopulationDone:
mov entityLeafTLSInit(%rip),%rax
test %rax,%rax
je entityNativeTLSDone
mov entityLeafTagAddress(%rip),%r11
cmpl $0x241a7bc,(%r11)
jne entityNativeTLSClear
mov entityLeafTLSValue(%rip),%r11d
mov %r11b,(%rax)
jmp entityNativeTLSDone
entityNativeTLSClear:
cmpl $0x1bb0,(%r11)
jne entityNativeTLSDone
cmpl $0,entityLeafTLSClear(%rip)
je entityNativeTLSDone
movb $0,(%rax)
entityNativeTLSDone:
mov entityLeafSavedR11(%rip),%r11
movdqu entityLeafVector(%rip),%xmm0
mov entityLeafTagAddress(%rip),%rax
mov (%rax),%eax
cmp entityLeafZeroTag(%rip),%eax
je entityNativeZeroReturn
cmp $0x4b9000,%eax
je entityNativeSettingsReturn
cmp $0xc3ed60,%eax
je entityNativePlayerReturn
cmp $0x18b0,%eax
jne entityNativeHeapNodeCheck
mov entityLeafHeapHeader(%rip),%rax
test %rax,%rax
jne entityNativeHeapReturn
jmp entityNativeReturnTable
entityNativeHeapNodeCheck:
cmp $0x18a0,%eax
jne entityNativeReturnTable
mov entityLeafHeapNode(%rip),%rax
test %rax,%rax
jne entityNativeHeapReturn
entityNativeReturnTable:
cmp $0x3201240,%eax
je entityNativeDefaultReturn
cmp $0x3201280,%eax
je entityNativeDefaultReturn
cmp $0xac68a0,%eax
jne entityNativeReturnTableLoad
mov entityLeafPopulationStatus(%rip),%rax
ret
entityNativeReturnTableLoad:
mov entityLeafReturns(%rip),%rax
test %rax,%rax
je entityNativeDefaultReturn
mov entityLeafCalls(%rip),%r11
dec %r11
mov (%rax,%r11,8),%rax
mov entityLeafSavedR11(%rip),%r11
ret
entityNativeDefaultReturn:
mov entityLeafReturn(%rip),%rax
entityNativeHeapReturn:
ret
entityNativeZeroReturn:
xor %eax,%eax
ret
entityNativeSettingsReturn:
mov entityLeafSettings(%rip),%rax
ret
entityNativePlayerReturn:
mov entityLeafPlayer(%rip),%rax
ret
)ASM");
asm(R"ASM(
 .text
.global cycleNativeService
cycleNativeService:
mov %r11,cycleServiceSavedR11(%rip)
movdqu %xmm0,cycleServiceCpu+0(%rip)
movdqu %xmm1,cycleServiceCpu+16(%rip)
movdqu %xmm2,cycleServiceCpu+32(%rip)
movdqu %xmm3,cycleServiceCpu+48(%rip)
movdqu %xmm4,cycleServiceCpu+64(%rip)
movdqu %xmm5,cycleServiceCpu+80(%rip)
movdqu %xmm6,cycleServiceCpu+96(%rip)
movdqu %xmm7,cycleServiceCpu+112(%rip)
movdqu %xmm8,cycleServiceCpu+128(%rip)
movdqu %xmm9,cycleServiceCpu+144(%rip)
movdqu %xmm10,cycleServiceCpu+160(%rip)
movdqu %xmm11,cycleServiceCpu+176(%rip)
movdqu %xmm12,cycleServiceCpu+192(%rip)
movdqu %xmm13,cycleServiceCpu+208(%rip)
movdqu %xmm14,cycleServiceCpu+224(%rip)
movdqu %xmm15,cycleServiceCpu+240(%rip)
mov %rax,cycleServiceCpu+256(%rip)
mov %rcx,cycleServiceCpu+264(%rip)
mov %rdx,cycleServiceCpu+272(%rip)
mov %rbx,cycleServiceCpu+280(%rip)
mov %rsp,cycleServiceCpu+288(%rip)
mov %rbp,cycleServiceCpu+296(%rip)
mov %rsi,cycleServiceCpu+304(%rip)
mov %rdi,cycleServiceCpu+312(%rip)
mov %r8,cycleServiceCpu+320(%rip)
mov %r9,cycleServiceCpu+328(%rip)
mov %r10,cycleServiceCpu+336(%rip)
mov %r12,cycleServiceCpu+352(%rip)
mov %r13,cycleServiceCpu+360(%rip)
mov %r14,cycleServiceCpu+368(%rip)
mov %r15,cycleServiceCpu+376(%rip)
mov cycleServiceSavedR11(%rip),%r11
mov %r11,cycleServiceCpu+344(%rip)
mov entityHostRsp(%rip),%rsp
and $-16,%rsp
call cycleNativeServiceBody
movdqu cycleServiceCpu+0(%rip),%xmm0
movdqu cycleServiceCpu+16(%rip),%xmm1
movdqu cycleServiceCpu+32(%rip),%xmm2
movdqu cycleServiceCpu+48(%rip),%xmm3
movdqu cycleServiceCpu+64(%rip),%xmm4
movdqu cycleServiceCpu+80(%rip),%xmm5
movdqu cycleServiceCpu+96(%rip),%xmm6
movdqu cycleServiceCpu+112(%rip),%xmm7
movdqu cycleServiceCpu+128(%rip),%xmm8
movdqu cycleServiceCpu+144(%rip),%xmm9
movdqu cycleServiceCpu+160(%rip),%xmm10
movdqu cycleServiceCpu+176(%rip),%xmm11
movdqu cycleServiceCpu+192(%rip),%xmm12
movdqu cycleServiceCpu+208(%rip),%xmm13
movdqu cycleServiceCpu+224(%rip),%xmm14
movdqu cycleServiceCpu+240(%rip),%xmm15
mov cycleServiceCpu+256(%rip),%rax
mov cycleServiceCpu+264(%rip),%rcx
mov cycleServiceCpu+272(%rip),%rdx
mov cycleServiceCpu+280(%rip),%rbx
mov cycleServiceCpu+288(%rip),%rsp
mov cycleServiceCpu+296(%rip),%rbp
mov cycleServiceCpu+304(%rip),%rsi
mov cycleServiceCpu+312(%rip),%rdi
mov cycleServiceCpu+320(%rip),%r8
mov cycleServiceCpu+328(%rip),%r9
mov cycleServiceCpu+336(%rip),%r10
mov cycleServiceCpu+344(%rip),%r11
mov cycleServiceCpu+352(%rip),%r12
mov cycleServiceCpu+360(%rip),%r13
mov cycleServiceCpu+368(%rip),%r14
mov cycleServiceCpu+376(%rip),%r15
ret
)ASM");
tse::traffic::TrafficServices* cycleOracleServices=nullptr;
extern "C" void cycleNativeServiceBody() {
    if(!cycleOracleServices)std::abort();
    const auto tag=rd<uint32_t>(cycleServiceTagAddress);
    cycleOracleServices->call(cycleServiceCpu,G(tag),tag==0x5122784);
}
namespace {
uint64_t base;
uint8_t* oracleTls=gTlsBlock;
struct Event {uint64_t target,a,b,c,depth,after;bool operator==(const Event&) const=default;};
struct Services:tse::traffic::ControlServices {
    std::vector<Event> events;unsigned scenario=0,updates=0,inits=0,removals=0;
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t=0,uint32_t=0) override {
        const auto after=rd<uint64_t>(rsp)-base;
        if(target==base+0x241a7bc)a=b=c=0;
        else if(after==0xfed7b1)c=0; // entity callback has RCX/RDX only
        events.push_back({target,a,b,c,entityStackRsp-rsp,after});
        if(target==base+0x241a7bc) {oracleTls[0x638]=1;++inits;return 0;}
        if(after==0xfed7b1) {
            ++updates;
            if(scenario&4)wr<int32_t>(base+0x4454468,1+int32_t(updates%8));
            const auto index=unsigned((a-0x10000)/16);
            if((scenario&8)&&index<31)wr<uint32_t>(base+0x444b238+24*(index+1),0xffffffff);
            if(scenario&16)oracleTls[0x638]=0;
            if(const auto desc=rd<uint64_t>(base+0x4454570);desc && (oracleTls[0x590]&1)) {
                const auto n=rd<uint16_t>(desc+8);
                if(n<4) {wr<uint64_t>(rd<uint64_t>(desc)+8*n,a);wr<uint16_t>(desc+8,n+1);}
            }
            if((scenario&32)&&updates==2)oracleTls[0x590]&=~1;
        } else if(target==base+0xfed410) {
            ++removals;
            if((scenario&64)&&removals==1)wr<uint64_t>(entityStackRsp-0x3108+8,0xbeef1234);
        }
        return 0;
    }
};
Services* active;
#ifdef TSE_BOOT_WORLD_FRAME
Services* bootActive;
#endif
void patch(uint64_t at,uint64_t target,bool tag=false) {
    auto* p=(uint8_t*)at;
    if(tag) {p[0]=0x49;p[1]=0xb8;wr<uint64_t>(at+2,at);p+=10;at+=10;}
    p[0]=0x48;p[1]=0xb8;wr<uint64_t>(at+2,target);p[10]=0xff;p[11]=0xe0;
}
}
extern "C" uint64_t __attribute__((ms_abi)) entityNativeBody(uint64_t a,uint64_t b,uint64_t tag,uint64_t rsp) {
    const auto after=rd<uint64_t>(rsp)-base;
    if(after==0xfed72d||after==0xfed7e2)return active->call(rsp,base+0x241a7bc);
    if(after==0xfed835)return active->call(rsp,base+0xfed410,a,b,tag);
    if(after==0xfed7b1)return active->call(rsp,tag,a,b);
    std::fprintf(stderr,"unknown entity call return%llx\n",(unsigned long long)after);std::exit(2);
}
uint64_t G(uint64_t rva) {return base+rva;}
uint64_t liftCode(uint64_t p) {return p-base;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"unexpected lifted call %llx -> %llx\n",(unsigned long long)site,(unsigned long long)target);std::exit(2);
}
[[noreturn]] void liftUnreached(uint64_t rva) {liftBadTarget(rva,0);}
namespace {
int registrationOracle() {
    // Neither original leaf is patched; compare every CPU lane and the table plus neighboring globals.
    std::array<uint8_t,0x74> clearCode{};std::array<uint8_t,0x40> registerCode{};
    std::memcpy(clearCode.data(),(void*)G(0xfed200),clearCode.size());
    std::memcpy(registerCode.data(),(void*)G(0xfed280),registerCode.size());
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::array<uint8_t,0x140> before{},expected{};
    const auto tableSpan=G(0x4454460);
    std::mt19937_64 random(0xfed200fed280ull);
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#else
    struct Remaining final:tse::traffic::ControlServices {
        uint64_t call(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint32_t) final {std::abort();}
    } remaining;
    tse::traffic::NativeWorldServices router(remaining);
#endif
    uint64_t bad=0,checks=0,zero=0,clear=0;
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& b:before)b=uint8_t(random());
        std::memcpy((void*)tableSpan,before.data(),before.size());
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        for(auto& b:stack)b=uint8_t(random());const auto stackBefore=stack;
        const bool initialize=trial%5==0;clear+=initialize;
        uint32_t mask=trial%3?1u<<(trial%32):uint32_t(random());
        if(trial%97==0)mask=0;
        if(trial%101==0)mask=0xffffffff;
        zero+=!initialize&&mask==0;
        entityInputCpu.g[1]=(random()&0xffffffff00000000ull)|mask;
        entityInputCpu.g[2]=trial%11?random():0;
        entityInputCpu.g[4]=rsp;
        entityNativeTarget=G(initialize?0xfed200:0xfed280);
        entityCpuInvoke();
        entityOutputCpu.g[4]-=8; // native RET popped the entry slot; dispatcher API retains entry RSP.
        std::memcpy(expected.data(),(void*)tableSpan,expected.size());
        const auto expectedStack=stack;stack=stackBefore;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        std::memcpy((void*)tableSpan,before.data(),before.size());
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);
        std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        if(initialize)tse::traffic::InitializeEntityCallbacks(cpu);
        else tse::traffic::RegisterEntityCallback(cpu);
#endif
        const bool state=!std::memcmp(expected.data(),(void*)tableSpan,expected.size());
        const bool cpuSame=!std::memcmp(&entityOutputCpu,&cpu,sizeof cpu);
        const bool stackSame=stack==expectedStack;
        bool routed=true;
#ifndef TSE_BOOT_WORLD_FRAME
        std::memcpy((void*)tableSpan,before.data(),before.size());
        const auto result=router.call(rsp,entityNativeTarget,entityInputCpu.g[1],entityInputCpu.g[2]);
        routed=!std::memcmp(expected.data(),(void*)tableSpan,expected.size()) &&
            (initialize||result==entityOutputCpu.g[0]);
        ++checks;
#endif
        checks+=3;
        if((!state||!cpuSame||!stackSame||!routed)&&bad++<8)
            std::printf("registration case%u init%d mask%x state%d CPU%d stack%d route%d\n",trial,initialize,mask,state,cpuSame,stackSame,routed);
    }
    if(std::memcmp(clearCode.data(),(void*)G(0xfed200),clearCode.size()) ||
       std::memcmp(registerCode.data(),(void*)G(0xfed280),registerCode.size()))return 2;
    std::printf("%sentity registration100000 cases/%llu clears/%llu zero-mask writes/%llu CPU+table+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct+router: ",
#endif
        (unsigned long long)clear,(unsigned long long)zero,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}
int populationCountOracle() {
    std::array<uint8_t,0xe4> code{};std::memcpy(code.data(),(void*)G(0xd8d160),code.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x30> pool{};std::array<uint8_t,16> bitmap{};
        std::array<std::array<uint8_t,0x1500>,16> peds{};
    } heap;
    std::memset(&heap,0xa5,sizeof heap);
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Span {uint32_t rva;std::array<uint8_t,32> before{},expected{};};
    std::array<Span,4> spans{{{0x2e97260},{0x4352900},{0x4352980},{0x434a918}}};
    std::mt19937_64 random(0xd8d160435290cull);
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#else
    struct Remaining final:tse::traffic::ControlServices {
        uint64_t call(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint32_t) final {std::abort();}
    } remaining;
    tse::traffic::NativeWorldServices router(remaining);
#endif
    uint64_t checks=0,bad=0,active=0,counted=0,backwards=0,empty=0;
    for(unsigned trial=0;trial<20000;++trial) {
        for(auto& span:spans) {
            for(auto& b:span.before)b=uint8_t(random());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        const uint32_t periods[]={0,1,1999,2000,2001,0x7fffffff,0x80000000,0xffffffff,uint32_t(random())};
        const auto elapsed=periods[trial%std::size(periods)],now=uint32_t(random());
        active+=elapsed>=2000;
        wr<uint32_t>(G(0x2e97268),now);wr<uint32_t>(G(0x4352990),now-elapsed);
        const auto pool=reinterpret_cast<uint64_t>(heap.pool.data());
        const bool reverse=trial&1;backwards+=reverse;
        const int32_t stride=trial%19?int32_t(reverse?-0x1500:0x1500):0;
        const uint64_t objects=reinterpret_cast<uint64_t>(heap.peds[reverse?15:0].data());
        const auto n=trial%17;empty+=n==0;
        wr<uint64_t>(pool+8,objects);wr<uint64_t>(pool+0x10,reinterpret_cast<uint64_t>(heap.bitmap.data()));
        wr<int32_t>(pool+0x18,n);wr<int32_t>(pool+0x1c,stride);
        for(unsigned i=0;i<16;++i) {
            heap.bitmap[i]=uint8_t(random());heap.peds[i][0x1091]=uint8_t(random());heap.peds[i][0x14b9]=uint8_t(random());
        }
        const auto key=std::rotl(random(),30);
        wr<uint64_t>(G(0x434a930),std::rotr(key,30));
        wr<uint64_t>(G(0x434a928),std::rotr(std::rotr(~pool,int((key&31)+2)),32)^key);
        wr<uint8_t>(G(0x434a920),uint8_t(random())|1);
        // Native never reads the pool on cached calls; a missing validity bit is safe only on that path.
        if(elapsed<2000&&trial%3==0)wr<uint8_t>(G(0x434a920),0);
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[4]=rsp;entityNativeTarget=G(0xd8d160);
        stack.fill(0xa5);
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        counted+=elapsed>=2000?entityOutputCpu.g[0]:0;
        const auto expectedStack=stack;const auto expectedHeap=heap;
        for(auto& span:spans) {
            std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        stack.fill(0xa5);std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);
        std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::PopulationPedCount(cpu);
#endif
        bool same=!std::memcmp(&entityOutputCpu,&cpu,sizeof cpu);++checks;
        same&=std::memcmp(&heap,&expectedHeap,sizeof heap)==0;++checks;
        same&=stack==expectedStack;++checks;
        for(const auto& span:spans) {same&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());++checks;}
#ifndef TSE_BOOT_WORLD_FRAME
        for(const auto& span:spans)std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        same&=router.call(rsp,entityNativeTarget)==entityOutputCpu.g[0];
        for(const auto& span:spans)same&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());
        ++checks;
#endif
        if(!same&&bad++<8)std::printf("population count case%u elapsed%u slots%u stride%d differ\n",trial,elapsed,n,stride);
    }
    if(!counted||std::memcmp(code.data(),(void*)G(0xd8d160),code.size()))return 2;
    std::printf("%spopulation-count20000 cases/%llu scans/%llu counted/%llu reverse/%llu empty/%llu fullCPU+heap+global+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct+router: ",
#endif
        (unsigned long long)active,(unsigned long long)counted,(unsigned long long)backwards,(unsigned long long)empty,
        (unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Existing dd2140 bodies are unchanged. These two native early gates isolate the new fullCPU ABI
// and boot route; retained traffic/ProcessControl replays cover the traced active body separately.
int vehicleAiRegistersOracle() {
    std::array<uint8_t,0x200> code{};std::memcpy(code.data(),(void*)G(0xdd2140),code.size());
    alignas(16) std::array<uint8_t,0xa00> vehicle{};
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#endif
    std::mt19937_64 random(0xdd2140c7f560ull);
    uint64_t checks=0,bad=0,globalGate=0,vehicleGate=0;
    entityNativeTarget=G(0xdd2140);
    for(unsigned trial=0;trial<100000;++trial) {
        const bool modeGate=trial&1;
        const auto mode=modeGate?2u:(uint32_t(random())|0x80000000u);
        wr<uint32_t>(G(0x3e31acc),mode);
        for(auto& b:vehicle)b=uint8_t(random());vehicle[0x98b]|=0x20;
        for(auto& b:stack)b=uint8_t(random());const auto stackBefore=stack;
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        // Mode2 must not dereference RCX; the other gate requires the actual native flag byte.
        entityInputCpu.g[1]=modeGate?random():reinterpret_cast<uint64_t>(vehicle.data());
        entityInputCpu.g[4]=rsp;
        const auto vehicleBefore=vehicle;
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;
        vehicle=vehicleBefore;stack=stackBefore;
        // Original CALL wrote the host return slot; the abstract dispatcher enters at that same slot.
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::VehicleAIStep(cpu);
#endif
        const bool registersSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu);
        const bool stackSame=stack==expectedStack;
        const bool stateSame=vehicle==vehicleBefore&&rd<uint32_t>(G(0x3e31acc))==mode;
        checks+=3;globalGate+=modeGate;vehicleGate+=!modeGate;
        if((!registersSame||!stackSame||!stateSame)&&bad++<8)
            std::printf("vehicle AI ABI case%u modeGate%d CPU%d stack%d state%d\n",trial,modeGate,registersSame,stackSame,stateSame);
    }
    if(std::memcmp(code.data(),(void*)G(0xdd2140),code.size()))return 2;
    std::printf("%svehicle AI fullCPU ABI100000 cases/%llu global gates/%llu vehicle gates/%llu CPU+stack+state checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)globalGate,(unsigned long long)vehicleGate,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}

int populationFlagsOracle() {
    std::array<uint8_t,21> original{};std::memcpy(original.data(),(void*)G(0x1332470),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0xe0> owner{};std::array<uint64_t,2> link{};
        std::array<uint8_t,32*0x70> entries{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::mt19937_64 random(0x1332470d8cd20ull);uint64_t checks=0,bad=0;
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#endif
    entityNativeTarget=G(0x1332470);
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& b:heap.owner)b=uint8_t(random());heap.link[1]=random();
        for(unsigned i=0;i<32;++i)wr<uint32_t>(reinterpret_cast<uint64_t>(heap.entries.data())+0x70*i+0x4c,uint32_t(random()));
        wr<uint64_t>(reinterpret_cast<uint64_t>(heap.owner.data())+0xd0,reinterpret_cast<uint64_t>(heap.link.data()));
        heap.link[0]=reinterpret_cast<uint64_t>(heap.entries.data());const auto beforeHeap=heap;
        for(auto& b:stack)b=uint8_t(random());const auto beforeStack=stack;
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[1]=reinterpret_cast<uint64_t>(heap.owner.data());entityInputCpu.g[4]=rsp;
        entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|(trial%32);
        entityCpuInvoke();entityOutputCpu.g[4]-=8;const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;
        const bool nativeHeapSame=!std::memcmp(&heap,&beforeHeap,sizeof heap);stack=beforeStack;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::PopulationEntryFlags(cpu);
#endif
        const bool cpuSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu),stackSame=stack==expectedStack;
        const bool heapSame=nativeHeapSame&&!std::memcmp(&heap,&beforeHeap,sizeof heap);checks+=3;
        if((!cpuSame||!stackSame||!heapSame)&&bad++<8)
            std::printf("population flags%u CPU%d heap%d stack%d\n",trial,cpuSame,heapSame,stackSame);
    }
    if(std::memcmp(original.data(),(void*)G(0x1332470),original.size()))return 2;
    std::printf("%spopulation flags100000 cases/%llu fullCPU+heap+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native d8cd20 keeps original13b9040 interpolation,13d37b0 getter and1332470 entry flags.
int populationTuningOracle() {
    std::array<uint8_t,1085> original{};std::memcpy(original.data(),(void*)G(0xd8cd20),original.size());
    std::array<uint8_t,21> flagsOriginal{};std::memcpy(flagsOriginal.data(),(void*)G(0x1332470),flagsOriginal.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x40> config{},params{};std::array<uint8_t,0xb0> settings{};
        std::array<uint8_t,0x10> zone{};std::array<uint8_t,0x40> manager{},node{};
        std::array<uint8_t,0xc0> player{};std::array<uint8_t,16> effect{};
        std::array<uint8_t,0xe0> entryOwner{};std::array<uint64_t,1> entryLink{};
        std::array<uint8_t,4*0x70> entries{};
    } heap;
    alignas(16) std::array<uint8_t,8192> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const auto sqrtLeaf=G(0x3200400);
    for(unsigned i=0;i<24;++i)if(rd<uint8_t>(sqrtLeaf+i))return 2;
    const std::array<uint32_t,3> tags{0x4b9000,0xc3ed60,0x51226fc};
    for(const auto tag:tags) {
        const auto at=tag==0x51226fc?sqrtLeaf:G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    wr<uint64_t>(G(0x51226fc),sqrtLeaf);
    entityLeafSettings=reinterpret_cast<uint64_t>(heap.settings.data());entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(rva==0x13b9040&&!import) {tse::traffic::PopulationConfigInit(cpu,target);return;}
            if(rva==0x1332470&&!import) {tse::traffic::PopulationEntryFlags(cpu);return;}
            if(rva==0x13d37b0&&!import) {
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(import!=(rva==0x51226fc) || (rva!=0x4b9000&&rva!=0xc3ed60&&rva!=0x51226fc))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            cpu.g[0]=rva==0x4b9000?entityLeafSettings:rva==0xc3ed60?entityLeafPlayer:entityLeafReturn;
            std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#endif
    tse::traffic::TrafficServiceScope services(service);
    struct Span {uint32_t rva;std::vector<uint8_t> before,expected;};
    std::vector<Span> spans;
    for(const auto [rva,size]:std::array<std::pair<uint32_t,unsigned>,14>{{
        {0x43528f0,0x30},{0x2e96fb0,8},{0x47125b4,4},{0x42eab78,8},{0x28ba990,4},
        {0x29cb211,1},{0x434d180,0x18},{0x28c22f0,0x14},{0x28c2320,4},{0x28c23bc,4},
        {0x29caf38,4},{0x472daa0,1},{0x2e97518,4},{0x29c8818,8}}})spans.push_back({rva,std::vector<uint8_t>(size),std::vector<uint8_t>(size)});
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));wr<uint32_t>(G(0x2e97518),7);
    unsigned long oldGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    tse::NativeTebScope actual(gTeb);
    const uint32_t floats[]={0,0x80000000,1,0x3f000000,0x3f800000,0x40800000,0xbf800000,0x7f800000,0x7fc12345};
    const uint32_t counts[]={0,7,8,23,24,0x7fffffff,0x80000000,0xffffffff};
    std::mt19937_64 random(0xd8cd204352900ull);
    uint64_t checks=0,bad=0,calls=0,absent=0,imports=0,positive=0;
    entityNativeTarget=G(0xd8cd20);
    for(unsigned trial=0;trial<50000;++trial) {
        for(auto& b:heap.config)b=uint8_t(random());for(auto& b:heap.params)b=uint8_t(random());
        for(auto& b:heap.settings)b=uint8_t(random());for(auto& b:heap.zone)b=uint8_t(random());
        const auto config=reinterpret_cast<uint64_t>(heap.config.data()),zone=reinterpret_cast<uint64_t>(heap.zone.data());
        const bool noZone=trial%7==0;absent+=noZone;
        wr<uint64_t>(G(0x43528f0),noZone?0:zone);wr<uint64_t>(G(0x2e96fb0),config);
        wr<uint64_t>(config+0x18,reinterpret_cast<uint64_t>(heap.params.data()));
        for(const auto offset:{0x20u,0x24u,0x28u,0x2cu,0x30u,0x34u})
            wr<uint32_t>(reinterpret_cast<uint64_t>(heap.params.data())+offset,trial%5?uint32_t(random()%10000):uint32_t(random()));
        wr<uint32_t>(entityLeafSettings+0xa8,floats[trial%std::size(floats)]);
        wr<uint32_t>(G(0x47125b4),floats[(trial/9)%std::size(floats)]);
        wr<uint64_t>(G(0x42eab78),trial%5?reinterpret_cast<uint64_t>(heap.manager.data()):0);
        wr<uint64_t>(reinterpret_cast<uint64_t>(heap.manager.data())+0x30,trial%3?reinterpret_cast<uint64_t>(heap.node.data()):0);
        wr<uint64_t>(reinterpret_cast<uint64_t>(heap.node.data())+0x20,reinterpret_cast<uint64_t>(heap.entryOwner.data()));
        wr<uint64_t>(reinterpret_cast<uint64_t>(heap.entryOwner.data())+0xd0,reinterpret_cast<uint64_t>(heap.entryLink.data()));
        heap.entryLink[0]=reinterpret_cast<uint64_t>(heap.entries.data());
        for(auto& b:heap.entries)b=uint8_t(random());
        wr<int32_t>(G(0x28ba990),int32_t(trial%5)-2);
        entityLeafPlayer=trial%5?reinterpret_cast<uint64_t>(heap.player.data()):0;
        wr<uint32_t>(reinterpret_cast<uint64_t>(heap.player.data())+0xb8,trial%9);
        wr<uint8_t>(G(0x29cb211),uint8_t(random()));
        for(const auto rva:{0x434d184u,0x434d18cu,0x434d194u})wr<uint32_t>(G(rva),trial%3?uint32_t(random()%20):uint32_t(random()));
        wr<uint32_t>(G(0x435290c),counts[trial%std::size(counts)]);
        for(const auto rva:{0x28c22f0u,0x28c22f4u,0x28c2300u,0x28c2320u,0x28c23bcu})wr<uint32_t>(G(rva),floats[(trial/81)%std::size(floats)]);
        wr<int32_t>(G(0x29caf38),-1);wr<int32_t>(reinterpret_cast<uint64_t>(gTlsBlock)+0x634,0);
        wr<uint8_t>(G(0x472daa0),uint8_t(random()));
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[4]=rsp;entityLeafReturn=random();for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityLeafVector[0]=floats[(trial/729)%std::size(floats)];entityLeafCalls=0;entityLeafEvents={};
        entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());stack.fill(0xa5);
        const auto beforeHeap=heap;entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;
        const auto expectedStack=stack;const auto expectedEvents=entityLeafEvents;
        const auto expectedCalls=entityLeafCalls;
        for(auto& span:spans) {std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());}
        heap=beforeHeap;stack.fill(0xa5);
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::PopulationTuning(cpu);
#endif
        const bool cpuSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu),heapSame=!std::memcmp(&expectedHeap,&heap,sizeof heap),stackSame=stack==expectedStack;
        bool globalsSame=true,eventsSame=service.events.size()==expectedCalls;
        for(const auto& span:spans)globalsSame&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());
        if(expectedCalls>expectedEvents.size())return 2;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i) {
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
            imports+=service.events[i].target==0x51226fc;
        }
        calls+=expectedCalls;positive+=rd<int32_t>(G(0x4352900))>0||rd<int32_t>(G(0x4352904))>0||rd<int32_t>(G(0x4352908))>0;checks+=5;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("population tuning%u CPU%d heap%d stack%d globals%d events%d\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);
    if(std::memcmp(original.data(),(void*)G(0xd8cd20),original.size()))return 2;
    if(std::memcmp(flagsOriginal.data(),(void*)G(0x1332470),flagsOriginal.size()))return 2;
    std::printf("%spopulation tuning50000 cases/%llu calls/%llu nullzones/%llu sqrt imports/%llu positive budgets/%llu CPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)calls,(unsigned long long)absent,(unsigned long long)imports,(unsigned long long)positive,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native d8cb20 descriptor scan and model-list traversal; parser/model/reset leaves are controlled.
int populationResourceOracle(bool actualQuery=false,bool actualFlags=false,bool actualParser=false,bool actualContext=false,bool actualCache=false,bool actualApplication=false,bool actualHash=false) {
    std::array<uint8_t,313> original{};std::memcpy(original.data(),(void*)G(0xd8cb20),original.size());
    struct alignas(16) Heap {
        std::array<std::array<uint8_t,0x100>,2> headers{};
        std::array<std::array<uint8_t,0xa8>,16> records{};
        std::array<std::array<uint32_t,16>,2> models{};
        std::array<uint8_t,0x100> modelResult{};std::array<uint8_t,16> effect{};
        std::array<std::array<uint8_t,0x30>,2> treeHeads{};
        std::array<std::array<uint8_t,0x30>,16> treeNodes{};
        std::array<uint8_t,128> allocatedFlags{};std::array<std::array<uint8_t,32>,16> flagRecords{};
    } heap;
    // New cache mode has room for native appends; previous fixture layout/random inputs stay unchanged.
    std::array<std::array<uint32_t,64>,2> cacheModels{};
    // Required parser/lookup providers supply valid native banks only in this complete-caller fixture.
    struct alignas(16) Bank {
        std::array<uint8_t,48> parsed{},source{};
        std::array<std::array<std::array<uint8_t,32>,64>,2> records{};
        std::array<std::array<uint8_t,32>,2> sourceRecords{};
        std::array<uint32_t,64> ids{},sourceIds{};
        std::array<uint8_t,32> allocator{};std::array<uint8_t,96> vtable{};
    } bank{};
    constexpr uint32_t allocatorFree=0x32012c0;
    std::array<std::vector<uint8_t>,6> applicationOriginal;
    constexpr std::array<uint32_t,6> applicationRoots{0xd8c030,0xdadfa0,0xdae240,0xd8a890,0xd8bf00,0x18d0};
    constexpr std::array<size_t,6> applicationLengths{1205,667,413,301,301,97};
    if(actualApplication)for(unsigned i=0;i<applicationRoots.size();++i) {
        applicationOriginal[i].resize(applicationLengths[i]);std::memcpy(applicationOriginal[i].data(),(void*)G(applicationRoots[i]),applicationLengths[i]);
    }
    const auto models0=actualCache?reinterpret_cast<uint64_t>(cacheModels[0].data()):reinterpret_cast<uint64_t>(heap.models[0].data());
    const auto models1=actualCache?reinterpret_cast<uint64_t>(cacheModels[1].data()):reinterpret_cast<uint64_t>(heap.models[1].data());
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    std::array<uint8_t,97> queryOriginal{};
    if(actualQuery)std::memcpy(queryOriginal.data(),(void*)G(0xc10830),queryOriginal.size());
    std::array<uint8_t,199> contextOriginal{};
    if(actualContext)std::memcpy(contextOriginal.data(),(void*)G(0x939940),contextOriginal.size());
    std::array<uint8_t,92> parserOriginal{};
    if(actualParser)std::memcpy(parserOriginal.data(),(void*)G(0x9398e0),parserOriginal.size());
    std::array<uint8_t,426> flagsOriginal{};
    if(actualFlags)std::memcpy(flagsOriginal.data(),(void*)G(0xd90100),flagsOriginal.size());
    std::array<uint8_t,15> hashOriginal{};std::array<uint8_t,139> algorithmOriginal{};
    if(actualHash) {std::memcpy(hashOriginal.data(),(void*)G(0xaa3e60),hashOriginal.size());std::memcpy(algorithmOriginal.data(),(void*)G(0x11a530),algorithmOriginal.size());}
    std::array<uint8_t,623> cacheOriginal{};std::array<uint8_t,25> getterOriginal{};
    if(actualCache) {std::memcpy(cacheOriginal.data(),(void*)G(0xd902b0),cacheOriginal.size());std::memcpy(getterOriginal.data(),(void*)G(0xaa4680),getterOriginal.size());}
    std::vector<uint32_t> leaves{0x4d50b0};
    if(!actualApplication)leaves.push_back(0xd8bf00);
    if(actualCache) {if(!actualApplication)leaves.push_back(0xd8c030);if(!actualHash)leaves.push_back(0x3201280);}else leaves.push_back(0xd902b0);
    if(actualApplication) {leaves.push_back(0xac68a0);leaves.push_back(allocatorFree);}
    if(actualContext) {leaves.push_back(0x241a7bc);leaves.push_back(0x1bb0);}else leaves.push_back(0x939940);
    if(actualParser) {leaves.push_back(0x102020);leaves.push_back(0x938dc0);}else leaves.push_back(0x9398e0);
    if(actualFlags) {leaves.push_back(0x18b0);if(!actualApplication)leaves.push_back(0x18d0);}else leaves.push_back(0xd90100);
    if(!actualQuery)leaves.push_back(0xc10830);
    for(const auto tag:leaves) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    entityLeafReturn=reinterpret_cast<uint64_t>(heap.modelResult.data());
    entityLeafHeapHeader=actualFlags?reinterpret_cast<uint64_t>(heap.allocatedFlags.data()):0;
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;bool actualQuery=false,actualFlags=false,actualParser=false,actualContext=false,actualCache=false,actualApplication=false;uint64_t queries=0,flags=0,parsers=0,contexts=0,caches=0,getters=0,applications=0,resets=0,freeWrappers=0,helpers=0;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(import||(rva!=0xac68a0&&rva!=allocatorFree&&rva!=0xdadfa0&&rva!=0xdae240&&rva!=0xd8a890&&rva!=0xaa4680&&rva!=0xd8c030&&rva!=0x3201280&&rva!=0x241a7bc&&rva!=0x1bb0&&rva!=0x102020&&rva!=0x938dc0&&rva!=0x18b0&&rva!=0x18d0&&rva!=0x4d50b0&&rva!=0xd8bf00&&rva!=0x939940&&rva!=0x9398e0&&rva!=0xd90100&&rva!=0xc10830&&rva!=0xd902b0))std::abort();
            if(actualApplication&&(rva==0x18d0||rva==0xd8bf00)) {
                freeWrappers+=rva==0x18d0;resets+=rva==0xd8bf00;
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(actualApplication&&rva==0xd8c030) {++applications;tse::traffic::ApplyPopulationModelResource(cpu);return;}
            if(actualApplication&&(rva==0xdadfa0||rva==0xdae240||rva==0xd8a890)) {++helpers;tse::traffic::PopulationResourceList(cpu,target);return;}
            if(actualCache&&rva==0xd902b0) {++caches;tse::traffic::CachePopulationModelResource(cpu);return;}
            if(actualCache&&rva==0xaa4680) {
                ++getters;tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(actualContext&&rva==0x939940) {++contexts;tse::traffic::CreatePopulationParserContext(cpu);return;}
            if(actualParser&&rva==0x9398e0) {++parsers;tse::traffic::ParsePopulationResource(cpu);return;}
            if(actualFlags&&rva==0xd90100) {++flags;tse::traffic::ResetPopulationModelFlags(cpu);return;}
            if(actualQuery&&rva==0xc10830) {++queries;tse::traffic::WorldEntityHelper(cpu,target);return;}
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(rva==0x241a7bc)wr<uint8_t>(entityLeafTLSInit,uint8_t(entityLeafTLSValue));
            if(rva==0x102020) {wr<uint64_t>(cpu.g[2],entityLeafPath);wr<uint8_t>(cpu.g[2]+8,0);}
            if(rva==0x938dc0) {
                wr<uint8_t>(cpu.g[9]+0x10,uint8_t(entityLeafParseStatus));
                if(entityLeafParsedPopulationLists)std::memcpy((void*)rd<uint64_t>(cpu.g[9]),(void*)entityLeafParsedPopulationLists,48);
            }
            if(rva==0xac68a0)std::memcpy((void*)rd<uint64_t>(cpu.g[4]+0x28),(void*)entityLeafPopulationLists,48);
            if(entityLeafCount&&rva==entityLeafCountTag&&events.size()==entityLeafCountAt)
                wr<uint16_t>(entityLeafCount,uint16_t(entityLeafNewCount));
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            cpu.g[0]=rva==0x18b0?entityLeafHeapHeader:rva==0xac68a0?entityLeafPopulationStatus:entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    service.actualQuery=actualQuery;service.actualFlags=actualFlags;service.actualParser=actualParser;service.actualContext=actualContext;service.actualCache=actualCache;service.actualApplication=actualApplication;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto rva:leaves) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);
            std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    struct Span {uint32_t rva;std::vector<uint8_t> before,expected;};
    std::vector<Span> spans;
    for(const auto [rva,size]:std::array<std::pair<uint32_t,unsigned>,4>{{{0x29cafb8,32},{0x43525f0,32},{0x43528b8,168},{0x28c44d0,32}}})
        spans.push_back({rva,std::vector<uint8_t>(size),std::vector<uint8_t>(size)});
    if(actualCache)spans.push_back({0x41518d0,std::vector<uint8_t>(32),std::vector<uint8_t>(32)});
    std::array<uint8_t,0x820> beforeTLS{},expectedTLS{};
    unsigned long oldGs=0;
    if(actualContext) {
        useTls(reinterpret_cast<uint64_t>(gTlsBlock));wr<uint32_t>(G(0x2e97518),7);
        if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
        entityLeafTLSInit=reinterpret_cast<uint64_t>(gTlsBlock)+0x638;entityLeafTLSValue=1;entityLeafTLSClear=0;
    }
    tse::NativeTebScope actual(gTeb);
    std::mt19937_64 random(0xd8cb20d90100ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,calls=0,fallback=0,matched=0,invalid=0,assertions=0,modelCalls=0,countWrites=0,listWrites=0,registryWrites=0,maxCalls=0;
    entityNativeTarget=G(0xd8cb20);entityLeafCountWidth=2;
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);if(actualCache)fill(cacheModels);
        if(actualContext) {fill(beforeTLS);std::memcpy(gTlsBlock,beforeTLS.data(),beforeTLS.size());gTlsBlock[0x638]=actualApplication?1:trial%7?1:0;wr<uint64_t>(reinterpret_cast<uint64_t>(gTlsBlock)+0x7c0,trial%3?random()|1:0);std::memcpy(beforeTLS.data(),gTlsBlock,beforeTLS.size());}
        for(auto& span:spans) {for(auto& b:span.before)b=uint8_t(random());std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());}
        if(actualCache)wr<uint64_t>(G(0x41518d8),G(actualHash?0xaa3e60:0x3201280));
        const auto header=reinterpret_cast<uint64_t>(heap.headers[0].data());
        const unsigned recordCount=trial%17;const bool select=recordCount&&trial%4!=0;
        const unsigned selected=select?(trial%3==0?0:trial%3==1?recordCount/2:recordCount-1):0;
        wr<uint64_t>(header,reinterpret_cast<uint64_t>(heap.records.data()));wr<uint16_t>(header+8,uint16_t(recordCount));
        wr<int32_t>(header+0x50+0x94,trial%5==0?-1:int32_t(random()&0x7fffffffu));
        for(unsigned i=0;i<16;++i) {
            const auto record=reinterpret_cast<uint64_t>(heap.records[i].data());
            wr<uint32_t>(record+0x90,select&&i>=selected?0xb:trial%2?0xa:0xc);
            wr<int32_t>(record+0x94,trial%5==0?-1:int32_t(random()&0x7fffffffu));
        }
        if(actualHash) {
            // Descriptor slots alias one bounded name per case; different cases retain raw-byte/quote inputs.
            std::array<uint8_t,64> name{};const unsigned n=(trial/7)%64;
            for(unsigned i=0;i<n;++i)name[i]=uint8_t(random())|1;
            if(n&&trial%4==0) {name[0]='"';if(n>2&&trial%8==0)name[n/2]='"';}
            for(auto& record:heap.records)std::memcpy(record.data(),name.data(),name.size());
        }
        if(!recordCount&&trial%2)wr<uint64_t>(header,0);
        if(actualQuery) {
            const auto nil=reinterpret_cast<uint64_t>(heap.treeHeads[0].data());
            for(unsigned i=0;i<16;++i) {
                const auto node=reinterpret_cast<uint64_t>(heap.treeNodes[i].data());
                wr<uint64_t>(node,nil);wr<uint64_t>(node+0x10,i+1<16?reinterpret_cast<uint64_t>(heap.treeNodes[i+1].data()):nil);
                wr<uint8_t>(node+0x19,0);wr<uint32_t>(node+0x1c,uint32_t(i*0x11111111u));wr<uint32_t>(node+0x20,uint32_t((i+trial)%16));
                wr<uint32_t>(models0+4*i,uint32_t(i*0x11111111u)+(i%3==0?1:0));
                wr<uint32_t>(models1+4*i,uint32_t(((i+3)%16)*0x11111111u));
            }
            for(unsigned i=0;i<2;++i) {
                const auto h=reinterpret_cast<uint64_t>(heap.headers[i].data()),head=reinterpret_cast<uint64_t>(heap.treeHeads[i].data());
                wr<uint64_t>(h,reinterpret_cast<uint64_t>(heap.records.data()));wr<uint64_t>(h+0x10,head);wr<uint8_t>(head+0x19,1);
                wr<uint64_t>(head+8,trial%(i?11:7)?reinterpret_cast<uint64_t>(heap.treeNodes[0].data()):head);
            }
        }
        wr<uint64_t>(G(0x29cafc0),header);
        const bool disabled=trial%5==0;
        const bool assertion=!disabled&&trial%3!=0;
        wr<uint16_t>(G(0x4352918),trial%3==1?uint16_t(random())|1:0);
        wr<uint16_t>(G(0x4352928),trial%3==2?uint16_t(random())|1:0);
        if(actualFlags) {
            wr<uint64_t>(G(0x43528c8),0);wr<uint64_t>(G(0x43528d8),0);
            wr<uint16_t>(G(0x4352918),trial%3==1?uint16_t(1+trial%16):0);
            wr<uint16_t>(G(0x4352928),trial%3==2?uint16_t(1+trial%16):0);
            wr<uint64_t>(G(0x4352920),reinterpret_cast<uint64_t>(heap.flagRecords.data()));
            if(trial%3==2&&trial%2)wr<uint32_t>(reinterpret_cast<uint64_t>(heap.flagRecords[trial%(1+trial%16)].data()),0xb98b07d0);
        }
        if(actualApplication) {
            fill(bank);
            const auto parsed=reinterpret_cast<uint64_t>(bank.parsed.data()),source=reinterpret_cast<uint64_t>(bank.source.data());
            for(unsigned group=0;group<2;++group) {
                const auto records=reinterpret_cast<uint64_t>(bank.records[group].data()),input=reinterpret_cast<uint64_t>(bank.sourceRecords[group].data());
                for(unsigned i=0;i<64;++i) {
                    const auto record=records+32*i;wr<uint32_t>(record,i+group*100);wr<uint64_t>(record+8,0);wr<uint32_t>(record+0x10,0);
                }
                wr<uint32_t>(input,group?0xb98b07d0:0xc001cafe);wr<uint64_t>(input+8,0);wr<uint32_t>(input+0x10,0);
                wr<uint64_t>(G(0x4352910)+16*group,records);wr<uint16_t>(G(0x435291a)+16*group,64);
                wr<uint64_t>(parsed+16*group,records);wr<uint16_t>(parsed+16*group+8,1);wr<uint16_t>(parsed+16*group+10,64);
                wr<uint64_t>(source+16*group,input);wr<uint16_t>(source+16*group+8,1);wr<uint16_t>(source+16*group+10,1);
            }
            for(unsigned i=0;i<64;++i) {bank.ids[i]=i*7;bank.sourceIds[i]=i*7+1;}
            wr<uint64_t>(parsed+32,reinterpret_cast<uint64_t>(bank.ids.data()));wr<uint16_t>(parsed+40,1);wr<uint16_t>(parsed+42,64);
            wr<uint64_t>(source+32,reinterpret_cast<uint64_t>(bank.sourceIds.data()));wr<uint16_t>(source+40,1);wr<uint16_t>(source+42,1);
            wr<uint64_t>(reinterpret_cast<uint64_t>(bank.vtable.data())+0x50,G(allocatorFree));
            wr<uint64_t>(reinterpret_cast<uint64_t>(bank.allocator.data()),reinterpret_cast<uint64_t>(bank.vtable.data()));
            wr<uint64_t>(reinterpret_cast<uint64_t>(gTlsBlock)+0x5c0,reinterpret_cast<uint64_t>(bank.allocator.data()));
            std::memcpy(beforeTLS.data(),gTlsBlock,beforeTLS.size());
            entityLeafParsedPopulationLists=parsed;entityLeafPopulationLists=source;entityLeafPopulationStatus=trial%3?1:0;
        }
        const unsigned extraContext=!actualApplication&&actualContext&&trial%7==0?1:0;
        const unsigned initCalls=actualApplication?7:(actualFlags?3+(trial%3!=0):4)+(actualParser?1:0)+extraContext;
        entityLeafPath=random();entityLeafParseStatus=trial%3?uint8_t(random())|1:0;
        const auto scenario=trial%6;
        unsigned modelCount=trial%17;
        if(scenario==1)modelCount=1;
        if(scenario==2)modelCount=16;
        if(scenario==3)modelCount=0;
        wr<uint64_t>(G(0x4352940),models0);wr<uint16_t>(G(0x4352948),uint16_t(modelCount));
        if(actualCache)wr<uint16_t>(G(0x435294a),64);
        entityLeafCount=0;entityLeafLink=0;
        if(!disabled&&(scenario==1||scenario==2||scenario==3)) {
            entityLeafCount=G(0x4352948);entityLeafCountTag=actualApplication?(scenario==3?0x938dc0:0xac68a0):scenario==3?(actualFlags?(actualParser?0x938dc0:0x9398e0):0xd90100):(actualCache?0xd8c030:0xd902b0);
            entityLeafCountAt=actualApplication?(assertion?1:0)+(scenario==3?5:initCalls+(actualHash?2:3)):(assertion?1:0)+(scenario==3?(actualFlags?(actualParser?4:3)+extraContext:4):initCalls+(actualQuery?(actualCache?2:1):2));
            entityLeafNewCount=scenario==1?16:scenario==2?0:6;
        }
        if(!disabled&&modelCount&&(scenario==4||scenario==5)) {
            entityLeafLink=scenario==4?G(0x4352940):G(0x29cafc0);
            entityLeafNewLink=scenario==4?models1:reinterpret_cast<uint64_t>(heap.headers[1].data());
            entityLeafLinkAt=(assertion?1:0)+initCalls+(actualApplication?(actualHash?2:3):actualQuery?(actualCache?2:1):2);
        }
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[4]=rsp;
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        const auto beforeHeap=heap;const auto beforeStack=stack;const auto beforeModels=cacheModels;const auto beforeBank=bank;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;const auto expectedModels=cacheModels;const auto expectedBank=bank;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(actualContext)std::memcpy(expectedTLS.data(),gTlsBlock,expectedTLS.size());
        if(expectedCalls>expectedEvents.size())return 2;
        for(auto& span:spans) {std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());}
        if(actualContext)std::memcpy(gTlsBlock,beforeTLS.data(),beforeTLS.size());
        heap=beforeHeap;stack=beforeStack;cacheModels=beforeModels;bank=beforeBank;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::InitializePopulationResource(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap)&&(!actualCache||cacheModels==expectedModels)&&(!actualApplication||!std::memcmp(&bank,&expectedBank,sizeof bank)),stackSame=stack==expectedStack;
        bool globalsSame=true,eventsSame=service.events.size()==expectedCalls;
        for(const auto& span:spans)globalsSame&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        const bool tlsSame=!actualContext||!std::memcmp(expectedTLS.data(),gTlsBlock,expectedTLS.size());
        globalsSame&=tlsSame;
        calls+=expectedCalls;maxCalls=std::max(maxCalls,expectedCalls);fallback+=!select;matched+=select;invalid+=disabled;assertions+=assertion;
        const bool countWritten=entityLeafCount&&entityLeafCountAt<=expectedCalls&&expectedEvents[entityLeafCountAt-1].target==entityLeafCountTag;
        const bool linkWritten=entityLeafLink&&entityLeafLinkAt<=expectedCalls;
        countWrites+=countWritten;listWrites+=linkWritten&&entityLeafLink==G(0x4352940);registryWrites+=linkWritten&&entityLeafLink==G(0x29cafc0);
        for(unsigned i=0;i<expectedCalls;++i)modelCalls+=expectedEvents[i].target==(actualApplication?0xac68a0:actualCache?0xd8c030:0xd902b0);
        checks+=actualApplication?6:5;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("population resource%u CPU%d heap%d stack%d globals%d events%d native%llu port%zu\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,(unsigned long long)expectedCalls,service.events.size());
    }
    if(actualContext) {syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);entityLeafTLSInit=0;}
    entityLeafParsedPopulationLists=entityLeafPopulationLists=0;
    if(actualHash&&(std::memcmp(hashOriginal.data(),(void*)G(0xaa3e60),hashOriginal.size())||std::memcmp(algorithmOriginal.data(),(void*)G(0x11a530),algorithmOriginal.size())))return 2;
    if(actualApplication)for(unsigned i=0;i<applicationRoots.size();++i)if(std::memcmp(applicationOriginal[i].data(),(void*)G(applicationRoots[i]),applicationLengths[i]))return 2;
    if(std::memcmp(original.data(),(void*)G(0xd8cb20),original.size()))return 2;
    if(actualQuery&&std::memcmp(queryOriginal.data(),(void*)G(0xc10830),queryOriginal.size()))return 2;
    if(actualFlags&&std::memcmp(flagsOriginal.data(),(void*)G(0xd90100),flagsOriginal.size()))return 2;
    if(actualParser&&std::memcmp(parserOriginal.data(),(void*)G(0x9398e0),parserOriginal.size()))return 2;
    if(actualContext&&std::memcmp(contextOriginal.data(),(void*)G(0x939940),contextOriginal.size()))return 2;
    if(actualCache&&(std::memcmp(cacheOriginal.data(),(void*)G(0xd902b0),cacheOriginal.size())||std::memcmp(getterOriginal.data(),(void*)G(0xaa4680),getterOriginal.size())))return 2;
    if(actualHash)std::puts("canonical metadata hash actual in all initializer getter calls;table producer still required");
    if(actualApplication)std::printf("actual application closure: %llu application roots/%llu list helpers/%llu reset roots/%llu free wrappers\n",(unsigned long long)service.applications,(unsigned long long)service.helpers,(unsigned long long)service.resets,(unsigned long long)service.freeWrappers);
    std::printf("%spopulation resource100000 cases/%llu actual contexts/%llu actual model caches/%llu actual getter wrappers/%llu actual parser wrappers/%llu actual flag resets/%llu actual model queries/%llu first matches/%llu default descriptors/%llu disabled tails/%llu nonempty assertion inputs/%llu model callbacks/%llu count mutations/%llu list mutations/%llu registry mutations/%llu controlled calls/%llu maximum calls per case/%llu CPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)service.contexts,(unsigned long long)service.caches,(unsigned long long)service.getters,(unsigned long long)service.parsers,(unsigned long long)service.flags,(unsigned long long)service.queries,(unsigned long long)matched,(unsigned long long)fallback,(unsigned long long)invalid,(unsigned long long)assertions,
        (unsigned long long)modelCalls,(unsigned long long)countWrites,(unsigned long long)listWrites,(unsigned long long)registryWrites,
        (unsigned long long)calls,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original model cache caller plus canonical bootaa4680; the actual getter-table target remains a service.
int populationModelCacheOracle(bool actualHash=false) {
    std::array<uint8_t,623> original{};std::memcpy(original.data(),(void*)G(0xd902b0),original.size());
    std::array<uint8_t,25> getterOriginal{};std::memcpy(getterOriginal.data(),(void*)G(0xaa4680),getterOriginal.size());
    std::array<uint8_t,15> hashOriginal{};std::array<uint8_t,139> algorithmOriginal{};
    if(actualHash) {std::memcpy(hashOriginal.data(),(void*)G(0xaa3e60),hashOriginal.size());std::memcpy(algorithmOriginal.data(),(void*)G(0x11a530),algorithmOriginal.size());}
    struct alignas(16) Heap {std::array<uint8_t,416> ids{},allocated{};std::array<uint8_t,128> model{};std::array<uint8_t,16> effect{};} heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    const uint32_t getter=actualHash?0xaa3e60:0x3201280;
    std::vector<uint32_t> leaves{0x18b0,0x18d0,0xd8c030,0xd90100};if(!actualHash)leaves.push_back(getter);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    for(const auto tag:leaves) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    wr<uint64_t>(G(0x41518d8),G(getter));entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    entityLeafReturns=entityLeafLink=entityLeafHeapNode=0;entityLeafCountWidth=2;entityLeafCountTag=0x18d0;
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;uint64_t queries=0;uint32_t getter=0x3201280;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import)std::abort();
            if(rva==0xaa4680) {
                ++queries;tse::boot::CallbackRegisters r;
                std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(rva!=0x18b0&&rva!=0x18d0&&rva!=0xd8c030&&rva!=0xd90100&&rva!=getter)std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafCount&&rva==entityLeafCountTag&&events.size()==entityLeafCountAt)wr<uint16_t>(entityLeafCount,uint16_t(entityLeafNewCount));
            cpu.g[0]=rva==0x18b0?entityLeafHeapHeader:entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;service.getter=getter;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto rva:leaves) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0xd902b0aa4680ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    std::array<uint8_t,88> beforeGlobals{},expectedGlobals{};
    uint64_t bad=0,checks=0,calls=0,duplicates=0,growth=0,aliases=0,countChanges=0,upper=0,nulls=0,empty=0,quoted=0;
    entityNativeTarget=G(0xd902b0);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(beforeGlobals);
        std::memcpy((void*)G(0x4352908),beforeGlobals.data(),beforeGlobals.size());
        const unsigned count=trial%65;const bool duplicate=count&&trial%3==0,resize=trial%2==0;
        const auto list=reinterpret_cast<uint64_t>(heap.ids.data())+(trial%5==0?3:trial%7==0?1:0);
        uint64_t model=reinterpret_cast<uint64_t>(heap.model.data());uint32_t hashKey=0;
        if(actualHash) {
            const unsigned n=(trial/7)%128;
            for(unsigned i=0;i<n;++i)heap.model[i]=uint8_t(random())|1;
            heap.model[n]=0;
            if(n&&trial%4==0) {heap.model[0]='"';if(n>2&&trial%8==0)heap.model[n/2]='"';quoted+=trial%11!=0;}
            if(trial%11==0) {model=0;++nulls;}else empty+=n==0;
            // Use the untouched original to place duplicate keys; the whole cache later compares full CPU/state.
            const auto savedCpu=entityInputCpu;const auto savedStack=stack;
            entityInputCpu.g[1]=model;entityInputCpu.g[4]=rsp;entityNativeTarget=G(0xaa3e60);
            entityCpuInvoke();hashKey=uint32_t(entityOutputCpu.g[0]);
            entityInputCpu=savedCpu;stack=savedStack;entityNativeTarget=G(0xd902b0);
        }
        for(unsigned i=0;i<65;++i) {uint32_t id=i*7+trial/65;if(actualHash&&id==hashKey)id^=0x80000000u;wr<uint32_t>(list+4*i,id);}
        const unsigned selected=(trial/3)%3==0?0:(trial/3)%3==1?count/2:count?count-1:0;
        if(actualHash&&duplicate)wr<uint32_t>(list+4*selected,hashKey);
        const auto key=actualHash?hashKey:duplicate?rd<uint32_t>(list+4*selected):uint32_t(0xf0000000u+trial);
        entityLeafReturn=(random()&0xffffffff00000000ull)|key;upper+=uint32_t(entityLeafReturn>>32)!=0;
        wr<uint64_t>(G(0x4352940),count||trial%4?list:0);wr<uint16_t>(G(0x4352948),uint16_t(count));
        wr<uint16_t>(G(0x435294a),uint16_t(resize?count:count+16));
        unsigned offset=trial%4;const bool alias=!duplicate&&resize&&trial%11==0;
        entityLeafHeapHeader=alias?list+offset:reinterpret_cast<uint64_t>(heap.allocated.data())+offset;
        aliases+=alias;duplicates+=duplicate;growth+=!duplicate&&resize;
        entityLeafCount=!duplicate&&resize&&count&&trial%13==0?G(0x4352948):0;
        entityLeafCountAt=actualHash?2:3;entityLeafNewCount=count?uint16_t(trial%(count+16)):0;countChanges+=entityLeafCount!=0;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[1]=model;entityInputCpu.g[4]=rsp;
        std::memcpy(beforeGlobals.data(),(void*)G(0x4352908),beforeGlobals.size());
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls>expectedEvents.size())return 2;
        std::memcpy(expectedGlobals.data(),(void*)G(0x4352908),expectedGlobals.size());std::memcpy((void*)G(0x4352908),beforeGlobals.data(),beforeGlobals.size());
        heap=beforeHeap;stack=beforeStack;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::CachePopulationModelResource(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool globalsSame=!std::memcmp(expectedGlobals.data(),(void*)G(0x4352908),expectedGlobals.size())&&rd<uint64_t>(G(0x41518d8))==G(getter);
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        checks+=5;calls+=expectedCalls;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("population cache%u CPU%d heap%d stack%d globals%d events%d native%llu port%zu\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,(unsigned long long)expectedCalls,service.events.size());
    }
    entityLeafCount=0;
    if(actualHash&&(std::memcmp(hashOriginal.data(),(void*)G(0xaa3e60),hashOriginal.size())||std::memcmp(algorithmOriginal.data(),(void*)G(0x11a530),algorithmOriginal.size())))return 2;
    if(actualHash)std::printf("canonical boot metadata hash100000 callbacks/%llu null/%llu empty/%llu quoted names;original15B+139B unchanged\n",(unsigned long long)nulls,(unsigned long long)empty,(unsigned long long)quoted);
    if(std::memcmp(original.data(),(void*)G(0xd902b0),original.size())||std::memcmp(getterOriginal.data(),(void*)G(0xaa4680),getterOriginal.size()))return 2;
    std::printf("%spopulation cache100000 cases/%llu actual getter wrappers/%llu duplicates/%llu growths/%llu aliases/%llu live count changes/%llu upper return words/%llu controlled calls/%llu CPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)service.queries,(unsigned long long)duplicates,(unsigned long long)growth,(unsigned long long)aliases,(unsigned long long)countChanges,(unsigned long long)upper,(unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Complete list/application roots, or canonical bootd8bf00 plus actual warm-TLS18d0 lifetime calls.
int populationApplicationOracle(bool actualReset=false,bool actualLifetime=false) {
    const bool nativeLifetime=actualReset||actualLifetime;
    const std::vector<uint32_t> roots=actualReset?std::vector<uint32_t>{0xd8bf00}:std::vector<uint32_t>{0xdadfa0,0xdae240,0xd8a890,0xd8c030};
    const std::vector<size_t> lengths=actualReset?std::vector<size_t>{301}:std::vector<size_t>{667,413,301,1205};
    std::vector<std::vector<uint8_t>> original(roots.size());
    std::array<uint8_t,97> freeOriginal{};std::array<uint8_t,301> resetOriginal{};
    if(nativeLifetime) {
        std::memcpy(freeOriginal.data(),(void*)G(0x18d0),freeOriginal.size());
        std::memcpy(resetOriginal.data(),(void*)G(0xd8bf00),resetOriginal.size());
    }
    for(unsigned i=0;i<roots.size();++i) {
        original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);
    }
    struct alignas(16) Heap {
        std::array<uint8_t,48> bank{},sourceBank{};
        std::array<std::array<std::array<uint8_t,32>,24>,2> records{},sourceRecords{};
        std::array<std::array<std::array<std::array<uint8_t,16>,3>,24>,2> references{},sourceReferences{};
        std::array<std::array<uint8_t,32>,2> objects{};std::array<uint8_t,64> vtable{};
        std::array<uint32_t,64> ids{},sourceIds{};
        std::array<std::array<uint8_t,768>,64> allocations{};
        std::array<uint8_t,16> effect{};
    } heap;
    static_assert(sizeof(Heap)%8==0);
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    constexpr uint32_t release=0x3201200,clone=0x3201240;
    constexpr uint32_t allocatorFree=0x32012c0;
    const std::vector<uint32_t> leaves=actualReset?std::vector<uint32_t>{allocatorFree,release}:actualLifetime?std::vector<uint32_t>{0x18b0,0x4d50b0,0xac68a0,release,allocatorFree}:std::vector<uint32_t>{0x18b0,0x18d0,0x4d50b0,0xd8bf00,0xac68a0,release};
    for(const auto tag:leaves) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    {const auto at=G(clone);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,clone);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));}
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    entityLeafHeapHeader=entityLeafHeapNode=entityLeafCount=entityLeafLink=0;
    std::array<uint64_t,64> returns{};entityLeafReturns=reinterpret_cast<uint64_t>(returns.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;const std::array<uint64_t,64>* returns=nullptr;
        uint64_t helpers=0,freeWrappers=0,resets=0;bool actualLifetime=false;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import)std::abort();
            if(actualLifetime&&(rva==0x18d0||rva==0xd8bf00)) {
                freeWrappers+=rva==0x18d0;resets+=rva==0xd8bf00;
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(rva==0xdadfa0||rva==0xdae240||rva==0xd8a890) {
                ++helpers;
#ifdef TSE_BOOT_WORLD_FRAME
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
                tse::traffic::PopulationResourceList(cpu,target);
#endif
                return;
            }
            if(rva!=0x18b0&&rva!=0x18d0&&rva!=0x4d50b0&&rva!=0xd8bf00&&rva!=0xac68a0&&rva!=release&&rva!=clone&&rva!=allocatorFree)std::abort();
            if(events.size()>=returns->size())std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            if(rva==0xac68a0)std::memcpy((void*)rd<uint64_t>(cpu.g[4]+0x28),(void*)entityLeafPopulationLists,48);
            cpu.g[0]=rva==clone?entityLeafReturn:rva==0xac68a0?entityLeafPopulationStatus:(*returns)[events.size()-1];std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;service.returns=&returns;service.actualLifetime=actualLifetime;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    auto external=leaves;external.push_back(clone);
    for(const auto rva:external) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0xd8c030dadfa0ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,calls=0,allocations=0,frees=0,clones=0,releases=0,aliases=0,lookups=0,missing=0,tlsChanges=0,capacityCases=0,maxCalls=0;
    // Warm actual18d0 reads TLS638/5c0 and tail-dispatches the real allocator vf50. Cold init is unported.
    struct alignas(16) Allocator {std::array<std::array<uint8_t,32>,2> objects;std::array<uint8_t,96> vtable;} allocator{};
    std::array<uint8_t,0x820> beforeTLS{},expectedTLS{};
    unsigned long oldGs=0;
    if(nativeLifetime) {
        useTls(reinterpret_cast<uint64_t>(gTlsBlock));wr<uint32_t>(G(0x2e97518),7);
        if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    }
    tse::NativeTebScope actual(gTeb);
    std::array<uint8_t,32> registryBefore{},registryExpected{},lookupBefore{},lookupExpected{};
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(registryBefore);fill(lookupBefore);
        std::memcpy((void*)G(0x43525f0),registryBefore.data(),32);std::memcpy((void*)G(0x4148168),lookupBefore.data(),32);
        const unsigned routine=trial%roots.size();entityNativeTarget=G(roots[routine]);
        const auto bank=reinterpret_cast<uint64_t>(heap.bank.data()),source=reinterpret_cast<uint64_t>(heap.sourceBank.data());
        const auto vt=reinterpret_cast<uint64_t>(heap.vtable.data());
        const auto object=reinterpret_cast<uint64_t>(heap.objects[1].data());
        wr<uint64_t>(vt+0x30,G(release));wr<uint64_t>(vt+0x38,G(clone));
        for(auto& o:heap.objects)wr<uint64_t>(reinterpret_cast<uint64_t>(o.data()),vt);
        unsigned copyCount=0;
        for(unsigned group=0;group<2;++group) {
            const unsigned oldCapacity=routine==0?(trial/4)%13:(trial/4+group)%4;
            const unsigned oldCount=routine==0?std::min(oldCapacity,(trial/9)%9):oldCapacity;
            const unsigned sourceCount=(trial/7+group)%4;
            if(group==0)copyCount=oldCount;
            wr<uint64_t>(bank+16*group,reinterpret_cast<uint64_t>(heap.records[group].data()));
            wr<uint16_t>(bank+16*group+8,uint16_t(oldCount));wr<uint16_t>(bank+16*group+10,uint16_t(oldCapacity));
            wr<uint64_t>(source+16*group,reinterpret_cast<uint64_t>(heap.sourceRecords[group].data()));
            wr<uint16_t>(source+16*group+8,uint16_t(sourceCount));wr<uint16_t>(source+16*group+10,uint16_t(sourceCount));
            for(unsigned i=0;i<24;++i) {
                const auto record=reinterpret_cast<uint64_t>(heap.records[group][i].data());
                const auto input=reinterpret_cast<uint64_t>(heap.sourceRecords[group][i].data());
                const auto refs=reinterpret_cast<uint64_t>(heap.references[group][i].data());
                const auto srcRefs=reinterpret_cast<uint64_t>(heap.sourceReferences[group][i].data());
                const unsigned n=(trial+i+group)%3,sn=(trial/3+i+group)%4;
                wr<uint32_t>(record,i*3+group);wr<uint64_t>(record+8,refs);wr<uint16_t>(record+0x10,uint16_t(n));wr<uint16_t>(record+0x12,uint16_t(n));
                wr<uint32_t>(input,trial%2?i*3+group:i*3+group+100);wr<uint64_t>(input+8,srcRefs);wr<uint16_t>(input+0x10,uint16_t(sn));wr<uint16_t>(input+0x12,uint16_t(sn));
                for(unsigned j=0;j<3;++j) {
                    wr<uint64_t>(refs+16*j+8,(trial+i+j)%3?reinterpret_cast<uint64_t>(heap.objects[(i+j)%2].data()):0);
                    wr<uint64_t>(srcRefs+16*j+8,(trial+i+j)%4?reinterpret_cast<uint64_t>(heap.objects[(i+j)%2].data()):0);
                }
            }
        }
        const unsigned idCount=(trial/4)%35,sourceIdCount=(trial/11)%9;
        wr<uint64_t>(bank+32,reinterpret_cast<uint64_t>(heap.ids.data()));wr<uint16_t>(bank+40,uint16_t(idCount));wr<uint16_t>(bank+42,uint16_t(trial%8<4?idCount:idCount+16));
        wr<uint64_t>(source+32,reinterpret_cast<uint64_t>(heap.sourceIds.data()));wr<uint16_t>(source+40,uint16_t(sourceIdCount));wr<uint16_t>(source+42,uint16_t(sourceIdCount));
        for(unsigned i=0;i<64;++i) {heap.ids[i]=i*7;heap.sourceIds[i]=trial%3?i*7:i*7+1;}
        entityInputCpu.g[1]=bank;entityInputCpu.g[2]=random();entityInputCpu.g[4]=rsp;
        if(!actualReset&&routine==0) {
            entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|(copyCount+(trial/13)%13);
            entityInputCpu.g[8]=(random()&0xffffffff00000000ull)|copyCount;
            aliases+=trial%17==0;
        } else if(!actualReset&&routine==1) {
            entityInputCpu.g[1]=reinterpret_cast<uint64_t>(heap.records[0][0].data())+8;
            entityInputCpu.g[2]=trial%11?reinterpret_cast<uint64_t>(heap.sourceRecords[0][0].data())+8:entityInputCpu.g[1];
            aliases+=trial%11==0;
        }
        for(unsigned i=0;i<64;++i)returns[i]=reinterpret_cast<uint64_t>(heap.allocations[i].data());
        // Native first resize allocation may alias its source; retained writes and clone order are compared.
        if(routine==0&&trial%17==0)returns[0]=reinterpret_cast<uint64_t>(heap.records[0].data());
        entityLeafPopulationLists=!actualReset&&routine==3?source:0;
        entityLeafPopulationStatus=(random()&~0xffull)|(trial%3?1:0);
        missing+=!actualReset&&routine==3&&trial%3==0;
        // General leaves and clones return a valid borrowed object; allocations use their own event-indexed buffer.
        entityLeafReturn=object;entityLeafZeroTag=0xffffffff;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityLeafLink=0;
        if(nativeLifetime) {
            fill(allocator);fill(beforeTLS);std::memcpy(gTlsBlock,beforeTLS.data(),beforeTLS.size());gTlsBlock[0x638]=1;
            const auto allocatorVtable=reinterpret_cast<uint64_t>(allocator.vtable.data());
            wr<uint64_t>(allocatorVtable+0x50,G(allocatorFree));
            for(auto& o:allocator.objects)wr<uint64_t>(reinterpret_cast<uint64_t>(o.data()),allocatorVtable);
            wr<uint64_t>(reinterpret_cast<uint64_t>(gTlsBlock)+0x5c0,reinterpret_cast<uint64_t>(allocator.objects[0].data()));
            if(actualReset)for(unsigned group=0;group<2;++group) {
                const auto h=bank+group*16;
                capacityCases+=rd<uint16_t>(h+8)!=rd<uint16_t>(h+10);
                if(!rd<uint16_t>(h+10)&&trial%(group?5:3)==0)wr<uint64_t>(h,0);
            }
            if(trial%4) {
                entityLeafLink=reinterpret_cast<uint64_t>(gTlsBlock)+0x5c0;entityLeafLinkAt=1+trial%5;
                entityLeafNewLink=reinterpret_cast<uint64_t>(allocator.objects[1].data());
            }
            std::memcpy(beforeTLS.data(),gTlsBlock,beforeTLS.size());
        }
        const auto beforeAllocator=allocator;
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls>returns.size())return 2;
        if(nativeLifetime)std::memcpy(expectedTLS.data(),gTlsBlock,expectedTLS.size());
        std::memcpy(registryExpected.data(),(void*)G(0x43525f0),32);std::memcpy(lookupExpected.data(),(void*)G(0x4148168),32);
        heap=beforeHeap;allocator=beforeAllocator;stack=beforeStack;
        if(nativeLifetime)std::memcpy(gTlsBlock,beforeTLS.data(),beforeTLS.size());
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        std::memcpy((void*)G(0x43525f0),registryBefore.data(),32);std::memcpy((void*)G(0x4148168),lookupBefore.data(),32);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        if(actualReset) {
            tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
            tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
        } else if(routine==3)tse::traffic::ApplyPopulationModelResource(cpu);else tse::traffic::PopulationResourceList(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap)&&(!nativeLifetime||!std::memcmp(&allocator,&beforeAllocator,sizeof allocator)),stackSame=stack==expectedStack;
        const bool globalsSame=(!nativeLifetime||!std::memcmp(expectedTLS.data(),gTlsBlock,expectedTLS.size()))&&!std::memcmp(registryExpected.data(),(void*)G(0x43525f0),32)&&!std::memcmp(lookupExpected.data(),(void*)G(0x4148168),32);
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        calls+=expectedCalls;maxCalls=std::max(maxCalls,expectedCalls);checks+=nativeLifetime?6:5;
        tlsChanges+=nativeLifetime&&entityLeafLink&&entityLeafLinkAt<=expectedCalls;
        for(unsigned i=0;i<expectedCalls;++i) {const auto t=expectedEvents[i].target;allocations+=t==0x18b0;frees+=t==(nativeLifetime?allocatorFree:0x18d0);clones+=t==clone;releases+=t==release;lookups+=t==0xac68a0;}
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("population application%x case%u CPU%d heap%d stack%d globals%d events%d native%llu port%zu\n",roots[routine],trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,(unsigned long long)expectedCalls,service.events.size());
    }
    if(nativeLifetime) {
        syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);
        if(std::memcmp(freeOriginal.data(),(void*)G(0x18d0),freeOriginal.size())||std::memcmp(resetOriginal.data(),(void*)G(0xd8bf00),resetOriginal.size()))return 2;
    }
    entityLeafLink=entityLeafPopulationLists=entityLeafReturns=0;
    for(unsigned i=0;i<roots.size();++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    if(actualLifetime) {
        std::printf("population application actual lifetime100000 cases/%llu allocator calls/%llu object releases/%llu allocations/%llu clones/%llu lookups/%llu missing/%llu actual nested helpers/%llu explicit free wrappers/%llu actual resets/%llu allocator switches/%llu maximum calls/%llu CPU+heap+stack+TLS+globals+order checks/%llu mismatches: %s\n",(unsigned long long)frees,(unsigned long long)releases,(unsigned long long)allocations,(unsigned long long)clones,(unsigned long long)lookups,(unsigned long long)missing,(unsigned long long)service.helpers,(unsigned long long)service.freeWrappers,(unsigned long long)service.resets,(unsigned long long)tlsChanges,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
    }
    if(actualReset) {
        std::printf("canonical boot population reset100000 cases/%llu actual warm allocator calls/%llu object releases/%llu allocator switches/%llu capacity-count differences/%llu maximum calls/%llu CPU+heap+stack+TLS+globals+order checks/%llu mismatches: %s\n",(unsigned long long)frees,(unsigned long long)releases,(unsigned long long)tlsChanges,(unsigned long long)capacityCases,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
    }
    std::printf("%spopulation application100000 cases/%llu controlled calls/%llu allocations/%llu frees/%llu clones/%llu releases/%llu aliases/%llu lookups/%llu missing/%llu actual nested helper calls/%llu CPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)calls,(unsigned long long)allocations,(unsigned long long)frees,(unsigned long long)clones,(unsigned long long)releases,(unsigned long long)aliases,(unsigned long long)lookups,(unsigned long long)missing,(unsigned long long)service.helpers,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original d90100 retained flag arrays and authored index search; only heap allocation/free is controlled.
int populationModelStateOracle() {
    std::array<uint8_t,426> original{};std::memcpy(original.data(),(void*)G(0xd90100),original.size());
    struct alignas(16) Heap {
        std::array<std::array<uint8_t,128>,2> flags{};
        std::array<std::array<uint8_t,32>,64> records{};std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::array<uint32_t,2> leaves{0x18b0,0x18d0};
    for(const auto tag:leaves) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    std::array<uint64_t,64> returns{};entityLeafReturns=reinterpret_cast<uint64_t>(returns.data());
    entityLeafCountTag=0x18b0;entityLeafCountWidth=2;
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;const std::array<uint64_t,64>* returns=nullptr;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=0x18b0&&rva!=0x18d0))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafCount&&rva==entityLeafCountTag&&events.size()==entityLeafCountAt)
                wr<uint16_t>(entityLeafCount,uint16_t(entityLeafNewCount));
            cpu.g[0]=(*returns)[events.size()-1];std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    service.returns=&returns;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto rva:leaves) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    struct Span {uint32_t rva;std::vector<uint8_t> before,expected;};
    std::vector<Span> spans;
    for(const auto [rva,size]:std::array<std::pair<uint32_t,unsigned>,2>{{{0x43528b8,160},{0x28c44d0,32}}})
        spans.push_back({rva,std::vector<uint8_t>(size),std::vector<uint8_t>(size)});
    std::mt19937_64 random(0xd90100b98b07d0ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,allocations=0,frees=0,zeroFirst=0,zeroSecond=0,aliases=0,mutations=0,found=0,missing=0;
    entityNativeTarget=G(0xd90100);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(returns);
        for(auto& span:spans) {for(auto& b:span.before)b=uint8_t(random());std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());}
        const unsigned first=trial%6==0?0:trial%65,second=trial%6==1?0:(trial/3)%65;
        const bool oldFirst=trial%3!=0,oldSecond=trial%4!=0,alias=trial%7==0;
        wr<uint64_t>(G(0x43528c8),oldFirst?reinterpret_cast<uint64_t>(heap.flags[0].data()):0);
        wr<uint64_t>(G(0x43528d8),oldSecond?reinterpret_cast<uint64_t>(heap.flags[1].data()):0);
        wr<uint16_t>(G(0x4352918),uint16_t(first));wr<uint16_t>(G(0x4352928),uint16_t(second));
        wr<uint64_t>(G(0x4352920),second?reinterpret_cast<uint64_t>(heap.records.data()):0);
        const bool magic=second&&trial%3!=0;const unsigned magicIndex=magic?trial%3==1?0:second-1:0;
        if(magic)wr<uint32_t>(reinterpret_cast<uint64_t>(heap.records[magicIndex].data()),0xb98b07d0);
        if(magic&&trial%5==0)wr<uint32_t>(reinterpret_cast<uint64_t>(heap.records[second-1].data()),0xb98b07d0);
        unsigned cursor=oldFirst?1:0;
        if(first)returns[cursor++]=reinterpret_cast<uint64_t>(heap.flags[0].data())+trial%16;
        cursor+=oldSecond;
        if(second)returns[cursor]=reinterpret_cast<uint64_t>(heap.flags[alias?0:1].data())+trial%16;
        entityLeafCount=first&&trial%5==0?G(0x4352918):0;
        entityLeafCountAt=(oldFirst?1:0)+1;entityLeafNewCount=first?trial%(first+1):0;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());entityInputCpu.g[4]=rsp;
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;if(expectedCalls>expectedEvents.size())return 2;
        for(auto& span:spans) {std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());}
        heap=beforeHeap;stack=beforeStack;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::ResetPopulationModelFlags(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        bool globalsSame=true,eventsSame=service.events.size()==expectedCalls;
        for(const auto& span:spans)globalsSame&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        for(unsigned i=0;i<expectedCalls;++i) {allocations+=expectedEvents[i].target==0x18b0;frees+=expectedEvents[i].target==0x18d0;}
        zeroFirst+=first==0;zeroSecond+=second==0;aliases+=alias&&first&&second;mutations+=entityLeafCount!=0;found+=magic;missing+=!magic;checks+=5;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("population model flags%u CPU%d heap%d stack%d globals%d events%d\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    entityLeafReturns=0;
    if(std::memcmp(original.data(),(void*)G(0xd90100),original.size()))return 2;
    std::printf("%spopulation model flags100000 cases/%llu allocations/%llu frees/%llu first-zero/%llu second-zero/%llu aliases/%llu live count changes/%llu authored matches/%llu absent keys/%llu CPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)allocations,(unsigned long long)frees,(unsigned long long)zeroFirst,(unsigned long long)zeroSecond,(unsigned long long)aliases,
        (unsigned long long)mutations,(unsigned long long)found,(unsigned long long)missing,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original9398e0 stack/path/status wrapper; existing builder/parser are controlled services, not copied.
int populationParserOracle() {
    std::array<uint8_t,92> original{};std::memcpy(original.data(),(void*)G(0x9398e0),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,32> object{},request{};std::array<uint8_t,0xa8> descriptor{};
        std::array<uint8_t,64> name{};std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::array<uint32_t,2> leaves{0x102020,0x938dc0};
    for(const auto tag:leaves) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=0x102020&&rva!=0x938dc0))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(rva==0x102020) {wr<uint64_t>(cpu.g[2],entityLeafPath);wr<uint8_t>(cpu.g[2]+8,0);}
            else wr<uint8_t>(cpu.g[9]+0x10,uint8_t(entityLeafParseStatus));
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto rva:leaves) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0x9398e0938dc0ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,trueStatus=0,falseStatus=0,highReturn=0;
    const uint8_t statuses[]={0,1,2,0x80,0xff,0};entityNativeTarget=G(0x9398e0);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        entityLeafPath=random();entityLeafParseStatus=statuses[trial%std::size(statuses)];entityLeafReturn=random();
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[1]=reinterpret_cast<uint64_t>(heap.object.data());entityInputCpu.g[2]=reinterpret_cast<uint64_t>(heap.descriptor.data());
        entityInputCpu.g[8]=reinterpret_cast<uint64_t>(heap.name.data());entityInputCpu.g[9]=reinterpret_cast<uint64_t>(heap.request.data());entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;if(expectedCalls!=2)return 2;
        heap=beforeHeap;stack=beforeStack;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::ParsePopulationResource(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        trueStatus+=entityLeafParseStatus!=0;falseStatus+=entityLeafParseStatus==0;highReturn+=(expectedCpu.g[0]>>8)!=0;checks+=4;
        if((!cpuSame||!heapSame||!stackSame||!eventsSame)&&bad++<8)std::printf("population parser%u CPU%d heap%d stack%d events%d\n",trial,cpuSame,heapSame,stackSame,eventsSame);
    }
    if(std::memcmp(original.data(),(void*)G(0x9398e0),original.size()))return 2;
    std::printf("%spopulation parser100000 cases/%llu true/%llu false/%llu preserved upper returns/200000 controlled calls/%llu CPU+heap+stack+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)trueStatus,(unsigned long long)falseStatus,(unsigned long long)highReturn,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original939940 context constructor: actual TLS reads, controlled initializer/thread poll only.
int populationParserContextOracle() {
    std::array<uint8_t,199> original{};std::memcpy(original.data(),(void*)G(0x939940),original.size());
    struct alignas(16) Heap {std::array<uint8_t,64> object{};std::array<uint8_t,16> effect{};} heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::array<uint32_t,2> leaves{0x1bb0,0x241a7bc};
    for(const auto tag:leaves) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    entityLeafTLSInit=reinterpret_cast<uint64_t>(gTlsBlock)+0x638;
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));
    unsigned long oldGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    tse::NativeTebScope actual(gTeb);
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=0x1bb0&&rva!=0x241a7bc))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(rva==0x241a7bc)wr<uint8_t>(entityLeafTLSInit,uint8_t(entityLeafTLSValue));
            else if(entityLeafTLSClear)wr<uint8_t>(entityLeafTLSInit,0);
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto rva:leaves) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::array<uint8_t,0x820> beforeTLS{},expectedTLS{};std::array<uint8_t,32> beforeGlobals{},expectedGlobals{};
    std::mt19937_64 random(0x9399406387c0ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    const uint8_t initialFlags[]={0,1,0x80,0,0xff,2},initFlags[]={0,1,0x80};
    uint64_t checks=0,bad=0,inits=0,polls=0,cold=0,warm=0,clears=0,links=0,worker=0;
    entityNativeTarget=G(0x939940);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(beforeTLS);fill(beforeGlobals);
        std::memcpy(gTlsBlock,beforeTLS.data(),beforeTLS.size());std::memcpy((void*)G(0x2e97510),beforeGlobals.data(),beforeGlobals.size());
        wr<uint32_t>(G(0x2e97518),trial%1024);
        const auto initial=initialFlags[trial%std::size(initialFlags)];entityLeafTLSValue=initFlags[(trial/std::size(initialFlags))%std::size(initFlags)];
        entityLeafTLSClear=trial%5==0;
        gTlsBlock[0x638]=initial;wr<uint64_t>(reinterpret_cast<uint64_t>(gTlsBlock)+0x7c0,trial%4?random()|1:0);
        entityLeafLink=trial%3==0?reinterpret_cast<uint64_t>(gTlsBlock)+0x7c0:0;
        entityLeafNewLink=trial%2?random()|1:0;entityLeafLinkAt=1+(initial==0?(entityLeafTLSValue==0?2:1):0);
        entityLeafReturn=random();for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[1]=reinterpret_cast<uint64_t>(heap.object.data());entityInputCpu.g[4]=rsp;
        std::memcpy(beforeTLS.data(),gTlsBlock,beforeTLS.size());std::memcpy(beforeGlobals.data(),(void*)G(0x2e97510),beforeGlobals.size());
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;if(expectedCalls>expectedEvents.size())return 2;
        std::memcpy(expectedTLS.data(),gTlsBlock,expectedTLS.size());std::memcpy(expectedGlobals.data(),(void*)G(0x2e97510),expectedGlobals.size());
        std::memcpy(gTlsBlock,beforeTLS.data(),beforeTLS.size());std::memcpy((void*)G(0x2e97510),beforeGlobals.data(),beforeGlobals.size());
        heap=beforeHeap;stack=beforeStack;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::CreatePopulationParserContext(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool tlsSame=!std::memcmp(expectedTLS.data(),gTlsBlock,expectedTLS.size()),globalsSame=!std::memcmp(expectedGlobals.data(),(void*)G(0x2e97510),expectedGlobals.size());
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        for(unsigned i=0;i<expectedCalls;++i) {inits+=expectedEvents[i].target==0x241a7bc;polls+=expectedEvents[i].target==0x1bb0;}
        cold+=initial==0;warm+=initial!=0;clears+=entityLeafTLSClear!=0;links+=entityLeafLink!=0;
        worker+=rd<uint64_t>(reinterpret_cast<uint64_t>(beforeTLS.data())+0x7c0)!=0;checks+=6;
        if((!cpuSame||!heapSame||!stackSame||!tlsSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("population context%u CPU%d heap%d stack%d TLS%d globals%d events%d\n",trial,cpuSame,heapSame,stackSame,tlsSame,globalsSame,eventsSame);
    }
    syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);entityLeafTLSInit=0;
    if(std::memcmp(original.data(),(void*)G(0x939940),original.size()))return 2;
    std::printf("%spopulation context100000 cases/%llu cold/%llu warm/%llu required init calls/%llu thread polls/%llu callback clears/%llu worker changes/%llu nonnull workers/%llu CPU+heap+stack+TLS+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)cold,(unsigned long long)warm,(unsigned long long)inits,(unsigned long long)polls,(unsigned long long)clears,
        (unsigned long long)links,(unsigned long long)worker,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native c4f210 executes the original registration bodies; object lifetime callees are controlled.
int worldInitializeOracle() {
    std::array<uint8_t,569> original{};std::memcpy(original.data(),(void*)G(0xc4f210),original.size());
    struct alignas(16) Heap {std::array<uint8_t,0x40> object{};std::array<uint8_t,16> effect{};} heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::array<uint32_t,3> leaves{0x18a0,0x9412e0,0x940940};
    for(const auto tag:leaves) {
        const auto at=G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafReturn=reinterpret_cast<uint64_t>(heap.object.data());
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            if(import)std::abort();const auto rva=liftCode(target);
            if(rva==0xfed200||rva==0xfed280) {
                tse::boot::CallbackRegisters r;
                std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);
                std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(rva!=0x18a0&&rva!=0x9412e0&&rva!=0x940940)std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    struct Span {uint32_t rva;std::vector<uint8_t> before,expected;};
    std::vector<Span> spans;
    for(const auto [rva,size]:std::array<std::pair<uint32_t,unsigned>,7>{{
        {0x4454460,0x140},{0x3ed9998,0x18},{0x3ed69a0,0x20},{0x42eb640,0x10},
        {0x42e6b38,0x20},{0x28b533c,0x10},{0x289b4b8,0x18}}})
        spans.push_back({rva,std::vector<uint8_t>(size),std::vector<uint8_t>(size)});
    std::mt19937_64 random(0xc4f210fed280ull);
    uint64_t checks=0,bad=0,calls=0,registered=0,reset2=0,reset8=0;
    entityNativeTarget=G(0xc4f210);
    const uint32_t modes[]={0,2,8,3,0xffffffff,0x80000000};
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& span:spans) {
            for(auto& b:span.before)b=uint8_t(random());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        for(auto& b:heap.object)b=uint8_t(random());for(auto& b:heap.effect)b=uint8_t(random());
        for(auto& b:stack)b=uint8_t(random());const auto beforeStack=stack;
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        const auto mode=trial%5?modes[(trial/5)%std::size(modes)]:1;
        entityInputCpu.g[1]=(random()&0xffffffff00000000ull)|mode;entityInputCpu.g[4]=rsp;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        const auto beforeHeap=heap;entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        for(auto& span:spans) {
            std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        heap=beforeHeap;stack=beforeStack;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::InitializeWorld(cpu);
#endif
        const bool cpuSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu);
        const bool heapSame=!std::memcmp(&expectedHeap,&heap,sizeof heap),stackSame=stack==expectedStack;
        bool globalsSame=true,eventsSame=service.events.size()==expectedCalls;
        for(const auto& span:spans)globalsSame&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());
        if(expectedCalls>expectedEvents.size())return 2;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        calls+=expectedCalls;registered+=mode==1;reset2+=mode==2;reset8+=mode==8;checks+=5;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("world init%u mode%x CPU%d heap%d stack%d globals%d events%d\n",trial,mode,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    if(std::memcmp(original.data(),(void*)G(0xc4f210),original.size()))return 2;
    std::printf("%sworld init100000 cases/%llu mode1 registrations/%llu mode2 resets/%llu mode8 resets/%llu controlled calls/%llu fullCPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)registered,(unsigned long long)reset2,(unsigned long long)reset8,
        (unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}

// New region/reaction wrapper roots keep original code; selector and reaction leaves are controlled.
int worldHelpersOracle() {
    constexpr uint32_t roots[]={0x15c6d30,0xc1f7a0,0x787030,0xe153e0};
    constexpr unsigned sizes[]={11,83,93,62};
    std::array<std::array<uint8_t,93>,4> original{};
    for(unsigned i=0;i<4;++i)std::memcpy(original[i].data(),(void*)G(roots[i]),sizes[i]);
    struct alignas(16) Heap {
        std::array<uint8_t,0x100> entity{},component{},modelInfo{},model{};
        std::array<uint8_t,17*48> regions{};std::array<uint8_t,8+16*40> list{};
        std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::array<uint32_t,2> leaves{0x791610,0xe14fa0};
    for(const auto tag:leaves) {
        const auto at=G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=0x791610&&rva!=0xe14fa0))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(rva==0xe14fa0&&entityLeafCount&&events.size()==entityLeafCountAt)
                wr<uint32_t>(entityLeafCount,entityLeafNewCount);
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    // Override only test leaves; the production selector reuses its existing recorded translation.
    for(const auto rva:leaves) {
        // This fixture owns the frame binding; replace its selector with the same controlled native leaf.
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
        LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
        service.call(cpu,G(rva),false);
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    struct Span {uint32_t rva;std::array<uint8_t,32> before{},expected{};};
    std::array<Span,3> spans{{{0x3e31ac0},{0x2e9e7d0},{0x3e2d628}}};
    std::mt19937_64 random(0x787030c1f7a0ull);
    const uint16_t indices[]={0,1,14,15,16,0x7fff,0x8000,0xffff};
    uint64_t checks=0,bad=0,calls=0,queries=0,changedLists=0,emptyLists=0;
    for(unsigned routine=0;routine<4;++routine)for(unsigned trial=0;trial<20000;++trial) {
        for(auto& span:spans) {
            for(auto& b:span.before)b=uint8_t(random());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        for(unsigned i=0;i<sizeof heap;++i)reinterpret_cast<uint8_t*>(&heap)[i]=uint8_t(random());
        const auto entity=reinterpret_cast<uint64_t>(heap.entity.data());
        const auto component=reinterpret_cast<uint64_t>(heap.component.data());
        const auto modelInfo=reinterpret_cast<uint64_t>(heap.modelInfo.data());
        heap.entity[0x28]=uint8_t(trial%8);
        wr<uint64_t>(entity+0x50,trial%3?component:0);wr<uint64_t>(component+0x40,trial%5?component:0);
        wr<uint64_t>(entity+0x20,modelInfo);
        wr<uint64_t>(modelInfo+0x58,trial%7?reinterpret_cast<uint64_t>(heap.model.data()):0);
        const uint32_t mode=trial%3?2:uint32_t(random()|0x80000000);
        wr<uint32_t>(G(0x3e31acc),mode);
        wr<uint64_t>(G(0x2e9e7d8),trial%5?reinterpret_cast<uint64_t>(heap.regions.data()):0);
        wr<uint16_t>(G(0x2e9e7e2),uint16_t(trial%18));
        wr<uint32_t>(G(0x3e2d634),uint32_t(random()));
        for(unsigned i=0;i<17;++i) {
            heap.regions[48*i+8]=trial%3?uint8_t(random()):0;
            if(trial%4==0)wr<uint32_t>(reinterpret_cast<uint64_t>(heap.regions.data())+48*i+0x10,rd<uint32_t>(G(0x3e2d634)));
        }
        entityLeafReturn=(random()&0xffffffff00000000ull)|indices[trial%std::size(indices)];
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityLeafCount=routine==3?reinterpret_cast<uint64_t>(heap.list.data()):0;
        entityLeafCountAt=1+trial%3;entityLeafNewCount=trial%17;
        wr<uint32_t>(reinterpret_cast<uint64_t>(heap.list.data()),(trial/17)%17);
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[1]=routine==0?component:routine==3?reinterpret_cast<uint64_t>(heap.list.data()):entity;
        if(routine==2&&mode!=2)entityInputCpu.g[1]=random();
        entityInputCpu.g[4]=rsp;entityNativeTarget=G(roots[routine]);
        for(auto& b:stack)b=uint8_t(random());const auto beforeStack=stack;const auto beforeHeap=heap;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        for(auto& span:spans) {
            std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldEntityHelper(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu),stackSame=stack==expectedStack;
        const bool heapSame=!std::memcmp(&expectedHeap,&heap,sizeof heap);
        bool globalsSame=true,eventsSame=service.events.size()==expectedCalls;
        if(expectedCalls>expectedEvents.size())return 2;
        for(const auto& span:spans)globalsSame&=span.expected==rd<std::array<uint8_t,32>>(G(span.rva));
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        calls+=expectedCalls;queries+=(routine==1||routine==2)&&expectedCalls;
        changedLists+=routine==3&&expectedCalls>=entityLeafCountAt;emptyLists+=routine==3&&!expectedCalls;checks+=5;
        if((!cpuSame||!stackSame||!heapSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("world helper%x case%u CPU%d heap%d stack%d globals%d events%d\n",roots[routine],trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    for(const auto rva:leaves)tse::boot::setExternalCallback(G(rva),{});
    entityLeafCount=0;
    for(unsigned i=0;i<4;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),sizes[i]))return 2;
    std::printf("%sworld helpers80000 cases/%llu controlled calls/%llu region queries/%llu changed lists/%llu empty lists/%llu fullCPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct exports: ",
#endif
        (unsigned long long)calls,(unsigned long long)queries,(unsigned long long)changedLists,(unsigned long long)emptyLists,
        (unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native world-list wrappers operate on retained objects/nodes; pool/lock/allocation leaves are controlled.
int worldListOracle() {
    constexpr uint32_t roots[]={0x9412e0,0x940940};constexpr unsigned sizes[]={152,141};
    std::array<std::array<uint8_t,152>,2> original{};
    for(unsigned i=0;i<2;++i)std::memcpy(original[i].data(),(void*)G(roots[i]),sizes[i]);
    struct alignas(16) Heap {
        std::array<uint8_t,0x40> object{};std::array<uint64_t,4> list{};
        std::array<std::array<uint64_t,2>,16> nodes{};
        std::array<uint8_t,0x80> allocation{};std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::array<uint32_t,5> leaves{0x1597e0,0x15a7c0,0x93e670,0x18a0,0x18d0};
    for(const auto tag:leaves) {
        const auto at=G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafReturn=reinterpret_cast<uint64_t>(heap.allocation.data());
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(import||(rva!=0x1597e0&&rva!=0x15a7c0&&rva!=0x93e670&&rva!=0x18a0&&rva!=0x18d0))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    struct Span {uint32_t rva;std::array<uint8_t,64> before{},expected{};};
    std::array<Span,2> spans{{{0x3ed9988},{0x3ed9aa0}}};
    std::mt19937_64 random(0x9412e0940940ull);
    uint64_t checks=0,bad=0,calls=0,removed=0,appended=0,empty=0,invalid=0;
    for(unsigned routine=0;routine<2;++routine)for(unsigned trial=0;trial<20000;++trial) {
        for(auto& span:spans) {
            for(auto& b:span.before)b=uint8_t(random());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        invalid+=routine==0&&!(rd<uint8_t>(G(0x3ed99a8))&1);
        for(unsigned i=0;i<sizeof heap;++i)reinterpret_cast<uint8_t*>(&heap)[i]=uint8_t(random());
        const auto n=trial%17;const auto list=reinterpret_cast<uint64_t>(heap.list.data());
        for(unsigned i=0;i<16;++i) {
            heap.nodes[i][0]=random();heap.nodes[i][1]=i+1<n?reinterpret_cast<uint64_t>(heap.nodes[i+1].data()):0;
        }
        heap.list[0]=n?reinterpret_cast<uint64_t>(heap.nodes[0].data()):0;
        heap.list[1]=n?reinterpret_cast<uint64_t>(heap.nodes[n-1].data()):0;
        const auto count=uint32_t(random());wr<uint32_t>(list+0x10,count);
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[1]=routine?list:reinterpret_cast<uint64_t>(heap.object.data());
        entityInputCpu.g[2]=trial%3?random()|1:0;entityInputCpu.g[4]=rsp;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        for(auto& b:stack)b=uint8_t(random());const auto beforeStack=stack;const auto beforeHeap=heap;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityNativeTarget=G(roots[routine]);entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        for(auto& span:spans) {
            std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldList(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu),stackSame=stack==expectedStack;
        const bool heapSame=!std::memcmp(&expectedHeap,&heap,sizeof heap);
        bool globalsSame=true,eventsSame=service.events.size()==expectedCalls;
        if(expectedCalls>expectedEvents.size())return 2;
        for(const auto& span:spans)globalsSame&=span.expected==rd<std::array<uint8_t,64>>(G(span.rva));
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        calls+=expectedCalls;removed+=routine?n:0;appended+=routine&&entityInputCpu.g[2]!=0;empty+=routine&&!n;checks+=5;
        if((!cpuSame||!stackSame||!heapSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("world list%x case%u CPU%d heap%d stack%d globals%d events%d\n",roots[routine],trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    for(unsigned i=0;i<2;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),sizes[i]))return 2;
    std::printf("%sworld list40000 cases/%llu controlled calls/%llu removed nodes/%llu appended/%llu empty lists/%llu invalid manager gates/%llu fullCPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct exports: ",
#endif
        (unsigned long long)calls,(unsigned long long)removed,(unsigned long long)appended,(unsigned long long)empty,
        (unsigned long long)invalid,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native1597e0 resets retained manager slots/blocks; allocator/free services stay controlled; actual ccca30 clears its linked nodes.
int worldManagerOracle(bool linked=false) {
    std::array<uint8_t,153> original{};
    std::array<uint8_t,87> listOriginal{};std::memcpy(listOriginal.data(),(void*)G(0xccca30),listOriginal.size());std::memcpy(original.data(),(void*)G(0x1597e0),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x60> manager{};
        std::array<uint64_t,18> oldSlots{},newSlots{};
        std::array<std::array<uint64_t,2>,16> nodes{};std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    for(const auto tag:{0x18b0u,0x18d0u}) {
        const auto at=G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafReturn=reinterpret_cast<uint64_t>(heap.newSlots.data());
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices,tse::audio::AmbientListServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(!import&&rva==0xccca30) {
#ifdef TSE_BOOT_WORLD_FRAME
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
                std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,registers);
                std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
                std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
                tse::audio::clearLinkedList({cpu.x,cpu.g},*this);
#endif
                return;
            }
            if(import||(rva!=0x18b0&&rva!=0x18d0))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
        void free(tse::audio::AmbientRegisters registers) final {
            LiftCpu cpu;
            std::memcpy(cpu.x,registers.x,sizeof cpu.x);
            std::memcpy(cpu.g,registers.g,sizeof cpu.g);
            call(cpu,G(0x18d0),false);
            std::memcpy(registers.x,cpu.x,sizeof cpu.x);
            std::memcpy(registers.g,cpu.g,sizeof cpu.g);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0x1597e09412e0ull);
    uint64_t checks=0,bad=0,calls=0,allocations=0,frees=0,empty=0;
    entityNativeTarget=G(linked?0xccca30:0x1597e0);
    for(unsigned trial=0;trial<50000;++trial) {
        for(unsigned i=0;i<sizeof heap;++i)reinterpret_cast<uint8_t*>(&heap)[i]=uint8_t(random());
        const auto manager=reinterpret_cast<uint64_t>(heap.manager.data());const auto n=trial%17;
        const auto oldSlots=reinterpret_cast<uint64_t>(heap.oldSlots.data());
        wr<uint16_t>(manager+0x1a,trial&1?uint16_t(random())|1:0);
        wr<uint64_t>(manager+0x10,(trial&1)||trial%3?oldSlots:0);
        for(unsigned i=0;i<16;++i) {
            heap.nodes[i][0]=trial%(i+2)?random()|1:0;
            heap.nodes[i][1]=i+1<n?reinterpret_cast<uint64_t>(heap.nodes[i+1].data()):0;
        }
        wr<uint64_t>(manager+0x20,n?reinterpret_cast<uint64_t>(heap.nodes[0].data()):0);empty+=!n;
        entityLeafLink=0;entityLeafLinkAt=1;
        if(linked&&n&&trial%4) {
            entityLeafLink=manager+0x20;
            entityLeafNewLink=trial%4==1?0:manager+0x30;
            wr<uint64_t>(manager+0x38,trial%4==2?(n>1?reinterpret_cast<uint64_t>(heap.nodes[1].data()):0):manager+0x40);
            wr<uint64_t>(manager+0x48,n>2?reinterpret_cast<uint64_t>(heap.nodes[2].data()):0);
        }
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[1]=manager+(linked?0x20:0);entityInputCpu.g[4]=rsp;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        for(auto& b:stack)b=uint8_t(random());const auto beforeStack=stack;const auto beforeHeap=heap;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        if(linked)tse::audio::clearLinkedList({cpu.x,cpu.g},service);
        else tse::traffic::WorldList(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu),stackSame=stack==expectedStack;
        const bool heapSame=!std::memcmp(&expectedHeap,&heap,sizeof heap);
        bool eventsSame=service.events.size()==expectedCalls;if(expectedCalls>expectedEvents.size())return 2;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i) {
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
            allocations+=service.events[i].target==0x18b0;frees+=service.events[i].target==0x18d0;
        }
        calls+=expectedCalls;checks+=4;
        if((!cpuSame||!stackSame||!heapSame||!eventsSame)&&bad++<8)
            std::printf("world %s%u CPU%d heap%d stack%d events%d\n",linked?"linked":"manager",trial,cpuSame,heapSame,stackSame,eventsSame);
    }
    if(std::memcmp(original.data(),(void*)G(0x1597e0),original.size())||std::memcmp(listOriginal.data(),(void*)G(0xccca30),listOriginal.size()))return 2;
    entityLeafLink=0;
    std::printf("%sworld %s50000 cases/%llu controlled calls/%llu allocations/%llu frees/%llu empty chains/%llu fullCPU+heap+stack+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        linked?"linked":"manager",(unsigned long long)calls,(unsigned long long)allocations,(unsigned long long)frees,(unsigned long long)empty,
        (unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original93e670 builds its encoded-pool reference stores; allocation services are controlled.
int worldReferenceConstructorOracle(bool nativeStorage=false,bool worldConstruction=false,bool initializeWorld=false) {
    const uint32_t root=initializeWorld?0xc4f210:worldConstruction?0x9412e0:0x93e670;
    std::vector<uint8_t> original(initializeWorld?569:worldConstruction?152:1293);std::memcpy(original.data(),(void*)G(root),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x60> object{},poolA{},poolB{},manager{};
        std::array<std::array<uint8_t,0x30>,2> a{},b{};
        std::array<uint64_t,8> bitmapA{},bitmapB{};
        std::array<std::array<uint8_t,0x20>,2> headers{};
        std::array<std::array<uint8_t,33*0x40>,2> records{};
        std::array<uint8_t,16> effect{};
    } heap;
    struct alignas(16) Storage {
        std::array<uint8_t,0x20> world{},worldListNode{};std::array<uint8_t,0x60> pool{};std::array<uint8_t,16> flags{};
        std::array<std::array<uint8_t,0x20>,2> nodes{};
        std::array<uint64_t,18> blocks{};
        std::array<uint8_t,2720*64> data{};
    } storage;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::array<uint64_t,6> returns{reinterpret_cast<uint64_t>(heap.headers[0].data()),
        nativeStorage?reinterpret_cast<uint64_t>(storage.nodes[0].data()):reinterpret_cast<uint64_t>(heap.headers[1].data()),
        reinterpret_cast<uint64_t>(heap.headers[1].data()),reinterpret_cast<uint64_t>(storage.nodes[1].data())};
    if(initializeWorld)returns={reinterpret_cast<uint64_t>(storage.world.data()),
        reinterpret_cast<uint64_t>(heap.headers[0].data()),reinterpret_cast<uint64_t>(storage.nodes[0].data()),
        reinterpret_cast<uint64_t>(heap.headers[1].data()),reinterpret_cast<uint64_t>(storage.nodes[1].data()),
        reinterpret_cast<uint64_t>(storage.worldListNode.data())};
    entityLeafReturns=reinterpret_cast<uint64_t>(returns.data());
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    const std::vector<uint32_t> leaves=nativeStorage?std::vector<uint32_t>{0x18b0,0x18a0}:std::vector<uint32_t>{0x159880};
    unsigned leafIndex=0;
    for(const auto tag:leaves) {
        const auto at=nativeStorage?G(0x3200200+32*leafIndex++):G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
        if(nativeStorage) {wr<uint8_t>(G(tag),0xe9);wr<int32_t>(G(tag)+1,int32_t(at-(G(tag)+5)));}
    }
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;const std::array<uint64_t,6>& returns;
        bool nativeStorage,initializeWorld;tse::traffic::BootTrafficServices boot;
        explicit Service(const std::array<uint64_t,6>& r,bool actual,bool init):returns(r),nativeStorage(actual),initializeWorld(init) {}
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(!import&&rva==0x1e700f0) {
#ifdef TSE_BOOT_WORLD_FRAME
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
                std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,registers);
                std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
                std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
                tse::traffic::PopulationSlotAllocate(cpu);
#endif
                return;
            }
            if(nativeStorage&&!import&&(rva==0x159880||rva==0x159a90||rva==0x15a180||rva==0x15d270||rva==0x1597e0||rva==0x93e670||rva==0x9412e0||rva==0x940940)) {
#ifdef TSE_BOOT_WORLD_FRAME
                boot.call(cpu,target,false);
#else
                tse::traffic::WorldList(cpu,target);
#endif
                return;
            }
            if(nativeStorage&&!import&&(rva==0x15a7c0||rva==0xccca30||rva==0xfed200||rva==0xfed280)) {
                boot.call(cpu,target,false);return;
            }
            if(import||(nativeStorage?(rva!=0x18b0&&rva!=0x18a0):rva!=0x159880)||events.size()>=(initializeWorld?6u:nativeStorage?4u:2u))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            cpu.g[0]=returns[events.size()-1];std::memcpy(cpu.x,entityLeafVector.data(),16);
        }
    } service(returns,nativeStorage,initializeWorld);
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0x93e6709412e0ull);
    uint64_t checks=0,bad=0,smallDivisions=0,wideDivisions=0,recordCount=0;
    entityNativeTarget=G(root);
    for(unsigned trial=0;trial<(nativeStorage?2000u:20000u);++trial) {
        for(unsigned i=0;i<sizeof heap;++i)reinterpret_cast<uint8_t*>(&heap)[i]=uint8_t(random());
        if(nativeStorage)for(size_t i=0;i<sizeof storage;i+=8)wr<uint64_t>((uint64_t)&storage+i,random());
        std::array<uint8_t,0x140> beforeGlobals{};for(auto& v:beforeGlobals)v=uint8_t(random());
        std::memcpy((void*)G(0x3ed9940),beforeGlobals.data(),beforeGlobals.size());
        const auto pa=reinterpret_cast<uint64_t>(heap.poolA.data()),pb=reinterpret_cast<uint64_t>(heap.poolB.data());
        const auto keyA=std::rotl(random(),31),keyB=std::rotl(random(),27);
        const auto encodedA=std::rotr(std::rotr(~pa,int((keyA&31)+4)),32)^keyA;
        const auto encodedB=std::rotr(std::rotr(~pb,32),int((keyB&31)+2))^keyB;
        wr<uint8_t>(G(0x3ed9950),uint8_t(random())|1);wr<uint8_t>(G(0x3ed9968),uint8_t(random())|1);
        wr<uint64_t>(G(0x3ed9958),encodedA);wr<uint64_t>(G(0x3ed9960),std::rotr(keyA,31));
        wr<uint64_t>(G(0x3ed9970),encodedB);wr<uint64_t>(G(0x3ed9978),std::rotr(keyB,27));
        wr<uint64_t>(G(0x3ed9998),reinterpret_cast<uint64_t>(heap.manager.data()));
        for(unsigned i=0;i<2;++i) {
            const auto pool=i?pb:pa;auto& allocations=i?heap.b:heap.a;
            const auto first=reinterpret_cast<uint64_t>(allocations[0].data());
            wr<uint64_t>(first,reinterpret_cast<uint64_t>(allocations[1].data()));
            wr<uint64_t>(reinterpret_cast<uint64_t>(allocations[1].data()),0);
            wr<uint64_t>(pool+0x18,2);wr<uint64_t>(pool+0x28,first);
            const uint64_t stride=(trial&(1u<<i))?(0x100000000ull+(random()&0xffff)):0x30;
            const auto index=random()%96;
            wr<uint64_t>(pool+8,first-stride*index);wr<uint64_t>(pool+0x20,stride);
            wr<uint64_t>(pool+0x38,reinterpret_cast<uint64_t>((i?heap.bitmapB:heap.bitmapA).data()));
            wideDivisions+=stride>0xffffffff;smallDivisions+=stride<=0xffffffff;
            const auto n=nativeStorage?(i?64u:2560u):uint32_t(1+(trial*(i?7:1))%33);recordCount+=n;
            if(!nativeStorage) {
                wr<uint32_t>(returns[i]+8,(uint32_t(random())&0xffff0000)|n);
                wr<uint64_t>(returns[i]+0x10,reinterpret_cast<uint64_t>(heap.records[i].data()));
            }
        }
        if(nativeStorage) {
            const auto manager=reinterpret_cast<uint64_t>(heap.manager.data());
            const uint32_t start=worldConstruction?0:trial%64,capacity=worldConstruction?2720:2624+trial%32;
            wr<uint32_t>(manager,2720);wr<uint64_t>(manager+8,reinterpret_cast<uint64_t>(storage.data.data()));
            wr<uint64_t>(manager+0x10,reinterpret_cast<uint64_t>(storage.blocks.data()));
            wr<uint16_t>(manager+0x18,1);wr<uint16_t>(manager+0x1a,18);wr<uint64_t>(manager+0x20,0);
            storage.blocks[0]=(uint64_t(capacity)<<32)|start;
        }
        if(worldConstruction) {
            const auto pool=reinterpret_cast<uint64_t>(storage.pool.data());const auto key=std::rotl(random(),29);
            const auto encoded=std::rotr(std::rotr(~pool,32),int((key&31)+1))^key;
            wr<uint8_t>(G(0x3ed99a8),uint8_t(random())|1);
            wr<uint64_t>(G(0x3ed99b0),encoded);wr<uint64_t>(G(0x3ed99b8),std::rotr(key,29));
            wr<uint64_t>(pool+8,reinterpret_cast<uint64_t>(heap.object.data()));
            wr<uint64_t>(pool+0x10,reinterpret_cast<uint64_t>(storage.flags.data()));
            wr<uint32_t>(pool+0x1c,0x60);wr<uint32_t>(pool+0x20,0);
            wr<uint32_t>(reinterpret_cast<uint64_t>(heap.object.data()),trial&1?0xffffffff:1);
            wr<uint64_t>(G(0x3ed9ac0),random());
        }
        if(initializeWorld) {
            for(unsigned i=0;i<0x140;i+=8)wr<uint64_t>(G(0x4454460)+i,random());
            for(unsigned i=0;i<0x20;i+=8)wr<uint64_t>(G(0x3ed69a0)+i,random());
            wr<uint64_t>(G(0x3ed69a8),0);wr<uint64_t>(G(0x3ed69b0),0);wr<uint32_t>(G(0x3ed69b8),0);
        }
        const auto registrationsBefore=rd<std::array<uint8_t,0x140>>(G(0x4454460));
        const auto worldListBefore=rd<std::array<uint8_t,0x20>>(G(0x3ed69a0));
        const auto publishedBefore=rd<uint64_t>(G(0x3ed9ac0));
        const auto globalsBefore=rd<std::array<uint8_t,0x140>>(G(0x3ed9940));
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[1]=initializeWorld?(random()&0xffffffff00000000ull)|1:reinterpret_cast<uint64_t>(worldConstruction?storage.world.data():heap.object.data());entityInputCpu.g[4]=rsp;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        for(auto& v:stack)v=uint8_t(random());const auto beforeStack=stack;const auto beforeHeap=heap;const auto beforeStorage=storage;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;const auto expectedStorage=storage;
        const auto expectedRegistrations=rd<std::array<uint8_t,0x140>>(G(0x4454460));
        const auto expectedWorldList=rd<std::array<uint8_t,0x20>>(G(0x3ed69a0));
        const auto expectedGlobals=rd<std::array<uint8_t,0x140>>(G(0x3ed9940));const auto expectedPublished=rd<uint64_t>(G(0x3ed9ac0));
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls!=(initializeWorld?6u:nativeStorage?4u:2u))return 2;
        stack=beforeStack;heap=beforeHeap;storage=beforeStorage;
        std::memcpy((void*)G(0x3ed9940),globalsBefore.data(),globalsBefore.size());wr<uint64_t>(G(0x3ed9ac0),publishedBefore);
        std::memcpy((void*)G(0x4454460),registrationsBefore.data(),registrationsBefore.size());
        std::memcpy((void*)G(0x3ed69a0),worldListBefore.data(),worldListBefore.size());
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        if(initializeWorld)tse::traffic::InitializeWorld(cpu);else tse::traffic::WorldList(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap);
        const bool stackSame=stack==expectedStack,globalsSame=expectedGlobals==rd<std::array<uint8_t,0x140>>(G(0x3ed9940))&&expectedPublished==rd<uint64_t>(G(0x3ed9ac0))&&expectedRegistrations==rd<std::array<uint8_t,0x140>>(G(0x4454460))&&expectedWorldList==rd<std::array<uint8_t,0x20>>(G(0x3ed69a0));
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size();++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        const bool storageSame=!nativeStorage||!std::memcmp(&storage,&expectedStorage,sizeof storage);
        checks+=nativeStorage?6:5;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame||!storageSame)&&bad++<8)
            std::printf("world reference%u CPU%d heap%d stack%d globals%d events%d storage%d\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,storageSame);
    }
    entityLeafReturns=0;
    if(std::memcmp(original.data(),(void*)G(root),original.size()))return 2;
    std::printf("%s%s%u cases/%u actual slot pops/%u %s calls/%llu narrow divisions/%llu wide divisions/%llu retained records/%llu fullCPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        initializeWorld?"world mode1 init":worldConstruction?"world construction":"world reference",nativeStorage?2000u:20000u,nativeStorage?8000u:80000u,initializeWorld?12000u:nativeStorage?8000u:40000u,
        nativeStorage?"controlled allocation (actual storage)":"controlled storage",
        (unsigned long long)smallDivisions,(unsigned long long)wideDivisions,(unsigned long long)recordCount,
        (unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original159880 operates on retained free blocks; coalescing/allocation/reinsert services controlled.
int worldStorageOracle() {
    std::array<uint8_t,523> original{};std::memcpy(original.data(),(void*)G(0x159880),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x60> manager{},header{};std::array<uint8_t,0x30> node{};
        std::array<uint64_t,18> blocks{};std::array<uint8_t,64*64> data{};
        std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    entityLeafHeapHeader=reinterpret_cast<uint64_t>(heap.header.data());
    entityLeafHeapNode=reinterpret_cast<uint64_t>(heap.node.data());
    entityLeafReturn=entityLeafHeapHeader;entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    const auto manager=reinterpret_cast<uint64_t>(heap.manager.data());entityLeafMerge=manager;
    unsigned leafIndex=0;
    for(const auto tag:{0x15a180u,0x18b0u,0x18a0u,0x159a90u}) {
        // 18a0/18b0 are only16 bytes apart; put24-byte tagged stubs in the fixture page.
        const auto at=G(0x3200200+32*leafIndex++),entry=G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
        wr<uint8_t>(entry,0xe9);wr<int32_t>(entry+1,int32_t(at-(entry+5)));
    }
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(import||(rva!=0x15a180&&rva!=0x18b0&&rva!=0x18a0&&rva!=0x159a90))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(rva==0x15a180) {
                wr<uint16_t>(entityLeafMerge+0x18,1);
                wr<uint32_t>(rd<uint64_t>(entityLeafMerge+0x10)+4,entityLeafMergedCapacity);
            }
            cpu.g[0]=rva==0x18a0?entityLeafHeapNode:entityLeafHeapHeader;
            std::memcpy(cpu.x,entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0x15988093e670ull);uint64_t checks=0,bad=0,calls=0,merges=0,allocations=0,reinsert=0,empty=0;
    entityNativeTarget=G(0x159880);
    for(unsigned trial=0;trial<50000;++trial) {
        for(unsigned i=0;i<sizeof heap;++i)reinterpret_cast<uint8_t*>(&heap)[i]=uint8_t(random());
        const auto kind=trial%7;const uint16_t n=kind==0?0:uint16_t(1+trial%17);
        empty+=!n;uint32_t request=1+random()%64,sum=0;
        for(unsigned i=0;i<18;++i) {
            uint32_t capacity=1+random()%20;
            if(kind==1&&i==0)capacity=request+random()%64;
            if(kind==2)capacity=i==n/2?request+random()%64:0;
            if(kind==5)capacity=0x40000000;
            heap.blocks[i]=(uint64_t(capacity)<<32)|(random()%64);if(i<n)sum+=capacity;
        }
        if(kind==3)request=sum;
        if(kind==4)request=sum+1;
        if(kind==5)request=0x80000000;
        if(kind==6)request=0;
        entityLeafMergedCapacity=sum;
        wr<uint64_t>(manager+8,reinterpret_cast<uint64_t>(heap.data.data()));
        wr<uint64_t>(manager+0x10,reinterpret_cast<uint64_t>(heap.blocks.data()));wr<uint16_t>(manager+0x18,n);
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[1]=manager;entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|request;entityInputCpu.g[4]=rsp;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        for(auto& v:stack)v=uint8_t(random());const auto beforeStack=stack;const auto beforeHeap=heap;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls>4)return 2;
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldList(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap);
        const bool stackSame=stack==expectedStack;bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size();++i) {
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
            merges+=service.events[i].target==0x15a180;allocations+=service.events[i].target==0x18b0;
            reinsert+=service.events[i].target==0x159a90;
        }
        calls+=expectedCalls;checks+=4;
        if((!cpuSame||!heapSame||!stackSame||!eventsSame)&&bad++<8)
            std::printf("world storage%u CPU%d heap%d stack%d events%d\n",trial,cpuSame,heapSame,stackSame,eventsSame);
    }
    entityLeafMerge=entityLeafHeapHeader=entityLeafHeapNode=0;
    if(std::memcmp(original.data(),(void*)G(0x159880),original.size()))return 2;
    std::printf("%sworld storage50000 cases/%llu controlled calls/%llu coalesces/%llu allocations/%llu remainder inserts/%llu empty/%llu fullCPU+heap+stack+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)calls,(unsigned long long)merges,(unsigned long long)allocations,(unsigned long long)reinsert,
        (unsigned long long)empty,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}


// Original compaction/reinsert/array insertion closure; only allocation/free are controlled.
int worldStorageHelpersOracle(bool zones=false) {
    const std::array<uint32_t,3> roots=zones?std::array<uint32_t,3>{0xdae3e0,0xdae510,0}:std::array<uint32_t,3>{0x15a180,0x159a90,0x15d270};
    const unsigned rootCount=zones?2:3;
    const std::array<size_t,3> lengths=zones?std::array<size_t,3>{304,322,0}:std::array<size_t,3>{353,895,1163};
    std::array<std::vector<uint8_t>,3> original;
    for(unsigned i=0;i<rootCount;++i) {
        original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);
    }
    // Installed Wine UCRT export enters directly from the game's untouched2479f20 IAT jump.
    if(!zones) {
        const auto ucrt=pe::map(std::string(std::getenv("HOME"))+"/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll",0x5e0000000000);
        wr<uint64_t>(G(0x51223c4),ucrt.exports.at("memmove"));
    }
    struct alignas(16) Heap {
        std::array<uint8_t,0x60> manager{};
        std::array<uint64_t,512> blocks{},arena{};
        std::array<std::array<uint8_t,0x20>,8> nodes{},headers{};
        std::array<uint8_t,256*64> data{};
        std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    const auto manager=reinterpret_cast<uint64_t>(heap.manager.data());
    const auto blocks=reinterpret_cast<uint64_t>(heap.blocks.data());
    const auto data=reinterpret_cast<uint64_t>(heap.data.data());
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());entityLeafReturn=0x7ae0341093ull;
    unsigned leafIndex=0;
    for(const auto tag:{0x18b0u,0x18d0u}) {
        const auto at=G(0x3200200+32*leafIndex++),entry=G(tag);
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
        wr<uint8_t>(entry,0xe9);wr<int32_t>(entry+1,int32_t(at-(entry+5)));
    }
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;tse::traffic::BootTrafficServices boot;
        uint64_t insertions=0,moves=0;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(!import&&(rva==0x15a180||rva==0x159a90||rva==0x15d270)) {
                insertions+=rva==0x15d270;
#ifdef TSE_BOOT_WORLD_FRAME
                boot.call(cpu,target,false);
#else
                tse::traffic::WorldList(cpu,target);
#endif
                return;
            }
            if(!import&&rva==0x2479f20) {++moves;boot.call(cpu,target,false);return;}
            if(import||(rva!=0x18b0&&rva!=0x18d0))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            cpu.g[0]=rva==0x18b0?entityLeafHeapHeader:entityLeafReturn;
            std::memcpy(cpu.x,entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0x15a180159a90ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,calls=0,allocations=0,frees=0,grows=0,overlaps=0,noInsert=0;
    for(unsigned routine=0;routine<rootCount;++routine)for(unsigned trial=0;trial<50000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        entityLeafHeapHeader=reinterpret_cast<uint64_t>(heap.arena.data());
        wr<uint32_t>(manager,256);wr<uint64_t>(manager+8,data);
        wr<uint64_t>(manager+0x10,blocks);wr<uint16_t>(manager+0x1a,512);
        entityInputCpu.g[1]=manager;entityInputCpu.g[4]=rsp;entityNativeTarget=G(roots[routine]);
        if(zones) {
            const uint16_t count=trial%13==0?0:uint16_t(trial%(routine?65:49));
            const bool grow=routine==0||trial%3==0;const uint32_t amount=trial%17;
            wr<uint16_t>(manager+0x18,count);wr<uint16_t>(manager+0x1a,grow?count:512);
            if(!count&&(trial&1)&&grow)wr<uint64_t>(manager+0x10,0);
            if(grow&&count&&trial%5==0) {entityLeafHeapHeader=blocks+8*(trial%4);++overlaps;}
            grows+=grow;entityInputCpu.g[1]=manager+0x10;
            entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|(routine?amount:count+amount);
            if(routine==0)entityInputCpu.g[8]=(random()&0xffffffff00000000ull)|count;
        } else if(routine==0) {
            const auto kind=trial%7;const uint16_t count=kind==0?0:1+trial%17;
            wr<uint16_t>(manager+0x18,count);wr<uint64_t>(manager+0x20,kind==1?0:reinterpret_cast<uint64_t>(heap.nodes[0].data()));
            for(unsigned i=0;i<count;++i) {
                const uint32_t start=8+i*10+random()%3,capacity=kind==3&&i==0?0:1+random()%3;
                heap.blocks[i]=(uint64_t(capacity)<<32)|start;
            }
            if(kind==2&&count)heap.blocks[0]=(uint64_t(3)<<32)|253;
            for(unsigned i=0;i<8;++i) {
                const auto node=reinterpret_cast<uint64_t>(heap.nodes[i].data());
                const auto header=reinterpret_cast<uint64_t>(heap.headers[i].data());
                const uint32_t index=i<3?8+i:random()%256;
                wr<uint64_t>(node,trial%(i+3)==0?0:header);
                wr<uint64_t>(node+8,i==7?0:reinterpret_cast<uint64_t>(heap.nodes[i+1].data()));
                wr<uint32_t>(header+0xc,index);wr<uint64_t>(header+0x10,data+64*index);
            }
        } else if(routine==1) {
            const uint16_t count=trial%13==0?0:1+trial%191;
            wr<uint32_t>(manager,4096);wr<uint16_t>(manager+0x18,count);
            wr<uint16_t>(manager+0x1a,trial%3==0?count:512);
            if(!count&&(trial&1)&&trial%3==0)wr<uint64_t>(manager+0x10,0);
            for(unsigned i=0;i<count;++i)heap.blocks[i]=(uint64_t(3)<<32)|(8+8*i);
            const unsigned j=count?random()%count:0;uint32_t start=0,capacity=2;
            switch(trial%8) {
            case 0:break;
            case 1:start=8+8*j+3;break;
            case 2:start=8+8*j-2;break;
            case 3:start=11+8*j;capacity=5;break;
            case 4:start=16+8*count;break;
            case 5:start=9+8*j;break;
            case 6:capacity=0;break;
            case 7:start=0xfffffff0;capacity=32;break;
            }
            entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|start;
            entityInputCpu.g[8]=(random()&0xffffffff00000000ull)|capacity;
        } else {
            const uint16_t count=trial%13==0?0:trial%256;
            const bool grow=trial%3==0;const int32_t index=trial%17==0?-3:count?random()%(count+1):0;
            const int32_t amount=trial%17==0?-7:trial%11==0?0:1+random()%16;
            noInsert+=amount<=0;grows+=grow&&amount>0;
            wr<uint16_t>(manager+0x18,count);wr<uint16_t>(manager+0x1a,grow?count:512);
            if(!count&&(trial&1)&&trial%3==0)wr<uint64_t>(manager+0x10,0);
            if(grow&&amount>0&&count&&trial%5==0) {
                entityLeafHeapHeader=blocks+8*(trial%4);++overlaps;
            }
            entityInputCpu.g[1]=manager+0x10;
            entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|uint32_t(index);
            entityInputCpu.g[8]=(random()&0xffffffff00000000ull)|uint32_t(amount);
        }
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        const auto beforeStack=stack;const auto beforeHeap=heap;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls>2)return 2;
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        service.boot.call(cpu,entityNativeTarget,false);
#else
        tse::traffic::WorldList(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap);
        const bool stackSame=stack==expectedStack;bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size();++i) {
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
            allocations+=service.events[i].target==0x18b0;frees+=service.events[i].target==0x18d0;
        }
        calls+=expectedCalls;checks+=4;
        if((!cpuSame||!heapSame||!stackSame||!eventsSame)&&bad++<8)
            std::printf("world storage helper%x case%u CPU%d heap%d stack%d events%d\n",roots[routine],trial,cpuSame,heapSame,stackSame,eventsSame);
    }
    entityLeafHeapHeader=0;
    for(unsigned i=0;i<rootCount;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    std::printf("%sworld %s%u cases/%llu allocation-free calls/%llu allocations/%llu frees/%llu actual memmoves/%llu actual nested inserts/%llu growth inputs/%llu allocation overlaps/%llu nonpositive inserts/%llu fullCPU+heap+stack+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        zones?"zone arrays":"storage helpers",50000*rootCount,
        (unsigned long long)calls,(unsigned long long)allocations,(unsigned long long)frees,
        (unsigned long long)service.moves,(unsigned long long)service.insertions,(unsigned long long)grows,
        (unsigned long long)overlaps,(unsigned long long)noInsert,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}


// Originalff1b00 fragment-child bit query; null owner and all three native tables, signed slot addressing.
int worldPopulationEntryOracle() {
    std::array<uint8_t,105> original{};std::memcpy(original.data(),(void*)G(0xff1b00),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0xc0> object{};
        std::array<uint8_t,0x170> owner{};
        std::array<uint8_t,0x100> descriptor{};
        std::array<uint8_t,0x30> collections{};
        std::array<std::array<uint8_t,0xe0>,3> collection{};
        std::array<std::array<uint64_t,17>,3> slots{};
        std::array<std::array<std::array<uint8_t,0x20>,17>,3> properties{};
        std::array<uint32_t,8> bits{};
        uint64_t bitPointer=0;
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    std::mt19937_64 random(0xff1b001dbddb0ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,on=0,off=0,negative=0,upper=0;
    std::array<uint64_t,4> branches{};
    entityNativeTarget=G(0xff1b00);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        const auto object=reinterpret_cast<uint64_t>(heap.object.data());
        const auto owner=reinterpret_cast<uint64_t>(heap.owner.data());
        const auto descriptor=reinterpret_cast<uint64_t>(heap.descriptor.data());
        const auto collections=reinterpret_cast<uint64_t>(heap.collections.data());
        const bool missing=trial%4==0;
        const uint32_t mode=trial%4==1?1:trial%4==2?2:uint32_t(random())|3u;
        const unsigned variant=mode==1?1:mode==2?2:0;
        ++branches[missing?0:variant+1];
        heap.bitPointer=reinterpret_cast<uint64_t>(heap.bits.data());
        wr<uint64_t>(object+0x68,missing?0:owner);wr<uint64_t>(owner+0x160,reinterpret_cast<uint64_t>(&heap.bitPointer));
        wr<uint64_t>(object+0x78,missing?0:descriptor);wr<uint64_t>(descriptor+0xf0,collections);
        wr<uint32_t>(object+0xb8,mode);
        for(unsigned v=0;v<3;++v) {
            const auto collection=reinterpret_cast<uint64_t>(heap.collection[v].data());
            wr<uint64_t>(collections+0x10+v*8,collection);
            wr<uint64_t>(collection+0xd0,reinterpret_cast<uint64_t>(heap.slots[v].data()+1));
            for(unsigned i=0;i<17;++i)heap.slots[v][i]=reinterpret_cast<uint64_t>(heap.properties[v][i].data());
        }
        const int32_t index=int32_t(trial%17)-1;negative+=index<0;
        entityInputCpu.g[1]=object;entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|uint32_t(index);entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        on+=(expectedCpu.g[0]&255)==1;off+=(expectedCpu.g[0]&255)==0;
        upper+=(expectedCpu.g[0]&~255ull)!=0;
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::FragmentChildEnabled(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        checks+=3;if((!cpuSame||!heapSame||!stackSame)&&bad++<8)std::printf("world enable query%u CPU%d heap%d stack%d\n",trial,cpuSame,heapSame,stackSame);
    }
    if(std::memcmp(original.data(),(void*)G(0xff1b00),original.size()))return 2;
    std::printf("%sworld fragment child enabled100000 cases/%llu null/%llu default/%llu table1/%llu table2/%llu enabled/%llu disabled/%llu negative slots/%llu preserved upper-bit results/%llu fullCPU+heap+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)branches[0],(unsigned long long)branches[1],(unsigned long long)branches[2],(unsigned long long)branches[3],
        (unsigned long long)on,(unsigned long long)off,(unsigned long long)negative,(unsigned long long)upper,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}


// Original93b6e0: active-slot gates and three constructed native chained hash tables.
int worldResourceLookupOracle(bool parent=false) {
    std::array<uint8_t,264> original{};std::memcpy(original.data(),(void*)G(0x93b6e0),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x220> registry{};
        std::array<uint8_t,32> flags{};std::array<std::array<uint8_t,16>,24> records{};
        std::array<uint64_t,7> firstBuckets{};std::array<uint64_t,5> secondBuckets{};std::array<uint64_t,11> thirdBuckets{};
        std::array<std::array<uint8_t,16>,4> firstNodes{},thirdNodes{};
        std::array<std::array<uint8_t,32>,4> secondNodes{};
        std::array<uint8_t,16> outputs{};
    } heap;
    struct alignas(16) ParentHeap {
        std::array<uint8_t,0x200> entity{};std::array<uint8_t,0xa0> model{};std::array<uint8_t,0x60> pool{};
        std::array<uint8_t,32> flags{};std::array<uint8_t,4096> slots{};
    } parentHeap;
    std::array<uint8_t,222> parentCode{};
    if(parent)std::memcpy(parentCode.data(),(void*)G(0xc6fd40),parentCode.size());
    std::array<uint8_t,0x220> beforeRegistry{},expectedRegistry{};std::array<uint8_t,0x20> beforePool{},expectedPool{};
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    struct Service final:tse::traffic::TrafficServices {
        uint64_t calls=0;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            if(import||liftCode(target)!=0x93b6e0)std::abort();++calls;
            tse::traffic::WorldEntityHelper(cpu,target);
        }
    } service;
    tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0x93b6e0c6fd40ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,absent=0,unmapped=0,found=0,negative=0,negativeGroup=0,collisions=0;
    entityNativeTarget=G(parent?0xc6fd40:0x93b6e0);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        const auto registry=reinterpret_cast<uint64_t>(heap.registry.data());
        const int32_t index=int32_t(trial%17)-(parent?0:3);const int32_t group=int32_t(uint32_t(random()));
        const auto scenario=trial%3;const unsigned count=1+trial%4;
        const auto record=reinterpret_cast<uint64_t>(heap.records[size_t(index+4)].data());
        heap.flags[size_t(index+4)]=scenario==0?uint8_t(random())|0x80:uint8_t(random())&0x7f;
        wr<uint8_t>(record+0xf,scenario==2?uint8_t(random())|0x20:uint8_t(random())&~0x20);
        wr<uint64_t>(registry+0x48,reinterpret_cast<uint64_t>(heap.flags.data()+4));
        wr<uint64_t>(registry+0x40,reinterpret_cast<uint64_t>(heap.records[4].data()));wr<uint32_t>(registry+0x54,16);
        wr<uint64_t>(registry+0x200,reinterpret_cast<uint64_t>(heap.firstBuckets.data()));wr<uint16_t>(registry+0x208,7);
        wr<uint64_t>(registry+0x1f0,reinterpret_cast<uint64_t>(heap.secondBuckets.data()));wr<uint16_t>(registry+0x1f8,5);
        heap.firstBuckets[uint64_t(int64_t(index))%7]=reinterpret_cast<uint64_t>(heap.firstNodes[0].data());
        heap.secondBuckets[uint64_t(int64_t(group))%5]=reinterpret_cast<uint64_t>(heap.secondNodes[0].data());
        heap.thirdBuckets[uint64_t(int64_t(index))%11]=reinterpret_cast<uint64_t>(heap.thirdNodes[0].data());
        for(unsigned i=0;i<count;++i) {
            const auto first=reinterpret_cast<uint64_t>(heap.firstNodes[i].data()),second=reinterpret_cast<uint64_t>(heap.secondNodes[i].data()),third=reinterpret_cast<uint64_t>(heap.thirdNodes[i].data());
            const bool match=i+1==count;
            wr<uint32_t>(first,match?uint32_t(index):uint32_t(index)^0x80000000u);wr<uint32_t>(first+4,uint32_t(group));
            wr<uint64_t>(first+8,reinterpret_cast<uint64_t>(heap.firstNodes[match?i:i+1].data()));
            wr<uint32_t>(second,match?uint32_t(group):uint32_t(group)^0x80000000u);
            wr<uint64_t>(second+8,reinterpret_cast<uint64_t>(heap.thirdBuckets.data()));wr<uint16_t>(second+0x10,11);
            wr<uint64_t>(second+0x18,reinterpret_cast<uint64_t>(heap.secondNodes[match?i:i+1].data()));
            wr<uint32_t>(third,match?uint32_t(index):uint32_t(index)^0x80000000u);
            wr<uint64_t>(third+8,reinterpret_cast<uint64_t>(heap.thirdNodes[match?i:i+1].data()));
        }
        entityInputCpu.g[1]=registry;entityInputCpu.g[2]=(random()&0xffffffff00000000ull)|uint32_t(index);
        entityInputCpu.g[8]=reinterpret_cast<uint64_t>(heap.outputs.data());entityInputCpu.g[9]=entityInputCpu.g[8]+4;entityInputCpu.g[4]=rsp;
        if(parent) {
            fill(parentHeap);fill(beforePool);
            const auto entity=reinterpret_cast<uint64_t>(parentHeap.entity.data()),model=reinterpret_cast<uint64_t>(parentHeap.model.data());
            const auto pool=reinterpret_cast<uint64_t>(parentHeap.pool.data());
            wr<uint64_t>(entity+0x20,trial%7?model:0);wr<uint8_t>(model+0x9d,uint8_t(random()&0xe0)|(trial%5==0?2:3));
            wr<uint64_t>(entity+0x188,random());
            wr<uint32_t>(entity+0xc8,(uint32_t(random())&0xe00000ffu)|(trial%5==4?0x04000000u:0x0b000000u)|(uint32_t(index)<<8));
            const int16_t slot=int16_t(trial%20)-3;wr<uint16_t>(reinterpret_cast<uint64_t>(heap.thirdNodes[count-1].data())+4,uint16_t(slot));
            wr<uint64_t>(pool+0x10,reinterpret_cast<uint64_t>(parentHeap.flags.data()+4));
            wr<uint64_t>(pool+8,reinterpret_cast<uint64_t>(parentHeap.slots.data()+256));wr<uint32_t>(pool+0x1c,64);
            const auto key=random(),rotated=std::rotl(key,28);
            std::memcpy((void*)G(0x42ea610),beforePool.data(),beforePool.size());
            wr<uint8_t>(G(0x42ea618),uint8_t(random())|1);wr<uint64_t>(G(0x42ea628),key);
            wr<uint64_t>(G(0x42ea620),std::rotr(std::rotr(~pool,int((rotated&31)+3)),32)^rotated);
            std::memcpy((void*)G(0x3ed8d80),heap.registry.data(),heap.registry.size());
            std::memcpy(beforeRegistry.data(),(void*)G(0x3ed8d80),beforeRegistry.size());
            std::memcpy(beforePool.data(),(void*)G(0x42ea610),beforePool.size());
            entityInputCpu.g[1]=entity;
        }
        const auto beforeParent=parentHeap;
        const auto beforeHeap=heap;const auto beforeStack=stack;entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedParent=parentHeap;
        if(parent) {
            std::memcpy(expectedRegistry.data(),(void*)G(0x3ed8d80),expectedRegistry.size());std::memcpy(expectedPool.data(),(void*)G(0x42ea610),expectedPool.size());
            std::memcpy((void*)G(0x3ed8d80),beforeRegistry.data(),beforeRegistry.size());std::memcpy((void*)G(0x42ea610),beforePool.data(),beforePool.size());
        }
        parentHeap=beforeParent;stack=beforeStack;heap=beforeHeap;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldEntityHelper(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap)&&(!parent||!std::memcmp(&parentHeap,&expectedParent,sizeof parentHeap)),stackSame=stack==expectedStack;
        const bool registrySame=!parent||!std::memcmp(expectedRegistry.data(),(void*)G(0x3ed8d80),expectedRegistry.size());
        const bool poolSame=!parent||!std::memcmp(expectedPool.data(),(void*)G(0x42ea610),expectedPool.size());
        checks+=parent?5:3;absent+=scenario==0;unmapped+=scenario==1;found+=scenario==2;negative+=scenario==2&&index<0;negativeGroup+=scenario==2&&group<0;collisions+=scenario==2?3*(count-1):0;
        if((!cpuSame||!heapSame||!stackSame||!registrySame||!poolSame)&&bad++<8)std::printf("world resource lookup%u CPU%d heap%d stack%d registry%d pool%d\n",trial,cpuSame,heapSame,stackSame,registrySame,poolSame);
    }
    if(std::memcmp(original.data(),(void*)G(0x93b6e0),original.size()))return 2;
    if(parent&&std::memcmp(parentCode.data(),(void*)G(0xc6fd40),parentCode.size()))return 2;
    std::printf("%sworld %s100000 cases/%llu actual child calls/%llu inactive inputs/%llu unmapped inputs/%llu linked inputs/%llu negative index inputs/%llu negative group inputs/%llu configured chained collisions/%llu fullCPU+heap+stack+globals checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        parent?"resource parent":"resource lookup",(unsigned long long)service.calls,
        (unsigned long long)absent,(unsigned long long)unmapped,(unsigned long long)found,(unsigned long long)negative,(unsigned long long)negativeGroup,
        (unsigned long long)collisions,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}


// Original c10830 model-tree lookup, with native nil nodes and unsigned keys; no controlled callees.
int worldModelQueryOracle() {
    std::array<uint8_t,97> original{};std::memcpy(original.data(),(void*)G(0xc10830),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x100> registry{};std::array<uint8_t,0x30> head{};
        std::array<std::array<uint8_t,0x30>,16> nodes{};
        std::array<uint8_t,16*0xa8+16> records{};std::array<uint8_t,16> query{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    std::mt19937_64 random(0xc10830d8cb20ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,empty=0,found=0,missing=0,upper=0;
    entityNativeTarget=G(0xc10830);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        const auto registry=reinterpret_cast<uint64_t>(heap.registry.data()),nil=reinterpret_cast<uint64_t>(heap.head.data());
        const unsigned count=trial%17,shape=trial%3;
        wr<uint64_t>(registry,reinterpret_cast<uint64_t>(heap.records.data())+trial%8);wr<uint64_t>(registry+0x10,nil);wr<uint8_t>(nil+0x19,1);
        auto build=[&](auto&& self,unsigned first,unsigned last)->uint64_t {
            if(first==last)return nil;
            const auto middle=shape==0?(first+last)/2:shape==1?first:last-1;
            const auto node=reinterpret_cast<uint64_t>(heap.nodes[middle].data());
            wr<uint64_t>(node,self(self,first,middle));wr<uint64_t>(node+0x10,self(self,middle+1,last));
            wr<uint8_t>(node+0x19,0);wr<uint32_t>(node+0x1c,uint32_t(middle*0x11111111u));wr<uint32_t>(node+0x20,uint32_t(random()%16));return node;
        };
        wr<uint64_t>(nil+8,build(build,0,count));
        const auto key=trial%4==0?uint32_t(random()):uint32_t((trial%16)*0x11111111u)+(trial%4==1?1:0);
        wr<uint32_t>(reinterpret_cast<uint64_t>(heap.query.data()),key);
        entityInputCpu.g[1]=registry;entityInputCpu.g[2]=reinterpret_cast<uint64_t>(heap.query.data());entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        heap=beforeHeap;stack=beforeStack;std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldEntityHelper(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        empty+=count==0;found+=expectedCpu.g[0]!=0;missing+=expectedCpu.g[0]==0;upper+=key>=0x80000000u;checks+=3;
        if((!cpuSame||!heapSame||!stackSame)&&bad++<8)std::printf("world model%u CPU%d heap%d stack%d\n",trial,cpuSame,heapSame,stackSame);
    }
    if(std::memcmp(original.data(),(void*)G(0xc10830),original.size()))return 2;
    std::printf("%sworld model query100000 cases/%llu empty trees/%llu matches/%llu misses/%llu upper-half keys/%llu CPU+heap+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)empty,(unsigned long long)found,(unsigned long long)missing,(unsigned long long)upper,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native resource-handle wrappers; only the three absent/uncomposed handle services are controlled.
int worldHandlesOracle(bool nativeWriters=false) {
    constexpr uint32_t roots[]={0xc6fd40,0xc67000};constexpr size_t lengths[]={222,117};
    std::array<std::vector<uint8_t>,2> original;
    for(unsigned i=0;i<2;++i) {original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    struct alignas(16) Heap {
        std::array<uint8_t,0x200> entity{};std::array<uint8_t,0xa0> model{};
        std::array<uint8_t,0x60> pool{};std::array<uint8_t,32> flags{};
        std::array<uint8_t,4096> slots{};std::array<uint8_t,16> handle{},effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    const std::vector<uint32_t> leaves=nativeWriters?std::vector<uint32_t>{0x93b6e0}:std::vector<uint32_t>{0x93b6e0,0x15a9c0,0x93f550};
    std::array<uint8_t,34> poolCode{};std::array<uint8_t,15> writerCode{};
    if(nativeWriters) {std::memcpy(poolCode.data(),(void*)G(0x15a9c0),poolCode.size());std::memcpy(writerCode.data(),(void*)G(0x93f550),writerCode.size());}
    for(const auto rva:leaves) {
        const auto at=G(rva);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,rva);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;bool nativeWriters=false;uint64_t actualLookups=0,actualWrites=0;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=0x93b6e0&&rva!=0x15a9c0&&rva!=0x93f550))std::abort();
            if(nativeWriters&&rva!=0x93b6e0) {
                actualLookups+=rva==0x15a9c0;actualWrites+=rva==0x93f550;
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);
                std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(rva==0x93b6e0) {wr<uint16_t>(cpu.g[8],entityLeafHandleIndex);wr<uint32_t>(cpu.g[9],entityLeafHandleToken);}
            if(rva==0x93f550)wr<uint16_t>(cpu.g[1]+2,uint16_t(entityLeafHandleToken));
            cpu.g[0]=entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
    service.nativeWriters=nativeWriters;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto rva:leaves) {
        tse::boot::setExternalCallback(G(rva),{});
        tse::boot::setExternalCallback(G(rva),[&service,rva](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(rva),false);
            std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0xc6fd40c67000ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    const int16_t indices[]={-3,-2,-1,0,1,14,15,16};
    std::array<uint8_t,0x20> beforeGlobals{},expectedGlobals{};
    uint64_t checks=0,bad=0,calls=0,direct=0,queries=0,missing=0,inactive=0,negative=0,lookup=0,writes=0;
    for(unsigned routine=nativeWriters?1:0;routine<2;++routine)for(unsigned trial=0;trial<50000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(beforeGlobals);
        std::memcpy((void*)G(0x42ea610),beforeGlobals.data(),beforeGlobals.size());
        const auto entity=reinterpret_cast<uint64_t>(heap.entity.data()),model=reinterpret_cast<uint64_t>(heap.model.data());
        const auto pool=reinterpret_cast<uint64_t>(heap.pool.data());const auto key=random();const auto rotated=std::rotl(key,28);
        const auto encoded=std::rotr(std::rotr(~pool,int((rotated&31)+3)),32)^rotated;
        wr<uint64_t>(G(0x42ea620),encoded);wr<uint64_t>(G(0x42ea628),key);
        wr<uint8_t>(G(0x42ea618),uint8_t(random())|1);
        const auto index=indices[trial%std::size(indices)];entityLeafHandleIndex=uint16_t(index);entityLeafHandleToken=uint32_t(random());
        wr<uint64_t>(pool+0x10,reinterpret_cast<uint64_t>(heap.flags.data()+4));
        wr<uint64_t>(pool+8,reinterpret_cast<uint64_t>(heap.slots.data()+256));wr<uint32_t>(pool+0x1c,64);
        wr<uint64_t>(entity+0x20,trial%7?model:0);
        wr<uint8_t>(model+0x9d,uint8_t(random()&0xe0)|(trial%5==0?2:3));
        wr<uint64_t>(entity+0x188,random());
        auto encodedHandle=uint32_t(random());encodedHandle=(encodedHandle&~0x1f000000u)|(trial%5!=4?0x0b000000u:0x04000000u);
        wr<uint32_t>(entity+0xc8,encodedHandle);
        for(auto& lane:entityLeafVector)lane=uint32_t(random());entityLeafReturn=random();
        entityInputCpu.g[1]=routine?reinterpret_cast<uint64_t>(heap.handle.data()):entity;
        if(routine) {
            entityInputCpu.g[2]=trial%3?(nativeWriters?reinterpret_cast<uint64_t>(heap.slots.data()+256)+int64_t(index)*64+(trial%10==0?16:0):entity):0;
            entityInputCpu.g[8]=(random()&0xffffffff00000000ull)|(trial%2?uint32_t(random())|0x80000000u:uint32_t(random())&0x7fffffffu);
            if(!nativeWriters&&trial%5==0)wr<uint8_t>(G(0x42ea618),rd<uint8_t>(G(0x42ea618))&~1);
        }
        entityInputCpu.g[4]=rsp;entityNativeTarget=G(roots[routine]);
        std::memcpy(beforeGlobals.data(),(void*)G(0x42ea610),beforeGlobals.size());
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls>expectedEvents.size())return 2;
        for(unsigned i=0;i<expectedCalls;++i) {
            queries+=expectedEvents[i].target==0x93b6e0;lookup+=expectedEvents[i].target==0x15a9c0;writes+=expectedEvents[i].target==0x93f550;
        }
        if(!routine) {
            direct+=trial%5==0&&trial%7!=0;missing+=expectedCalls&&index==-1;
            inactive+=expectedCalls&&index!=-1&&(beforeHeap.flags[size_t(index+4)]&0x80);negative+=expectedCalls&&index<0&&index!=-1;
        }
        std::memcpy(expectedGlobals.data(),(void*)G(0x42ea610),expectedGlobals.size());
        std::memcpy((void*)G(0x42ea610),beforeGlobals.data(),beforeGlobals.size());heap=beforeHeap;stack=beforeStack;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldEntityHelper(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool globalsSame=!std::memcmp(expectedGlobals.data(),(void*)G(0x42ea610),expectedGlobals.size());
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        calls+=expectedCalls;checks+=5;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("world handle%x case%u CPU%d heap%d stack%d globals%d events%d\n",roots[routine],trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    for(unsigned i=0;i<2;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    if(nativeWriters&&(std::memcmp(poolCode.data(),(void*)G(0x15a9c0),poolCode.size())||std::memcmp(writerCode.data(),(void*)G(0x93f550),writerCode.size())))return 2;
    std::printf("%sworld handles%u cases/%llu actual pool lookups/%llu actual handle writes/%llu controlled calls/%llu direct resources/%llu resource queries/%llu missing handles/%llu inactive slots/%llu negative slots/%llu pool lookups/%llu handle writes/%llu CPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        nativeWriters?50000u:100000u,(unsigned long long)service.actualLookups,(unsigned long long)service.actualWrites,
        (unsigned long long)calls,(unsigned long long)direct,(unsigned long long)queries,(unsigned long long)missing,(unsigned long long)inactive,
        (unsigned long long)negative,(unsigned long long)lookup,(unsigned long long)writes,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}


// Existing c1ea30 getter+query closure: actual type3/4 and read-only component tails, no leaf answers.
int worldComponentOracle() {
    constexpr uint32_t roots[]={0xc1ea30,0xc1ea70,0x53eef0,0x975500};
    constexpr size_t lengths[]={52,58,5,176};
    std::array<std::vector<uint8_t>,4> original;
    for(unsigned i=0;i<4;++i) {original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    struct alignas(16) Heap {
        std::array<uint8_t,0xc00> entity{};std::array<uint8_t,0x600> component{};
        std::array<std::array<uint8_t,0xd0>,2> vtables{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    std::mt19937_64 random(0xc1ea30c1ea70ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,absent=0,nullComponents=0,getters=0,queries=0;
    std::array<uint64_t,4> types{};
    entityNativeTarget=G(0xc1ea30);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        const auto entity=reinterpret_cast<uint64_t>(heap.entity.data());
        const auto mode=trial%6;
        const uint8_t type=mode==1?4:mode==3?5:mode==4?uint8_t(random()|0x80):3;
        const bool query=mode==1||mode==5,hasComponent=mode==0||mode==1||mode==5;
        ++types[type==3?0:type==4?1:type==5?2:3];nullComponents+=!hasComponent;
        getters+=hasComponent&&!query;queries+=hasComponent&&query;
        const auto component=type==4?entity+0x880:reinterpret_cast<uint64_t>(heap.component.data());
        const auto entityTable=reinterpret_cast<uint64_t>(heap.vtables[0].data());
        const auto componentTable=reinterpret_cast<uint64_t>(heap.vtables[1].data());
        wr<uint64_t>(entity,entityTable);wr<uint64_t>(entityTable+0xc8,G(0xc1ea70));wr<uint8_t>(entity+0x28,type);
        wr<uint64_t>(entity+0x998,hasComponent?component:0);wr<uint64_t>(component,componentTable);
        if(type==5)wr<uint8_t>(entity+0x2f8,rd<uint8_t>(entity+0x2f8)&~2);
        wr<uint64_t>(componentTable+0xc8,G(query?0x975500:0x53eef0));
        const auto value=trial%7?random():0;wr<uint64_t>(component+0x38,value);absent+=hasComponent&&!value;
        entityInputCpu.g[1]=entity;entityInputCpu.g[2]=query?(random()&0xffffffffffffff00ull):random();entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedStack=stack;const auto expectedHeap=heap;
        stack=beforeStack;heap=beforeHeap;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldComponentQuery(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        checks+=3;if((!cpuSame||!heapSame||!stackSame)&&bad++<8)std::printf("world component query%u CPU%d heap%d stack%d\n",trial,cpuSame,heapSame,stackSame);
    }
    for(unsigned i=0;i<4;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    std::printf("%sworld component100000 cases/%llu type3/%llu type4/%llu disabled type5/%llu other absent types/%llu null components/%llu actual getter tails/%llu actual read-only query tails/%llu absent resources/%llu fullCPU+heap+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)types[0],(unsigned long long)types[1],(unsigned long long)types[2],(unsigned long long)types[3],
        (unsigned long long)nullComponents,(unsigned long long)getters,(unsigned long long)queries,
        (unsigned long long)absent,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// d8b2e0's complete schedule/record closure; only terminal file, CRT and heap services controlled.
int populationScheduleOracle(bool zone=false,bool resource=false,bool actualLines=false,bool groupedBounds=false) {
    constexpr uint32_t roots[]={0xd8b2e0,0xd8aaa0,0xd8aea0,0xd8bc30,0xdad750,0xdad890,0xdadc20,0xaa4680,0xaa3e60,0x11a530,0xd90520,0xd905e0,0xd90c50};
    constexpr size_t lengths[]={2382,1018,643,366,305,901,882,25,15,139,184,870,542};
    std::array<std::vector<uint8_t>,std::size(roots)> original;
    for(unsigned i=0;i<std::size(roots);++i) {original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    struct alignas(16) Heap {
        std::array<uint8_t,16> header{};
        std::array<uint8_t,4*0x260> records{};
        std::array<uint8_t,2*32*32> models{};
        std::array<uint8_t,2*2*32*8> oldWeights{};
        std::array<uint8_t,131072> arena{};
        std::array<uint64_t,4> effects{};
    } heap;
    alignas(16) std::array<uint8_t,16384> stack{};
    struct alignas(16) Zone {
        std::array<uint8_t,16> header{};std::array<uint8_t,8*0x58> parameters{};
        std::array<uint8_t,32*0x38> regions{};std::array<uint8_t,32*0x14> links{};
    } zoneHeap;
    struct alignas(16) File {
        std::array<uint8_t,64> object{},device{};std::array<uint64_t,0x130/8> table{};
        std::array<uint8_t,512> buffer{};std::array<uint8_t,65536> data{};
        uint32_t position=0,size=0,shortLimit=0;uint64_t reads=0,eof=0,sizeCalls=0;
    } file;
    constexpr uint32_t readerRoots[]={0x4f92a0,0x103bd0,0x1037e0};constexpr size_t readerLengths[]={127,149,332};
    std::array<std::vector<uint8_t>,3> readerOriginal;
    if(actualLines)for(unsigned i=0;i<3;++i) {readerOriginal[i].resize(readerLengths[i]);std::memcpy(readerOriginal[i].data(),(void*)G(readerRoots[i]),readerLengths[i]);}
    const auto oldTrace=rd<uint64_t>(G(0x2bc4d48));if(actualLines)wr<uint64_t>(G(0x2bc4d48),0);
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    const auto oldHash=rd<uint64_t>(G(0x41518d8)),oldAtoi=rd<uint64_t>(G(0x5122784));
    wr<uint64_t>(G(0x41518d8),G(0xaa3e60));
    const auto atoiTarget=G(0x3201500);wr<uint64_t>(G(0x5122784),atoiTarget);
    const std::pair<uint32_t,uint32_t> leaves[]={{0x4f8450,0x4f8450},{0x4f92a0,0x4f92a0},{0x4f85d0,0x4f85d0},
        {0x11ade0,0x11ade0},{0x247a2f0,0x247a2f0},{0x2479f30,0x2479f30},{0x18b0,0x18b0},{0x18d0,0x18d0},{0x3201500,0x5122784},{0x939940,0x939940},{0x9398e0,0x9398e0},{0x11a040,0x11a040},{0x3201540,0x3201540},{0x3201580,0x3201580}};
    for(const auto& [rva,tag]:leaves) {
        if(actualLines&&rva==0x4f92a0)continue;
        cycleServiceTagAddress=G(0x32014f0);
        const auto at=G(rva);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(cycleServiceTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&cycleNativeService));
    }
    struct Service final:tse::traffic::TrafficServices {
        Heap* heap=nullptr;Zone* zone=nullptr;File* file=nullptr;bool parsed=true;std::vector<std::string> lines;std::vector<EntityLeafEvent> events;
        size_t row=0,cursor=0;uint64_t hashes=0,allocations=0,frees=0,reads=0;
        void reset() {row=0;cursor=0;hashes=allocations=frees=reads=0;events.clear();}
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);
            if(!import&&(rva==0xaa4680||(file&&rva==0x4f92a0))) {
                hashes+=rva==0xaa4680;tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            if(events.size()>=16384)std::abort();events.push_back({cpu,rva});
            if(import||rva==0x11ade0||rva==0x247a2f0) {
                if(import&&rva!=0x5122784)std::abort();
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                if(import)tse::boot::runImportCallback(cpu.g[4],rva,r);else tse::boot::runCallback(cpu.g[4],target,r);
                std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            switch(rva) {
            case 0x939940: std::memset((void*)cpu.g[1],0,0x18);cpu.g[0]=cpu.g[1];break;
            case 0x9398e0:
                if(!zone)std::abort();std::memcpy((void*)rd<uint64_t>(cpu.g[9]),zone->header.data(),zone->header.size());cpu.g[0]=parsed?1:0;break;
            case 0x11a040: ++frees;heap->effects[2]+=cpu.g[1];cpu.g[0]=0x11a0400000003ull;break;
            case 0x3201540: {
                if(!file||cpu.g[1]!=(uint64_t)file->device.data()||cpu.g[2]!=0x18273645||file->position>file->size)std::abort();
                ++file->reads;auto n=std::min<uint64_t>(cpu.g[9],file->size-file->position);
                if(file->shortLimit)n=std::min<uint64_t>(n,file->shortLimit);
                file->eof+=!n;std::memcpy((void*)cpu.g[8],file->data.data()+file->position,n);file->position+=uint32_t(n);cpu.g[0]=n;break;
            }
            case 0x3201580:
                if(!file||cpu.g[1]!=(uint64_t)file->device.data()||cpu.g[2]!=0x18273645)std::abort();
                ++file->sizeCalls;cpu.g[0]=file->size;break;
            case 0x4f8450: cpu.g[0]=file?(uint64_t)file->object.data():G(0x3201800);break;
            case 0x4f92a0:
                if(cpu.g[1]!=G(0x3201800)||uint32_t(cpu.g[8])!=0x400)std::abort();
                ++reads;
                if(row<lines.size()) {const auto& line=lines[row++];if(line.size()+1>0x400)std::abort();std::memcpy((void*)cpu.g[2],line.c_str(),line.size()+1);cpu.g[0]=1;}
                else cpu.g[0]=0;break;
            case 0x4f85d0: if(cpu.g[1]!=(file?(uint64_t)file->object.data():G(0x3201800)))std::abort();cpu.g[0]=0xc1ea30f000000003ull;break;
            case 0x18b0: {
                ++allocations;cursor=(cursor+7)&~size_t(7);const auto size=cpu.g[1];
                if(size>heap->arena.size()||cursor+size>heap->arena.size())std::abort();
                cpu.g[0]=reinterpret_cast<uint64_t>(heap->arena.data()+cursor);cursor+=size;break;
            }
            case 0x18d0: ++frees;heap->effects[0]+=cpu.g[1];++heap->effects[1];cpu.g[0]=0x18d000000001ull;break;
            case 0x2479f30: std::memset((void*)cpu.g[1],int(cpu.g[2]),size_t(cpu.g[8]));cpu.g[0]=cpu.g[1];break;
            default:std::abort();
            }
        }
    } service;
    service.heap=&heap;service.zone=&zoneHeap;cycleOracleServices=&service;
    service.file=actualLines?&file:nullptr;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));tse::traffic::TrafficServiceScope services(service);
    if(actualLines)for(const auto target:{G(0x3201540),G(0x3201580)})tse::boot::setExternalCallback(target,[&service,target](auto& r) {
        LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
        service.call(cpu,target,false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
    });
    std::array<std::array<std::string,32>,2> names;std::array<std::array<uint32_t,32>,2> keys;
    for(unsigned bank=0;bank<2;++bank)for(unsigned i=0;i<32;++i) {
        names[bank][i]=(bank?"car_":"ped_")+std::to_string(i);
        LiftCpu cpu{};cpu.g[1]=0;cpu.g[2]=reinterpret_cast<uint64_t>(names[bank][i].c_str());cpu.g[4]=rsp;
        service.call(cpu,G(0xaa4680),false);keys[bank][i]=uint32_t(cpu.g[0]);
    }
    std::mt19937_64 random(0xd8b2e0dad750ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,allocations=0,frees=0,hashes=0,reads=0,parsed=0,weighted=0,growth=0,maxCalls=0;
    uint64_t appliedCases=0,changedRegions=0,changedLinks=0,resourceRequests=0;
    constexpr uint32_t zoneGlobalRvas[]={0x4352950,0x4353980,0x4353a18};
    const auto prepareZone=[&](unsigned trial) {
        // The references resolve the actual schedule bank produced in the preceding native/ported call.
        const auto bank=rd<uint64_t>((uint64_t)heap.header.data());const auto count=rd<uint16_t>((uint64_t)heap.header.data()+8);
        wr<uint64_t>(G(0x4352950),bank);wr<uint16_t>(G(0x4352958),count);
        for(unsigned i=0;i<8;++i) {
            const auto at=reinterpret_cast<uint64_t>(zoneHeap.parameters.data())+i*0x58;
            wr<uint64_t>(at,reinterpret_cast<uint64_t>(names[0][(trial+i)%32].c_str()));
            for(unsigned which=0;which<2;++which) {
                const auto mode=(trial+i+which)%5;uint32_t key=0x7d143edb;
                if(mode&&count)key=mode==4?0xfedcba98:rd<uint32_t>(bank+((mode==1?0:mode==2?count/2:count-1)*0x260));
                wr<uint32_t>(at+8+4*which,key);
            }
        }
    };
    entityNativeTarget=G(0xd8b2e0);
    uint64_t deviceReads=0,deviceEof=0,deviceSizes=0,bytes=0;
    uint64_t boundSteps=0,boundChanges=0;
    const unsigned trials=actualLines?1000:5000;
    for(unsigned trial=0;trial<trials;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        if(zone) {
            fill(zoneHeap);
            wr<uint64_t>((uint64_t)zoneHeap.header.data(),reinterpret_cast<uint64_t>(zoneHeap.parameters.data()));
            const auto n=uint16_t(trial%9);wr<uint16_t>((uint64_t)zoneHeap.header.data()+8,n);wr<uint16_t>((uint64_t)zoneHeap.header.data()+10,n);
            for(unsigned i=0;i<32;++i)wr<uint32_t>((uint64_t)zoneHeap.regions.data()+i*0x38,keys[0][i]);
            wr<uint64_t>(G(0x4353980),reinterpret_cast<uint64_t>(zoneHeap.regions.data()));wr<uint16_t>(G(0x4353988),trial%17?32:0);
            wr<uint64_t>(G(0x4353a18),reinterpret_cast<uint64_t>(zoneHeap.links.data()));
        }
        service.parsed=trial%5!=0;
        std::memset(heap.records.data(),0,heap.records.size());heap.effects={};
        const unsigned initial=trial%3,capacity=initial+(trial%4?1:0);
        wr<uint64_t>((uint64_t)heap.header.data(),reinterpret_cast<uint64_t>(heap.records.data()));
        wr<uint16_t>((uint64_t)heap.header.data()+8,initial);wr<uint16_t>((uint64_t)heap.header.data()+10,capacity);
        for(unsigned record=0;record<initial;++record)for(unsigned array=0;array<2;++array) {
            const auto slot=reinterpret_cast<uint64_t>(heap.records.data())+record*0x260+8+array*16+16;
            const unsigned count=1+(trial+array+record)%20;const auto ptr=reinterpret_cast<uint64_t>(heap.oldWeights.data())+(record*2+array)*32*8;
            wr<uint64_t>(slot,ptr);wr<uint16_t>(slot+8,count);wr<uint16_t>(slot+10,count);
            for(unsigned i=0;i<count;++i) {wr<uint32_t>(ptr+8*i,keys[array][i]);wr<uint32_t>(ptr+8*i+4,1+i);}
        }
        const auto models=reinterpret_cast<uint64_t>(heap.models.data());
        for(unsigned bank=0;bank<2;++bank)for(unsigned i=0;i<32;++i)wr<uint32_t>(models+(bank*32+i)*32,keys[bank][i]);
        wr<uint64_t>(G(0x4352910),models);wr<uint64_t>(G(0x4352920),models+32*32);
        const auto modelCount=uint16_t(trial%23?20:0);wr<uint16_t>(G(0x4352918),modelCount);wr<uint16_t>(G(0x4352928),modelCount);
        service.lines={"/ population fixture comment","","x","xy"};
        const unsigned groups=trial%11?1+(trial%3):0;
        for(unsigned group=0;group<groups;++group) {
            service.lines.push_back("POP_SCHEDULE:");service.lines.push_back("group_"+std::to_string(group));
            const unsigned rows=1+(trial+group)%12;
            for(unsigned row=0;row<rows;++row) {
                std::string line;
                for(unsigned i=0;i<10;++i)line+=std::to_string(int((trial+row+i)%1024)-256)+(i%2?",":" ");
                line+="0 ";const unsigned pairs=(trial+row+group)%25;
                for(unsigned i=0;i<pairs;++i)line+=names[0][(i+row)%32]+" "+std::to_string(trial%17?1+(i*13)%255:0)+" ";
                if(trial%5) {line+="cars ";for(unsigned i=0;i<pairs;++i)line+=names[1][(i+row)%32]+" "+std::to_string(1+(i*7)%255)+" ";}
                service.lines.push_back(std::move(line));
            }
            if(trial%7)service.lines.push_back("END_POP_SCHEDULE");
        }
        if(actualLines) {
            file={};file.table[0x30/8]=G(0x3201540);file.table[0x70/8]=G(0x3201580);
            for(const auto& line:service.lines) {
                const std::string wire=line+(trial%2?"\r\n":"\n");
                if(file.size+wire.size()>file.data.size())std::abort();
                std::memcpy(file.data.data()+file.size,wire.data(),wire.size());file.size+=uint32_t(wire.size());
            }
            file.shortLimit=trial%5?0:17+trial%13;
            wr<uint64_t>((uint64_t)file.object.data(),(uint64_t)file.device.data());
            wr<uint64_t>((uint64_t)file.device.data(),(uint64_t)file.table.data());
            wr<uint64_t>((uint64_t)file.object.data()+8,0x18273645);
            wr<uint64_t>((uint64_t)file.object.data()+0x10,(uint64_t)file.buffer.data());
            wr<uint32_t>((uint64_t)file.object.data()+0x28,std::array<unsigned,6>{16,32,64,128,256,512}[trial%6]);
            bytes+=file.size;
        }
        entityInputCpu.g[1]=reinterpret_cast<uint64_t>(heap.header.data());entityInputCpu.g[2]=G(0x27da46d);entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;
        const auto beforeFile=file;
        const auto beforeZone=zoneHeap;std::array<std::array<uint8_t,16>,3> zoneGlobals{};
        if(zone)for(unsigned i=0;i<3;++i)std::memcpy(zoneGlobals[i].data(),(void*)G(zoneGlobalRvas[i]),16);
        std::array<uint8_t,32> globals;std::memcpy(globals.data(),(void*)G(0x4352910),globals.size());
        const auto savedInput=entityInputCpu;service.reset();entityNativeTarget=G(0xd8b2e0);entityCpuInvoke();entityOutputCpu.g[4]-=8;
        if(zone) {
            prepareZone(trial);entityInputCpu=entityOutputCpu;
            entityInputCpu.g[1]=resource?G(0x27da46d):reinterpret_cast<uint64_t>(zoneHeap.header.data());
            entityNativeTarget=G(resource?0xd90520:0xd905e0);entityCpuInvoke();entityOutputCpu.g[4]-=8;
            appliedCases+=rd<uint16_t>((uint64_t)zoneHeap.header.data()+8)!=0;resourceRequests+=resource;
            if(groupedBounds) {
                const auto beforeBounds=zoneHeap;entityInputCpu=entityOutputCpu;entityNativeTarget=G(0xd90c50);entityCpuInvoke();entityOutputCpu.g[4]-=8;
                ++boundSteps;boundChanges+=zoneHeap.regions!=beforeBounds.regions;
            }
        }
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;const auto expectedEvents=service.events;
        const auto expectedFile=file;
        if(actualLines) {deviceReads+=file.reads;deviceEof+=file.eof;deviceSizes+=file.sizeCalls;}
        const auto expectedZone=zoneHeap;std::array<std::array<uint8_t,16>,3> expectedZoneGlobals{};
        if(zone)for(unsigned i=0;i<3;++i)std::memcpy(expectedZoneGlobals[i].data(),(void*)G(zoneGlobalRvas[i]),16);
        changedRegions+=zone&&zoneHeap.regions!=beforeZone.regions;changedLinks+=zone&&zoneHeap.links!=beforeZone.links;
        const auto expectedAllocations=service.allocations,expectedFrees=service.frees,expectedReads=service.reads;
        parsed+=rd<uint16_t>((uint64_t)heap.header.data()+8)-initial;growth+=rd<uint16_t>((uint64_t)heap.header.data()+10)!=capacity;
        allocations+=expectedAllocations;frees+=expectedFrees;reads+=expectedReads;maxCalls=std::max(maxCalls,uint64_t(expectedEvents.size()));
        if(expectedAllocations)++weighted;
        heap=beforeHeap;stack=beforeStack;std::memcpy((void*)G(0x4352910),globals.data(),globals.size());
        if(actualLines)file=beforeFile;
        if(zone) {zoneHeap=beforeZone;for(unsigned i=0;i<3;++i)std::memcpy((void*)G(zoneGlobalRvas[i]),zoneGlobals[i].data(),16);}
        std::memcpy((void*)rsp,expectedStack.data()+stack.size()-0x108,8);service.reset();LiftCpu cpu=savedInput;entityNativeTarget=G(0xd8b2e0);
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::PopulationSchedule(cpu,entityNativeTarget);
#endif
        if(zone) {
            prepareZone(trial);cpu.g[1]=resource?G(0x27da46d):reinterpret_cast<uint64_t>(zoneHeap.header.data());
#ifdef TSE_BOOT_WORLD_FRAME
            tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
            tse::boot::runCallback(cpu.g[4],G(resource?0xd90520:0xd905e0),r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
            tse::traffic::PopulationSchedule(cpu,G(resource?0xd90520:0xd905e0));
#endif
            if(groupedBounds) {
#ifdef TSE_BOOT_WORLD_FRAME
                tse::boot::CallbackRegisters r;std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],G(0xd90c50),r);std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
                tse::traffic::PopulationZoneBounds(cpu);
#endif
            }
        }
        hashes+=service.hashes;
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool globalsSame=!std::memcmp(globals.data(),(void*)G(0x4352910),globals.size());
        bool eventsSame=service.events.size()==expectedEvents.size()&&service.allocations==expectedAllocations&&service.frees==expectedFrees&&service.reads==expectedReads;
        for(unsigned i=0;i<service.events.size()&&i<expectedEvents.size();++i)eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        bool zoneSame=!std::memcmp(&zoneHeap,&expectedZone,sizeof zoneHeap);
        if(zone)for(unsigned i=0;i<3;++i)zoneSame&=!std::memcmp(expectedZoneGlobals[i].data(),(void*)G(zoneGlobalRvas[i]),16);
        const bool fileSame=!std::memcmp(&file,&expectedFile,sizeof file);
        checks+=5+zone+actualLines;
        if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame||(zone&&!zoneSame)||(actualLines&&!fileSame))&&bad++<8)std::printf("population schedule%u CPU%d heap%d stack%d globals%d events%d zone%d file%d\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,zoneSame,fileSame);
    }
    cycleOracleServices=nullptr;wr<uint64_t>(G(0x41518d8),oldHash);wr<uint64_t>(G(0x5122784),oldAtoi);
    for(unsigned i=0;i<std::size(roots);++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    if(actualLines) {
        for(unsigned i=0;i<3;++i)if(std::memcmp(readerOriginal[i].data(),(void*)G(readerRoots[i]),readerLengths[i]))return 2;
        for(const auto target:{G(0x3201540),G(0x3201580)})tse::boot::setExternalCallback(target,{});
        wr<uint64_t>(G(0x2bc4d48),oldTrace);if(!deviceReads||!deviceEof||!deviceSizes||!bytes)return 2;
        std::printf("actual native file chain/%llu bytes/%llu device reads/%llu EOF/%llu size queries\n",(unsigned long long)bytes,(unsigned long long)deviceReads,(unsigned long long)deviceEof,(unsigned long long)deviceSizes);
    }
    if(!parsed||!weighted||!growth||!hashes||!allocations||!frees)return 2;
    if(zone&&(!appliedCases||!changedRegions||!changedLinks))return 2;
    if(groupedBounds) {if(!boundSteps||!boundChanges)return 2;std::printf("actual parser+zone+bounds/%llu grouped steps/%llu changed groups\n",(unsigned long long)boundSteps,(unsigned long long)boundChanges);}
    if(zone)std::printf("schedule zone resource%d/%llu positive requests/%llu changed regions/%llu changed links/%llu resource requests\n",resource,(unsigned long long)appliedCases,(unsigned long long)changedRegions,(unsigned long long)changedLinks,(unsigned long long)resourceRequests);
    std::printf("%spopulation schedule%u cases/%llu parsed groups/%llu positive allocation cases/%llu bank growths/%llu allocations/%llu frees/%llu actual hash calls/%llu line reads/%llu max service calls/%llu wholeCPU+bank+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        trials,(unsigned long long)parsed,(unsigned long long)weighted,(unsigned long long)growth,(unsigned long long)allocations,(unsigned long long)frees,(unsigned long long)hashes,(unsigned long long)reads,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native d90c50 reads constructed56B zones and20B bounds; no terminal service runs for typed coordinates.
int populationZoneBoundsOracle() {
    std::array<uint8_t,542> original{};std::memcpy(original.data(),(void*)G(0xd90c50),original.size());
    struct alignas(16) Heap {std::array<uint8_t,32*0x38> zones{};std::array<uint8_t,32*0x14> bounds{};} heap;
    alignas(16)std::array<uint8_t,4096> stack{};const auto rsp=(uint64_t)stack.data()+stack.size()-0x108;
    const auto oldRegions=rd<uint64_t>(G(0x4353980)),oldBounds=rd<uint64_t>(G(0x4353a18));
    const auto oldCount=rd<uint64_t>(G(0x4353988));
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    struct Service final:tse::traffic::TrafficServices {void call(LiftCpu&,uint64_t,bool) final {std::abort();}} service;
    tse::traffic::BootWorldFrame frame(clock,(uint64_t)gTeb);tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0xd90c50);auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t bad=0,checks=0,empty=0,aliases=0,negative=0,large=0,small=0;entityNativeTarget=G(0xd90c50);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);const unsigned count=trial%33;
        const auto zones=(uint64_t)heap.zones.data(),bounds=trial%7==0?zones:(uint64_t)heap.bounds.data();aliases+=bounds==zones;empty+=!count;
        wr<uint64_t>(G(0x4353980),zones);wr<uint64_t>(G(0x4353a18),bounds);wr<uint64_t>(G(0x4353988),random());wr<uint16_t>(G(0x4353988),uint16_t(count));
        for(unsigned i=0;i<count;++i) {
            // Distinct Z widths within a group preserve native use of the outer record's Z in every distance.
            for(unsigned offset:{8,10,12,14,16,18}) {
                const int16_t coordinate=trial%4?int16_t(random()):int16_t(0);
                wr<int16_t>(bounds+i*0x14+offset,coordinate);
            }
        }
        for(unsigned i=0;i<count;++i)wr<uint32_t>(zones+i*0x38+4,trial%3==0?7:trial%3==1?i:uint32_t(random()%8));
        entityInputCpu.g[4]=rsp;const auto input=entityInputCpu;
        const auto beforeHeap=heap;const auto beforeStack=stack;const auto countInput=rd<uint64_t>(G(0x4353988));
        entityCpuInvoke();entityOutputCpu.g[4]-=8;const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        for(unsigned i=0;i<count;++i) {
            negative+=rd<int16_t>(zones+i*0x38+0x24)<0||rd<int16_t>(zones+i*0x38+0x26)<0;
            const bool radius=(rd<uint8_t>(zones+i*0x38+0x35)&8)!=0;large+=radius;small+=!radius;
        }
        heap=beforeHeap;stack=beforeStack;std::memcpy((void*)rsp,expectedStack.data()+stack.size()-0x108,8);auto cpu=input;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::PopulationZoneBounds(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool globalsSame=rd<uint64_t>(G(0x4353980))==zones&&rd<uint64_t>(G(0x4353a18))==bounds&&rd<uint64_t>(G(0x4353988))==countInput;
        checks+=4;if((!cpuSame||!heapSame||!stackSame||!globalsSame)&&bad++<8)std::printf("zone bounds%u CPU%d heap%d stack%d globals%d\n",trial,cpuSame,heapSame,stackSame,globalsSame);
    }
    wr<uint64_t>(G(0x4353980),oldRegions);wr<uint64_t>(G(0x4353a18),oldBounds);wr<uint64_t>(G(0x4353988),oldCount);
    if(std::memcmp(original.data(),(void*)G(0xd90c50),original.size())||!empty||!aliases||!negative||!large||!small)return 2;
    std::printf("%spopulation zone bounds100000 cases/%llu empty/%llu aliased banks/%llu negative centers/%llu large/%llu small radiusflags/%llu wholeCPU-heap-stack-global checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)empty,(unsigned long long)aliases,(unsigned long long)negative,(unsigned long long)large,(unsigned long long)small,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Original1a6db12 consumes the real outer frame; bridge only supplies its caller's return slot.
int populationZonePhaseOracle(bool actualBounds=false,bool actualArrays=false,bool actualHash=false,bool guarded=false,size_t imageSize=0,bool actualRegistration=false,bool actualMetadataInit=false,bool localCache=true) {
    constexpr uint32_t roots[]={0x1a6db12,0xd90a45,0xd90c50,0xdae3e0,0xdae510,0xaa4680,0xaa3e60,0x11a530,0xaa4460,0xaa4470,0xabf060,0xaa2f70,0xaa3b40};constexpr size_t lengths[]={14,511,542,304,322,25,15,139,5,528,556,3016,786};
    std::array<std::vector<uint8_t>,13> original;
    for(unsigned i=0;i<(actualMetadataInit?13:actualRegistration?11:actualHash?8:actualArrays?5:3);++i){original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    struct alignas(16) Heap {
        std::array<uint8_t,32*56> oldZones{},newZones{};
        std::array<uint8_t,32*20> oldBounds{},newBounds{};
        std::array<std::array<uint64_t,3>,2> registered{};
        std::array<uint64_t,6> effects{};
    } heap;
    // Actual aa4470/abf060 own distinct16B local/global headers; heap vf8 remains a required service.
    struct alignas(16) Metadata {
        std::array<uint8_t,4096> tls{};
        std::array<uint64_t,1> slots{};
        std::array<uint8_t,2*16> local{},global{};
        std::array<std::array<uint64_t,11>,2> buckets{};
        std::array<std::array<uint64_t,3>,16> nodes{};
        std::array<uint64_t,13> vtable{};
        std::array<uint64_t,1> allocator{};
        std::array<uint8_t,4096> arena{};
        uint64_t cursor=0,allocations=0,groups=0;
    } metadata;
    constexpr uint32_t allocate=0x3201500,allocatorGroup=0x3201520;
    // aa3b40 allocates its native65521-entry bucket table; older mode keeps its exact4KiB RNG input.
    std::vector<uint8_t> startupArena(actualMetadataInit?1u<<20:0),beforeArena,expectedArena;
    alignas(16)std::array<uint8_t,4096> stack{};
    const auto rsp=(uint64_t)stack.data()+stack.size()-0x150+(guarded?8:0);
    std::array<uint8_t,0xe0> savedGlobals{};std::memcpy(savedGlobals.data(),(void*)G(0x4353980),savedGlobals.size());
    const auto oldTag=cycleServiceTagAddress;cycleServiceTagAddress=G(0x32014f0);
    // aa4680 selects type1 at table41518b0+80+28; keep the actual authored string/hash code.
    const auto hashSlot=G(0x4151928),savedHash=rd<uint64_t>(hashSlot);
    if(actualHash&&!actualMetadataInit)wr<uint64_t>(hashSlot,G(0xaa3e60));
    for(uint32_t tag:{0x18d0,0xaa4680,0xaa4460,0xdae3e0,0xdae510,0xd90c50,0x18b0}) {
        if((actualBounds&&tag==0xd90c50)||(actualArrays&&(tag==0xdae3e0||tag==0xdae510))||(actualHash&&tag==0xaa4680)||(actualRegistration&&tag==0xaa4460)||(!actualArrays&&tag==0x18b0))continue;
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(cycleServiceTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);wr<uint64_t>(at+16,(uint64_t)&cycleNativeService);
    }
    struct Service final:tse::traffic::TrafficServices {
        Heap* heap=nullptr;Metadata* metadata=nullptr;uint8_t* arena=nullptr;size_t arenaSize=0;unsigned trial=0;bool actualBounds=false,actualArrays=false,actualHash=false,actualRegistration=false,actualMetadataInit=false,tagWrite=false;uint64_t arrayCalls=0,hashCalls=0;std::vector<EntityLeafEvent> events;tse::traffic::BootTrafficServices boot;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            if(import||events.size()>=(actualMetadataInit?64:16))std::abort();const auto rva=liftCode(target);
            if(actualBounds&&rva==0xd90c50){tse::traffic::PopulationZoneBounds(cpu);return;}
            if(actualHash&&rva==0xaa4680){++hashCalls;boot.call(cpu,target,false);return;}
            if(actualRegistration&&rva==0xaa4460){boot.call(cpu,target,false);return;}
            if(actualArrays&&(rva==0xdae3e0||rva==0xdae510)) {
                ++arrayCalls;
#ifdef TSE_BOOT_WORLD_FRAME
                boot.call(cpu,target,false);
#else
                tse::traffic::WorldList(cpu,target);
#endif
                return;
            }
            if(tagWrite)wr<uint32_t>(cycleServiceTagAddress,uint32_t(rva));
            events.push_back({cpu,rva});unsigned effect=0;
            switch(rva) {
            case allocate: {
                if(!actualRegistration||cpu.g[1]!=(uint64_t)metadata->allocator.data()||cpu.g[8]!=16||cpu.g[9])std::abort();
                const auto size=cpu.g[2],at=(metadata->cursor+15)&~uint64_t(15);
                if(at+size>arenaSize)std::abort();
                metadata->cursor=at+size;++metadata->allocations;cpu.g[0]=(uint64_t)arena+at;return;
            }
            case allocatorGroup: {
                if(!actualMetadataInit||cpu.g[1]!=(uint64_t)metadata->allocator.data()||(cpu.g[2]!=0&&cpu.g[2]!=4))std::abort();
                ++metadata->groups;cpu.g[0]=(uint64_t)metadata->allocator.data();return;
            }
            case 0x18b0: {
                if(!actualArrays||cpu.g[2]!=4)std::abort();const auto after=rd<uint64_t>(cpu.g[4])-base;
                if(after==0xdae40d) {
                    if(cpu.g[1]>heap->newZones.size())std::abort();effect=3;cpu.g[0]=(uint64_t)heap->newZones.data();
                }else if(after==0xdae551) {
                    if(cpu.g[1]>heap->newBounds.size())std::abort();effect=4;cpu.g[0]=(uint64_t)heap->newBounds.data();
                }else std::abort();
                ++heap->effects[effect];return;
            }
            case 0x18d0:
                if(!cpu.g[1])std::abort();
                std::memset((void*)cpu.g[1],0xdd,16);
                if(trial%5==0&&cpu.g[1]==(uint64_t)heap->oldZones.data())wr<uint64_t>(G(0x4353a18),0);
                break;
            case 0xaa4680:
                effect=1;if(cpu.g[1]!=1||(cpu.g[2]!=G(0x28042fe)&&cpu.g[2]!=G(0x27f7776)))std::abort();
                cpu.g[0]=0xabc1000000000000ull+(cpu.g[2]==G(0x28042fe)?0x12340000u:0x56780000u)+trial;
                ++heap->effects[effect];return;
            case 0xaa4460: {
                effect=2;const auto index=heap->effects[effect];if(cpu.g[1]!=1||index>1)std::abort();
                heap->registered[index]={cpu.g[1],cpu.g[2],cpu.g[8]};
                // A real callback may change a live header before the parent's allocation gate.
                if(index==1&&trial%7==0) {
                    wr<uint64_t>(G(0x4353980),(uint64_t)(actualArrays?heap->oldZones.data():heap->newZones.data()));
                    wr<uint16_t>(G(0x4353988),uint16_t(trial%4));wr<uint16_t>(G(0x435398a),actualArrays&&trial%3==0?uint16_t(trial%4):16);
                }
                break;
            }
            case 0xdae3e0: {
                effect=3;if(cpu.g[1]!=G(0x4353980)||cpu.g[2]>32||cpu.g[8]>16)std::abort();
                if(cpu.g[8])std::memmove(heap->newZones.data(),(void*)rd<uint64_t>(G(0x4353980)),size_t(cpu.g[8])*56);
                wr<uint64_t>(G(0x4353980),(uint64_t)heap->newZones.data());wr<uint16_t>(G(0x435398a),uint16_t(cpu.g[2]));break;
            }
            case 0xdae510:
                effect=4;if(cpu.g[1]!=G(0x4353a18)||cpu.g[2]!=16)std::abort();
                wr<uint64_t>(G(0x4353a18),(uint64_t)heap->newBounds.data());wr<uint32_t>(G(0x4353a20),0x100001);
                cpu.g[0]=(uint64_t)heap->newBounds.data();++heap->effects[effect];return;
            case 0xd90c50:effect=5;break;
            default:std::abort();
            }
            ++heap->effects[effect];cpu.g[0]=0xc01ad60000000000ull+rva+trial;
            for(unsigned i=0;i<4;++i)wr<uint32_t>((uint64_t)&cpu.x[0]+4*i,0x3f100000u+trial+i);
        }
    } service;
    service.heap=&heap;service.actualBounds=actualBounds;service.actualArrays=actualArrays;service.actualHash=actualHash;service.actualRegistration=actualRegistration;service.actualMetadataInit=actualMetadataInit;service.metadata=&metadata;service.arena=actualMetadataInit?startupArena.data():metadata.arena.data();service.arenaSize=actualMetadataInit?startupArena.size():metadata.arena.size();service.tagWrite=guarded;cycleOracleServices=&service;
    struct Clock final:tse::timer::TimerHost{uint64_t counter() final{std::abort();}} clock;
    unsigned actualTicks=0,actualShared=0,phaseCalls=0;
    std::array<uint8_t,64> peb{};
    std::unique_ptr<NativeZoneImports> imports;
    std::unique_ptr<protection_test::ClockSignals> hardware;
    tse::traffic::PopulationProtectionClocks clocks;
    if(guarded) {
        protection_test::nativeBase=base;
        hardware=std::make_unique<protection_test::ClockSignals>();
        imports=std::make_unique<NativeZoneImports>(base,peb.data());
        if(actualRegistration)imports->setTlsSlots((uint64_t)metadata.slots.data());
        clocks.timestampCounter=[&]{return protection_test::stamp+uint64_t(actualTicks++)*protection_test::tickDelta;};
        clocks.systemTimeLow=[&]{++actualShared;return protection_test::low;};
        clocks.processEnvironmentBlock=[&]{return (uint64_t)peb.data();};
        clocks.processorFlags=[] {uint64_t flags;asm volatile("pushfq; pop %0":"=r"(flags));return flags;};
    }
    tse::traffic::BootWorldFrame frame(clock,(uint64_t)gTeb,clocks);tse::traffic::TrafficServiceScope services(service);
    tse::boot::ProtectionServices protection{clocks.systemTimeLow,clocks.timestampCounter,
        [&](uint32_t target,tse::boot::CallbackRegisters& registers) {
            if(target!=0x1a6db12)std::abort();++phaseCalls;LiftCpu cpu;
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            tse::traffic::PopulationZonePhase(cpu);
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        },clocks.processEnvironmentBlock,clocks.processorFlags};
    std::vector<uint8_t> cold,beforeImage,expectedImage;
    if(guarded) {
        cold.resize(imageSize);beforeImage.resize(imageSize);expectedImage.resize(imageSize);
        std::memcpy(cold.data(),(void*)base,imageSize);
    }
    for(const auto boundary:{allocate,allocatorGroup}) {
        if(!actualRegistration||(boundary==allocatorGroup&&!actualMetadataInit))continue;
        const auto at=G(boundary);for(unsigned i=0;i<24;++i)if(rd<uint8_t>(at+i))std::abort();
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(cycleServiceTagAddress-(at+10)));
        wr<uint32_t>(at+6,boundary);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);wr<uint64_t>(at+16,(uint64_t)&cycleNativeService);
        tse::boot::setExternalCallback(at,[&,boundary](tse::boot::CallbackRegisters& registers) {
            LiftCpu cpu;std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(boundary),false);
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    struct RestoreAllocation {uint64_t first,second;~RestoreAllocation(){if(first)tse::boot::setExternalCallback(first,{});if(second)tse::boot::setExternalCallback(second,{});}} restoreAllocation{actualRegistration?G(allocate):0,actualMetadataInit?G(allocatorGroup):0};
    entityEntryReturnOffset=guarded?0:0x48;entityZoneTarget=G(0x1a6db12);entityNativeTarget=guarded?G(0xd90a30):(uint64_t)&entityZoneEntryBridge;
    struct RestoreBridge{~RestoreBridge(){entityEntryReturnOffset=0;}} restoreBridge;
    if(actualRegistration)std::memcpy(cold.data(),(void*)base,imageSize);
    std::mt19937_64 random(guarded?0xd90a30:0x1a6db12);
    auto fill=[&](auto& a){static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    constexpr uint32_t modes[]={0,1,2,4,8,0xffffffff,12,2};
    uint64_t checks=0,bad=0,initializations=0,groups=0,changed=0,freeCalls=0,registrations=0,grows=0,boundsAppends=0,calls=0,maxCalls=0,allocations=0,arrayCalls=0,hashCalls=0;
    const unsigned trials=guarded?256:50000;uint64_t retained=0,ticks=0,shared=0,metadataChecks=0,metadataAllocations=0,metadataGroups=0,startupChecks=0;
    for(unsigned trial=0;trial<trials;++trial) {
        const uint32_t phase=guarded?std::array<uint32_t,4>{2,4,8,1}[trial%4]:modes[trial%8];
        if(guarded) {
            if(trial%4==0)std::memcpy((void*)base,cold.data(),imageSize);else ++retained;
            protection_test::low=1735044880u+trial*160000u;
            protection_test::stamp=0x1800030000000000ull+trial*50000000ull;
            protection_test::tickDelta=std::array<uint64_t,3>{0,1,1000}[(trial/4)%3];
            protection_test::nativeTicks=protection_test::nativeShared=0;imports->events.clear();
        }
        fill(heap);fill(stack);fill(entityInputCpu);heap.effects={};service.trial=trial;service.events.clear();service.arrayCalls=service.hashCalls=0;
        for(unsigned i=0;i<savedGlobals.size();i+=8)wr<uint64_t>(G(0x4353980)+i,random());
        const unsigned count=unsigned(random()%13);const bool nullZone=trial%11==0&&phase!=4;
        const bool nullBounds=trial%13==0&&phase!=4;const bool alias=trial%7==0;
        wr<uint64_t>(G(0x4353980),nullZone?0:(uint64_t)heap.oldZones.data());wr<uint32_t>(G(0x4353988),count|(16u<<16));
        wr<uint64_t>(G(0x4353a18),nullBounds?0:(uint64_t)(alias?heap.oldZones.data():heap.oldBounds.data()));wr<uint32_t>(G(0x4353a20),count|(16u<<16));
        for(unsigned i=0;i<count;++i)wr<uint32_t>((uint64_t)heap.oldZones.data()+i*56+4,uint32_t(random()%4));
        entityInputCpu.g[1]=(entityInputCpu.g[1]&0xffffffff00000000ull)|phase;entityInputCpu.g[4]=rsp;
        if(actualRegistration) {
            metadata=Metadata{};
            for(auto& byte:metadata.arena)byte=uint8_t(random());
            metadata.slots[0]=(uint64_t)metadata.tls.data();
            metadata.vtable[8]=G(allocate);metadata.allocator[0]=(uint64_t)metadata.vtable.data();
            if(actualMetadataInit){metadata.vtable[12]=G(allocatorGroup);for(auto& byte:startupArena)byte=uint8_t(random());}
            wr<uint8_t>((uint64_t)metadata.tls.data()+0x638,1);
            for(unsigned offset:{0x5c0,0x5c8,0x5d0})wr<uint64_t>((uint64_t)metadata.tls.data()+offset,(uint64_t)metadata.allocator.data());
            // Native aa44b8/aa4529 permit absent thread-local caching; global registration still runs.
            wr<uint64_t>((uint64_t)metadata.tls.data()+0x7d0,localCache?(uint64_t)metadata.local.data():0);
            wr<uint32_t>(G(0x2e97518),0);
            if(actualMetadataInit) {
                // Native CRT's zero-initialized storage, before aa2f70 produces all27 type descriptors/headers.
                std::memset((void*)G(0x41518b0),0,0x8e0);wr<uint8_t>(G(0x3fd17f1),0);
            }else {
                wr<uint64_t>(G(0x4152138),(uint64_t)metadata.global.data());
                wr<uint64_t>(G(0x41518b0)+0x50,0);wr<uint64_t>(G(0x41518b0)+0x50+0x30,(uint64_t)metadata.allocator.data());wr<uint8_t>(G(0x41518b0)+0x50+0x48,2);
            }
            // Authored image strings have native borrowed lifetime; no copied runtime names.
            wr<uint64_t>(G(0x2e1bfe0),base);wr<uint64_t>(G(0x2e1bfe8),base+imageSize);
            for(unsigned namespaceIndex=0;!actualMetadataInit&&namespaceIndex<2;++namespaceIndex) {
                const auto header=(uint64_t)(namespaceIndex?metadata.local.data():metadata.global.data())+16;
                const unsigned count=(trial/4)%3?3:0;
                if(count) {
                    wr<uint64_t>(header,(uint64_t)metadata.buckets[namespaceIndex].data());wr<uint16_t>(header+8,11);wr<uint16_t>(header+10,count);
                    for(unsigned i=0;i<count;++i) {
                        auto& node=metadata.nodes[namespaceIndex*8+i];const uint32_t key=0xf0000000u+i;
                        node={key,G(0x28042fe),metadata.buckets[namespaceIndex][key%11]};metadata.buckets[namespaceIndex][key%11]=(uint64_t)node.data();
                    }
                }
            }
        }
        const auto beforeMetadata=metadata;
        const auto beforeHeap=heap;const auto beforeStack=stack;const auto input=entityInputCpu;
        std::array<LiftCpu,2> expectedStartup{};
        if(actualMetadataInit)beforeArena=startupArena;
        std::array<uint8_t,0xe0> beforeGlobals{};std::memcpy(beforeGlobals.data(),(void*)G(0x4353980),beforeGlobals.size());
        if(guarded)std::memcpy(beforeImage.data(),(void*)base,imageSize);
        auto invokeNative=[&] {
            if(actualMetadataInit) {
                entityNativeTarget=G(0xaa2f70);
                for(auto& expected:expectedStartup){entityInputCpu=input;entityCpuInvoke();entityOutputCpu.g[4]-=8;expected=entityOutputCpu;}
                entityInputCpu=input;entityNativeTarget=G(0xd90a30);
            }
            entityCpuInvoke();
        };
        if(guarded)hardware->run(invokeNative);else invokeNative();entityOutputCpu.g[4]-=8;
        const auto expectedImportEvents=imports?imports->events:std::vector<NativeZoneImports::Event>{};
        if(guarded)std::memcpy(expectedImage.data(),(void*)base,imageSize);
        const auto expectedMetadata=metadata;const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;const auto expectedEvents=service.events;
        if(actualMetadataInit)expectedArena=startupArena;
        std::array<uint8_t,0xe0> expectedGlobals{};std::memcpy(expectedGlobals.data(),(void*)G(0x4353980),expectedGlobals.size());
        const bool initialize=phase==2;initializations+=initialize;
        groups+=phase==4;if(actualBounds&&phase==4)changed+=std::memcmp(&heap,&beforeHeap,sizeof heap)!=0;
        freeCalls+=heap.effects[0];registrations+=actualRegistration?(localCache?uint16_t(rd<uint16_t>((uint64_t)metadata.local.data()+26)-rd<uint16_t>((uint64_t)beforeMetadata.local.data()+26)):rd<uint16_t>(rd<uint64_t>(G(0x4152138))+26)):heap.effects[2];grows+=heap.effects[3];boundsAppends+=heap.effects[4];calls+=service.events.size();maxCalls=std::max(maxCalls,uint64_t(service.events.size()));
        allocations+=std::count_if(service.events.begin(),service.events.end(),[](const auto& event){return event.target==0x18b0;});
        metadata=beforeMetadata;heap=beforeHeap;stack=beforeStack;service.events.clear();service.arrayCalls=service.hashCalls=0;std::memcpy((void*)G(0x4353980),beforeGlobals.data(),beforeGlobals.size());
        if(actualMetadataInit)startupArena=beforeArena;
        if(guarded) {
            std::memcpy((void*)base,beforeImage.data(),imageSize);imports->events.clear();
            actualTicks=actualShared=phaseCalls=0;
        }
        const auto returnSlot=rsp+(guarded?0:0x48);
        std::memcpy((void*)returnSlot,expectedStack.data()+returnSlot-(uint64_t)stack.data(),8);auto cpu=input;
        if(actualMetadataInit) {
            for(const auto& expected:expectedStartup) {
                auto startup=input;service.boot.call(startup,G(0xaa2f70),false);++checks;++startupChecks;
                if(std::memcmp(&startup,&expected,sizeof startup)&&bad++<8)std::printf("zone metadata startup trial%u wholeCPU mismatch\n",trial);
            }
        }
        #ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        if(guarded)tse::boot::runCallback(rsp,G(0xd90a30),registers);
        else tse::boot::runContinuation(G(0x1a6db12),registers);
        std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        if(guarded) {
            tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
            tse::boot::populationZoneEntry(registers,protection);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
        }else tse::traffic::PopulationZonePhase(cpu);
#endif
        arrayCalls+=service.arrayCalls;hashCalls+=service.hashCalls;
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool globalsSame=!std::memcmp((void*)G(0x4353980),expectedGlobals.data(),expectedGlobals.size())&&(!actualHash||rd<uint64_t>(hashSlot)==G(0xaa3e60));
        bool eventsSame=service.events.size()==expectedEvents.size();
        for(unsigned i=0;i<service.events.size()&&i<expectedEvents.size();++i)eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        if(actualRegistration) {
            ++checks;++metadataChecks;metadataAllocations+=metadata.allocations;metadataGroups+=metadata.groups;
            if(std::memcmp(&metadata,&expectedMetadata,sizeof metadata)||(actualMetadataInit&&startupArena!=expectedArena)) {
                if(bad++<8)std::printf("metadata trial%u whole-state mismatch\n",trial);
            }
        }
        bool guardSame=true;
        if(guarded) {
            guardSame=!std::memcmp((void*)base,expectedImage.data(),imageSize)&&actualTicks==protection_test::nativeTicks&&actualShared==protection_test::nativeShared&&imports->events==expectedImportEvents;
#ifndef TSE_BOOT_WORLD_FRAME
            guardSame&=phaseCalls==1;++checks;
#endif
            checks+=4;ticks+=actualTicks;shared+=actualShared;
        }
        checks+=5;if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame||!guardSame)&&bad++<8) {
            std::printf("zone phase%u CPU%d heap%d stack%d globals%d events%d guard%d\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,guardSame);
            if(guarded) {
                std::printf("RDTSC%u/%u shared%u/%u phase%u\n",actualTicks,protection_test::nativeTicks,actualShared,protection_test::nativeShared,phaseCalls);
                for(unsigned i=0;i<16;++i)if(cpu.g[i]!=expectedCpu.g[i])std::printf("gpr%u %llx/%llx\n",i,(unsigned long long)cpu.g[i],(unsigned long long)expectedCpu.g[i]);
                for(size_t i=0;i<stack.size();++i)if(stack[i]!=expectedStack[i]){std::printf("stack%lld %02x/%02x\n",(long long)((uint64_t)stack.data()+i-rsp),stack[i],expectedStack[i]);break;}
                for(size_t i=0;i<imageSize;++i)if(rd<uint8_t>(base+i)!=expectedImage[i]){std::printf("image%zx %02x/%02x\n",i,rd<uint8_t>(base+i),expectedImage[i]);break;}
            }
        }
    }
    #ifdef TSE_BOOT_WORLD_FRAME
    for(unsigned invalid=0;!guarded&&invalid<3;++invalid) {
        tse::boot::CallbackRegisters registers{};registers.gpr[4]=invalid==0?0:invalid==1?rsp+8:rsp;
        const auto initial=registers;bool rejected=false;
        try{tse::boot::runContinuation(G(invalid==2?0xd90a30:0x1a6db12),registers);}
        catch(const std::invalid_argument&){rejected=true;}
        ++checks;if(!rejected||std::memcmp(&initial,&registers,sizeof registers))return 2;
    }
#endif
    cycleOracleServices=nullptr;cycleServiceTagAddress=oldTag;std::memcpy((void*)G(0x4353980),savedGlobals.data(),savedGlobals.size());
    for(unsigned i=0;i<(actualMetadataInit?13:actualRegistration?11:actualHash?8:actualArrays?5:actualBounds?3:2);++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    if(!initializations||!groups||!freeCalls||!registrations||!grows||!boundsAppends||(actualBounds&&!changed))return 2;
    if(actualHash) {
        if(hashCalls!=(guarded?128:25000))return 2;wr<uint64_t>(hashSlot,savedHash);
        std::printf("actual zone type1 hash%llu canonicalcalls/25+15+139B unpatched\n",(unsigned long long)hashCalls);
    }
    if(actualArrays) {
        if(!allocations||!arrayCalls)return 2;
        std::printf("actual zone constructors%llu originalallocations/%llu canonicalarraycalls/304+322B unpatched\n",(unsigned long long)allocations,(unsigned long long)arrayCalls);
    }
    if(actualRegistration) {
        if(!metadataAllocations||metadataChecks!=256)return 2;
        std::printf("actual native metadata parents aa4460/aa4470/abf060:%llu heap-vf8 allocations/%llu whole TLS/global/local/arena checks;original parents unpatched\n",(unsigned long long)metadataAllocations,(unsigned long long)metadataChecks);
    }
    if(actualMetadataInit) {
        if(startupChecks!=512||!metadataGroups)return 2;
        std::printf("actual CRT metadata aa2f70→aa3b40:512 cold/warm fullCPU checks/%llu required allocator roles/whole1MiB arena/local-cache%d;3016+786B unpatched\n",(unsigned long long)metadataGroups,localCache);
    }
    if(guarded) {
        if(retained!=192||!ticks)return 2;
        std::printf("actual zone guard→controller%u entries/%llu retained/%llu RDTSC/%llu cachedtime/wholeimage+importorder\n",trials,(unsigned long long)retained,(unsigned long long)ticks,(unsigned long long)shared);
    }
    std::printf("%szone continuation%u cases/bounds%d/%llu init/%llu group passes/%llu changed/%llu frees/%llu registrations/%llu grows/%llu bound appends/%llu services/%llu max/%llu CPU-heap-stack-globals-order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot continuation: ",
#else
        "direct continuation: ",
#endif
        trials,actualBounds,
        (unsigned long long)initializations,(unsigned long long)groups,(unsigned long long)changed,(unsigned long long)freeCalls,(unsigned long long)registrations,(unsigned long long)grows,(unsigned long long)boundsAppends,(unsigned long long)calls,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Native5906b63 controller, optionally entered through originald8c8c0 with oracle-only hardware reads.
int populationCyclePhaseOracle(bool guarded=false,size_t imageSize=0) {
    constexpr uint32_t roots[]={0x5906b63,0xd8c8d0};constexpr size_t lengths[]={25,588};
    std::array<std::vector<uint8_t>,2> original;
    for(unsigned i=0;i<2;++i) {original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    struct alignas(16) Heap {
        std::array<std::array<uint8_t,256>,2> headers{};
        std::array<std::array<uint8_t,6*0xa8>,2> records{};
        std::array<uint64_t,6> effects{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=(uint64_t)stack.data()+stack.size()-0x108;
    struct Global {uint32_t rva,size;};
    constexpr Global globals[]={{0x42e3300,0xb00},{0x4352800,0x200},{0x288ec28,8},{0x28c44c8,8},{0x29cafc0,8}};
    std::array<std::vector<uint8_t>,5> saved;
    for(unsigned i=0;i<5;++i) {saved[i].resize(globals[i].size);std::memcpy(saved[i].data(),(void*)G(globals[i].rva),globals[i].size);}
    const auto originalTag=cycleServiceTagAddress;cycleServiceTagAddress=G(0x32014f0);
    for(uint32_t tag:{0x2479f30,0xd8b150,0xd8bf00,0xd8cb20,0xd8b2e0,0xd90520}) {
        const auto at=G(tag);wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(cycleServiceTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);wr<uint64_t>(at+16,(uint64_t)&cycleNativeService);
    }
    struct Service final:tse::traffic::TrafficServices {
        Heap* heap=nullptr;unsigned trial=0;bool tagWrite=false;std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            if(import||events.size()>=16)std::abort();const auto rva=liftCode(target);events.push_back({cpu,rva});
            // Native oracle trampoline writes this tag before entering the controlled service.
            if(tagWrite)wr<uint32_t>(cycleServiceTagAddress,uint32_t(rva));
            unsigned index=0;
            switch(rva) {
            case 0x2479f30:
                if(cpu.g[1]!=G(0x42e3360)||cpu.g[8]!=0x340)std::abort();
                std::memset((void*)cpu.g[1],uint8_t(cpu.g[2]),cpu.g[8]);break;
            case 0xd8b150: index=1;if(cpu.g[1]!=G(0x4352950))std::abort();break;
            case 0xd8bf00: index=2;if(cpu.g[1]!=G(0x4352910))std::abort();break;
            case 0xd8cb20:
                index=3;if(trial%3==0)wr<uint64_t>(G(0x29cafc0),(uint64_t)heap->headers[1].data());break;
            case 0xd8b2e0:
                index=4;if(cpu.g[1]!=G(0x4352950))std::abort();
                if(trial%5==0)wr<uint64_t>(G(0x29cafc0),(uint64_t)heap->headers[0].data());
                if(trial%7==0) {
                    const auto header=rd<uint64_t>(G(0x29cafc0));wr<uint16_t>(header+8,uint16_t(trial%7));
                    wr<int32_t>(header+0x50+0x94,trial%2?-1:19);
                }
                break;
            case 0xd90520:index=5;break;
            default:std::abort();
            }
            ++heap->effects[index];cpu.g[0]=0xc010d60000000000ull+rva+trial;
            for(unsigned i=0;i<4;++i)wr<uint32_t>((uint64_t)&cpu.x[0]+4*i,0x3f100000u+trial+i);
        }
    } service;
    service.heap=&heap;service.tagWrite=guarded;cycleOracleServices=&service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    unsigned actualTicks=0,actualShared=0,phaseCalls=0;
    tse::traffic::PopulationProtectionClocks clocks;
    if(guarded) {
        clocks.timestampCounter=[&]{++actualTicks;return protection_test::stamp;};
        clocks.systemTimeLow=[&]{++actualShared;return protection_test::low;};
    }
    tse::traffic::BootWorldFrame frame(clock,(uint64_t)gTeb,clocks);tse::traffic::TrafficServiceScope services(service);
    std::unique_ptr<protection_test::ClockSignals> hardware;
    std::vector<uint8_t> cold,beforeImage,expectedImage;
    if(guarded) {
        protection_test::nativeBase=base;hardware=std::make_unique<protection_test::ClockSignals>();
        cold.resize(imageSize);beforeImage.resize(imageSize);expectedImage.resize(imageSize);
        std::memcpy(cold.data(),(void*)base,imageSize);
    }
    tse::boot::ProtectionServices protection{clocks.systemTimeLow,clocks.timestampCounter,
        [&](uint32_t target,tse::boot::CallbackRegisters& registers) {
            if(target!=0x5906b63)std::abort();++phaseCalls;LiftCpu cpu;
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            tse::traffic::PopulationCyclePhase(cpu);
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        }};
    std::mt19937_64 random(0x5906b63);auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,calls=0,initializations=0,resources=0,schedules=0,zones=0,switches=0,maxCalls=0;
    constexpr uint32_t modes[]={0,1,2,4,8,16,0xffffffff,12};entityNativeTarget=G(guarded?0xd8c8c0:0x5906b63);
    uint64_t retained=0,ticks=0,shared=0;
    const unsigned trials=guarded?256:50000;
    for(unsigned trial=0;trial<trials;++trial) {
        if(guarded) {
            if(trial%4==0)std::memcpy((void*)base,cold.data(),imageSize);else ++retained;
            protection_test::stamp=0x1800030000000000ull+trial*50000000ull;
            protection_test::low=uint32_t(1735044880u+trial*160000u);
            protection_test::nativeTicks=protection_test::nativeShared=0;
        }
        fill(heap);fill(stack);fill(entityInputCpu);heap.effects={};service.trial=trial;service.events.clear();
        for(const auto& global:globals)for(unsigned i=0;i<global.size;i+=8)wr<uint64_t>(G(global.rva)+i,random());
        wr<uint8_t>(G(0x288ec2c),trial%4==0);
        for(uint32_t rva:{0x42e362c,0x42e3630,0x42e3398,0x42e339c})wr<int32_t>(G(rva),random()%2?-1:int32_t(random()));
        for(unsigned bank=0;bank<2;++bank) {
            const auto header=(uint64_t)heap.headers[bank].data(),records=(uint64_t)heap.records[bank].data();
            wr<uint64_t>(header,records);wr<uint16_t>(header+8,uint16_t(random()%7));
            wr<int32_t>(header+0x50+0x94,random()%2?-1:int32_t(random()));
            for(unsigned i=0;i<6;++i) {
                wr<uint32_t>(records+i*0xa8+0x90,std::array<unsigned,5>{0,0xe,0xf,0xe,0xf}[random()%5]);
                wr<int32_t>(records+i*0xa8+0x94,random()%3?-1:int32_t(random()));
            }
        }
        wr<uint64_t>(G(0x29cafc0),(uint64_t)heap.headers[0].data());
        entityInputCpu.g[1]=(entityInputCpu.g[1]&0xffffffff00000000ull)|(guarded?(trial&2?4:8):modes[trial%std::size(modes)]);entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;const auto input=entityInputCpu;
        std::array<std::vector<uint8_t>,5> before,expected;
        for(unsigned i=0;i<5;++i) {before[i].resize(globals[i].size);std::memcpy(before[i].data(),(void*)G(globals[i].rva),globals[i].size);}
        if(guarded)std::memcpy(beforeImage.data(),(void*)base,imageSize);
        if(guarded)hardware->run([]{entityCpuInvoke();});else entityCpuInvoke();entityOutputCpu.g[4]-=8;
        if(guarded)std::memcpy(expectedImage.data(),(void*)base,imageSize);
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;const auto expectedEvents=service.events;
        for(unsigned i=0;i<5;++i) {expected[i].resize(globals[i].size);std::memcpy(expected[i].data(),(void*)G(globals[i].rva),globals[i].size);}
        calls+=expectedEvents.size();initializations+=heap.effects[0];resources+=heap.effects[3];schedules+=heap.effects[4];zones+=heap.effects[5];maxCalls=std::max(maxCalls,uint64_t(expectedEvents.size()));
        switches+=rd<uint64_t>(G(0x29cafc0))!=(uint64_t)heap.headers[0].data();
        heap=beforeHeap;stack=beforeStack;service.events.clear();
        if(guarded)std::memcpy((void*)base,beforeImage.data(),imageSize);
        actualTicks=actualShared=phaseCalls=0;
        for(unsigned i=0;i<5;++i)std::memcpy((void*)G(globals[i].rva),before[i].data(),globals[i].size);
        std::memcpy((void*)rsp,expectedStack.data()+stack.size()-0x108,8);auto cpu=input;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        if(guarded) {
            tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
            tse::boot::populationCycleEntry(registers,protection);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
        } else tse::traffic::PopulationCyclePhase(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        bool globalsSame=true,eventsSame=service.events.size()==expectedEvents.size();
        for(unsigned i=0;i<5;++i)globalsSame&=!std::memcmp((void*)G(globals[i].rva),expected[i].data(),globals[i].size);
        for(unsigned i=0;i<service.events.size()&&i<expectedEvents.size();++i)eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        bool guardSame=true;
        if(guarded) {
            guardSame=!std::memcmp((void*)base,expectedImage.data(),imageSize)&&actualTicks==protection_test::nativeTicks&&actualShared==protection_test::nativeShared;
#ifndef TSE_BOOT_WORLD_FRAME
            guardSame&=phaseCalls==1;++checks;
#endif
            ticks+=actualTicks;shared+=actualShared;checks+=3;
        }
        checks+=5;if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame||!guardSame)&&bad++<8) {
            std::printf("cycle phase%u CPU%d heap%d stack%d globals%d events%d guard%d\n",trial,cpuSame,heapSame,stackSame,globalsSame,eventsSame,guardSame);
            if(guarded) {
                std::printf("clocks RDTSC%u/%u cached%u/%u phases%u\n",actualTicks,protection_test::nativeTicks,actualShared,protection_test::nativeShared,phaseCalls);
                for(unsigned i=0;i<16;++i)if(cpu.g[i]!=expectedCpu.g[i])std::printf("gpr%u %llx/%llx\n",i,(unsigned long long)cpu.g[i],(unsigned long long)expectedCpu.g[i]);
                for(size_t i=0;i<stack.size();++i)if(stack[i]!=expectedStack[i]){std::printf("stack%lld %02x/%02x\n",(long long)((uint64_t)stack.data()+i-rsp),stack[i],expectedStack[i]);break;}
                for(size_t i=0;i<imageSize;++i)if(rd<uint8_t>(base+i)!=expectedImage[i]){std::printf("image%zx %02x/%02x\n",i,rd<uint8_t>(base+i),expectedImage[i]);break;}
            }
        }
    }
    cycleOracleServices=nullptr;cycleServiceTagAddress=originalTag;
    for(unsigned i=0;i<5;++i)std::memcpy((void*)G(globals[i].rva),saved[i].data(),globals[i].size);
    for(unsigned i=0;i<2;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    if(!initializations||!resources||!schedules||!zones||!switches)return 2;
    if(guarded) {
        if(!ticks||!shared||retained!=192)return 2;
        std::printf("actual guard→controller256 cases/%llu retained/%llu RDTSC/%llu cachedtime/wholeimage comparison\n",(unsigned long long)retained,(unsigned long long)ticks,(unsigned long long)shared);
    }
    std::printf("%spopulation cycle phase%u cases/%llu flag initializations/%llu resources/%llu schedules/%llu zone tails/%llu live header switches/%llu controlled calls/%llu maximum calls/%llu wholeCPU-heap-stack-globals-order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot continuation: ",
#else
        "direct continuation: ",
#endif
        trials,(unsigned long long)initializations,(unsigned long long)resources,(unsigned long long)schedules,(unsigned long long)zones,(unsigned long long)switches,(unsigned long long)calls,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

// Existing bootd8b150 releases the twelve channels in each population-cycle record, using real18d0.
int populationCycleResetOracle() {
    std::array<uint8_t,390> original{};std::array<uint8_t,97> freeOriginal{};
    std::memcpy(original.data(),(void*)G(0xd8b150),original.size());std::memcpy(freeOriginal.data(),(void*)G(0x18d0),freeOriginal.size());
    struct alignas(16) Heap {
        std::array<uint8_t,16> header{},effect{};
        std::array<std::array<uint8_t,6*0x260>,2> banks{};
        std::array<std::array<uint8_t,0x58>,2> allocators{};
        std::array<std::array<uint8_t,0x58>,2> tables{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    constexpr uint32_t firstAllocator=0x3201420,secondAllocator=0x3201460;
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());entityLeafReturns=0;
    for(const auto tag:{firstAllocator,secondAllocator}) {
        const auto at=G(tag);for(unsigned i=0;i<24;++i)if(rd<uint8_t>(at+i))return 2;
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));wr<uint32_t>(G(0x2e97518),7);
    unsigned long oldGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    tse::NativeTebScope actual(gTeb);
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=firstAllocator&&rva!=secondAllocator))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafCount&&rva==entityLeafCountTag&&events.size()==entityLeafCountAt)wr<uint16_t>(entityLeafCount,uint16_t(entityLeafNewCount));
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            cpu.g[0]=entityLeafReturn;std::memcpy(cpu.x,entityLeafVector.data(),16);
        }
    } service;
    for(const auto tag:{firstAllocator,secondAllocator}) {
        tse::boot::setExternalCallback(G(tag),[&service,tag](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(tag),false);std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0xd8b15018d0ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    std::array<uint8_t,0x800> tls{},expectedTls{};
    uint64_t checks=0,bad=0,frees=0,bankChanges=0,allocatorChanges=0,countChanges=0,capacityChanges=0,empty=0,maxCalls=0;
    entityNativeTarget=G(0xd8b150);
    for(unsigned trial=0;trial<50000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(tls);
        std::memcpy(gTlsBlock,tls.data(),tls.size());gTlsBlock[0x638]=1;
        const auto header=reinterpret_cast<uint64_t>(heap.header.data()),firstBank=reinterpret_cast<uint64_t>(heap.banks[0].data()),secondBank=reinterpret_cast<uint64_t>(heap.banks[1].data());
        const auto allocator=reinterpret_cast<uint64_t>(heap.allocators[0].data()),otherAllocator=reinterpret_cast<uint64_t>(heap.allocators[1].data());
        for(unsigned i=0;i<2;++i) {
            const auto a=reinterpret_cast<uint64_t>(heap.allocators[i].data()),table=reinterpret_cast<uint64_t>(heap.tables[i].data());
            wr<uint64_t>(a,table);wr<uint64_t>(table+0x50,G(i?secondAllocator:firstAllocator));
        }
        wr<uint64_t>((uint64_t)gTlsBlock+0x5c0,allocator);
        const uint16_t count=trial%6,capacity=count+(trial/6)%(7-count);
        const bool nullBank=trial%13==0;empty+=nullBank;
        wr<uint64_t>(header,nullBank?0:firstBank);wr<uint16_t>(header+8,nullBank?0:count);wr<uint16_t>(header+0xa,nullBank?0:capacity);
        for(unsigned bank=0;bank<2;++bank)for(unsigned row=0;row<6;++row)for(unsigned channel=0;channel<12;++channel) {
            const auto slot=reinterpret_cast<uint64_t>(heap.banks[bank].data())+row*0x260+8+channel*0x30;
            wr<uint64_t>(slot+0x10,trial%(channel+2)?firstBank+row*0x260:0);
            wr<uint64_t>(slot+0x20,trial%(channel+3)?secondBank+row*0x260:0);
            wr<uint16_t>(slot+0x18,uint16_t(random()%4));wr<uint16_t>(slot+0x1a,uint16_t(random()%4));
            wr<uint16_t>(slot+0x28,uint16_t(random()%4));wr<uint16_t>(slot+0x2a,uint16_t(random()%4));
        }
        entityLeafCountTag=firstAllocator;entityLeafCountWidth=2;entityLeafCountAt=entityLeafLinkAt=1;
        const unsigned mode=trial%5;
        entityLeafLink=!nullBank&&mode==1?header:!nullBank&&mode==2?(uint64_t)gTlsBlock+0x5c0:0;
        entityLeafNewLink=mode==1?secondBank:otherAllocator;
        entityLeafCount=!nullBank&&mode>=3?header+(mode==3?8:0xa):0;
        entityLeafNewCount=mode==3?trial%(capacity+1):count+(trial/7)%(7-count);
        entityLeafReturn=random();for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[1]=header;entityInputCpu.g[4]=rsp;
        const auto beforeHeap=heap;const auto beforeStack=stack;std::memcpy(tls.data(),gTlsBlock,tls.size());
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;if(expectedCalls>entityLeafEvents.size())return 2;
        std::memcpy(expectedTls.data(),gTlsBlock,tls.size());
        frees+=expectedCalls;maxCalls=std::max(maxCalls,expectedCalls);
        bankChanges+=expectedCalls&&entityLeafLink&&mode==1;allocatorChanges+=expectedCalls&&entityLeafLink&&mode==2;
        countChanges+=expectedCalls&&entityLeafCount&&mode==3;capacityChanges+=expectedCalls&&entityLeafCount&&mode==4;
        heap=beforeHeap;stack=beforeStack;std::memcpy(gTlsBlock,tls.data(),tls.size());
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool tlsSame=!std::memcmp(expectedTls.data(),gTlsBlock,tls.size());bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        checks+=5;if((!cpuSame||!heapSame||!stackSame||!tlsSame||!eventsSame)&&bad++<8)
            std::printf("population cycle reset%u CPU%d heap%d stack%d TLS%d events%d\n",trial,cpuSame,heapSame,stackSame,tlsSame,eventsSame);
    }
    entityLeafLink=entityLeafCount=0;if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))return 2;
    if(std::memcmp(original.data(),(void*)G(0xd8b150),original.size())||std::memcmp(freeOriginal.data(),(void*)G(0x18d0),freeOriginal.size())||!frees||!bankChanges||!allocatorChanges||!countChanges||!capacityChanges)return 2;
    std::printf("canonical boot population cycle reset50000 cases/%llu actual warm frees/%llu null banks/%llu bank changes/%llu allocator changes/%llu count changes/%llu capacity changes/%llu max calls/%llu wholeCPU+banks+stack+TLS+order checks/%llu mismatches: %s\n",(unsigned long long)frees,(unsigned long long)empty,(unsigned long long)bankChanges,(unsigned long long)allocatorChanges,(unsigned long long)countChanges,(unsigned long long)capacityChanges,(unsigned long long)maxCalls,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}

// Complete975500 caller; only its required vfB8 creation and physics services are controlled.
int worldComponentCreationOracle() {
    std::array<uint8_t,176> original{};std::memcpy(original.data(),(void*)G(0x975500),original.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x600> owner{};std::array<uint8_t,0x140> resource{};
        std::array<uint8_t,0xc0> table{};std::array<uint8_t,16> effect{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    constexpr uint32_t create=0x3201340;
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());entityLeafReturns=0;
    for(const auto tag:{create,0x1dc1b70u,0x1dd2c10u}) {
        const auto at=G(tag);if(tag==create)for(unsigned i=0;i<24;++i)if(rd<uint8_t>(at+i))return 2;
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import||(rva!=create&&rva!=0x1dc1b70&&rva!=0x1dd2c10))std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            if(entityLeafCount&&rva==entityLeafCountTag&&events.size()==entityLeafCountAt)wr<uint32_t>(entityLeafCount,entityLeafNewCount);
            cpu.g[0]=entityLeafReturn;std::memcpy(cpu.x,entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    std::mt19937_64 random(0x9755001dc1b70ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    std::array<uint8_t,0x58> globals{},expectedGlobals{};std::array<uint8_t,16> flags{},expectedFlags{};
    uint64_t checks=0,bad=0,creates=0,inits=0,responses=0,failed=0,queries=0,aliases=0,mutations=0;
    entityNativeTarget=G(0x975500);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);fill(globals);fill(flags);
        std::memcpy((void*)G(0x289c200),globals.data(),globals.size());std::memcpy((void*)G(0x29445b0),flags.data(),flags.size());
        const auto owner=reinterpret_cast<uint64_t>(heap.owner.data()),table=reinterpret_cast<uint64_t>(heap.table.data());
        const unsigned kind=trial%8;const bool request=kind>=2,existing=kind==1||kind==2;
        const bool alias=kind==7;const auto resource=alias?owner+0x100:reinterpret_cast<uint64_t>(heap.resource.data());
        wr<uint64_t>(owner,table);wr<uint64_t>(table+0xb8,G(create));wr<uint64_t>(owner+0x38,existing?resource:0);
        wr<uint8_t>(G(0x29445b8),kind==5?1:kind==6?0x80:kind==7?uint8_t(random()):0);
        entityLeafLink=owner+0x38;entityLeafLinkAt=1;entityLeafNewLink=kind==3?0:resource;
        entityLeafCountTag=create;entityLeafCountWidth=4;entityLeafCountAt=1;
        entityLeafCount=trial%3==0?G(0x289c20c):0;entityLeafNewCount=uint32_t(random());
        entityLeafReturn=random();for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[1]=owner;entityInputCpu.g[2]=(random()&0xffffffffffffff00ull)|(request?uint8_t(random()|1):0);entityInputCpu.g[4]=rsp;
        std::memcpy(globals.data(),(void*)G(0x289c200),globals.size());std::memcpy(flags.data(),(void*)G(0x29445b0),flags.size());
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;const auto expectedStack=stack;
        const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;if(expectedCalls>3)return 2;
        queries+=!expectedCalls;failed+=request&&!existing&&kind==3;aliases+=alias;
        for(unsigned i=0;i<expectedCalls;++i) {creates+=expectedEvents[i].target==create;inits+=expectedEvents[i].target==0x1dc1b70;responses+=expectedEvents[i].target==0x1dd2c10;}
        mutations+=expectedCalls&&entityLeafCount!=0;
        std::memcpy(expectedGlobals.data(),(void*)G(0x289c200),globals.size());std::memcpy(expectedFlags.data(),(void*)G(0x29445b0),flags.size());
        std::memcpy((void*)G(0x289c200),globals.data(),globals.size());std::memcpy((void*)G(0x29445b0),flags.data(),flags.size());
        heap=beforeHeap;stack=beforeStack;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldComponentResource(cpu);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        const bool globalsSame=!std::memcmp(expectedGlobals.data(),(void*)G(0x289c200),globals.size())&&!std::memcmp(expectedFlags.data(),(void*)G(0x29445b0),flags.size());
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        checks+=5;if((!cpuSame||!heapSame||!stackSame||!globalsSame||!eventsSame)&&bad++<8)
            std::printf("component creation%u kind%u CPU%d heap%d stack%d globals%d events%d\n",trial,kind,cpuSame,heapSame,stackSame,globalsSame,eventsSame);
    }
    entityLeafLink=entityLeafCount=0;
    if(std::memcmp(original.data(),(void*)G(0x975500),original.size())||!creates||!inits||!responses||!mutations||!aliases)return 2;
    std::printf("%scomponent creation100000 cases/%llu creation calls/%llu physics-init calls/%llu response calls/%llu failed creations/%llu existing-readonly queries/%llu aliases/%llu live scalar mutations/%llu wholeCPU+heap+stack+globals+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)creates,(unsigned long long)inits,(unsigned long long)responses,(unsigned long long)failed,(unsigned long long)queries,(unsigned long long)aliases,(unsigned long long)mutations,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}

// Installed entity vtables bind these existing model-info getters; compare every CPU lane and byte.
int worldEntityModelOracle() {
    constexpr uint32_t roots[]={0x4831d0,0xf33740,0x1b849c0};
    constexpr size_t lengths[]={17,8,8};
    std::array<std::vector<uint8_t>,3> original;
    for(unsigned i=0;i<3;++i) {original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    alignas(16) std::array<uint8_t,0x1460> entity{};
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    std::mt19937_64 random(0x4831d0f33740ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,nulls=0,upper=0,unaligned=0;
    for(unsigned root=0;root<3;++root)for(unsigned trial=0;trial<100000;++trial) {
        fill(entity);fill(stack);fill(entityInputCpu);
        const auto owner=reinterpret_cast<uint64_t>(entity.data())+trial%8;
        const uint64_t value=trial%7?random():0;
        const unsigned offset=root==0?0x30:root==1?0x9c0:0x1430;
        wr<uint64_t>(owner+offset,value);
        const uint8_t flag=uint8_t(random());wr<uint8_t>(owner+0xc0,trial&1?flag|0x40:flag&~0x40);
        entityInputCpu.g[1]=owner;entityInputCpu.g[4]=rsp;entityNativeTarget=G(roots[root]);
        const auto beforeEntity=entity;const auto beforeStack=stack;
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedEntity=entity;const auto expectedStack=stack;
        nulls+=expectedCpu.g[0]==0;upper+=uint32_t(expectedCpu.g[0]>>32)!=0;unaligned+=(owner&7)!=0;
        entity=beforeEntity;stack=beforeStack;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::EntityModelInfo(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),stateSame=entity==expectedEntity,stackSame=stack==expectedStack;
        checks+=3;if((!cpuSame||!stateSame||!stackSame)&&bad++<8)
            std::printf("entity model root%x trial%u CPU%d state%d stack%d\n",roots[root],trial,cpuSame,stateSame,stackSame);
    }
    for(unsigned i=0;i<3;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    std::printf("%sentity model300000 cases/%llu null/%llu upper results/%llu unaligned owners/%llu wholeCPU+state+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        (unsigned long long)nulls,(unsigned long long)upper,(unsigned long long)unaligned,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}

// Native1109390 reads the model twice and scans its authored flags; no component is allocated here.
int worldActiveComponentOracle(bool parent=false,bool actualModel=false) {
    constexpr uint32_t roots[]={0x1109390,0xc1ea30,0xc1ea70,0x53eef0,0x975500};
    constexpr size_t lengths[]={152,52,58,5,176};
    std::array<std::vector<uint8_t>,5> original;
    for(unsigned i=0;i<5;++i) {original[i].resize(lengths[i]);std::memcpy(original[i].data(),(void*)G(roots[i]),lengths[i]);}
    std::array<uint8_t,17> modelOriginal{};
    std::array<uint8_t,0xd0> tableOriginal{};
    if(actualModel) {
        if(rd<uint64_t>(G(0x26cf240+0x78))!=G(0x4831d0)||rd<uint64_t>(G(0x26cf240+0xc8))!=G(0xc1ea70))return 2;
        std::memcpy(modelOriginal.data(),(void*)G(0x4831d0),modelOriginal.size());
        std::memcpy(tableOriginal.data(),(void*)G(0x26cf240),tableOriginal.size());
    }
    struct alignas(16) Heap {
        std::array<uint8_t,0xc00> entity{};
        std::array<uint8_t,0xc0> fragment{};
        std::array<std::array<uint8_t,0x80>,2> models{};
        std::array<uint8_t,0x168> auxiliary{};
        std::array<uint8_t,16> header{},effect{};
        std::array<uint8_t,272> flags{};
        std::array<std::array<uint8_t,0xd0>,3> vtables{};
    } heap;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    constexpr uint32_t firstGetter=0x32012c0,secondGetter=0x3201300;
    entityLeafTagAddress=G(0x3200ff0);entityLeafZeroTag=0xffffffff;
    for(const auto tag:{firstGetter,secondGetter}) {
        const auto at=G(tag);
        for(unsigned i=0;i<24;++i)if(rd<uint8_t>(at+i))return 2;
        wr<uint16_t>(at,0x05c7);wr<int32_t>(at+2,int32_t(entityLeafTagAddress-(at+10)));
        wr<uint32_t>(at+6,tag);wr<uint16_t>(at+10,0x25ff);wr<uint32_t>(at+12,0);
        wr<uint64_t>(at+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    std::array<uint64_t,2> returns{};
    entityLeafReturns=reinterpret_cast<uint64_t>(returns.data());
    entityLeafTouch=reinterpret_cast<uint64_t>(heap.effect.data());
    entityLeafCountTag=firstGetter;entityLeafCountAt=entityLeafLinkAt=1;
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;uint64_t queries=0,models=0;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            const auto rva=liftCode(target);if(import)std::abort();
            if(rva==0x4831d0) {++models;tse::traffic::EntityModelInfo(cpu,target);return;}
            if(rva==0x1109390) {
                ++queries;
#ifdef TSE_BOOT_WORLD_FRAME
                tse::boot::CallbackRegisters r;
                std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],target,r);
                std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
                tse::traffic::WorldEntityHelper(cpu,target);
#endif
                return;
            }
            if(rva!=firstGetter&&rva!=secondGetter)std::abort();
            events.push_back({cpu,rva});wr<uint8_t>(entityLeafTouch,0x3e);
            if(entityLeafCount&&rva==entityLeafCountTag&&events.size()==entityLeafCountAt) {
                if(entityLeafCountWidth==2)wr<uint16_t>(entityLeafCount,uint16_t(entityLeafNewCount));
                else wr<uint32_t>(entityLeafCount,entityLeafNewCount);
            }
            if(entityLeafLink&&events.size()==entityLeafLinkAt)wr<uint64_t>(entityLeafLink,entityLeafNewLink);
            cpu.g[0]=rd<uint64_t>(entityLeafReturns+8*(events.size()-1));
            std::memcpy(cpu.x,entityLeafVector.data(),16);
        }
    } service;
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    tse::traffic::TrafficServiceScope services(service);
    for(const auto tag:{firstGetter,secondGetter}) {
        tse::boot::setExternalCallback(G(tag),[&service,tag](tse::boot::CallbackRegisters& r) {
            LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
            service.call(cpu,G(tag),false);
            std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0x1109390c1ea30ull);
    auto fill=[&](auto& a) {static_assert(sizeof(a)%8==0);for(size_t i=0;i<sizeof(a);i+=8)wr<uint64_t>((uint64_t)&a+i,random());};
    uint64_t checks=0,bad=0,calls=0,nulls=0,present=0,countWrites=0,flagWrites=0,tableWrites=0,getters=0,readOnly=0;
    entityNativeTarget=G(parent?0xc1ea30:0x1109390);
    for(unsigned trial=0;trial<100000;++trial) {
        fill(heap);fill(stack);fill(entityInputCpu);
        const unsigned kind=trial%16;
        const auto entity=reinterpret_cast<uint64_t>(heap.entity.data());
        const auto component=entity+0x450,fragment=reinterpret_cast<uint64_t>(heap.fragment.data());
        const auto firstModel=reinterpret_cast<uint64_t>(heap.models[0].data()),secondModel=reinterpret_cast<uint64_t>(heap.models[1].data());
        const auto auxiliary=reinterpret_cast<uint64_t>(heap.auxiliary.data()),header=reinterpret_cast<uint64_t>(heap.header.data());
        const auto flags=reinterpret_cast<uint64_t>(heap.flags.data())+trial%4;
        const auto table=reinterpret_cast<uint64_t>(heap.vtables[0].data()),changedTable=reinterpret_cast<uint64_t>(heap.vtables[1].data());
        const auto componentTable=reinterpret_cast<uint64_t>(heap.vtables[2].data());
        wr<uint64_t>(entity,table);wr<uint8_t>(entity+0x574,kind==0?0:uint8_t(random()|1));
        wr<uint64_t>(entity+0x560,kind==1?0:fragment);wr<uint64_t>(fragment+0xb0,kind==2?random()|1:0);
        wr<uint64_t>(table+0x78,G(firstGetter));wr<uint64_t>(changedTable+0x78,G(secondGetter));
        if(actualModel) {
            wr<uint64_t>(entity,G(0x26cf240));
            wr<uint64_t>(table+0x78,G(0x4831d0));wr<uint64_t>(changedTable+0x78,G(0x4831d0));
            wr<uint64_t>(entity+0x30,kind==3?0:secondModel);
            wr<uint8_t>(entity+0xc0,trial%9?rd<uint8_t>(entity+0xc0)|0x40:rd<uint8_t>(entity+0xc0)&~0x40);
        }
        wr<uint64_t>(table+0xc8,G(0xc1ea70));wr<uint64_t>(changedTable+0xc8,G(0xc1ea70));
        wr<uint8_t>(entity+0x28,5);wr<uint8_t>(entity+0x2f8,rd<uint8_t>(entity+0x2f8)|2);
        wr<uint64_t>(component,componentTable);wr<uint64_t>(componentTable+0xc8,G(trial&1?0x975500:0x53eef0));
        const uint64_t value=trial%17?random():0;wr<uint64_t>(component+0x38,value);
        returns={kind==3?0:firstModel,secondModel};
        // Only the SECOND model's chain is valid: caching the first getter result changes the answer.
        wr<uint64_t>(firstModel+0x68,0);wr<uint64_t>(secondModel+0x68,kind==4?0:auxiliary);
        wr<uint64_t>(auxiliary+0x160,kind==5?0:header);
        uint16_t count=kind==6?0:kind==7||kind==8?1:uint16_t(2+(trial/16)%64);
        wr<uint64_t>(header,flags);wr<uint16_t>(header+8,count);
        for(unsigned i=0;i<66;++i)wr<uint32_t>(flags+4*i,0);
        if(kind==8||kind==9)wr<uint32_t>(flags,uint32_t(random())|1);
        if(kind==10)wr<uint32_t>(flags+4*(count-1),uint32_t(random())|1);
        if(kind==11)wr<uint32_t>(flags+4*(count/2),uint32_t(random())|1);
        entityLeafCount=kind==13?flags+4*(count/2):kind==14?header+8:0;
        entityLeafCountWidth=kind==14?2:4;entityLeafNewCount=kind==14?uint16_t(trial%66):uint32_t(random())|1;
        entityLeafLink=kind==15?entity:0;entityLeafNewLink=changedTable;
        if(actualModel)entityLeafCount=entityLeafLink=0;
        for(auto& lane:entityLeafVector)lane=uint32_t(random());
        entityInputCpu.g[1]=entity;entityInputCpu.g[2]=random()&0xffffffffffffff00ull;entityInputCpu.g[4]=rsp;
        entityLeafCalls=0;entityLeafEvents={};entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());
        const auto beforeHeap=heap;const auto beforeStack=stack;
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedHeap=heap;
        const auto expectedStack=stack;const auto expectedEvents=entityLeafEvents;const auto expectedCalls=entityLeafCalls;
        if(expectedCalls>2)return 2;
        nulls+=expectedCpu.g[0]==0;present+=expectedCpu.g[0]!=0;calls+=expectedCalls;
        countWrites+=expectedCalls&&kind==14;flagWrites+=expectedCalls&&kind==13;tableWrites+=expectedCalls&&kind==15;
        if(parent&&(expectedCalls||actualModel)) {getters+=!(trial&1)&&expectedCpu.g[0]!=0;readOnly+=(trial&1)&&expectedCpu.g[0]!=0;}
        heap=beforeHeap;stack=beforeStack;
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;service.events.clear();
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters r;
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,r);
        std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
#else
        if(parent)tse::traffic::WorldComponentQuery(cpu);
        else tse::traffic::WorldEntityHelper(cpu,entityNativeTarget);
#endif
        const bool cpuSame=!std::memcmp(&cpu,&expectedCpu,sizeof cpu),heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        bool eventsSame=service.events.size()==expectedCalls;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            eventsSame&=service.events[i].target==expectedEvents[i].target&&!std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        checks+=4;if((!cpuSame||!heapSame||!stackSame||!eventsSame)&&bad++<8)
            std::printf("active component%u parent%d kind%u CPU%d heap%d stack%d events%d\n",trial,parent,kind,cpuSame,heapSame,stackSame,eventsSame);
    }
    entityLeafCount=entityLeafLink=entityLeafReturns=0;
    for(unsigned i=0;i<5;++i)if(std::memcmp(original[i].data(),(void*)G(roots[i]),lengths[i]))return 2;
    if(actualModel&&(std::memcmp(modelOriginal.data(),(void*)G(0x4831d0),modelOriginal.size())||
        std::memcmp(tableOriginal.data(),(void*)G(0x26cf240),tableOriginal.size())))return 2;
    if(actualModel) {
        if(!service.models||calls||!nulls||!present||(parent&&(!getters||!readOnly||service.queries!=100000)))return 2;
        std::printf("actual model getter%llu calls;zero controlled model answers,original17B unchanged\n",(unsigned long long)service.models);
    } else if(!calls||!nulls||!present||!countWrites||!flagWrites||!tableWrites||(parent&&(!getters||!readOnly||service.queries!=100000)))return 2;
    std::printf("%sactive component parent%d100000 cases/%llu getter calls/%llu null/%llu present/%llu count writes/%llu flag writes/%llu table writes/%llu positive value tails/%llu positive readonly tails/%llu wholeCPU+heap+stack+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct export: ",
#endif
        parent,(unsigned long long)calls,(unsigned long long)nulls,(unsigned long long)present,(unsigned long long)countWrites,(unsigned long long)flagWrites,(unsigned long long)tableWrites,(unsigned long long)getters,(unsigned long long)readOnly,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}

int worldCallbacksOracle() {
    constexpr uint32_t roots[]={0xc7f560,0xc7f580,0xc7f5a0,0xc7f780,0xc7f7a0,0xc7f940,0xc7f950,0xc7f6b0,0xc7f350,0xc7f5d0,0xc7f7e0,0xc7f370};
    constexpr unsigned sizes[]={0x20,0x20,0x30,0x20,0x40,0x10,0x10,0xd0,0x20,0xe0,0x160,0x1f0};
    std::array<std::array<uint8_t,0x1f0>,std::size(roots)> original{};
    for(unsigned i=0;i<std::size(roots);++i)std::memcpy(original[i].data(),(void*)G(roots[i]),sizes[i]);
    const auto leaf=G(0x3200000),helper=G(0x15dd0f0),managerTail=G(0x1afe150),query=G(0x787030);
    entityLeafTagAddress=G(0x3200ff0);
    const auto indexLeaf=G(0x3200200);
    const std::array<uint64_t,5> reactions{indexLeaf,G(0x15c6d30),G(0xc802d0),G(0x1b65120),G(0xe153e0)};
    entityLeafZeroTag=uint32_t(liftCode(indexLeaf));
    for(unsigned i=0;i<32;++i)if(rd<uint8_t>(leaf+i)) {std::fprintf(stderr,"world callback controlled code span is not zero\n");return 2;}
    for(unsigned i=0;i<4;++i)if(rd<uint8_t>(entityLeafTagAddress+i))return 2;
    for(unsigned i=0;i<24;++i)if(rd<uint8_t>(indexLeaf+i))return 2;
    // Each controlled callee writes its RVA to a private fixture marker without changing CPU inputs.
    // RIP-indirect jump then preserves all registers for the ordered fullCPU event recorder.
    std::vector<uint64_t> controlledTargets{leaf,helper,managerTail,query};
    controlledTargets.insert(controlledTargets.end(),reactions.begin(),reactions.end());
    for(const auto target:controlledTargets) {
        wr<uint16_t>(target,0x05c7);
        wr<int32_t>(target+2,int32_t(entityLeafTagAddress-(target+10)));
        wr<uint32_t>(target+6,uint32_t(liftCode(target)));
        wr<uint16_t>(target+10,0x25ff);wr<uint32_t>(target+12,0);
        wr<uint64_t>(target+16,reinterpret_cast<uint64_t>(&entityNativeLeaf));
    }
    struct alignas(16) Heap {
        std::array<uint8_t,0x120> manager{};
        std::array<uint8_t,0x70> componentLink{};std::array<uint8_t,0x380> component{};
        std::array<uint8_t,0x1800> entity{};std::array<uint8_t,0xd20> intelligence{};
        std::array<uint64_t,0x3c0/8> vtable{};std::array<uint64_t,2> contextGuard{};
        std::array<uint32_t,0x380/4> context{};std::array<uint64_t,16> componentObject{};
        std::array<uint8_t,0xa00> mount{};
        std::array<uint64_t,2> registryLink{},deferredDescriptor{};
        std::array<uint64_t,3> registryRecord{};std::array<uint64_t,4> registryVtable{};
        std::array<uint64_t,16> deferredActors{};
        std::array<uint64_t,514> firstReferences{};std::array<uint64_t,18> secondReferences{};
    } heap;
    std::memset(&heap,0xa5,sizeof heap);
    const auto entity=reinterpret_cast<uint64_t>(heap.entity.data());
    wr<uint64_t>(entity,reinterpret_cast<uint64_t>(heap.vtable.data()));
    wr<uint64_t>(entity+0x10a0,reinterpret_cast<uint64_t>(heap.intelligence.data()));
    heap.vtable.fill(leaf);
    entityLeafTouch=entity+0xf0;
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Service final:tse::traffic::TrafficServices {
        std::vector<EntityLeafEvent> events;
        void call(LiftCpu& cpu,uint64_t at,bool import) final {
            if(import)std::abort();
            if(at==G(0x1afe900)||at==G(0x33e90)||at==G(0x7142e0)||at==G(0xfed330)||at==G(0xfed410)) {
                // Reuse original getters and reference body, including guest stack writes. Fixtures select
                // held references or sentinel owner removal; no replacement reference/locking helper.
                tse::boot::CallbackRegisters r;
                std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(cpu.g[4],at,r);
                std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);return;
            }
            const auto rva=liftCode(at);
            if(rva!=0x3200000&&rva!=0x15dd0f0&&rva!=0x1afe150&&rva!=0x787030&&rva!=0x3200200&&rva!=0x15c6d30&&rva!=0xc802d0&&rva!=0x1b65120&&rva!=0xe153e0)std::abort();
            events.push_back({cpu,liftCode(at)});wr<uint8_t>(entityLeafTouch,0x3e);
            cpu.g[0]=rva==entityLeafZeroTag?0:entityLeafReturn;std::memcpy(&cpu.x[0],entityLeafVector.data(),16);
        }
    } service;
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#else
    tse::traffic::TrafficServiceScope services(service);
#endif
    // Direct wrapper reuses canonical boot helpers too; their virtual query leaves need this same binding.
    for(const auto target:controlledTargets) {
        // New production helper bindings belong to this fixture's frame; retain controlled-child coverage here.
        tse::boot::setExternalCallback(target,{});
        tse::boot::setExternalCallback(target,[&service,target](tse::boot::CallbackRegisters& r) {
        LiftCpu cpu;std::memcpy(cpu.x,r.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,r.gpr.data(),sizeof cpu.g);
        service.call(cpu,target,false);
        std::memcpy(r.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(r.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
    std::mt19937_64 random(0xc7f560c7f950ull);
    uint64_t checks=0,bad=0,calls=0,references=0,classifications=0,clears=0,registryUpdates=0,deferred=0;std::array<uint64_t,std::size(roots)> coverage{};
    for(unsigned routine=0;routine<std::size(roots);++routine)for(unsigned trial=0;trial<20000;++trial) {
        heap.entity[0x2f]=uint8_t(random());heap.entity[0xd8]=uint8_t(random());heap.entity[0xde]=uint8_t(random());
        wr<uint16_t>(entity+0xda,trial%4?uint16_t(random()):6);
        for(auto& b:heap.context)b=uint32_t(random());
        for(auto& b:entityLeafVector)b=uint32_t(random());
        const uint32_t steps[]={0,0x80000000,1,0x3d088889,0xbf800000,0x7f800000,0x7fc12345};
        wr<uint32_t>(G(0x2e97274),steps[trial%std::size(steps)]);
        wr<uint8_t>(G(0x42e40a0),uint8_t(random()));
        const auto stepBefore=rd<std::array<uint8_t,16>>(G(0x2e97270));
        const auto phaseBefore=rd<std::array<uint8_t,16>>(G(0x42e4098));
        const auto link=reinterpret_cast<uint64_t>(heap.componentLink.data()),component=reinterpret_cast<uint64_t>(heap.component.data());
        wr<uint64_t>(entity+0x50,trial%5?link:0);wr<uint64_t>(link+0x40,trial%7?component:0);
        for(unsigned i=0;i<12;++i)wr<uint64_t>(component+0x48+8*i,trial%(i+2)?entity+16*i:0);
        for(unsigned i=0;i<32;++i)heap.component[0xe4+i]=trial%11?uint8_t(random()%13):12;
        wr<uint32_t>(G(0x47a2fb0),1+trial%8);
        const auto historyBefore=rd<std::array<uint8_t,16>>(G(0x47a2fa8));
        wr<uint64_t>(G(0x4811c58),reinterpret_cast<uint64_t>(heap.manager.data()));
        const auto managerBefore=rd<std::array<uint8_t,16>>(G(0x4811c50));
        heap.entity[0x28]=uint8_t(random()%9);
        wr<uint64_t>(entity+0xd0,trial%5?component:0);wr<uint64_t>(component,reinterpret_cast<uint64_t>(heap.vtable.data()));
        heap.component[0x4b]=uint8_t(trial%3);
        const int32_t firstCounts[]={-1,0,1,510,511,512,0x7fffffff};
        const int32_t secondCounts[]={-1,0,1,14,15,16,0x7fffffff};
        // Guard slots permit the native signed -1 index; every selected reference already owns this actor.
        heap.firstReferences.fill(entity);heap.secondReferences.fill(entity);
        wr<uint64_t>(reinterpret_cast<uint64_t>(heap.context.data()),reinterpret_cast<uint64_t>(heap.firstReferences.data()+1));
        wr<uint64_t>(reinterpret_cast<uint64_t>(heap.context.data())+0x10,reinterpret_cast<uint64_t>(heap.secondReferences.data()+1));
        heap.context[2]=uint32_t(firstCounts[trial%std::size(firstCounts)]);
        heap.context[6]=uint32_t(secondCounts[(trial/7)%std::size(secondCounts)]);
        // c7f7e0 classification arrays occupy the actual context offsets, with a guard for signed -1.
        if(routine==10) {
            const int32_t counts[]={-1,0,1,48,49,50,51,0x7fffffff};
            heap.context[0x190/4]=uint32_t(counts[trial%std::size(counts)]);
            heap.context[0x328/4]=uint32_t(counts[(trial/8)%std::size(counts)]);
            heap.context[0x350/4]=trial%3?0:uint32_t(random());
            heap.context[0x34c/4]=steps[trial%std::size(steps)];
            wr<uint64_t>(reinterpret_cast<uint64_t>(heap.context.data())+0x330,reinterpret_cast<uint64_t>(heap.secondReferences.data()+1));
            heap.context[0x338/4]=uint32_t(int32_t(trial%17)-1);
            heap.componentObject[0]=reinterpret_cast<uint64_t>(heap.vtable.data());
            wr<uint64_t>(component+0x58,trial%5?reinterpret_cast<uint64_t>(heap.componentObject.data()):0);
            wr<uint64_t>(link+0x58,trial%7?entity:0);heap.componentLink[0x68]=uint8_t(random());
            wr<uint16_t>(entity+8,0xffff); // native untracked owner skips the encoded reference pool lookup.
            wr<uint64_t>(G(0x2e97430),0); // actual native lock wrappers' nullable-handle branch.
        }
        if(routine==11) {
            heap.entity[0x29]=uint8_t(random());heap.entity[0x144b]=uint8_t(random());
            const auto mount=reinterpret_cast<uint64_t>(heap.mount.data());
            wr<uint64_t>(entity+0x1530,trial%5?mount:0);
            heap.mount[0x29]=uint8_t(random());heap.mount[0x978]=uint8_t(random());
            wr<uint32_t>(entity+0xc0,uint32_t(random()));heap.entity[0xc18]=uint8_t(random());heap.entity[0x984]=uint8_t(random());
            heap.registryVtable.fill(indexLeaf);
            heap.registryRecord={reinterpret_cast<uint64_t>(heap.registryVtable.data()),entity,0x40000000ull|uint8_t(random())};
            heap.registryLink={reinterpret_cast<uint64_t>(heap.registryRecord.data()),0};
            wr<uint64_t>(entity+0x10,reinterpret_cast<uint64_t>(heap.registryLink.data()));wr<uint32_t>(entity+0x18,1);
            wr<uint32_t>(G(0x444b1fc),0);
            heap.deferredDescriptor={reinterpret_cast<uint64_t>(heap.deferredActors.data()),0};
            wr<uint64_t>(G(0x4454570),reinterpret_cast<uint64_t>(heap.deferredDescriptor.data()));
        }
        const auto registryBefore=rd<std::array<uint8_t,16>>(G(0x444b1f0));
        const auto deferredBefore=rd<std::array<uint8_t,16>>(G(0x4454568));
        const auto referenceBefore=rd<std::array<uint8_t,16>>(G(0x2e97430));
        const auto beforeHeap=heap;
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[4]=rsp;entityInputCpu.g[1]=entity;entityInputCpu.g[2]=reinterpret_cast<uint64_t>(heap.context.data());
        entityLeafReturn=routine==10?(random()&0xffffffff00000000ull)|(trial%6):random();
        entityLeafCalls=0;entityLeafEvents={};
        entityLeafCursor=reinterpret_cast<uint64_t>(entityLeafEvents.data());entityNativeTarget=G(roots[routine]);
        stack.fill(0xa5);entityCpuInvoke();entityOutputCpu.g[4]-=8;
        const auto expectedCpu=entityOutputCpu;const auto expectedEvents=entityLeafEvents;
        const auto expectedCalls=entityLeafCalls;const auto expectedHeap=heap;const auto expectedStack=stack;
        heap=beforeHeap;service.events.clear();stack.fill(0xa5);
        std::memcpy(reinterpret_cast<void*>(rsp),expectedStack.data()+stack.size()-0x108,8);
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);
        std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::WorldEntityCallback(cpu,entityNativeTarget);
#endif
        const bool registersSame=!std::memcmp(&expectedCpu,&cpu,sizeof cpu);
        const bool heapSame=!std::memcmp(&heap,&expectedHeap,sizeof heap),stackSame=stack==expectedStack;
        bool serviceSame=service.events.size()==expectedCalls;
        if(expectedCalls>expectedEvents.size())return 2;
        for(unsigned i=0;i<service.events.size()&&i<expectedCalls;++i)
            serviceSame&=service.events[i].target==expectedEvents[i].target && !std::memcmp(&service.events[i].cpu,&expectedEvents[i].cpu,sizeof cpu);
        if(routine==9)references+=expectedHeap.context[2]!=beforeHeap.context[2] || expectedHeap.context[6]!=beforeHeap.context[6];
        if(routine==10) {
            classifications+=expectedHeap.context[0x190/4]!=beforeHeap.context[0x190/4] || expectedHeap.context[0x328/4]!=beforeHeap.context[0x328/4] || expectedHeap.context[0x338/4]!=beforeHeap.context[0x338/4];
            clears+=rd<uint64_t>(reinterpret_cast<uint64_t>(expectedHeap.componentLink.data())+0x58)!=rd<uint64_t>(reinterpret_cast<uint64_t>(beforeHeap.componentLink.data())+0x58);
        }
        if(routine==11) {
            registryUpdates+=expectedHeap.registryRecord[2]!=beforeHeap.registryRecord[2];
            deferred+=uint16_t(expectedHeap.deferredDescriptor[1]);
        }
        const bool globalsSame=registryBefore==rd<std::array<uint8_t,16>>(G(0x444b1f0)) && deferredBefore==rd<std::array<uint8_t,16>>(G(0x4454568)) && referenceBefore==rd<std::array<uint8_t,16>>(G(0x2e97430)) && stepBefore==rd<std::array<uint8_t,16>>(G(0x2e97270)) && phaseBefore==rd<std::array<uint8_t,16>>(G(0x42e4098)) && historyBefore==rd<std::array<uint8_t,16>>(G(0x47a2fa8)) && managerBefore==rd<std::array<uint8_t,16>>(G(0x4811c50));
        checks+=5;calls+=expectedCalls;coverage[routine]+=expectedCalls;
        if((!registersSame||!heapSame||!stackSame||!serviceSame||!globalsSame)&&bad++<8)
            std::printf("world callback%x case%u CPU%d heap%d stack%d service%d globals%d\n",roots[routine],trial,registersSame,heapSame,stackSame,serviceSame,globalsSame);
    }
    for(const auto target:controlledTargets)tse::boot::setExternalCallback(target,{});
    for(unsigned i=0;i<std::size(roots);++i) {
        if(std::memcmp(original[i].data(),(void*)G(roots[i]),sizes[i]))return 2;
        if(i!=3&&i!=4&&!coverage[i])return 2;
    }
    std::printf("%sworld-entity twelve roots/240000 cases/%llu controlled calls/%llu held-reference appends/%llu classifications/%llu sentinel-owner clears/%llu registration flag updates/%llu deferred removals/%llu fullCPU+heap+stack+callee+global checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct required services: ",
#endif
        (unsigned long long)calls,(unsigned long long)references,(unsigned long long)classifications,(unsigned long long)clears,(unsigned long long)registryUpdates,(unsigned long long)deferred,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

}
int main(int argc,char** argv) {
    const bool borrowed=argc==3&&!std::strcmp(argv[2],"borrowed");
    const bool registration=argc==3&&!std::strcmp(argv[2],"register");
    const bool count=argc==3&&!std::strcmp(argv[2],"count");
    const bool tuning=argc==3&&!std::strcmp(argv[2],"tuning");
    const bool populationResource=argc==3&&!std::strcmp(argv[2],"population-resource");
    const bool populationState=argc==3&&!std::strcmp(argv[2],"population-state");
    const bool populationResourceState=argc==3&&!std::strcmp(argv[2],"population-resource-state");
    const bool populationParser=argc==3&&!std::strcmp(argv[2],"population-parser");
    const bool populationContext=argc==3&&!std::strcmp(argv[2],"population-context");
    const bool populationResourceCache=argc==3&&!std::strcmp(argv[2],"population-resource-cache");
    const bool populationCache=argc==3&&!std::strcmp(argv[2],"population-cache");
    const bool populationResourceHash=argc==3&&!std::strcmp(argv[2],"population-resource-hash");
    const bool populationCacheHash=argc==3&&!std::strcmp(argv[2],"population-cache-hash");
    const bool populationResourceApplication=argc==3&&!std::strcmp(argv[2],"population-resource-application");
    const bool populationLifetime=argc==3&&!std::strcmp(argv[2],"population-lifetime");
    const bool populationReset=argc==3&&!std::strcmp(argv[2],"population-reset");
    const bool populationApplication=argc==3&&!std::strcmp(argv[2],"population-application");
    const bool populationResourceContext=argc==3&&!std::strcmp(argv[2],"population-resource-context");
    const bool populationResourceParser=argc==3&&!std::strcmp(argv[2],"population-resource-parser");
    const bool populationModel=argc==3&&!std::strcmp(argv[2],"population-model");
    const bool populationModels=argc==3&&!std::strcmp(argv[2],"population-resource-models");
    const bool initialize=argc==3&&!std::strcmp(argv[2],"initialize");
    const bool helpers=argc==3&&!std::strcmp(argv[2],"helpers");
    const bool lists=argc==3&&!std::strcmp(argv[2],"lists");
    const bool flags=argc==3&&!std::strcmp(argv[2],"entry-flags");
    const bool manager=argc==3&&!std::strcmp(argv[2],"manager");
    const bool linked=argc==3&&!std::strcmp(argv[2],"linked");
    const bool reference=argc==3&&!std::strcmp(argv[2],"reference");
    const bool referenceStorage=argc==3&&!std::strcmp(argv[2],"reference-storage");
    const bool construction=argc==3&&!std::strcmp(argv[2],"construction");
    const bool initialized=argc==3&&!std::strcmp(argv[2],"initialized");
    const bool storage=argc==3&&!std::strcmp(argv[2],"storage");
    const bool storageHelpers=argc==3&&!std::strcmp(argv[2],"storage-helpers");
    const bool zoneArrays=argc==3&&!std::strcmp(argv[2],"zone-arrays");
    const bool enabled=argc==3&&!std::strcmp(argv[2],"entry-enabled");
    const bool resourceParent=argc==3&&!std::strcmp(argv[2],"resource-parent");
    const bool nativeWriters=argc==3&&!std::strcmp(argv[2],"handle-writers");
    const bool resourceLookup=argc==3&&!std::strcmp(argv[2],"resource-lookup");
    const bool handles=argc==3&&!std::strcmp(argv[2],"handles");
    const bool component=argc==3&&!std::strcmp(argv[2],"component");
    const bool activeComponent=argc==3&&!std::strcmp(argv[2],"component-active");
    const bool activeComponentParent=argc==3&&!std::strcmp(argv[2],"component-active-parent");
    const bool entityModel=argc==3&&!std::strcmp(argv[2],"entity-model");
    const bool componentCreation=argc==3&&!std::strcmp(argv[2],"component-create");
    const bool scheduleFile=argc==3&&!std::strcmp(argv[2],"cycle-file");
    const bool cyclePhase=argc==3&&!std::strcmp(argv[2],"cycle-phase");
    const bool cycleGuard=argc==3&&!std::strcmp(argv[2],"cycle-guard");
    const bool zoneBounds=argc==3&&!std::strcmp(argv[2],"zone-bounds");
    const bool zonePhase=argc==3&&!std::strcmp(argv[2],"zone-phase");
    const bool zonePhaseBounds=argc==3&&!std::strcmp(argv[2],"zone-phase-bounds");
    const bool zonePhaseArrays=argc==3&&!std::strcmp(argv[2],"zone-phase-arrays");
    const bool zonePhaseHash=argc==3&&!std::strcmp(argv[2],"zone-phase-hash");
    const bool zoneGuard=argc==3&&!std::strcmp(argv[2],"zone-guard");
    const bool zoneRegistration=argc==3&&!std::strcmp(argv[2],"zone-registration");
    const bool zoneMetadata=argc==3&&!std::strcmp(argv[2],"zone-metadata");
    const bool zoneMetadataGlobal=argc==3&&!std::strcmp(argv[2],"zone-metadata-global");
    const bool zoneSchedule=argc==3&&!std::strcmp(argv[2],"cycle-zone");
    const bool zoneResource=argc==3&&!std::strcmp(argv[2],"cycle-zone-resource");
    const bool scheduleZoneBounds=argc==3&&!std::strcmp(argv[2],"cycle-zone-bounds");
    const bool scheduleZoneResourceBounds=argc==3&&!std::strcmp(argv[2],"cycle-zone-resource-bounds");
    const bool cycleSchedule=argc==3&&!std::strcmp(argv[2],"cycle-schedule");
    const bool cycleReset=argc==3&&!std::strcmp(argv[2],"cycle-reset");
    const bool componentModel=argc==3&&!std::strcmp(argv[2],"component-model");
    const bool componentModelParent=argc==3&&!std::strcmp(argv[2],"component-model-parent");
    const bool vehicleAi=argc==3&&!std::strcmp(argv[2],"vehicle-ai");
    const bool proxies=argc==3&&!std::strcmp(argv[2],"proxies");
    if(argc!=2&&!borrowed&&!registration&&!count&&!proxies&&!vehicleAi&&!tuning&&!initialize&&!helpers&&!lists&&!flags&&!manager&&!linked&&!reference&&!referenceStorage&&!construction&&!initialized&&!storage&&!storageHelpers&&!zoneArrays&&!enabled&&!component&&!handles&&!resourceLookup&&!nativeWriters&&!resourceParent&&!populationResource&&!populationModel&&!populationModels&&!populationState&&!populationResourceState&&!populationParser&&!populationResourceParser&&!populationContext&&!populationResourceContext&&!populationApplication&&!populationCache&&!populationResourceCache&&!populationReset&&!populationLifetime&&!populationResourceApplication&&!populationCacheHash&&!populationResourceHash&&!activeComponent&&!activeComponentParent&&!entityModel&&!componentModel&&!componentModelParent&&!componentCreation&&!cycleReset&&!cycleSchedule&&!zoneSchedule&&!zoneResource&&!scheduleFile&&!cyclePhase&&!cycleGuard&&!zoneBounds&&!zonePhase&&!zonePhaseBounds&&!zonePhaseArrays&&!zonePhaseHash&&!zoneGuard&&!zoneRegistration&&!zoneMetadata&&!zoneMetadataGlobal&&!scheduleZoneBounds&&!scheduleZoneResourceBounds)return 2;
    const auto image=[&] {if(scheduleFile||scheduleZoneBounds||scheduleZoneResourceBounds) {gd::load_images(argv[1]);return gd::g_exe;}return pe::map(argv[1]);}();base=image.base;
    if(zoneMetadata||zoneMetadataGlobal) {
        // Same installed original CRT export as startup_registration.cpp; no host shim/import defaults.
        const auto crt=pe::map(std::string(std::getenv("HOME"))+"/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll",0x5e0000000000);
        wr<uint64_t>(G(0x51223cc),crt.export_va("memset"));
    }
    if(registration)return registrationOracle();
    if(count)return populationCountOracle();
    if(proxies)return worldCallbacksOracle();
    if(vehicleAi)return vehicleAiRegistersOracle();
    if(tuning)return populationTuningOracle();
    if(populationResourceHash)return populationResourceOracle(true,true,true,true,true,true,true);
    if(populationResourceApplication)return populationResourceOracle(true,true,true,true,true,true);
    if(populationResourceCache)return populationResourceOracle(true,true,true,true,true);
    if(populationCache||populationCacheHash)return populationModelCacheOracle(populationCacheHash);
    if(populationApplication||populationReset||populationLifetime)return populationApplicationOracle(populationReset,populationLifetime);
    if(populationResource||populationModels||populationResourceState||populationResourceParser||populationResourceContext)return populationResourceOracle(populationModels||populationResourceState||populationResourceParser||populationResourceContext,populationResourceState||populationResourceParser||populationResourceContext,populationResourceParser||populationResourceContext,populationResourceContext);
    if(populationModel)return worldModelQueryOracle();
    if(populationState)return populationModelStateOracle();
    if(populationParser)return populationParserOracle();
    if(populationContext)return populationParserContextOracle();
    if(initialize)return worldInitializeOracle();
    if(helpers)return worldHelpersOracle();
    if(lists)return worldListOracle();
    if(flags)return populationFlagsOracle();
    if(manager||linked)return worldManagerOracle(linked);
    if(reference||referenceStorage||construction||initialized)return worldReferenceConstructorOracle(referenceStorage||construction||initialized,construction||initialized,initialized);
    if(storage)return worldStorageOracle();
    if(storageHelpers||zoneArrays)return worldStorageHelpersOracle(zoneArrays);
    if(enabled)return worldPopulationEntryOracle();
    if(component)return worldComponentOracle();
    if(activeComponent||activeComponentParent)return worldActiveComponentOracle(activeComponentParent);
    if(entityModel)return worldEntityModelOracle();
    if(componentCreation)return worldComponentCreationOracle();
    if(cycleReset)return populationCycleResetOracle();
    if(cyclePhase||cycleGuard)return populationCyclePhaseOracle(cycleGuard,image.size);
    if(zoneBounds)return populationZoneBoundsOracle();
    if(zoneRegistration)return populationZonePhaseOracle(true,true,true,true,image.size,true);
    if(zoneMetadata||zoneMetadataGlobal)return populationZonePhaseOracle(true,true,true,true,image.size,true,true,!zoneMetadataGlobal);
    if(zoneGuard)return populationZonePhaseOracle(true,true,true,true,image.size);
    if(zonePhase||zonePhaseBounds||zonePhaseArrays||zonePhaseHash)return populationZonePhaseOracle(zonePhaseBounds||zonePhaseArrays||zonePhaseHash,zonePhaseArrays||zonePhaseHash,zonePhaseHash);
    if(cycleSchedule)return populationScheduleOracle();
    if(scheduleFile)return populationScheduleOracle(false,false,true);
    if(zoneSchedule||zoneResource)return populationScheduleOracle(true,zoneResource);
    if(scheduleZoneBounds||scheduleZoneResourceBounds)return populationScheduleOracle(true,scheduleZoneResourceBounds,true,true);
    if(componentModel||componentModelParent)return worldActiveComponentOracle(componentModelParent,true);
    if(handles||nativeWriters)return worldHandlesOracle(nativeWriters);
    if(resourceLookup||resourceParent)return worldResourceLookupOracle(resourceParent);
    entityNativeTarget=G(0xfed690);
    patch(G(0x241a7bc),(uint64_t)&entityNativeCall);patch(G(0xfed410),(uint64_t)&entityNativeCall);
    // Every table index has a distinct tagged target, so an incorrect popcount index cannot alias a match.
#ifdef TSE_BOOT_WORLD_FRAME
    // Boot external targets require image VAs. Use a checked zero page untouched by these private-image roots.
    auto* callbacks=(uint8_t*)G(0x3200000);
    for(unsigned i=0;i<4096;++i)if(callbacks[i]) {
        std::fprintf(stderr,"controlled guest callback page is not empty at RVA%x\n",0x3200000+i);return 2;
    }
#else
    auto* callbacks=(uint8_t*)mmap(nullptr,4096,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(callbacks==MAP_FAILED)return 2;
#endif
    for(unsigned i=0;i<33;++i)patch((uint64_t)callbacks+32*i,(uint64_t)&entityNativeCall,true);
    wr<uint8_t>(G(0x241aa30),0xc3); // pure stack probe, reservation supplied by native sub rsp,rax
    alignas(16) static std::array<uint8_t,1<<20> stack{};
    entityStackRsp=(uint64_t)stack.data()+stack.size()-0x108;
    useTls((uint64_t)gTlsBlock);wr<uint32_t>(G(0x2e97518),7);
    alignas(16) static std::array<uint8_t,0x16000> actualTls{};
    alignas(16) static std::array<uint8_t,0x60> actualTeb{};
    std::array<uint64_t,1024> actualSlots{};
    uint8_t* oracleTeb=gTeb;
    if(borrowed) {
        oracleTls=actualTls.data();oracleTeb=actualTeb.data();actualSlots.fill((uint64_t)oracleTls);
        wr<uint64_t>((uint64_t)oracleTeb+0x58,(uint64_t)actualSlots.data());
        // An ignored borrowed TEB must disagree with the original's TLS-init/deferred behavior.
        gTlsBlock[0x638]=0;gTlsBlock[0x590]=0xff;
    }
#ifdef TSE_BOOT_WORLD_FRAME
    struct Timer final:tse::timer::TimerHost {uint64_t counter() final {return 1000000;}} timer;
    tse::traffic::BootWorldFrame bootWorld(timer,(uint64_t)oracleTeb);
    for(unsigned i=0;i<33;++i) {
        const auto target=(uint64_t)callbacks+32*i;
        tse::boot::setExternalCallback(target,[target](tse::boot::CallbackRegisters& r) {
            r.gpr[0]=bootActive->call(r.gpr[4],target,r.gpr[1],r.gpr[2],r.gpr[8]);
        });
    }
#endif
    unsigned long oldGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,oracleTeb))return 2;
    std::array<uint8_t,24*32> beforeRegistry{},nativeRegistry{};
    std::array<uint8_t,0x640> beforeTls{},nativeTls{};
    std::array<uint8_t,12> nativeDescriptor{};
    std::array<uint8_t,32> nativeDeferred{};
    std::mt19937_64 rng(0xfed690fed6e0ull);
    uint64_t checks=0,bad=0,updates=0,inits=0,removals=0,empty=0,zeroMask=0;
    for(unsigned trial=0;trial<100000;++trial) {
        uint32_t mask=trial%5?uint32_t(1u<<(trial%32)):uint32_t(rng());
        if(trial%31==0)mask=0;
        zeroMask+=mask==0;
        for(unsigned i=0;i<33;++i)wr<uint64_t>(G(0x4454470)+8*i,(uint64_t)callbacks+32*i);
        for(unsigned i=0;i<32;++i) {
            wr<uint64_t>(G(0x444b230)+24*i,0x10000+16*i);
            wr<uint32_t>(G(0x444b238)+24*i,uint32_t(rng()));
        }
        const int32_t count=int32_t(trial%34)-1;empty+=count<=0;
        wr<int32_t>(G(0x4454468),count);wr<uint64_t>(G(0x4454570),0);
        std::memcpy(beforeRegistry.data(),(void*)G(0x444b230),beforeRegistry.size());
        for(auto& b:beforeTls)b=uint8_t(rng());beforeTls[0x590]=uint8_t(trial&1);beforeTls[0x638]=uint8_t((trial>>1)&1);
#ifdef TSE_BOOT_WORLD_FRAME
        // Positive boot path has initialized TLS and no deferred-removal mode; the full direct oracle retains
        // every initializer/removal gate. Existing boot bodies take precedence over controlled replacements.
        beforeTls[0x590]=0;beforeTls[0x638]=1;
#endif
        std::memcpy(oracleTls,beforeTls.data(),beforeTls.size());
        std::memset((void*)(entityStackRsp-0x3200),0xa5,0x3200);
        const uint64_t context=rng();Services native;native.scenario=trial;
#ifdef TSE_BOOT_WORLD_FRAME
        native.scenario&=~(16u|32u);
#endif
        active=&native;entityNativeRoot(mask,context);
        const auto nativeCount=rd<int32_t>(G(0x4454468));const auto nativePending=rd<uint64_t>(G(0x4454570));
        std::memcpy(nativeRegistry.data(),(void*)G(0x444b230),nativeRegistry.size());
        std::memcpy(nativeTls.data(),oracleTls,nativeTls.size());
        std::memcpy(nativeDescriptor.data(),(void*)(entityStackRsp-0x40),nativeDescriptor.size());
        std::memcpy(nativeDeferred.data(),(void*)(entityStackRsp-0x3108),nativeDeferred.size());
        std::memcpy((void*)G(0x444b230),beforeRegistry.data(),beforeRegistry.size());
        wr<int32_t>(G(0x4454468),count);wr<uint64_t>(G(0x4454570),0);
        std::memcpy(oracleTls,beforeTls.data(),beforeTls.size());std::memset((void*)(entityStackRsp-0x3200),0xa5,0x3200);
        Services port;port.scenario=native.scenario;
        tse::NativeTebScope actual(oracleTeb);
#ifdef TSE_BOOT_WORLD_FRAME
        bootActive=&port;
        tse::boot::CallbackRegisters r;r.gpr[1]=mask;r.gpr[2]=context;
        tse::boot::runCallback(entityStackRsp,G(0xfed690),r);
#else
        tse::traffic::NativeWorldServices world(port);world.call(entityStackRsp,G(0xfed690),mask,context);
#endif
        const bool order=native.events==port.events;
        const bool state=nativeCount==rd<int32_t>(G(0x4454468)) && nativePending==rd<uint64_t>(G(0x4454570)) &&
            !std::memcmp(nativeRegistry.data(),(void*)G(0x444b230),nativeRegistry.size()) &&
            !std::memcmp(nativeTls.data(),oracleTls,nativeTls.size());
        const bool locals=!std::memcmp(nativeDescriptor.data(),(void*)(entityStackRsp-0x40),nativeDescriptor.size()) &&
            (!(trial&1)||!std::memcmp(nativeDeferred.data(),(void*)(entityStackRsp-0x3108),nativeDeferred.size()));
        checks+=3;updates+=native.updates;inits+=native.inits;removals+=native.removals;
        if((!order||!state||!locals)&&bad++<5)
            std::printf("case%u mask%x count%d order%d state%d locals%d native%zu port%zu\n",trial,mask,count,order,state,locals,native.events.size(),port.events.size());
    }
    syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);
#ifdef TSE_BOOT_WORLD_FRAME
    for(unsigned i=0;i<33;++i)tse::boot::setExternalCallback((uint64_t)callbacks+32*i,{});
    std::printf("actual boot entity path (initialized TLS/deferred0): ");
#endif
#ifndef TSE_BOOT_WORLD_FRAME
    munmap(callbacks,4096);
#endif
    if(borrowed)std::printf("borrowed actual TEB: ");
    std::printf("entity-update100000 cases/%llu updates/%llu inits/%llu removals/%llu checks/%llu mismatches;empty%llu zeroMask%llu: %s\n",
        (unsigned long long)updates,(unsigned long long)inits,(unsigned long long)removals,(unsigned long long)checks,
        (unsigned long long)bad,(unsigned long long)empty,(unsigned long long)zeroMask,bad?"FAIL":"PASS");return bad?1:0;
}
