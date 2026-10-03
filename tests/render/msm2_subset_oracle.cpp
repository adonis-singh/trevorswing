// msm2Subset vs Spider-Man2.exe 0x2b22030, native mesh records and random placed records. Only the record allocator
// and locks are stubbed; half conversions and the bitfield arithmetic run in the exe. No rendering involved.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <bit>

#include "../math/pe.h"
#include "msm2_hero.h"

#define MSABI __attribute__((ms_abi))
namespace {
std::array<uint32_t, 16> output;
MSABI void* allocate(void*, uint32_t) { return output.data(); }
MSABI void nothing() {}
void jump(const pe::Image& exe, uint32_t from, void* to) {
    auto* p = reinterpret_cast<uint8_t*>(exe.va(from));
    p[0] = 0x48, p[1] = 0xb8;
    const auto dst = reinterpret_cast<uint64_t>(to);
    std::memcpy(p + 2, &dst, 8);
    p[10] = 0xff, p[11] = 0xe0;
}
}
int main() {
    const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
    const pe::Image exe = pe::map(install + "/Spider-Man2.exe");
    const auto ucrt=pe::map(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    *reinterpret_cast<uint64_t*>(exe.va(0x529b7d8))=ucrt.export_va("roundf");
    jump(exe, 0x2b20b00, reinterpret_cast<void*>(&allocate));
    jump(exe, 0x3083160, reinterpret_cast<void*>(&nothing));
    jump(exe, 0x500bb6c, reinterpret_cast<void*>(&nothing));
    *reinterpret_cast<uint8_t*>(exe.va(0xc144400)) = 1;
    std::array<uint8_t, 1024> manager{};
    const uint64_t live = reinterpret_cast<uint64_t>(manager.data());
    std::memcpy(manager.data() + 0x40, &live, 8);
    using Fn = void (MSABI *)(void*, void*, void*);
    const auto run = reinterpret_cast<Fn>(exe.va(0x2b22030));
    size_t checks = 0, failures = 0;
    auto check = [&](std::array<uint32_t, 32> m) {
        // Allocation/registration is external; a placed subset already has its id.
        if (m[4] == 0x3ffff) m[4] = 0;
        output.fill(0xcdcdcdcd);
        run(manager.data(), manager.data(), m.data());
        const auto got = tse::msm2Subset(m);
        for (size_t i = 0; i < got.size(); ++i) {
            ++checks;
            if (output[i] == got[i]) continue;
            if (failures++ < 10) std::printf("word %zu: got %08x expected %08x\n", i, got[i], output[i]);
        }
    };
    msm2::assets::Archives a(install);
    for (const char* path : {"characters/hero/hero_spiderman/hero_spiderman_body.model",
                             "characters/prop/prop_web_cone/prop_web_cone_spread_reduced.model"})
        for (const auto& mesh : msm2::assets::LoadModel(a, path).meshes) check(mesh.record);
    std::mt19937 rng(13);
    for (uint32_t i = 0; i < 200000; ++i) {
        std::array<uint32_t, 32> m;
        for (auto& w : m) w = rng();
        check(m);
    }
    // Procedural tube job2b17040 writes its own GPU subset bounds rather than
    // passing through the static asset record writer. Check that native helper too.
    using Bounds=void(MSABI*)(void*,void*,const void*,const void*,float,float);
    const auto bounds=reinterpret_cast<Bounds>(exe.va(0x2b59d90));
    size_t boundsChecks=0;
    constexpr uint32_t special[]{0,0x80000000,1,0x80000001,0x007fffff,0x00800000,0x3f000000,
        0xbf000000,0x3f800000,0xbf800000,0x477fe000,0x7f800000,0xff800000,0x7fc00000,0x7f800001,0xffc12345};
    const auto previousCsr=simd::getcsr();
    for(uint32_t mode:{0u,0x8040u}) {
        simd::setcsr((previousCsr&~0x8040u)|mode);rng.seed(59);
        for(size_t n=0;n<200000;++n) {
            auto value=[&]{return std::bit_cast<float>(n<2048?special[rng()%std::size(special)]:uint32_t(rng()));};
            std::array<float,3> centre{value(),value(),value()},extent{value(),value(),value()};
            float scale=value(),radius=value();
            if(n%4==0) {
                scale=float(1+rng()%4000)/4096.f;radius=simd::mul_ss(scale,32767.f);
                for(size_t i=0;i<3;++i){centre[i]=float(int(rng()%8000)-4000);extent[i]=float(rng()%10000)/100.f;}
            }
            std::array<uint32_t,4> expected{};bounds(expected.data(),expected.data()+3,centre.data(),extent.data(),radius,scale);
            const auto got=tse::msm2PackedBounds(centre,extent,radius,scale);
            for(size_t i=0;i<got.size();++i) {
                ++boundsChecks;
                if(got[i]!=expected[i]&&failures++<10)
                    std::printf("bounds CSR%x case%zu word%zu: got%08x expected%08x\n",mode,n,i,got[i],expected[i]);
            }
        }
    }
    simd::setcsr(previousCsr);
    std::printf("procedural bounds: %zu checks\n",boundsChecks);
    std::printf("subset: %zu checks, %zu mismatches\n%s\n", checks, failures, failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
