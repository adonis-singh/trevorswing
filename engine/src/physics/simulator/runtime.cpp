#include "tse/physics_runtime.h"
#include "tse/native_teb.h"
#include <bit>
#include "../../core/lifted/runtime.h"

namespace tse::physics {
uint64_t NativePhysicsServices::call(uint64_t rsp, uint64_t target, uint64_t a, uint64_t b,
                                     uint64_t c, uint64_t d, std::array<uint32_t,3> x) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb_));
    switch(liftCode(target)) {
    case 0x1049720: physicsFrame(rsp,teb_,*this); break;
    case 0x1047ef0: case 0x1049b30: {
        LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=a;cpu.g[2]=b;cpu.g[8]=c;cpu.g[9]=d;
        for(unsigned i=0;i<x.size();++i)cpu.x[i]=simd::set_ss(std::bit_cast<float>(x[i]));
        if(liftCode(target)==0x1047ef0)entityPhysics(cpu,teb_);else entityWriteback(cpu,teb_);
        break;
    }
    case 0x1049a80: simulationSlice(rsp,std::bit_cast<float>(x[0]),uint32_t(b),*this); break;
    case 0x1080dd0: simulatorUpdate(rsp,a,std::bit_cast<float>(x[1]),uint32_t(c),*this); break;
    case 0x1828060: collisionCompletion(rsp,*this); break;
    // 33e80 is jmp [rcx]: preserve the callback's context and entry stack, including its return slot.
    case 0x33e80: return call(rsp,rd<uint64_t>(a),a,b,c,d,x);
    default: return remaining_.call(rsp,target,a,b,c,d,x);
    }
    return 0; // These native boundaries are void; callers must not consume volatile RAX residue.
}

uint64_t NativePhysicsServices::call(uint64_t rsp, uint64_t target, uint64_t a, uint64_t b,
                                     uint64_t c, uint32_t x0, uint32_t x1, uint32_t x2) {
    return call(rsp,target,a,b,c,0,{x0,x1,x2});
}
void NativePhysicsServices::update(uint64_t rsp,uint64_t target,uint64_t s,float dt,uint8_t final) {
    call(rsp,target,s,0,final,0,{0,std::bit_cast<uint32_t>(dt),0});
}
void NativePhysicsServices::afterUpdate(uint64_t rsp) { call(rsp,G(0x104acd0)); }
void NativePhysicsServices::fragments(uint64_t rsp,uint64_t manager,float dt) {
    call(rsp,G(0x1003f60),manager,0,0,0,{0,std::bit_cast<uint32_t>(dt),0});
}
void NativePhysicsServices::finishSimulator(uint64_t rsp,uint64_t s,float dt) {
    call(rsp,G(0x1079b90),s,0,0,0,{0,std::bit_cast<uint32_t>(dt),0});
}
void NativePhysicsServices::optionalPass(uint64_t rsp) { call(rsp,G(0x13bf4f0)); }
void NativePhysicsServices::step(uint64_t rsp,uint64_t s,float dt,uint32_t last) {
    call(rsp,G(0x1080ae0),s,0,last,0,{0,std::bit_cast<uint32_t>(dt),0});
}
void NativePhysicsServices::flushLevel(uint64_t rsp,uint64_t level) { call(rsp,G(0x1ec8f30),level); }
void NativePhysicsServices::postStepPass(uint64_t rsp,uint64_t s) { call(rsp,G(0x107d630),s); }
void NativePhysicsServices::completed(uint64_t rsp,uint64_t context,uint64_t target) {
    call(rsp,target,context);
}
void NativePhysicsServices::processGroup(uint64_t rsp,uint64_t object,uint64_t records,uint32_t count,uint64_t batch) {
    call(rsp,G(0x1828490),object,records,count,batch);
}
void NativePhysicsServices::submit(uint64_t rsp,uint64_t manager,uint64_t batch) { call(rsp,G(0x1053e30),manager,batch); }
void NativePhysicsServices::release(uint64_t rsp,uint64_t batch) { call(rsp,G(0xe8710),batch); }
} // namespace tse::physics
