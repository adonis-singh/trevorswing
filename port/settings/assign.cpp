#include "msm2/settings.h"
#include "tse/simd.h"
#include <bit>
#include <cstring>
#include <limits>
#include <type_traits>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }

//314f29e..314f4f5: integer arithmetic truncates at the selected field width.
template<class U,bool Signed>
void Integral(void* target,uint32_t operation,uint64_t value,Reader& reader,Errors& errors) {
    if(operation>4) return;
    const U operand=U(value);
    if(operation==0) { Write(target,operand); return; }
    const U old=Read<U>(target);
    uint64_t result;
    switch(operation) {
        case 1: result=uint64_t(old)+uint64_t(operand); break;
        case 2: result=uint64_t(old)-uint64_t(operand); break;
        case 3: result=uint64_t(old)*uint64_t(operand); break;
        default:
            if(!operand) errors.DivisionFault(reader);
            if constexpr(Signed) {
                using S=std::make_signed_t<U>;
                const int64_t left=std::bit_cast<S>(old),right=std::bit_cast<S>(operand);
                //Byte/word divisions widen to32; only DWORD/QWORD min/-1 faults.
                if constexpr(sizeof(U)>=4)
                    if(left==std::numeric_limits<S>::min() && right==-1) errors.DivisionFault(reader);
                result=uint64_t(left/right);
            } else result=uint64_t(old)/uint64_t(operand);
            break;
    }
    Write(target,U(result));
}

//314f4f6/591 and314f0c6/144 preserve scalar arithmetic's operand order.
void Float(void* target,uint32_t operation,tse::simd::f32x4 operand) {
    if(operation>4) return;
    auto result=operand;
    if(operation) {
        const auto old=tse::simd::load_ss(static_cast<const float*>(target));
        switch(operation) {
            case 1: result=tse::simd::add_ss(operand,old); break;
            case 2: result=tse::simd::sub_ss(old,operand); break;
            case 3: result=tse::simd::mul_ss(operand,old); break;
            case 4: result=tse::simd::div_ss(old,operand); break;
        }
    }
    tse::simd::store_ss(static_cast<float*>(target),result);
}
void Double(void* target,uint32_t operation,tse::simd::f64x2 operand) {
    if(operation>4) return;
    auto result=operand;
    if(operation) {
        const auto old=tse::simd::load_sd(static_cast<const double*>(target));
        switch(operation) {
            case 1: result=tse::simd::add_sd(operand,old); break;
            case 2: result=tse::simd::sub_sd(old,operand); break;
            case 3: result=tse::simd::mul_sd(operand,old); break;
            case 4: result=tse::simd::div_sd(old,operand); break;
        }
    }
    tse::simd::store_sd(static_cast<double*>(target),result);
}
//314ee0a: unsigned64 converts with a conditional2^63 subtraction and high-bit add.
uint64_t Unsigned64(tse::simd::f64x2 value) {
    const auto boundary=tse::simd::set_sd(0x1p63);
    uint64_t high=0;
    if(!tse::simd::comi_sd(value,boundary).cf) {
        value=tse::simd::sub_sd(value,boundary);
        if(tse::simd::comi_sd(value,boundary).cf) high=uint64_t(1)<<63;
    }
    return uint64_t(tse::simd::cvttsd_si64(value))+high;
}
}

SceneSettings* ConstructSceneSettings(SceneSettings& scene) {
    std::memset(scene.b,0,sizeof scene.b);
    return &scene;
}

bool ResetSceneSettings(SceneSettings& scene) {
    Write<uint32_t>(scene.b+0x64,0x3ccccccd);
    Write<uint32_t>(scene.b+0x60,0x3e000000);
    constexpr uint32_t defaults[]={
        0x18000,0x800,0x5800,0x5800,0x24000,0x28000,0x1000,0x1000,
        0x1000,0x400,0x800,0x1000,0x1000,0x1000,0x80,0x20,
        0x4000,0x4000,0x40000,0x4000,0x800,0x800,0x200,0x100
    };
    for(size_t i=0;i<std::size(defaults);++i) Write<uint32_t>(scene.b+i*4,defaults[i]);
    Write<uint32_t>(scene.b+0x68,0xff);
    scene.b[0x6c]=0;
    return true;
}

