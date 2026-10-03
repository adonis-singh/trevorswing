// GTA/native scene texture layout bridge. Independent CPU sampling of the GTA paraboloid and rectangle membership;
// external frame batches retain allocations to their fence. No native suit/global lighting fixtures are involved.
#include "vk_msm2_scene.h"
#include "tse/renderer.h"
#include "lights.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <stdexcept>

using namespace tse::vk;
namespace {
std::vector<uint8_t> read(Context& context,const Image& image,uint32_t mip,uint32_t layers,uint32_t bytes,VkImageLayout& layout) {
    const uint32_t w=image.width>>mip,h=image.height>>mip;
    auto buffer=context.buffer(size_t(w)*h*layers*bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    const auto cb=context.begin();
    transition(cb,image.img,VK_IMAGE_ASPECT_COLOR_BIT,layout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,mip,0,layers};copy.imageExtent={w,h,1};
    vkCmdCopyImageToBuffer(cb,image.img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer.buf,1,&copy);
    context.submitWait(cb);layout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    std::vector<uint8_t> result(size_t(w)*h*layers*bytes);std::memcpy(result.data(),buffer.mapped,result.size());
    context.destroy(buffer);return result;
}
float halfValue(uint16_t h) {
    const uint32_t exponent=(h>>10)&31,sign=uint32_t(h&0x8000)<<16,mantissa=h&1023;
    if(!exponent)return std::ldexp(float(mantissa),-24)*(sign?-1:1);
    return std::bit_cast<float>(sign|((exponent+112)<<23)|(mantissa<<13));
}
uint16_t nearestHalf(float f) {
    // Fixtures stay in the positive, normal binary16 range; RNE quantization is independent of the bridge shader.
    const uint32_t word=std::bit_cast<uint32_t>(f),normal=(word&0x7fffffff)-0x38000000u;
    return uint16_t((normal+0xfffu+((normal>>13)&1u))>>13);
}

void checkSceneGeometry() {
    using namespace tse;
    std::mt19937 random(0xabc9621);
    std::uniform_real_distribution<double> unit(-1,1);
    using D=std::array<double,3>;
    const auto dot=[](D a,D b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; };
    const auto norm=[&](D v) { const double n=std::sqrt(dot(v,v));for(auto& x:v)x/=n;return v; };
    size_t covered=0;
    for(uint32_t view=0;view<32;++view) {
        const double yaw=unit(random)*3.1,pitch=unit(random)*1.4;
        Camera camera{{float(unit(random)*3000),float(unit(random)*3000),float(unit(random)*400)},{},35.f+view,257+int(view)*7,191+int(view)*3};
        const D eye{camera.eye.x,camera.eye.y,camera.eye.z};
        camera.target={camera.eye.x+float(std::cos(yaw)*std::cos(pitch)*100),
                       camera.eye.y+float(std::sin(yaw)*std::cos(pitch)*100),camera.eye.z+float(std::sin(pitch)*100)};
        const D forward=norm({double(camera.target.x)-camera.eye.x,double(camera.target.y)-camera.eye.y,double(camera.target.z)-camera.eye.z});
        const D levelRight=norm({forward[1],-forward[0],0});
        const D levelUp{levelRight[1]*forward[2],-levelRight[0]*forward[2],levelRight[0]*forward[1]-levelRight[1]*forward[0]};
        const double roll=double(int(view%8)-4)*.35;
        D right,up;
        for(size_t c=0;c<3;++c) {
            right[c]=levelRight[c]*std::cos(roll)-levelUp[c]*std::sin(roll);
            up[c]=levelUp[c]*std::cos(roll)+levelRight[c]*std::sin(roll);
        }
        camera.up={float(up[0]),float(up[1]),float(up[2])};
        const double tangent=std::tan(double(camera.vfovDeg)*3.141592653589793/360),aspect=double(camera.width)/camera.height;
        for(uint32_t box=0;box<300;++box) {
            const double depth=unit(random)*200,side=unit(random)*100,height=unit(random)*80,radius=.01+std::abs(unit(random))*40;
            D centre;for(size_t c=0;c<3;++c)centre[c]=forward[c]*depth+right[c]*side+up[c]*height;
            DeferredLight light{};
            for(size_t c=0;c<3;++c)light.boxMin[c]=float(centre[c]+eye[c]-radius),light.boxMax[c]=float(centre[c]+eye[c]+radius);
            const auto rectangle=msm2GtaLightBounds(light,camera);
            if(rectangle[0]>rectangle[2]||rectangle[1]>rectangle[3]||rectangle[2]>(uint32_t(camera.width)+7)/8||rectangle[3]>(uint32_t(camera.height)+7)/8)
                throw std::runtime_error("native light tile rectangle is not bounded");
            for(uint32_t sample=0;sample<32;++sample) {
                D point;
                for(size_t c=0;c<3;++c)point[c]=light.boxMin[c]+(unit(random)+1)*.5*(light.boxMax[c]-light.boxMin[c])-eye[c];
                const double z=dot(point,forward);
                if(z<.25)continue;
                const double x=(.5+.5*dot(point,right)/(z*tangent*aspect))*camera.width,
                             y=(.5-.5*dot(point,up)/(z*tangent))*camera.height;
                if(x<0||y<0||x>=camera.width||y>=camera.height)continue;
                const uint32_t tx=uint32_t(x)/8,ty=uint32_t(y)/8;
                if(tx<rectangle[0]||tx>=rectangle[2]||ty<rectangle[1]||ty>=rectangle[3])
                    throw std::runtime_error("visible scene light point omitted from native tile rectangle");
                ++covered;
            }
        }
    }
    if(covered<10000)throw std::runtime_error("native light tile coverage insufficient");
    std::printf("scene geometry:32 rolled/oblique/near/behind views,%zu visible light-volume points covered\n",covered);
}
}
int main() {
    checkSceneGeometry();
    Context context({},true);Programs programs(context);
    VkPhysicalDeviceProperties properties;vkGetPhysicalDeviceProperties(context.phys,&properties);
    const double filterSteps=std::ldexp(1.,int(properties.limits.subTexelPrecisionBits));
    constexpr uint32_t side=32,mips=6;
    HeroEnvironment environment(context,side,mips);
    size_t checks=0,failures=0;uint32_t maximumHalfSteps=0;
    size_t textureUploads=0,readbacks=0,submissions=0;
    // Cube faces' forward/right/down vectors, independently evaluated as a camera ray.
    constexpr float axes[6][3][3]={
        {{1,0,0},{0,0,-1},{0,-1,0}},{{-1,0,0},{0,0,1},{0,-1,0}},
        {{0,1,0},{1,0,0},{0,0,1}},{{0,-1,0},{1,0,0},{0,0,-1}},
        {{0,0,1},{1,0,0},{0,-1,0}},{{0,0,-1},{-1,0,0},{0,-1,0}}};
    for(uint32_t frame=0;frame<6;++frame) {
        std::vector<uint16_t> source;
        std::array<size_t,mips> starts;
        for(uint32_t mip=0;mip<mips;++mip) {
            const uint32_t s=side>>mip;starts[mip]=source.size();
            for(uint32_t y=0;y<s;++y)for(uint32_t x=0;x<2*s;++x) {
                source.push_back(nearestHalf(.125f+float(x)/(2*s)+frame*.03125f));
                source.push_back(nearestHalf(.125f+float(y)/s));
                source.push_back(nearestHalf(.125f+float(mip)*.125f+frame*.03125f));
                source.push_back(nearestHalf(1));
            }
        }
        std::vector<uint8_t> bytes(source.size()*2);std::memcpy(bytes.data(),source.data(),bytes.size());
        auto texture=programs.createTexture({{1,0},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,
                                             2*side,side,1,1,mips,&bytes});
        Programs::Surface reflection{texture->image,texture->view,VK_NULL_HANDLE,VK_FORMAT_R16G16B16A16_SFLOAT,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,2*side,side};
        const auto before=programs.stats();
        const auto cb=context.begin();programs.beginBatch(cb);environment.record(programs,reflection);
        auto retained=programs.endBatch();
        if(!retained)throw std::runtime_error("environment frame resources not retained");
        textureUploads+=programs.stats().imageUploads-before.imageUploads;
        readbacks+=programs.stats().imageReadbacks-before.imageReadbacks;
        submissions+=programs.stats().submissions-before.submissions;
        context.submitWait(cb);retained.reset();
        for(uint32_t mip=0;mip<mips;++mip) {
            const uint32_t s=side>>mip;
            auto data=read(context,environment.image(),mip,6,8,environment.cube.layout);
            environment.array.layout=environment.cube.layout;
            for(uint32_t face=0;face<6;++face)for(uint32_t y=0;y<s;++y)for(uint32_t x=0;x<s;++x) {
                const float offsets[]{1,(2*float(x)+1)/s-1,(2*float(y)+1)/s-1};
                double native[3]{};
                for(size_t axis=0;axis<3;++axis)for(size_t component=0;component<3;++component)
                    native[component]+=double(axes[face][axis][component])*offsets[axis];
                const double length=std::sqrt(native[0]*native[0]+native[1]*native[1]+native[2]*native[2]);
                const double gta[]{native[0]/length,-native[2]/length,native[1]/length};
                const double u=(gta[2]>0?.75:.25)+(gta[2]>0?.25:-.25)*gta[0]/(1+std::abs(gta[2]));
                const double v=.5-.5*gta[1]/(1+std::abs(gta[2]));
                const double px=u*2*s-.5,py=v*s-.5;
                const int ix=int(std::floor(px)),iy=int(std::floor(py));
                // Vulkan's reported subTexelPrecisionBits bounds fixed-point interpolation weights. Use that
                // device contract rather than compare its sampler to ideal infinite-precision bilinear weights.
                const double fx=std::round((px-ix)*filterSteps)/filterSteps,fy=std::round((py-iy)*filterSteps)/filterSteps;
                for(size_t channel=0;channel<4;++channel) {
                    double expected=0;
                    for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx) {
                        const uint32_t sx=uint32_t(std::clamp(ix+dx,0,int(2*s)-1)),sy=uint32_t(std::clamp(iy+dy,0,int(s)-1));
                        expected+=halfValue(source[starts[mip]+4*(size_t(sy)*2*s+sx)+channel])*
                                  (dx?fx:1-fx)*(dy?fy:1-fy);
                    }
                    uint16_t actual;std::memcpy(&actual,data.data()+8*((size_t(face)*s+y)*s+x)+2*channel,2);
                    const uint16_t reference=nearestHalf(float(expected));
                    const uint32_t delta=actual>reference?actual-reference:reference-actual;
                    maximumHalfSteps=std::max(maximumHalfSteps,delta);++checks;
                    if(delta>1&&failures++<12)std::printf("env frame%u face%u mip%u pixel%u,%u channel%zu:%x/%x\n",
                                                         frame,face,mip,x,y,channel,actual,reference);
                }
            }
        }
    }
    constexpr uint32_t width=129,height=67,maximumLights=192;
    HeroLightLookup lookup(context,width,height,maximumLights);
    std::mt19937 rng(205);
    size_t maskChecks=0;
    for(uint32_t count:{0u,1u,31u,32u,33u,maximumLights}) {
        std::vector<std::array<uint32_t,4>> bounds(count);
        for(auto& r:bounds) {
            r={uint32_t(rng()%20),uint32_t(rng()%12),uint32_t(rng()%20),uint32_t(rng()%12)};
            if(r[2]<r[0])std::swap(r[2],r[0]);if(r[3]<r[1])std::swap(r[3],r[1]);
        }
        const auto before=programs.stats();const auto cb=context.begin();programs.beginBatch(cb);lookup.record(programs,bounds);
        auto retained=programs.endBatch();if(!retained)throw std::runtime_error("light lookup frame not retained");
        textureUploads+=programs.stats().imageUploads-before.imageUploads;
        readbacks+=programs.stats().imageReadbacks-before.imageReadbacks;
        submissions+=programs.stats().submissions-before.submissions;
        context.submitWait(cb);retained.reset();
        const uint32_t layers=std::max(1u,(count+31)/32);
        const auto data=read(context,lookup.image(),0,layers,4,lookup.lookup.layout);
        for(uint32_t word=0;word<layers;++word)for(uint32_t y=0;y<lookup.lookup.height;++y)for(uint32_t x=0;x<lookup.lookup.width;++x) {
            uint32_t actual;std::memcpy(&actual,data.data()+4*((size_t(word)*lookup.lookup.height+y)*lookup.lookup.width+x),4);
            uint32_t expected=0;
            for(uint32_t light=0;light<count;++light)if(light/32==word) {
                const auto& r=bounds[light];
                if(x>=r[0]&&x<r[2]&&y>=r[1]&&y<r[3])expected|=1u<<(light%32);
            }
            ++maskChecks;if(actual!=expected&&failures++<12)std::printf("lookup count%u word%u tile%u,%u:%x/%x\n",count,word,x,y,actual,expected);
        }
    }
    failures+=textureUploads!=0||readbacks!=0||submissions!=0;
    std::printf("environment:6 external frames,%zu half channels,%u filter fraction bits,max%u half steps,1 allowed; masks:6 counts,%zu exact words; in-frame image upload%zu/readback%zu/submission%zu; %zu failures\n%s\n",
                checks,properties.limits.subTexelPrecisionBits,maximumHalfSteps,maskChecks,textureUploads,readbacks,submissions,failures,failures?"FAIL":"PASS");
    return failures?1:0;
}
