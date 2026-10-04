// Actual sampler address axes/LOD/border cache identity against an independent 3D texel reference.
#include "vk_msm2_hero.h"
#include "tse/render_device.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include "stb_image_write.h"

using namespace tse::vk;
namespace {
constexpr uint32_t W=8;
const std::vector<uint32_t> vertex={
#include "fullscreen.vert.inc"
},fragment={
#include "msm2_sampler_test.frag.inc"
};
std::array<uint32_t,4> texel(uint32_t x,uint32_t y,uint32_t z,uint32_t mip) {
    const float base=float(x+8*y+64*z+512*mip)/2048.f;
    return {std::bit_cast<uint32_t>(base),std::bit_cast<uint32_t>(base/2),
            std::bit_cast<uint32_t>(base/4),std::bit_cast<uint32_t>(1.f)};
}
int addressed(int i,int n,VkSamplerAddressMode mode) {
    if(mode==VK_SAMPLER_ADDRESS_MODE_REPEAT)return (i%n+n)%n;
    if(mode==VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT) {
        i=(i%(2*n)+2*n)%(2*n);return i>=n?2*n-1-i:i;
    }
    if(mode==VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE)return std::clamp(i,0,n-1);
    return i<0||i>=n?-1:i;
}
void save(const std::vector<uint32_t>& data,const std::filesystem::path& path) {
    std::vector<uint8_t> rgba(data.size());
    for(size_t i=0;i<data.size();++i)rgba[i]=uint8_t(std::lround(std::clamp(std::bit_cast<float>(data[i]),0.f,1.f)*255));
    if(!stbi_write_png(path.c_str(),W,W,4,rgba.data(),W*4))throw std::runtime_error("sampler PNG write");
}
}
int main(int argc,char** argv) {
    tse::GraphicsDevice device;const auto handle=device.handle();Context context({},true,&handle);Programs gpu(context);
    if(!handle.customBorderColorWithoutFormat||!context.customBorderColorWithoutFormat)
        throw std::runtime_error("actual custom-border feature unavailable or lost on borrowed device");
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2";
    const tse::Msm2FixedStates fixed(install,context.conservativeRasterization);
    std::array<float,4> nativeBorder;for(size_t c=0;c<4;++c)nativeBorder[c]=std::bit_cast<float>(fixed.samplers[5][7+c]);
    const std::filesystem::path output=argc>1?argv[1]:"";
    if(!output.empty())std::filesystem::create_directories(output);
    std::vector<uint8_t> bytes;
    for(uint32_t mip=0;mip<4;++mip) {
        const uint32_t n=W>>mip;
        for(uint32_t z=0;z<n;++z)for(uint32_t y=0;y<n;++y)for(uint32_t x=0;x<n;++x) {
            const auto v=texel(x,y,z,mip);const auto* p=reinterpret_cast<const uint8_t*>(v.data());
            bytes.insert(bytes.end(),p,p+16);
        }
    }
    Programs::Image image{{2,0},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_VIEW_TYPE_3D,W,W,W,1,4,&bytes};
    const auto texture=gpu.createTexture(image);image.resident=texture.get();
    Programs::Resources resources;resources.images={image};resources.pushConstants={0};
    uint64_t checks=0;uint32_t saved=0;
    auto run=[&](Programs::Sampler sampler,uint32_t implicit,uint32_t mip,
                 std::array<VkSamplerAddressMode,3> axes,VkBorderColor border,bool linear=false,
                 std::optional<std::array<float,4>> custom={}) {
        resources.samplers={sampler};resources.pushConstants={implicit};
        std::vector<uint32_t> actual;
        Programs::Draw draw{&vertex,&fragment,3,W,W,{{VK_FORMAT_R32G32B32A32_SFLOAT,&actual}}};
        gpu.draw(draw,resources);
        constexpr float coordinates[]{-1.625,-1.125,-.625,-.125,.125,.625,1.125,1.625};
        for(uint32_t y=0;y<W;++y)for(uint32_t x=0;x<W;++x) {
            const int n=W>>mip;
            const auto coord=[&](uint32_t i) {return int(std::floor(coordinates[i%8]*n));};
            const int sx=implicit?int(x>>mip):addressed(coord(x),n,axes[0]);
            const int sy=implicit?int(y>>mip):addressed(coord(y),n,axes[1]);
            const int sz=implicit?int(std::floor(.4375f*n)):addressed(coord(x+y),n,axes[2]);
            const auto sample=[&](int x,int y,int z) {
                std::array<uint32_t,4> result{};
                if(x<0||y<0||z<0) {
                    if(border==VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK)result[3]=std::bit_cast<uint32_t>(1.f);
                    if(border==VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE)result.fill(std::bit_cast<uint32_t>(1.f));
                    if(custom)for(size_t c=0;c<4;++c)result[c]=std::bit_cast<uint32_t>((*custom)[c]);
                } else result=texel(x,y,z,mip);
                return result;
            };
            auto expected=sample(sx,sy,sz);
            if(linear) {
                // All coordinates have exact half-texel fractions: eight neighbours, equal weights.
                std::array<float,4> sum{};
                for(uint32_t corner=0;corner<8;++corner) {
                    const auto index=[&](uint32_t i,uint32_t axis) {
                        const int lo=int(std::floor(coordinates[i%8]*n-.5f));
                        return addressed(lo+int((corner>>axis)&1),n,axes[axis]);
                    };
                    const auto value=sample(index(x,0),index(y,1),index(x+y,2));
                    for(size_t c=0;c<4;++c)sum[c]+=std::bit_cast<float>(value[c])/8;
                }
                for(size_t c=0;c<4;++c)expected[c]=std::bit_cast<uint32_t>(sum[c]);
            }
            for(size_t c=0;c<4;++c) {
                ++checks;if(actual[(y*W+x)*4+c]!=expected[c]) {
                    std::printf("sampler implicit%u mip%u U%u/V%u/W%u border%u pixel%u,%u channel%zu actual%08x expected%08x\n",
                        implicit,mip,sampler.address,sampler.addressV.value_or(sampler.address),sampler.addressW.value_or(sampler.address),sampler.border,x,y,c,actual[(y*W+x)*4+c],expected[c]);
                    throw std::runtime_error("sampler pixel differs");
                }
            }
        }
        if(saved<6&&!output.empty())save(actual,output/("sampler"+std::to_string(saved++)+".png"));
    };
    for(uint32_t repeat=0;repeat<2;++repeat) {
        const auto before=gpu.stats();
        for(uint32_t u=0;u<4;++u)for(uint32_t v=0;v<4;++v)for(uint32_t w=0;w<4;++w)
            for(auto border:{VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK,VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE})for(bool linear:{false,true}) {
                std::array<uint32_t,13> raw{linear?21u:0u,u+1,v+1,w+1,0,0,1,0,0,0,0,
                    std::bit_cast<uint32_t>(-std::numeric_limits<float>::max()),std::bit_cast<uint32_t>(std::numeric_limits<float>::max())};
                if(border==VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK)raw[10]=std::bit_cast<uint32_t>(1.f);
                if(border==VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE)for(size_t i=7;i<11;++i)raw[i]=std::bit_cast<uint32_t>(1.f);
                run(msm2Sampler({3,0},raw),0,0,{VkSamplerAddressMode(u),VkSamplerAddressMode(v),VkSamplerAddressMode(w)},border,linear);
            }
        for(const auto& colour:{nativeBorder,std::array<float,4>{2.5f,-.25f,10000.f,.75f}})
            for(uint32_t u=0;u<4;++u)for(uint32_t v=0;v<4;++v)for(uint32_t w=0;w<4;++w)for(bool linear:{false,true}) {
                std::array<uint32_t,13> raw{linear?21u:0u,u+1,v+1,w+1,0,0,1,0,0,0,0,
                    std::bit_cast<uint32_t>(-std::numeric_limits<float>::max()),std::bit_cast<uint32_t>(std::numeric_limits<float>::max())};
                for(size_t c=0;c<4;++c)raw[7+c]=std::bit_cast<uint32_t>(colour[c]);
                run(msm2Sampler({3,0},raw),0,0,{VkSamplerAddressMode(u),VkSamplerAddressMode(v),VkSamplerAddressMode(w)},
                    VK_BORDER_COLOR_FLOAT_CUSTOM_EXT,linear,colour);
            }
        run(msm2Sampler({3,0},fixed.samplers[5]),0,0,
            {VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE},
            VK_BORDER_COLOR_FLOAT_CUSTOM_EXT,false,nativeBorder);
        for(uint32_t test=0;test<10;++test) {
            Programs::Sampler sampler{{3,0},VK_FILTER_NEAREST,VK_SAMPLER_MIPMAP_MODE_NEAREST,
                VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_NEVER,0};
            uint32_t mip=0;
            if(test<4)sampler.bias=float(mip=test);
            else if(test==4)sampler.minLod=sampler.maxLod=float(mip=2);
            else if(test==5)sampler.bias=3,sampler.maxLod=0;
            else {
                mip=test-6;
                const std::array<uint32_t,13> retained{0,3,3,3,std::bit_cast<uint32_t>(50.f+float(mip)),1,1,0,0,0,0,
                    0,std::bit_cast<uint32_t>(VK_LOD_CLAMP_NONE)};
                sampler=msm2Sampler({3,0},retained);
            }
            const auto beforeDecoded=gpu.stats().samplerBuilds;
            run(sampler,1,mip,{VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE},VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK);
            if(test>=6&&gpu.stats().samplerBuilds!=beforeDecoded)
                throw std::runtime_error("native streamed marker changed the physical sampler cache identity");
        }
        if(repeat&&(gpu.stats().samplerBuilds!=before.samplerBuilds||gpu.stats().pipelineBuilds!=before.pipelineBuilds))
            throw std::runtime_error("restored sampler or pipeline state rebuilt");
    }
    size_t guards=0;
    const auto reject=[&](Programs::Sampler sampler) {
        auto r=resources;r.samplers={sampler};const auto before=gpu.stats();
        try {gpu.compute(vertex,1,r);}catch(const std::invalid_argument&) {
            ++guards;if(gpu.stats().samplerBuilds!=before.samplerBuilds||gpu.stats().submissions!=before.submissions)
                throw std::runtime_error("invalid sampler reached GPU");
            return;
        }
        throw std::runtime_error("invalid sampler accepted");
    };
    Programs::Sampler bad{{3,0},VK_FILTER_NEAREST,VK_SAMPLER_MIPMAP_MODE_NEAREST,VK_SAMPLER_ADDRESS_MODE_REPEAT,VK_COMPARE_OP_NEVER,0};
    bad.bias=std::numeric_limits<float>::infinity();reject(bad);
    bad.bias=std::numeric_limits<float>::max();reject(bad);
    bad.bias=0;bad.minLod=2;bad.maxLod=1;reject(bad);
    bad.minLod=0;bad.maxLod=1;bad.addressW=VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;reject(bad);
    bad.addressW={};bad.magFilter=VkFilter(99);reject(bad);
    bad.magFilter={};bad.border=VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;reject(bad);
    bad.customBorder=std::array<float,4>{1,2,3,std::numeric_limits<float>::infinity()};reject(bad);
    bad.customBorder=nativeBorder;bad.border=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;reject(bad);
    auto disabled=handle;disabled.customBorderColorWithoutFormat=false;
    Context borrowed({},true,&disabled);Programs withoutCustom(borrowed);auto absent=resources;
    absent.samplers={msm2Sampler({3,0},fixed.samplers[5])};bool rejected=false;
    try{withoutCustom.compute(vertex,1,absent);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||withoutCustom.stats().samplerBuilds||withoutCustom.stats().pipelineBuilds||withoutCustom.stats().submissions)
        throw std::runtime_error("borrowed device without custom-border feature accepted a request");
    ++guards;
    std::printf("actual samplers:768 prior+512 custom+2 original-border cases+20 implicit bias/LOD/native-marker cases/%llu exact channels0,decoded+restored sampler/pipeline builds0,guards%zu\nPASS\n",
        (unsigned long long)checks,guards);
}
