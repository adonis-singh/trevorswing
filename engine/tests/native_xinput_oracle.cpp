// Installed Wine XINPUT1_4 wrappers with controlled device/OS services, not a live hardware claim.
#include "tse/native_xinput.h"
#include "../../tests/math/pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <random>
#include <vector>

namespace {
using namespace tse;
std::array<NativeXInputSnapshot,4> devices;
uint64_t controllerBase;
struct MotorWrite {
    uint32_t user;
    NativeXInputVibration motors;
};
std::vector<MotorWrite> motors;
uint64_t scanCalls=0;
std::array<bool,4> polling{},ready{};
std::vector<std::array<uint32_t,2>> lifecycle;
bool changeNextDevice=false;
void publishDevice(uint32_t user) {
    const uint64_t handle=devices[user].connected?uint64_t(user+1):0;
    std::memcpy(reinterpret_cast<void*>(controllerBase+user*0x500+0x18),&handle,8);
}
void alterNext(uint32_t user) {
    if(user==0 && changeNextDevice) {
        devices[1].connected=!devices[1].connected;
        publishDevice(1);
    }
}

struct Services final : NativeXInputServices {
    NativeXInputSnapshot snapshot(uint32_t user) final { return devices.at(user); }
    void rumble(uint32_t user,const NativeXInputVibration& vibration) final {
        motors.push_back({user,vibration});
    }
    void suspend(uint32_t user) final {
        lifecycle.push_back({0,user});polling[user]=false;alterNext(user);
    }
    bool resume(uint32_t user) final {
        lifecycle.push_back({1,user});polling[user]=ready[user];alterNext(user);
        return ready[user];
    }
    void disconnect(uint32_t user) final {
        lifecycle.push_back({2,user});devices[user].connected=false;devices[user].state={};
        publishDevice(user);
    }
} services;
uint32_t userOf(uint64_t controller) {
    const auto offset=controller-controllerBase;
    if(offset%0x500 || offset/0x500>=4)std::abort();
    return uint32_t(offset/0x500);
}
extern "C" void __attribute__((ms_abi)) nativeMotors(uint64_t controller,const void* input) {
    NativeXInputVibration vibration;
    std::memcpy(&vibration,input,4);
    motors.push_back({userOf(controller),vibration});
}
extern "C" void __attribute__((ms_abi)) suspendNative(uint64_t controller) { services.suspend(userOf(controller)); }
extern "C" uint32_t __attribute__((ms_abi)) resumeNative(uint64_t controller) { return services.resume(userOf(controller)); }
extern "C" void __attribute__((ms_abi)) disconnectNative(uint64_t controller,uint32_t close) {
    if(close!=1)std::abort();services.disconnect(userOf(controller));
}
extern "C" void __attribute__((ms_abi)) scan() { ++scanCalls; }
extern "C" uint32_t __attribute__((ms_abi)) once(uint64_t,uint64_t,uint64_t,uint64_t) { return 1; }
extern "C" void __attribute__((ms_abi)) lock(uint64_t) {}
extern "C" uint32_t __attribute__((ms_abi)) wait(uint64_t,uint32_t) {
    // Native SetState's enable event is process-wide; fixtures use the same state for all four devices.
    return devices[0].inputAllowed?258:0;
}
void jump(uint64_t address,uint64_t target) {
    // Oracle-only device service boundary: roots2080/2210 remain the installed DLL's own instructions.
    const uint8_t code[]{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    std::memcpy(reinterpret_cast<void*>(address),code,sizeof code);
    std::memcpy(reinterpret_cast<void*>(address+2),&target,8);
}
bool equal(const std::vector<MotorWrite>& a,const std::vector<MotorWrite>& b) {
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i)
        if(a[i].user!=b[i].user || std::memcmp(&a[i].motors,&b[i].motors,4))return false;
    return true;
}
}
int main(int argc,char** argv) {
    if(argc!=2 && argc!=3)return 2;
    const uint64_t cases=argc==3?std::strtoull(argv[2],nullptr,10):100000;
    if(!cases)return 2;
    auto image=pe::map(argv[1]);
    auto kernelbase=pe::map((std::filesystem::path(argv[1]).parent_path()/"kernelbase.dll").string());
    if(image.export_va("XInputGetState")!=image.va(0x2080) ||
       image.export_va("XInputSetState")!=image.va(0x2210) ||
       image.export_va("XInputEnable")!=image.va(0x1990)) {
        std::fprintf(stderr,"installed XInput version differs: audit its native service sites first\n");return 2;
    }
    // Four actual device records from the installed Wine wrapper (6080, stride500, handle+18).
    controllerBase=image.va(0x6080);
    // Native5ee0 reads the complete cache, handles packet0 and suppresses all16 bytes on focus loss.
    // Keep it unpatched; controlled scan and OS synchronization are the only read-side boundaries.
    jump(image.va(0x1770),reinterpret_cast<uint64_t>(&nativeMotors));
    jump(image.va(0x5900),reinterpret_cast<uint64_t>(&scan));
    // Enable1990 remains native; device suspend/resume/disconnect are mandatory platform services.
    jump(image.va(0x2d80),reinterpret_cast<uint64_t>(&suspendNative));
    jump(image.va(0x2e10),reinterpret_cast<uint64_t>(&resumeNative));
    jump(image.va(0x2c40),reinterpret_cast<uint64_t>(&disconnectNative));
    *reinterpret_cast<uint8_t*>(image.va(0x6060))=0; // Wine debug channel disabled, not device state.
    pe::bind_imports(image,[&](const std::string& dll,const std::string& name)->uint64_t {
        if(dll!="kernel32.dll")return 0;
        if(name=="MulDiv")return kernelbase.export_va("MulDiv");
        if(name=="InitOnceExecuteOnce")return reinterpret_cast<uint64_t>(&once);
        if(name=="EnterCriticalSection" || name=="LeaveCriticalSection" ||
           name=="AcquireSRWLockShared" || name=="ReleaseSRWLockShared")return reinterpret_cast<uint64_t>(&lock);
        if(name=="WaitForSingleObject")return reinterpret_cast<uint64_t>(&wait);
        return 0;
    });
    using Call=uint32_t(__attribute__((ms_abi)) *)(uint32_t,void*);
    const auto get=reinterpret_cast<Call>(image.export_va("XInputGetState"));
    const auto set=reinterpret_cast<Call>(image.export_va("XInputSetState"));
    using Enable=void(__attribute__((ms_abi)) *)(int32_t);
    const auto enable=reinterpret_cast<Enable>(image.export_va("XInputEnable"));
    // Actual installed HID scaler and kernelbase MulDiv, neither replaced by a test implementation.
    using Scale=int32_t(__attribute__((ms_abi)) *)(uint32_t,uint32_t,int32_t,int32_t,int32_t,int32_t);
    const auto scale=reinterpret_cast<Scale>(image.va(0x5560));
    uint64_t axisChecks=0;
    for(uint32_t bits=0;bits<=0xffff;++bits) {
        const int16_t raw=int16_t(bits);
        const int16_t y=int16_t(uint16_t(bits^0xffff)); // Wine SDL's XUSB/GIP complement mapping.
        const auto nativeX=scale(bits,16,-32768,32767,-32768,32767);
        const auto nativeY=scale(uint16_t(y),16,-32768,32767,-32768,32767);
        const auto nativeTrigger=scale(bits,16,0,32767,0,255);
        axisChecks+=3;
        if(nativeX!=raw || nativeY!=nativeXInputSDLStickY(raw) ||
           nativeTrigger!=nativeXInputSDLTrigger(raw)) {
            std::fprintf(stderr,"raw axis%04x x%d y%d trigger%d differs\n",bits,nativeX,nativeY,nativeTrigger);
            return 1;
        }
    }
    std::mt19937_64 random(0x20802210);
    uint64_t checks=0,connected=0,disabled=0,invalid=0,nullGet=0,guide=0,resumeFailures=0;
    for(uint64_t i=0;i<cases;++i) {
        const bool enabled=i%3!=0;
        for(uint32_t u=0;u<4;++u) {
            auto& d=devices[u];d.connected=(random()&3)!=0;d.inputAllowed=enabled;
            auto* bytes=reinterpret_cast<uint8_t*>(&d.state);
            for(size_t n=0;n<sizeof d.state;++n)bytes[n]=uint8_t(random());
            // Repeat unchanged packet samples and wraparound without any adapter clock synthesis.
            if(i%7==0)d.state.packet=0xffffffff;
            if(i%29==0)d.state.packet=0;
            if(i%11==0)d.state.gamepad.leftX=-32768;
            if(i%13==0)d.state.gamepad.rightY=32767;
            const uint64_t handle=d.connected?uint64_t(u+1):0;
            std::memcpy(reinterpret_cast<void*>(controllerBase+u*0x500+0x18),&handle,8);
            std::memcpy(reinterpret_cast<void*>(image.va(0x7480)+u*16),&d.state,16);
        }
        const uint32_t user=i%17==0?0xffffffff:i%7==0?4:uint32_t(random()&3);
        const bool null=i%19==0;
        std::array<uint8_t,48> output;
        for(auto& byte:output)byte=uint8_t(random());
        const auto before=output;
        const auto expectedReturn=get(user,null?nullptr:output.data()+17);
        const auto expected=output;output=before;
        const auto got=nativeXInputGetState(services,user,null?nullptr:output.data()+17);
        checks+=2;
        if(got!=expectedReturn || output!=expected) {
            std::fprintf(stderr,"GetState case%llu user%u return%u/%u bytes%d\n",
                (unsigned long long)i,user,got,expectedReturn,output==expected);return 1;
        }
        if(null)++nullGet;
        if(user>=4)++invalid;
        else {
            connected+=devices[user].connected;
            guide+=(devices[user].state.gamepad.buttons&0x400)!=0;
        }
        NativeXInputVibration input{uint16_t(random()),uint16_t(random())};
        const auto inputBefore=input;
        // SetState must not read NULL while disconnected or disabled. Enabled+connected NULL is undefined.
        const bool nullSet=i%23==0 && (user>=4 || !devices[user].connected || !enabled);
        motors.clear();
        const auto expectedSet=set(user,nullSet?nullptr:&input);
        const auto expectedMotors=motors;motors.clear();
        const auto gotSet=nativeXInputSetState(services,user,nullSet?nullptr:&input);
        checks+=3;
        if(gotSet!=expectedSet || !equal(motors,expectedMotors) || std::memcmp(&input,&inputBefore,4)) {
            std::fprintf(stderr,"SetState case%llu user%u return%u/%u motors%zu/%zu\n",
                (unsigned long long)i,user,gotSet,expectedSet,motors.size(),expectedMotors.size());return 1;
        }
        disabled+=!enabled;
        const auto initialDevices=devices;
        for(uint32_t u=0;u<4;++u) { ready[u]=(random()&3)!=0;polling[u]=(random()&1)!=0; }
        const auto initialPolling=polling;
        changeNextDevice=i%31==0;
        const int32_t request=i%4==0?0:i%4==1?-1:i%4==2?int32_t(0x80000000u):1;
        lifecycle.clear();enable(request);
        const auto expectedDevices=devices;
        const auto expectedPolling=polling;
        const auto expectedLifecycle=lifecycle;
        for(const auto& action:lifecycle)resumeFailures+=action[0]==2;
        devices=initialDevices;polling=initialPolling;lifecycle.clear();
        for(uint32_t u=0;u<4;++u)publishDevice(u);
        nativeXInputEnable(services,request);
        checks+=4;
        bool same=expectedPolling==polling && expectedLifecycle==lifecycle;
        for(uint32_t u=0;u<4;++u)
            same &= devices[u].connected==expectedDevices[u].connected &&
                    devices[u].inputAllowed==expectedDevices[u].inputAllowed &&
                    !std::memcmp(&devices[u].state,&expectedDevices[u].state,16);
        if(!same) {
            std::fprintf(stderr,"Enable case%llu order/state differs\n",(unsigned long long)i);return 1;
        }
    }
    std::printf("native_xinput_oracle: %llu cases/%llu state,return,guard,motor,Enable checks0;connected%llu focusDisabled%llu invalid%llu null%llu guide%llu;fullNativeRead5ee0 scans%llu resumeFailures%llu;rawAxes65536/nativeScaleMulDiv%llu checks0 PASS\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)connected,
        (unsigned long long)disabled,(unsigned long long)invalid,(unsigned long long)nullGet,
        (unsigned long long)guide,(unsigned long long)scanCalls,(unsigned long long)resumeFailures,
        (unsigned long long)axisChecks);
}