void AssignInteger(Reader& reader,uint32_t operation,uint64_t value,Errors& errors) {
    const int32_t count=Read<int32_t>(reader.b+0x144);
    if(count<2) errors.Fatal(reader,"Can't apply a setting without an object");
    const auto* selector=reader.b+int64_t(count)*32+0x128;
    void* target=Read<void*>(selector+0x10);
    if(!target) return;
    if(selector[1]>=3) errors.Fatal(reader,"Unknown or unsupported assignment");
    switch(selector[0]) {
        case 0: Integral<uint8_t,false>(target,operation,value,reader,errors); break;
        case 1: Integral<uint16_t,false>(target,operation,value,reader,errors); break;
        case 2: Integral<uint32_t,false>(target,operation,value,reader,errors); break;
        case 3: Integral<uint64_t,false>(target,operation,value,reader,errors); break;
        case 4: Integral<uint8_t,true>(target,operation,value,reader,errors); break;
        case 5: Integral<uint16_t,true>(target,operation,value,reader,errors); break;
        case 6: Integral<uint32_t,true>(target,operation,value,reader,errors); break;
        case 7: Integral<uint64_t,true>(target,operation,value,reader,errors); break;
        case 8:
            if(operation<=4) Float(target,operation,tse::simd::cvtsi64_ss(tse::simd::setzero_ps(),std::bit_cast<int64_t>(value)));
            break;
        case 9:
            if(operation<=4) Double(target,operation,tse::simd::cvtsi64_sd(tse::simd::setzero_pd(),std::bit_cast<int64_t>(value)));
            break;
        case 12:
            if(value) errors.Fatal(reader,"Non-zero values may not be assigned to bitfield settings");
            Write<uint32_t>(target,0);
            break;
        default: errors.Fatal(reader,"unsupported type");
    }
}

void AssignDouble(Reader& reader,uint32_t operation,double value,Errors& errors) {
    const int32_t count=Read<int32_t>(reader.b+0x144);
    if(count<2) errors.Fatal(reader,"Can't apply a setting without an object");
    const auto* selector=reader.b+int64_t(count)*32+0x128;
    void* target=Read<void*>(selector+0x10);
    if(!target) return;
    if(selector[1]>=3) errors.Fatal(reader,"Unknown or unsupported assignment");
    const auto operand=tse::simd::set_sd(value);
    switch(selector[0]) {
        case 0:
            if(operation<=4) Integral<uint8_t,false>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 1:
            if(operation<=4) Integral<uint16_t,false>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 2:
            if(operation<=4) Integral<uint32_t,false>(target,operation,uint64_t(tse::simd::cvttsd_si64(operand)),reader,errors);
            break;
        case 3:
            if(operation<=4) Integral<uint64_t,false>(target,operation,Unsigned64(operand),reader,errors);
            break;
        case 4:
            if(operation<=4) Integral<uint8_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 5:
            if(operation<=4) Integral<uint16_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 6:
            if(operation<=4) Integral<uint32_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si32(operand)),reader,errors);
            break;
        case 7:
            if(operation<=4) Integral<uint64_t,true>(target,operation,uint64_t(tse::simd::cvttsd_si64(operand)),reader,errors);
            break;
        case 8:
            if(operation<=4) Float(target,operation,tse::simd::cvtsd_ss(tse::simd::setzero_ps(),operand));
            break;
        case 9: Double(target,operation,operand); break;
        case 12:
            //314f1b2 testsZF only; unordered NaN, as well as +/-zero, writes zero.
            if(!tse::simd::comi_sd(operand,tse::simd::setzero_pd()).zf)
                errors.Fatal(reader,"Non-zero values may not be assigned to bitfield settings");
            Write<uint32_t>(target,0);
            break;
        default: errors.Fatal(reader,"unsupported type");
    }
}
}  //namespace msm2::settings
