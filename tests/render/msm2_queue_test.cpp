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
namespace {
void uber(Programs& gpu,const LightingPrograms& programs,LightingQueue& tiles,uint32_t w,uint32_t h,
          std::mt19937& rng,size_t& checks,size_t& differences) {
    UberLightingQueue queue(gpu,tiles);
    std::vector<uint32_t> gb0(size_t(w)*h*2),gb1(gb0.size()),world(296),materials(132*24),lookup(33,UINT32_MAX);
    for(size_t p=0;p<size_t(w)*h;++p) {
        gb0[p*2]=rng();gb0[p*2+1]=(rng()%3==0?6u:rng()%8)<<29|(rng()%8)<<22;
        gb1[p*2+1]=(rng()%17==0?65535u:rng()%132)<<16;
    }
    for(uint32_t m=0;m<128;++m) {
        const uint32_t shift=(m&3)*8;
        lookup[m/4]=(lookup[m/4]&~(255u<<shift))|(((m*37)%128)<<shift);
    }
    std::vector<uint8_t> bytes0(gb0.size()*4),bytes1(gb1.size()*4);
    std::memcpy(bytes0.data(),gb0.data(),bytes0.size());std::memcpy(bytes1.data(),gb1.data(),bytes1.size());
    Programs::Image image0{{1,118},VK_FORMAT_R32G32_UINT,VK_IMAGE_VIEW_TYPE_2D,w,h,1,1,1,&bytes0};
    Programs::Image image1{{1,119},VK_FORMAT_R32G32_UINT,VK_IMAGE_VIEW_TYPE_2D,w,h,1,1,1,&bytes1};
    auto texture0=gpu.createTexture(image0),texture1=gpu.createTexture(image1);
    image0.resident=texture0.get();image1.resident=texture1.get();
    using K=Programs::BufferKind;
    Programs::Resources inputs;inputs.images={image0,image1};
    inputs.buffers={{{0,6},K::Uniform,&world},{{1,102},K::UniformTexel,&materials}};
    for(uint32_t mode=0;mode<2;++mode) {
        if(mode)std::fill(lookup.begin(),lookup.end(),UINT32_MAX); // stale nonempty flags and counters must disappear
        const auto before=gpu.stats();
        gpu.beginBatch();classifyLighting(gpu,programs,tiles,inputs);
        auto flagsInput=inputs;flagsInput.buffers.clear();
        classifyUberLighting(gpu,programs,tiles,queue,flagsInput,lookup);gpu.endBatch();
        if(gpu.stats().imageUploads!=before.imageUploads||gpu.stats().imageReadbacks!=before.imageReadbacks||
           gpu.stats().bufferReadbacks!=before.bufferReadbacks)throw std::runtime_error("Uber flags CPU round trip");
        std::array<std::vector<uint32_t>,1> actual;std::vector<uint32_t> depth;
        gpu.readTargets(*queue.flags,actual,depth);
        std::vector<std::array<uint32_t,4>> masks(size_t(tiles.tilesX)*tiles.tilesY);
        for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
            const size_t p=size_t(y)*w+x;const uint32_t kind=gb0[p*2+1]>>29,material=gb1[p*2+1]>>16;
            if(kind!=6||!(gb0[p*2+1]&0x1c00000)||material==65535)continue;
            const uint32_t shader=(lookup[material/4]>>((material&3)*8))&255;
            if(shader!=255)masks[size_t(y/8)*tiles.tilesX+x/8][shader/32]|=1u<<(shader&31);
        }
        constexpr std::array<std::array<uint32_t,2>,4> quadrants{{{0,1},{1,1},{1,0},{0,0}}};
        for(uint32_t y=0;y<tiles.tilesY;++y)for(uint32_t x=0;x<tiles.tilesX;++x)for(size_t i=0;i<4;++i) {
            ++checks;differences+=actual[0][size_t(y*2+quadrants[i][1])*tiles.tilesX*2+x*2+quadrants[i][0]]!=
                                 masks[size_t(y)*tiles.tilesX+x][i];
        }
        for(uint32_t offset:{0u,24u,56u,120u})for(uint32_t count:{8u,3u,0u})for(bool cropped:{false,true}) {
            const uint32_t origin=cropped?1:0,minX=origin,minY=origin;
            const uint32_t maxX=cropped?std::max(1u,tiles.tilesX-1):tiles.tilesX;
            const uint32_t maxY=cropped?std::max(1u,tiles.tilesY-1):tiles.tilesY;
            const std::array<uint32_t,12> batch{count,0,offset,128,origin,origin,0,0,minX,minY,maxX,maxY};
            const auto beforeQueue=gpu.stats();
            gpu.beginBatch();buildUberLightingQueues(gpu,programs,queue,batch,(tiles.tilesX+7)/8,(tiles.tilesY+7)/8);gpu.endBatch();
            if(gpu.stats().imageReadbacks!=beforeQueue.imageReadbacks||gpu.stats().bufferReadbacks!=beforeQueue.bufferReadbacks)
                throw std::runtime_error("Uber append CPU round trip");
            for(uint32_t i=0;i<8;++i) {
                std::array<uint32_t,4> arguments{};gpu.readBuffer(*queue.dispatch[i],arguments);
                std::vector<uint32_t> expected;
                if(i<count)for(uint32_t y=minY;y<maxY;++y)for(uint32_t x=minX;x<maxX;++x) {
                    const uint32_t shader=offset+i;
                    if(!(masks[size_t(y)*tiles.tilesX+x][shader/32]&(1u<<(shader&31))))continue;
                    const uint32_t entry=x|y<<12;expected.push_back(entry);expected.push_back(entry|2048);
                }
                if(arguments[0]>size_t(tiles.tilesX)*tiles.tilesY*2)throw std::runtime_error("Uber append overrun");
                std::vector<uint32_t> work(size_t(tiles.tilesX)*tiles.tilesY*2);gpu.readBuffer(*queue.work[i],work);
                work.resize(arguments[0]);std::sort(work.begin(),work.end());std::sort(expected.begin(),expected.end());
                checks+=5;differences+=work!=expected;differences+=arguments[0]!=expected.size();
                differences+=arguments[1]!=1;differences+=arguments[2]!=1;differences+=arguments[3]!=0;
            }
        }
        if(mode&&gpu.stats().pipelineBuilds!=before.pipelineBuilds)throw std::runtime_error("Uber rebuilds warm pipelines");
    }
}
}
int main() {
    const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
    const LightingPrograms programs(install, "data/engine/cache/msm2_programs");
    const uint32_t consumerBytes[] = {
#include "msm2_queue_test.comp.inc"
    };
    const std::vector<uint32_t> consumer(std::begin(consumerBytes), std::end(consumerBytes));
    Programs gpu;
    std::vector<uint32_t> duplicateData(4);
    Programs::Resources ambiguous;
    ambiguous.buffers={{{1,52},Programs::BufferKind::UniformTexel,&duplicateData}};
    ambiguous.images={{{1,52},VK_FORMAT_R32_UINT,VK_IMAGE_VIEW_TYPE_2D,1,1,1,1,1,nullptr}};
    const auto beforeAmbiguous=gpu.stats();bool rejected=false;
    try {gpu.compute(consumer,1,ambiguous);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||gpu.stats().pipelineBuilds!=beforeAmbiguous.pipelineBuilds||
       gpu.stats().submissions!=beforeAmbiguous.submissions)
        throw std::runtime_error("ambiguous mutable descriptor reached GPU");
    // Mutate a same-sized shader at the same address, then restore it and use an equal copy at another address.
    // Independent pixels detect stale pointer/hash keys; pipeline counters distinguish reuse from recompilation.
    auto changedConsumer=consumer;size_t constant=0;
    for(size_t at=5;at<changedConsumer.size();) {
        const uint32_t count=changedConsumer[at]>>16,opcode=changedConsumer[at]&65535;
        if(!count||count>changedConsumer.size()-at)throw std::runtime_error("queue fixture SPIR-V instruction");
        if(opcode==43&&count==4&&changedConsumer[at+3]==2047) {
            if(constant)throw std::runtime_error("queue fixture mask is ambiguous");constant=at+3;
        }
        at+=count;
    }
    if(!constant)throw std::runtime_error("queue fixture mask absent");
    // This operand is outside the bucket sample: both executable variants deliberately collide.
    if(constant%std::max(size_t(1),changedConsumer.size()/16)==0)
        throw std::runtime_error("queue fixture no longer exercises an unsampled shader edit");
    const VkFormat keyFormat=VK_FORMAT_R32_UINT;auto keyTarget=gpu.createTargets(16,4,{&keyFormat,1});
    std::vector<uint32_t> keyWork{1};
    Programs::Resources keyResources;
    keyResources.buffers={{{1,56},Programs::BufferKind::UniformTexel,&keyWork}};
    keyResources.residentImages={{{5,0},&keyTarget->colour[0],VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
    auto keyCheck=[&](const auto& program,uint32_t minX,uint64_t builds) {
        const auto before=gpu.stats();gpu.beginBatch();gpu.clearTargets(*keyTarget);
        gpu.compute(program,1,keyResources);gpu.endBatch();
        if(gpu.stats().pipelineBuilds-before.pipelineBuilds!=builds)throw std::runtime_error("content pipeline cache rebuild/reuse differs");
        std::array<std::vector<uint32_t>,1> pixels;std::vector<uint32_t> depth;gpu.readTargets(*keyTarget,pixels,depth);
        for(uint32_t y=0;y<4;++y)for(uint32_t x=0;x<16;++x)
            if(pixels[0][y*16+x]!=uint32_t(x>=minX&&x<minX+8))throw std::runtime_error("content pipeline cache selected stale code");
    };
    keyCheck(changedConsumer,8,1);changedConsumer[constant]=2046;keyCheck(changedConsumer,0,1);
    changedConsumer[constant]=2047;keyCheck(changedConsumer,8,0);
    const auto equalCopy=consumer;keyCheck(equalCopy,8,0);
    std::puts("content pipeline identity: unsampled collision,same-address/same-size edit,restore,equal-copy pixels+cache PASS");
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
        uber(gpu,programs,queue,w,h,rng,checks,differences);
        std::printf("%ux%u: CPU half/tile/queue/Uber masks+8-array append + GPU indirect, cumulative %zu checks / %zu differences\n",w,h,checks,differences);
    }
    std::printf(differences?"FAIL\n":"PASS\n");
    return differences?1:0;
}
