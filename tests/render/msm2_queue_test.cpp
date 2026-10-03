// Original flag/append shaders versus an independent CPU reduction; indirect consume verifies that no queue count
// or words leave the GPU between stages. Includes odd dimensions, edge reads, all material masks and queue reuse.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include "vk_msm2_lighting.h"

using namespace tse::vk;
int main() {
    const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
    const LightingPrograms programs(install, "data/engine/cache/msm2_programs");
    const uint32_t consumerBytes[] = {
#include "msm2_queue_test.comp.inc"
    };
    const std::vector<uint32_t> consumer(std::begin(consumerBytes), std::end(consumerBytes));
    Programs gpu;
    std::mt19937 rng(20261003);
    size_t checks = 0, differences = 0;
    for (const auto [w,h] : std::array<std::pair<uint32_t,uint32_t>,6>{{{64,32},{67,39},{9,7},{127,65},{256,384},{1,1}}}) {
        LightingQueue queue(gpu,w,h);
        std::vector<uint32_t> world(296), materials(4*24), gb0(size_t(w)*h*2), gb1(gb0.size());
        for (uint32_t m=0;m<4;++m) materials[m*24+2] = (m&1 ? 4096u : 0u) | (m&2 ? 8192u : 0u);
        for (size_t p=0;p<size_t(w)*h;++p) {
            gb0[p*2] = rng();
            gb0[p*2+1] = ((rng()%8)<<29) | ((rng()%8)<<22);
            gb1[p*2+1] = (rng()%4)<<16;
        }
        std::vector<uint8_t> bytes0(gb0.size()*4),bytes1(gb1.size()*4);
        std::memcpy(bytes0.data(),gb0.data(),bytes0.size()),std::memcpy(bytes1.data(),gb1.data(),bytes1.size());
        Programs::Image image0{{1,118},VK_FORMAT_R32G32_UINT,VK_IMAGE_VIEW_TYPE_2D,w,h,1,1,1,&bytes0};
        Programs::Image image1{{1,119},VK_FORMAT_R32G32_UINT,VK_IMAGE_VIEW_TYPE_2D,w,h,1,1,1,&bytes1};
        auto resident0=gpu.createTexture(image0),resident1=gpu.createTexture(image1);
        image0.resident=resident0.get(),image1.resident=resident1.get();
        using K=Programs::BufferKind;
        Programs::Resources inputs;
        inputs.buffers={{{0,6},K::Uniform,&world},{{1,102},K::UniformTexel,&materials}};
        inputs.images={image0,image1};
        const VkFormat outputFormat=VK_FORMAT_R32_UINT;
        auto output=gpu.createTargets(w,h,{&outputFormat,1});
        for (uint32_t mode=0;mode<2;++mode) {
            world[292]=mode;
            const uint64_t builds=gpu.stats().pipelineBuilds;
            gpu.beginBatch();
            classifyLighting(gpu,programs,queue,inputs);
            gpu.endBatch();
            std::array<std::vector<uint32_t>,1> actualHalf,actualTiles;
            std::vector<uint32_t> depth;
            gpu.readTargets(*queue.halfFlags,actualHalf,depth);
            gpu.readTargets(*queue.tileFlags,actualTiles,depth);
            const uint32_t halfW=(w+1)/2,halfH=(h+1)/2;
            std::vector<uint32_t> half(size_t(halfW)*halfH),tiles(size_t(queue.tilesX)*queue.tilesY);
            auto get=[&](const std::vector<uint32_t>& words,uint32_t x,uint32_t y,uint32_t word) {
                return x<w && y<h ? words[(size_t(y)*w+x)*2+word] : 0u;
            };
            for (uint32_t y=0;y<halfH;++y) for (uint32_t x=0;x<halfW;++x) {
                uint32_t flags=0;
                for (uint32_t dy=0;dy<2;++dy) for (uint32_t dx=0;dx<2;++dx) {
                    const uint32_t g=get(gb0,x*2+dx,y*2+dy,1),kind=g>>29, material=get(gb1,x*2+dx,y*2+dy,1)>>16;
                    const uint32_t materialFlags=materials[material*24+2];
                    const bool ssr=(materialFlags&8192)==0 && ((materialFlags&4096)==0 || world[292]==0);
                    flags |= ((g>>22)&7) != 0 ? 1u<<kind : 0u;
                    if (ssr && !(kind==5 || kind==2 || (kind&5)==1)) flags |=128;
                }
                half[size_t(y)*halfW+x]=flags;
            }
            auto flag=[&](int x,int y) {return x>=0 && y>=0 && uint32_t(x)<halfW && uint32_t(y)<halfH ? half[size_t(y)*halfW+uint32_t(x)] : 0u;};
            for (uint32_t y=0;y<queue.tilesY;++y) for (uint32_t x=0;x<queue.tilesX;++x) {
                uint32_t flags=0;
                for (int dy=-1;dy<=4;++dy) for (int dx=-1;dx<=4;++dx)
                    flags |= flag(int(x*4)+dx,int(y*4)+dy) & (dx==-1 || dx==4 || dy==-1 || dy==4 ? 128u : ~0u);
                tiles[size_t(y)*queue.tilesX+x]=flags;
            }
            for (size_t i=0;i<half.size();++i) ++checks,differences+=half[i]!=actualHalf[0][i];
            for (size_t i=0;i<tiles.size();++i) ++checks,differences+=tiles[i]!=actualTiles[0][i];
            // Include a zero queue after nonempty masks to catch stale indirect counts when reusing the buffer.
            for (uint32_t mask : {1u,2u,4u,8u,16u,32u,64u,128u,0u,255u}) {
                const auto before=gpu.stats();
                gpu.beginBatch();
                buildLightingQueue(gpu,programs,queue,mask);
                gpu.clearTargets(*output);
                Programs::Resources consume;
                consume.buffers={{{1,56},K::UniformTexel,nullptr,VK_FORMAT_R32_UINT,queue.work.get()}};
                consume.residentImages={{{5,0},&output->colour[0],VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
                gpu.computeIndirect(consumer,*queue.dispatch,consume);
                gpu.endBatch();
                if (gpu.stats().bufferReadbacks!=before.bufferReadbacks || gpu.stats().imageReadbacks!=before.imageReadbacks ||
                    gpu.stats().imageUploads!=before.imageUploads || gpu.stats().submissions!=before.submissions+1)
                    throw std::runtime_error("queue batch performed CPU round trip");
                std::array<uint32_t,4> arguments{};
                std::vector<uint32_t> work(size_t(queue.tilesX)*queue.tilesY*2),expected;
                gpu.readBuffer(*queue.dispatch,arguments),gpu.readBuffer(*queue.work,work);
                std::array<std::vector<uint32_t>,1> pixels;
                gpu.readTargets(*output,pixels,depth);
                for (uint32_t y=0;y<queue.tilesY;++y) for (uint32_t x=0;x<queue.tilesX;++x) {
                    const uint32_t flags=tiles[size_t(y)*queue.tilesX+x],entry=x | y<<12 | flags<<22;
                    if (flags&mask) expected.push_back(entry),expected.push_back(entry|2048u);
                }
                if (arguments[0]>work.size()) throw std::runtime_error("append overran work buffer");
                work.resize(arguments[0]);
                std::sort(work.begin(),work.end()),std::sort(expected.begin(),expected.end());
                ++checks,differences+=work!=expected;
                checks+=3;differences+=arguments[0]!=expected.size();differences+=arguments[1]!=1;differences+=arguments[2]!=1;
                for (uint32_t y=0;y<h;++y) for (uint32_t x=0;x<w;++x) {
                    const uint32_t flags=tiles[size_t(y/8)*queue.tilesX+x/8];
                    const uint32_t entry=(x/8) | (y/8)<<12 | flags<<22 | (y%8>=4 ? 2048u : 0u);
                    ++checks,differences+=pixels[0][size_t(y)*w+x]!=((flags&mask) ? entry : 0u);
                }
            }
            if (mode && gpu.stats().pipelineBuilds!=builds) throw std::runtime_error("queue rebuilds cached pipelines");
        }
        std::printf("%ux%u: CPU half/tile/queue + GPU indirect, cumulative %zu checks / %zu differences\n",w,h,checks,differences);
    }
    std::printf(differences?"FAIL\n":"PASS\n");
    return differences?1:0;
}
