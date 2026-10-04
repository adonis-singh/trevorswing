// Whole native material-shadow selection 2ae8830: original pass clamp, resource bits, stage packet,
// debug pixel-state override and displacement return. Only terminal device bindings are adapted.
#include "msm2_hero.h"
#include "msm2/programs.h"
#include "../math/pe.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <stdexcept>
#include <vector>
#include <string_view>
#define MSABI __attribute__((ms_abi))
namespace {
tse::Msm2ShadowPassGpu actual;
std::vector<uint32_t> calls;
uint64_t context,device,resource32,resource33;
uint64_t hullContext,hullTable,hullOwner,hullFlags,hullData,hullState;
std::string_view selectedHull;
bool missingHull=false;
uint64_t casterVertex,casterPixel,casterOutput;
bool selectingVoxel=false;
uint64_t voxelGeometry,voxelSelectedView;
std::array<uint32_t,4> voxelBoundView{};
bool voxelBatch=false,batchEnding=false;
uint64_t voxelBaseMapPixel;
uint32_t batchCase,batchRow;
std::span<const uint64_t> batchList;
std::array<uint64_t,8> batchBuffers{};
std::array<uint64_t,3> batchMaterials{},batchFurs{};
std::array<uint32_t,2> batchRange{};
std::vector<std::array<uint64_t,8>> batchViews;
std::vector<std::array<uint32_t,5>> batchDraws;
uint32_t casterCount,casterFlags;
uint32_t casterInputFlags;
bool casterAligned;
bool fxExtended;
bool zeroExtra;
bool mutateRaster;
bool voxelBinding=false,mutateVoxelDepth=false;
uint64_t voxelOutput;
uint32_t voxelDepth=UINT32_MAX;
uint8_t* nativeFirstEntry;
uint32_t fxMode,fxValue;
alignas(16)std::array<uint8_t,0x180> nativeFx{},portedFx{};
std::span<const uint8_t> fxMaterial,fxFirstBuffer,fxSecondBuffer;
tse::Msm2CasterState casterState{};
const pe::Image* casterImage;
MSABI void casterReset() {
    if(voxelBatch&&!batchEnding) {
        nativeFirstEntry=reinterpret_cast<uint8_t*>(batchList[2*batchRow+1]);++batchRow;
        uint64_t source,graph;std::memcpy(&source,nativeFirstEntry+0x48,8);
        std::memcpy(&graph,reinterpret_cast<void*>(source+0x40),8);
        zeroExtra=*reinterpret_cast<uint8_t*>(graph+0xa7)==2;
    }
    calls.push_back(10);
}
MSABI uint64_t casterVertexState(uint32_t index) {
    uint32_t expected=9;if(selectingVoxel)std::memcpy(&expected,reinterpret_cast<void*>(casterImage->va(0xc0bc4c0)),4);
    if(index!=expected)std::abort();
    uint64_t record,name;std::memcpy(&record,reinterpret_cast<void*>(casterImage->va(0xc0bbc18)+8*index),8);
    std::memcpy(&name,reinterpret_cast<void*>(record+16),8);
    if(std::string_view(reinterpret_cast<const char*>(name))!=(selectingVoxel?"VertexShaders/VS_DefaultMaterialForward":"VertexShaders/VS_ModelShadowCaster"))std::abort();
    calls.push_back(11);return casterVertex;
}
MSABI uint64_t casterPixelState(uint32_t index) {
    uint32_t expected=13;if(selectingVoxel)std::memcpy(&expected,reinterpret_cast<void*>(casterImage->va(0xc0ba9e4)),4);
    uint32_t baseMap=UINT32_MAX;if(voxelBatch)std::memcpy(&baseMap,reinterpret_cast<void*>(casterImage->va(0xc0ba9d4)),4);
    const bool overriding=voxelBatch&&index==baseMap;
    if(overriding)expected=baseMap;
    if(index!=expected)std::abort();
    uint64_t record,name;std::memcpy(&record,reinterpret_cast<void*>(casterImage->va(0xc0b9628)+8*index),8);
    std::memcpy(&name,reinterpret_cast<void*>(record+16),8);
    if(std::string_view(reinterpret_cast<const char*>(name))!=(overriding?"PixelShaders/PS_BaseMapMaterialVoxel":
        selectingVoxel?"PixelShaders/PS_DefaultMaterialVoxel":"PixelShaders/PS_ShadowCaster"))std::abort();
    calls.push_back(overriding?26:12);return overriding?voxelBaseMapPixel:casterPixel;
}
MSABI uint64_t voxelGeometryState(uint32_t index) {
    uint32_t expected;std::memcpy(&expected,reinterpret_cast<void*>(casterImage->va(0xc0b9590)),4);
    if(!selectingVoxel||index!=expected)std::abort();
    uint64_t record,name;std::memcpy(&record,reinterpret_cast<void*>(casterImage->va(0xc0b9568)+8*index),8);
    std::memcpy(&name,reinterpret_cast<void*>(record+16),8);
    if(std::string_view(reinterpret_cast<const char*>(name))!="GeometryShaders/GS_DefaultMaterialVoxel")std::abort();
    calls.push_back(22);return voxelGeometry;
}
MSABI void voxelTexture(void* source,uint32_t slot,uint32_t count,const void* const* views,uint32_t bytes) {
    if(!selectingVoxel||reinterpret_cast<uint64_t>(source)!=context||slot||count!=1||bytes!=16)std::abort();
    if(!views) {if(!voxelBatch)std::abort();calls.push_back(27);return;}
    voxelSelectedView=reinterpret_cast<uint64_t>(views[0]);std::memcpy(voxelBoundView.data(),views[0],16);calls.push_back(21);
    if(voxelBatch)batchViews.push_back({actual.pipeline[0],actual.pipeline[1],actual.pipeline[2],actual.pipeline[3],actual.pipeline[4],
        actual.pixelState,(uint64_t(voxelBoundView[1])<<32)|voxelBoundView[0],(uint64_t(voxelBoundView[3])<<32)|voxelBoundView[2]});
}
void batchReadyMutation(std::span<uint8_t> entry,uint32_t row) {
    if(batchCase%5==0) {
        const uint64_t replacement=batchBuffers[(row+3)%8];std::memcpy(entry.data()+0x10,&replacement,8);
        const uint32_t index=(batchCase%17==0?0:row%8)|(0xa5a40000u^batchCase*0x40000u);
        std::memcpy(entry.data()+8,&index,4);
    }
    if(batchCase%7==0) {
        const uint64_t replacement=batchMaterials[(row+1)%3];std::memcpy(entry.data()+0x48,&replacement,8);
        const uint64_t fur=batchFurs[(row+2)%3];std::memcpy(entry.data()+0x78,&fur,8);
    }
}
void batchBindMutation(std::span<uint8_t> entry,uint32_t row,std::array<uint32_t,2>& range) {
    if(batchCase%13==0) {
        uint32_t index;std::memcpy(&index,entry.data()+8,4);
        index=(index&0xfffc0000u)|(batchCase%17==0?0:(row+5)%8);std::memcpy(entry.data()+8,&index,4);
        range={batchCase%26?3u:0x80000000u,1u};
    }
}
MSABI void batchBegin(void* owner,const void* marker) {
    uint64_t cache;std::memcpy(&cache,reinterpret_cast<void*>(casterImage->va(0xbd56460)),8);
    if(!voxelBatch||reinterpret_cast<uint64_t>(owner)!=device||reinterpret_cast<uint64_t>(marker)!=casterImage->va(0xbed37f0)||cache)
        std::abort();
    calls.push_back(24);
}
MSABI bool batchBufferReady(const void* buffer) {
    calls.push_back(25);
    if(std::find(batchBuffers.begin(),batchBuffers.end(),reinterpret_cast<uint64_t>(buffer))==batchBuffers.end())std::abort();
    const bool ready=(batchCase+batchRow)%3!=0;
    if(ready)batchReadyMutation({nativeFirstEntry,0x1bc},batchRow-1);
    return ready;
}
MSABI void batchDraw(void* owner,uint32_t count,uint32_t instances,uint32_t firstIndex,int32_t baseVertex,uint32_t firstInstance) {
    if(reinterpret_cast<uint64_t>(owner)!=device||instances!=1||baseVertex||firstInstance)std::abort();
    calls.push_back(30);batchDraws.push_back({count,instances,firstIndex,std::bit_cast<uint32_t>(baseVertex),firstInstance});
}
MSABI void batchFlush(void* source) {if(reinterpret_cast<uint64_t>(source)!=context)std::abort();calls.push_back(31);}
MSABI void batchClear(void* source,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    if(reinterpret_cast<uint64_t>(source)!=context||a||b||c||d!=255)std::abort();calls.push_back(28);
}
MSABI bool casterAlignment(void* source) {
    if(reinterpret_cast<uint64_t>(source)!=context)std::abort();
    calls.push_back(13);return casterAligned;
}
MSABI void* casterAllocate(void* source,uint32_t bytes,uint32_t slot,uint32_t flags,uint32_t stages) {
    if(reinterpret_cast<uint64_t>(source)!=device||stages!=2)
        std::abort();
    if(slot==8) {
        if(!voxelBinding||bytes!=32||flags!=uint32_t(casterAligned?1:31))std::abort();
        calls.push_back(20);return reinterpret_cast<void*>(voxelOutput);
    }
    if(flags!=casterFlags)std::abort();
    if(slot==11) {
        if(bytes!=uint32_t(!zeroExtra&&fxExtended?0x180:0xc0))std::abort();calls.push_back(18);return nativeFx.data();
    }
    if(bytes!=casterCount*16||slot!=1)std::abort();
    if(voxelBatch) {
        batchBindMutation({nativeFirstEntry,0x1bc},batchRow-1,batchRange);
        std::memcpy(reinterpret_cast<void*>(casterImage->va(0x9f167a8)),&batchRange[0],4);
        std::memcpy(reinterpret_cast<void*>(casterImage->va(0x9f16790)),&batchRange[1],4);
    }
    calls.push_back(14);return reinterpret_cast<void*>(casterOutput);
}
MSABI void casterRaster(void* owner,uint64_t state) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state<2000||state>=2025)std::abort();
    casterState.raster=uint32_t(state-2000);calls.push_back(16);
    if(mutateRaster) {
        uint64_t flags;std::memcpy(&flags,nativeFirstEntry+0x28,8);flags=(flags&~(uint64_t(127)<<40))|(uint64_t(24)<<40);
        std::memcpy(nativeFirstEntry+0x28,&flags,8);
    }
}
MSABI void casterBlend(void* owner,uint64_t state,const uint32_t* factor,uint32_t mask) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state<1000||state>=1024||mask!=UINT32_MAX)std::abort();
    for(size_t i=0;i<4;++i)if(factor[i]!=0x3f800000)std::abort();
    if(voxelBinding) {
        uint32_t cached;std::memcpy(&cached,reinterpret_cast<void*>(casterImage->va(0xc0bc790)),4);
        if(cached!=12)std::abort();
    }
    casterState.blend=uint32_t(state-1000);calls.push_back(17);
}
void voxelMutate(std::span<uint8_t> first) {
    uint64_t header;std::memcpy(&header,first.data()+0x28,8);
    header^=(uint64_t(0x5a)<<40)|(uint64_t(0xad0)<<48);
    std::memcpy(first.data()+0x28,&header,8);
}
MSABI void casterDepth(void* owner,uint64_t state,uint32_t reference) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state!=3001||reference!=255)std::abort();
    voxelDepth=1;calls.push_back(19);
    if(mutateVoxelDepth)voxelMutate({nativeFirstEntry,0x30});
}
struct CasterServices final:tse::Msm2VoxelServices {
    std::span<uint8_t> first,output,voxelUniform;
    std::vector<uint32_t> order;
    tse::Msm2CasterState selected{};uint32_t cached=UINT32_MAX,selectedDepth=UINT32_MAX;
    uint32_t batchIndex=0;std::array<uint32_t,2>* range=nullptr;
    void bindFx(std::span<uint8_t> entry,uint32_t flags)override {
        if(entry.data()!=first.data()||flags!=casterInputFlags)std::abort();
        tse::msm2BindCasterFx({entry,fxMaterial,fxFirstBuffer,fxSecondBuffer,fxMode,fxValue},flags,fxExtended,*this);
    }
    bool aligned()override {order.push_back(13);return casterAligned;}
    std::span<uint8_t> uniform(uint32_t bytes,uint32_t slot,uint32_t flags,uint32_t stages)override {
        if(stages!=2)std::abort();
        if(slot==8) {
            if(!voxelBinding||bytes!=32||flags!=uint32_t(casterAligned?1:31))std::abort();
            order.push_back(20);return voxelUniform;
        }
        if(flags!=casterFlags)std::abort();
        if(slot==11) {
            if(bytes!=uint32_t(!zeroExtra&&fxExtended?0x180:0xc0))std::abort();order.push_back(18);return {portedFx.data(),bytes};
        }
        if(bytes!=casterCount*16||slot!=1)std::abort();
        if(range)batchBindMutation(first,batchIndex,*range);
        order.push_back(14);return output;
    }
    void raster(uint32_t index)override {
        selected.raster=index;order.push_back(16);
        if(mutateRaster) {
            uint64_t flags;std::memcpy(&flags,first.data()+0x28,8);flags=(flags&~(uint64_t(127)<<40))|(uint64_t(24)<<40);
            std::memcpy(first.data()+0x28,&flags,8);
        }
    }
    void cacheBlend(uint32_t index)override {cached=index;}
    void depth(uint32_t index,uint32_t reference)override {
        if(index!=1||reference!=255)std::abort();selectedDepth=index;order.push_back(19);
        if(mutateVoxelDepth)voxelMutate(first);
    }
    void blend(uint32_t index,const std::array<uint32_t,4>& factor,uint32_t mask)override {
        if(cached!=index||mask!=UINT32_MAX||factor!=std::array<uint32_t,4>{0x3f800000,0x3f800000,0x3f800000,0x3f800000})std::abort();
        selected.blend=index;order.push_back(17);
    }
};
struct FurVoxelServices final:tse::Msm2FurVoxelServices {
    std::span<const std::span<uint8_t>> entries;
    std::span<const uint8_t> fallback,descriptors;
    std::span<uint8_t> entry,output,voxelUniform;
    std::span<const uint8_t> capturedMaterial;
    uint32_t row=0;bool force=false,missingTable=false;
    size_t viewBytes=16,descriptorBytes=16;
    uint64_t materialCache=UINT64_MAX;
    std::array<uint32_t,2> range{};
    std::vector<uint32_t> order;
    std::vector<std::array<uint64_t,8>> views;
    std::vector<std::array<uint32_t,5>> draws;
    tse::Msm2VoxelPassGpu packet;
    tse::Msm2CasterState state;
    uint32_t cached=UINT32_MAX,depth=UINT32_MAX;
    template<class T>static T read(std::span<const uint8_t> source,size_t offset) {
        T value;std::memcpy(&value,source.data()+offset,sizeof value);return value;
    }
    void clearMaterial()override {materialCache=0;}
    void begin()override {if(materialCache)std::abort();order.push_back(24);}
    std::span<const uint8_t> material(uint64_t handle)override {
        if(std::find(batchMaterials.begin(),batchMaterials.end(),handle)==batchMaterials.end())std::abort();
        entry=entries[row++];capturedMaterial={reinterpret_cast<const uint8_t*>(handle),0x100};return capturedMaterial;
    }
    void select(std::span<const uint8_t> source)override {
        const auto graph=read<uint64_t>(source,0x40);
        zeroExtra=*reinterpret_cast<const uint8_t*>(graph+0xa7)==2;
        const auto base=read<uint64_t>(source,0x80),over=read<uint64_t>(source,0x88);
        packet=tse::msm2GraphlessVoxelPass({read<uint32_t>(source,0x68),force,
            {reinterpret_cast<const uint8_t*>(base),0x100},over?
                std::optional<std::span<const uint8_t>>{{reinterpret_cast<const uint8_t*>(over),0x100}}:std::nullopt,
            fallback,{casterVertex,voxelGeometry,casterPixel}});
        order.insert(order.end(),{10,11,22,0,12,1});texture(packet.textureView);
    }
    void baseMapPixel()override {packet.pixelState=voxelBaseMapPixel;order.insert(order.end(),{26,1});}
    bool bufferReady(uint64_t handle)override {
        if(std::find(batchBuffers.begin(),batchBuffers.end(),handle)==batchBuffers.end())std::abort();
        order.push_back(25);const bool ready=(batchCase+row)%3!=0;
        if(ready)batchReadyMutation(entry,row-1);return ready;
    }
    uint32_t bufferIndex(uint64_t handle)override {
        if(std::find(batchBuffers.begin(),batchBuffers.end(),handle)==batchBuffers.end())std::abort();
        return read<uint32_t>({reinterpret_cast<const uint8_t*>(handle),4},0);
    }
    std::span<const uint8_t> baseMapView(uint64_t handle)override {
        if(std::find(batchFurs.begin(),batchFurs.end(),handle)==batchFurs.end())std::abort();
        const auto bitmap=read<uint64_t>({reinterpret_cast<const uint8_t*>(handle),0x38},0x30);
        return {reinterpret_cast<const uint8_t*>(bitmap+0x40),viewBytes};
    }
    void texture(std::span<const uint8_t> view)override {
        if(view.empty()){order.push_back(27);return;}
        if(view.size()!=16)std::abort();order.push_back(21);
        views.push_back({packet.pipeline[0],packet.pipeline[1],packet.pipeline[2],packet.pipeline[3],packet.pipeline[4],
            packet.pixelState,read<uint64_t>(view,0),read<uint64_t>(view,8)});
    }
    void bind(std::span<const uint8_t> source,std::span<uint8_t> current)override {
        if(source.data()!=capturedMaterial.data()||current.data()!=entry.data())std::abort();
        const auto graph=read<uint64_t>(source,0x40);const uint8_t type=*reinterpret_cast<const uint8_t*>(graph+0xa7);
        CasterServices services;services.first=entry;services.output=output;services.voxelUniform=voxelUniform;
        services.batchIndex=row-1;services.range=&range;
        if(tse::msm2BindGraphlessVoxel({&entry,1},entry,source,type,0,force,services))std::abort();
        order.insert(order.end(),services.order.begin(),services.order.end());
        state=services.selected;cached=services.cached;depth=services.selectedDepth;
    }
    std::array<uint32_t,2> subsetRange()override {return range;}
    std::optional<std::span<const uint8_t>> subset(uint32_t index)override {
        if(missingTable){if(index)std::abort();return std::nullopt;}
        if(index>=8)std::abort();return descriptors.subspan(index*16,descriptorBytes);
    }
    void draw(uint32_t count,uint32_t instances,uint32_t firstIndex,int32_t baseVertex,uint32_t firstInstance)override {
        order.push_back(30);draws.push_back({count,instances,firstIndex,std::bit_cast<uint32_t>(baseVertex),firstInstance});
    }
    void flush()override {order.push_back(31);}
    void clearPass()override {order.push_back(28);}
    void end()override {packet.pipeline={};order.insert(order.end(),{29,10});}
};
MSABI const void* hullLookup(void* source,uint32_t index) {
    if(reinterpret_cast<uint64_t>(source)!=hullContext||index>=4)std::abort();
    uint64_t record,name;std::memcpy(&record,reinterpret_cast<void*>(hullTable+index*8),8);
    std::memcpy(&name,reinterpret_cast<void*>(record+16),8);
    selectedHull=reinterpret_cast<const char*>(name);selectedHull=selectedHull.substr(selectedHull.rfind('/')+1);
    calls.push_back(2);hullData=record;
    return missingHull?nullptr:reinterpret_cast<void*>(record);
}
MSABI void hullDescriptor(void* destination,const void* data,uint64_t owner,uint64_t flags,
                         uint64_t extra,uint64_t link) {
    if(owner!=0x5544||flags!=hullFlags||extra||link!=0x1234||
       std::memcmp(data,reinterpret_cast<void*>(hullData),16))std::abort();
    std::memcpy(destination,data,16);calls.push_back(3);
}
MSABI uint64_t hullProgram(void* source,void* cache,const void* descriptor) {
    if(reinterpret_cast<uint64_t>(source)!=hullContext||cache!=reinterpret_cast<void*>(hullOwner)||
       std::memcmp(descriptor,reinterpret_cast<void*>(hullData),16))std::abort();
    calls.push_back(4);return hullState;
}
MSABI void pipeline(void* source,const void* packet) {
    if(reinterpret_cast<uint64_t>(source)!=context)std::abort();
    if(!packet) {if(!voxelBatch)std::abort();batchEnding=true;actual.pipeline={};calls.push_back(29);return;}
    std::memcpy(actual.pipeline.data(),packet,40);calls.push_back(0);
}
MSABI void resource(void* source,uint32_t slot,uint32_t count,const void* view,uint32_t bytes) {
    if(reinterpret_cast<uint64_t>(source)!=context||count!=1||bytes!=16||
       (slot!=32&&slot!=33)||reinterpret_cast<uint64_t>(view)!=(slot==32?resource32:resource33))std::abort();
    actual.resourceMask|=1u<<(slot-32);calls.push_back(slot);
}
MSABI void pixel(void* source,uint64_t state,uint32_t a,uint32_t b) {
    if(reinterpret_cast<uint64_t>(source)!=device||a||b)std::abort();
    actual.pixelState=state;calls.push_back(1);
}
void jump(const pe::Image& image,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(image.va(rva));p[0]=0x48;p[1]=0xb8;
    const auto address=reinterpret_cast<uint64_t>(target);std::memcpy(p+2,&address,8);p[10]=0xff;p[11]=0xe0;
}
template<class T> void put(void* p,size_t offset,T value) {std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof(value));}
template<class T>T get(std::span<const uint8_t> source,size_t offset){T value;std::memcpy(&value,source.data()+offset,sizeof value);return value;}
std::span<uint8_t> readyNative;
uint32_t readyCase,readyProgress,readyThreshold,readyWaitCount;
std::array<uint64_t,4> readyFences{};
std::array<uint64_t,2> readyAllocations{};
uint64_t readyWaitOwner;
uint64_t readyCopyDevice;
size_t readyAliasCopies=0;
std::vector<tse::Msm2BufferCopyGpu> readyPackets;
void readyMutation(std::span<uint8_t> buffer,bool progress) {
    buffer[4]=(buffer[4]&~0x40u)|(readyCase%3==0?0x40u:0u);
    if(progress||readyCase%5)buffer[4]|=0x20;else buffer[4]&=~0x20u;
    if(readyCase%3==2)put(buffer.data(),8,readyAllocations[(readyCase/2)%2]);
    put(buffer.data(),0x10,get<uint32_t>(buffer,0x10)^0xa5712345u);
    put(buffer.data(),0x18,get<uint32_t>(buffer,0x18)+0x923489abu);
}
MSABI void readyWait(void* source,uint64_t fence,uint32_t count,uint64_t owner,uint64_t extra) {
    const auto slot=get<int16_t>(readyNative,0x2e);
    if(reinterpret_cast<uint64_t>(source)!=context||slot<0||fence!=readyFences[size_t(slot)]||count!=readyWaitCount||owner!=readyWaitOwner||extra)
        std::abort();
    calls.push_back(41);readyMutation(readyNative,false);
}
MSABI void readyAdvance() {
    calls.push_back(42);if(++readyProgress>=readyThreshold)readyMutation(readyNative,true);
}
MSABI void readyCopy(void* owner,uint64_t resource,uint32_t subresource,const uint32_t* box,uint64_t source,uint32_t rowPitch,uint32_t slicePitch) {
    if(reinterpret_cast<uint64_t>(owner)!=readyCopyDevice||!(readyNative[4]&0x40)||subresource||rowPitch||slicePitch)std::abort();
    readyAliasCopies+=get<uint64_t>(readyNative,8)==reinterpret_cast<uint64_t>(readyNative.data());
    tse::Msm2BufferCopyGpu packet{resource,source,{}};std::copy_n(box,6,packet.box.begin());readyPackets.push_back(packet);calls.push_back(44);
    if(readyCase%13==0)readyNative[4]&=~0x40u;
}
struct BufferReadyServices final:tse::Msm2BufferReadyServices {
    std::span<uint8_t> buffer;std::span<const uint8_t> registry;
    std::vector<uint32_t> order;std::vector<tse::Msm2BufferCopyGpu> packets;
    uint32_t progresses=0;size_t fenceCount=4,allocationBytes=8;
    tse::Msm2BufferWaitState waitState()override {return {{readyFences.data(),fenceCount},readyWaitCount,readyWaitOwner};}
    void wait(uint64_t fence,uint32_t count,uint64_t owner)override {
        const auto slot=get<int16_t>(buffer,0x2e);
        if(slot<0||fence!=readyFences[size_t(slot)]||count!=readyWaitCount||owner!=readyWaitOwner)std::abort();
        order.push_back(41);readyMutation(buffer,false);
    }
    void progress()override {order.push_back(42);if(++progresses>=readyThreshold)readyMutation(buffer,true);}
    std::span<const uint8_t> allocation(uint64_t handle)override {
        if(handle==reinterpret_cast<uint64_t>(readyNative.data()))return buffer.first(allocationBytes);
        if(std::find(readyAllocations.begin(),readyAllocations.end(),handle)==readyAllocations.end())std::abort();
        return {reinterpret_cast<const uint8_t*>(handle),allocationBytes};
    }
    void copy(uint32_t destination,int32_t source,uint32_t bytes)override {
        if(!(buffer[4]&0x40))std::abort();packets.push_back(tse::msm2BufferCopyGpu(registry,destination,source,bytes));order.push_back(44);
        if(readyCase%13==0)buffer[4]&=~0x40u;
    }
};
}
int main() {
    const auto image=pe::map(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    jump(image,0x2c64e90,reinterpret_cast<void*>(&pipeline));
    jump(image,0x2c654d0,reinterpret_cast<void*>(&resource));
    std::array<uint64_t,44> vtable{};vtable[9]=reinterpret_cast<uint64_t>(&pixel);
    const uint64_t object=reinterpret_cast<uint64_t>(vtable.data());device=reinterpret_cast<uint64_t>(&object);
    context=image.va(0xc0bc770);resource32=image.va(0x9f92dd0);resource33=image.va(0x9f938d0);
    put(reinterpret_cast<void*>(context),0,device);put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,uint8_t(0));
    using Run=float(MSABI*)(uint32_t,uint32_t,const void*,uint32_t);
    const auto run=reinterpret_cast<Run>(image.va(0x2ae8830));
    std::array<uint8_t,0xb0> graph{};
    std::array<std::array<uint32_t,0x280/4>,8> passes{};
    put(graph.data(),0x40,reinterpret_cast<uint64_t>(passes.data()));
    std::mt19937 rng(0x2ae8830);size_t checks=0,differences=0,bindings=0,clamped=0,debug=0,displaced=0;
    for(uint32_t n=0;n<200000;++n) {
        for(auto& pass:passes)for(auto& word:pass)word=rng();
        const uint8_t count=uint8_t(1+rng()%passes.size());put(graph.data(),0xa6,count);
        const uint32_t index=n%5==0?UINT32_MAX:rng()%12,mode=n%7==0?27:rng()%50;
        put(reinterpret_cast<void*>(image.va(0xc0b177c)),0,mode);
        actual={};calls.clear();actual.displacementBits=std::bit_cast<uint32_t>(run(rng(),4,graph.data(),index));
        const std::span<const uint8_t> source(reinterpret_cast<const uint8_t*>(passes.data()),size_t(count)*0x280);
        const auto expected=tse::msm2ShadowPassGpu(source,index,mode);
        const auto* a=reinterpret_cast<const uint8_t*>(&actual);const auto* e=reinterpret_cast<const uint8_t*>(&expected);
        static_assert(sizeof(actual)==56);
        for(size_t off=0;off<sizeof(actual);off+=4) {
            uint32_t aw,ew;std::memcpy(&aw,a+off,4);std::memcpy(&ew,e+off,4);++checks;
            if(aw==ew)continue;
            if(differences++<12)std::printf("shadow pass%u index%u mode%u +%zx: %08x/%08x\n",count,index,mode,off,aw,ew);
        }
        std::vector<uint32_t> expectedCalls;
        if(expected.resourceMask&1)expectedCalls.push_back(32);
        if(expected.resourceMask&2)expectedCalls.push_back(33);
        expectedCalls.push_back(0);expectedCalls.push_back(1);
        ++checks;differences+=calls!=expectedCalls;bindings+=calls.size();
        clamped+=index>=count;debug+=mode==27;displaced+=expected.pipeline[4]!=(uint64_t(4)<<32);
    }
    size_t rejected=0;
    for(const size_t bytes:{size_t(0),size_t(0x27f),size_t(0x280*256)}) {
        std::vector<uint8_t> invalid(bytes);
        try {tse::msm2ShadowPassGpu(invalid,0,0);}catch(const std::invalid_argument&) {++rejected;}
    }
    differences+=rejected!=3;
    std::printf("native material shadow:200000 cases/%zu checks/%zu differences,%zu ordered bindings,%zu clamped,%zu debug,%zu displaced,guards%zu/3\n%s\n",
                checks,differences,bindings,clamped,debug,displaced,rejected,differences?"FAIL":"PASS");
    std::fflush(stdout);
    // Execute the installed static initializers to populate the actual HS table,
    // then run the original full selection helper with terminal GPU services only.
    using Initialize=void(MSABI*)();
    put(reinterpret_cast<void*>(image.va(0xc0b95b0)),0,uint32_t(0));
    for(const uint32_t rva:{0x271b70u,0x271ba0u,0x271bd0u,0x271c00u})
        reinterpret_cast<Initialize>(image.va(rva))();
    hullContext=image.va(0x9f68d40);hullTable=image.va(0xc0b95b8);hullOwner=0x2af0380;
    jump(image,0x2caee10,reinterpret_cast<void*>(&hullLookup));
    jump(image,0x2cae2b0,reinterpret_cast<void*>(&hullDescriptor));
    jump(image,0x2cae600,reinterpret_cast<void*>(&hullProgram));
    using Hull=void(MSABI*)(void*,void*,uint64_t,uint64_t,uint64_t);
    const auto hull=reinterpret_cast<Hull>(image.va(0x2af0380));
    size_t hullChecks=0,hullDifferences=0,noWrite=0,missing=0;
    for(uint32_t n=0;n<200000;++n) {
        std::array<uint64_t,3> output{};for(auto& word:output)word=(uint64_t(rng())<<32)|rng();
        const auto prior=output;hullFlags=(uint64_t(rng())<<32)|rng();hullState=(uint64_t(rng())<<32)|rng();
        missingHull=n%9==0;selectedHull={};calls.clear();
        hull(reinterpret_cast<void*>(hullOwner),output.data(),0x5544,hullFlags,0x1234);
        const auto expected=msm2::programs::GraphHullProgramName(hullFlags);
        ++hullChecks;hullDifferences+=selectedHull!=expected;
        if(expected.empty()||missingHull) {
            hullChecks+=3;hullDifferences+=output!=prior;noWrite+=expected.empty();missing+=!expected.empty();
            ++hullChecks;hullDifferences+=calls!=(expected.empty()?std::vector<uint32_t>{}:std::vector<uint32_t>{2});
        }else {
            hullChecks+=3;hullDifferences+=output!=std::array<uint64_t,3>{hullState,0,0};
            ++hullChecks;hullDifferences+=calls!=std::vector<uint32_t>{2,3,4};
        }
    }
    std::printf("native hull selection:200000 cases/%zu checks/%zu differences,%zu no-write/%zu missing-program preserves\n%s\n",
                hullChecks,hullDifferences,noWrite,missing,hullDifferences?"FAIL":"PASS");
    differences+=hullDifferences;
    // Whole2ae81c0, actual pass4: installed static table registrations and native
    // material/force/texture guards execute; only terminal graphics services adapt.
    casterImage=&image;
    put(reinterpret_cast<void*>(image.va(0xc0bbc10)),0,uint32_t(9));
    put(reinterpret_cast<void*>(image.va(0xc0b9620)),0,uint32_t(13));
    reinterpret_cast<Initialize>(image.va(0x277390))();
    reinterpret_cast<Initialize>(image.va(0x274d20))();
    jump(image,0x2ae2010,reinterpret_cast<void*>(&casterReset));
    jump(image,0x2caed70,reinterpret_cast<void*>(&casterVertexState));
    jump(image,0x2caec90,reinterpret_cast<void*>(&casterPixelState));
    using CasterPass=float(MSABI*)(const void*,uint32_t,uint32_t,uint32_t);
    const auto casterPass=reinterpret_cast<CasterPass>(image.va(0x2ae81c0));
    std::array<uint8_t,0x100> material{},texture{},overrideTexture{};
    size_t casterChecks=0,casterDifferences=0,forced=0;
    for(uint32_t n=0;n<200000;++n) {
        for(auto& byte:material)byte=uint8_t(rng());
        uint32_t runtime=rng();const bool force=n%3==0;if(!force)runtime&=~0x80u;
        put(material.data(),0x68,runtime);
        put(material.data(),0x80,reinterpret_cast<uint64_t>(texture.data()));
        put(material.data(),0x88,n%2?reinterpret_cast<uint64_t>(overrideTexture.data()):uint64_t(0));
        put(texture.data(),0x80,uint16_t(rng()));put(overrideTexture.data(),0x80,uint16_t(rng()));
        put(reinterpret_cast<void*>(image.va(0xc0b12ba)),0,uint8_t(force));
        const uint8_t active=uint8_t(n%8);put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,active);
        put(reinterpret_cast<void*>(context),8*active,device);
        casterVertex=(uint64_t(rng())<<32)|rng();casterPixel=(uint64_t(rng())<<32)|rng();
        actual={};calls.clear();actual.displacementBits=std::bit_cast<uint32_t>(casterPass(material.data(),4,rng(),rng()));
        const auto expected=tse::msm2GraphlessCasterPass(runtime,force,casterVertex,casterPixel);
        for(size_t off=0;off<sizeof(actual);off+=4) {
            uint32_t aw,ew;std::memcpy(&aw,reinterpret_cast<const uint8_t*>(&actual)+off,4);
            std::memcpy(&ew,reinterpret_cast<const uint8_t*>(&expected)+off,4);++casterChecks;
            if(aw!=ew&&casterDifferences++<12)std::printf("graphless caster +%zx:%08x/%08x\n",off,aw,ew);
        }
        ++casterChecks;casterDifferences+=calls!=std::vector<uint32_t>{10,11,0,12,1};forced+=force;
    }
    bool rejectedReady=false;try {tse::msm2GraphlessCasterPass(0x80,false,0,0);}
    catch(const std::invalid_argument&) {rejectedReady=true;}
    casterDifferences+=!rejectedReady;
    std::printf("native graphless caster:200000 whole selections/%zu checks/%zu differences,%zu forced defaults,guard%u/1\n%s\n",
                casterChecks,casterDifferences,forced,unsigned(rejectedReady),casterDifferences?"FAIL":"PASS");
    differences+=casterDifferences;std::fflush(stdout);
    // Whole2ae81c0 graphless pass3, including original registrations and actual
    // material override/base/default texture selection. Device lookups stay terminal.
    put(reinterpret_cast<void*>(image.va(0xc0b9560)),0,uint32_t(0));
    for(uint32_t rva:{0x276df0u,0x271a80u,0x2731c0u})reinterpret_cast<Initialize>(image.va(rva))();
    jump(image,0x2caebb0,reinterpret_cast<void*>(&voxelGeometryState));
    jump(image,0x2c65a60,reinterpret_cast<void*>(&voxelTexture));
    selectingVoxel=true;
    std::span<uint8_t> defaultTexture(reinterpret_cast<uint8_t*>(image.va(0x9f93e80)),0x90);
    size_t voxelPassChecks=0,voxelPassDifferences=0,defaultViews=0,overrideViews=0,baseViews=0,viewAliases=0;
    for(uint32_t n=0;n<200000;++n) {
        for(auto source:{std::span<uint8_t>(material),std::span<uint8_t>(texture),std::span<uint8_t>(overrideTexture),defaultTexture})
            for(auto& byte:source)byte=uint8_t(rng());
        uint32_t runtime=rng();const bool force=n%3==0;if(!force)runtime&=~0x80u;
        put(material.data(),0x68,runtime);put(reinterpret_cast<void*>(image.va(0xc0b12ba)),0,uint8_t(force));
        const bool hasOverride=n%3!=0,alias=hasOverride&&n%5==0;viewAliases+=alias;
        auto* overrideSource=alias?texture.data():overrideTexture.data();
        put(material.data(),0x80,reinterpret_cast<uint64_t>(texture.data()));
        put(material.data(),0x88,hasOverride?reinterpret_cast<uint64_t>(overrideSource):0);
        put(texture.data(),0x80,uint16_t(rng()));put(overrideSource,0x80,uint16_t(rng()));
        const uint8_t active=uint8_t(n%8);put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,active);
        put(reinterpret_cast<void*>(context),8*active,device);
        casterVertex=(uint64_t(rng())<<32)|rng();voxelGeometry=(uint64_t(rng())<<32)|rng();casterPixel=(uint64_t(rng())<<32)|rng();
        const tse::Msm2VoxelPassInput input{runtime,force,texture,
            hasOverride?std::optional<std::span<const uint8_t>>{std::span<const uint8_t>(overrideSource,overrideTexture.size())}:std::nullopt,
            defaultTexture,{casterVertex,voxelGeometry,casterPixel}};
        const auto expected=tse::msm2GraphlessVoxelPass(input);
        const auto beforeMaterial=material,beforeTexture=texture,beforeOverride=overrideTexture;
        std::array<uint8_t,0x90> beforeDefault;std::copy(defaultTexture.begin(),defaultTexture.end(),beforeDefault.begin());
        actual={};calls.clear();voxelSelectedView=0;voxelBoundView={};
        const auto returned=std::bit_cast<uint32_t>(casterPass(material.data(),3,rng(),rng()));
        for(size_t i=0;i<expected.pipeline.size();++i) {
            const auto a=std::bit_cast<std::array<uint32_t,2>>(actual.pipeline[i]);
            const auto e=std::bit_cast<std::array<uint32_t,2>>(expected.pipeline[i]);
            for(size_t j=0;j<2;++j){++voxelPassChecks;voxelPassDifferences+=a[j]!=e[j];}
        }
        const auto a=std::bit_cast<std::array<uint32_t,2>>(actual.pixelState);
        const auto e=std::bit_cast<std::array<uint32_t,2>>(expected.pixelState);
        for(size_t j=0;j<2;++j){++voxelPassChecks;voxelPassDifferences+=a[j]!=e[j];}
        voxelPassChecks+=4;voxelPassDifferences+=returned||
            voxelSelectedView!=reinterpret_cast<uint64_t>(expected.textureView.data())||expected.textureView.size()!=16||
            calls!=std::vector<uint32_t>{10,11,22,0,12,1,21};
        for(size_t i=0;i<4;++i) {
            uint32_t word;std::memcpy(&word,expected.textureView.data()+4*i,4);++voxelPassChecks;
            voxelPassDifferences+=word!=voxelBoundView[i];
        }
        auto unchanged=[&](std::span<const uint8_t> now,std::span<const uint8_t> prior) {
            for(size_t i=0;i<now.size();i+=4){++voxelPassChecks;voxelPassDifferences+=std::memcmp(now.data()+i,prior.data()+i,4)!=0;}
        };
        unchanged(material,beforeMaterial);unchanged(texture,beforeTexture);unchanged(overrideTexture,beforeOverride);unchanged(defaultTexture,beforeDefault);
        if(expected.textureView.data()==defaultTexture.data()+0x40)++defaultViews;
        else if(hasOverride)++overrideViews;else ++baseViews;
    }
    selectingVoxel=false;
    size_t voxelPassGuards=0;
    const auto rejectPass=[&](auto input){try{tse::msm2GraphlessVoxelPass(input);}catch(const std::invalid_argument&){++voxelPassGuards;}};
    put(texture.data(),0x80,uint16_t(0x10));
    tse::Msm2VoxelPassInput invalidPass{0x80,false,texture,std::nullopt,defaultTexture,{1,2,3}};
    rejectPass(invalidPass);invalidPass.runtimeFlags=0;
    auto shortPass=invalidPass;shortPass.primaryTexture={texture.data(),0x81};rejectPass(shortPass);
    shortPass=invalidPass;shortPass.overrideTexture=std::span<const uint8_t>{};rejectPass(shortPass);
    put(texture.data(),0x80,uint16_t(0));shortPass=invalidPass;shortPass.defaultTexture={defaultTexture.data(),0x4f};rejectPass(shortPass);
    voxelPassDifferences+=voxelPassGuards!=4||!baseViews||!overrideViews||!defaultViews||!viewAliases;
    std::printf("native voxel program/texture:200000 whole2ae81c0 roots/%zu packet+source+order checks/%zu differences;"
                "%zu base/%zu override/%zu default/%zu source aliases;guards%zu/4\n%s\n",
        voxelPassChecks,voxelPassDifferences,baseViews,overrideViews,defaultViews,viewAliases,voxelPassGuards,voxelPassDifferences?"FAIL":"PASS");
    differences+=voxelPassDifferences;std::fflush(stdout);
    // Whole2ae7db0 pass4, preserving allocator ordering and each ordered source
    // bit-write/load/store, including overlapping entries and output.
    jump(image,0x2ccb440,reinterpret_cast<void*>(&casterAlignment));
    jump(image,0x2cc0e60,reinterpret_cast<void*>(&casterAllocate));
    using Entries=void(MSABI*)(const void*,uint32_t,void* const*,uint32_t,uint32_t);
    const auto entryWriter=reinterpret_cast<Entries>(image.va(0x2ae7db0));
    using Bind=uint64_t(MSABI*)(const void*,uint32_t,uint32_t,void* const*,uint32_t);
    const auto binder=reinterpret_cast<Bind>(image.va(0x2ae8f20));
    vtable[43]=reinterpret_cast<uint64_t>(&casterRaster);vtable[35]=reinterpret_cast<uint64_t>(&casterBlend);
    vtable[36]=reinterpret_cast<uint64_t>(&casterDepth);
    put(reinterpret_cast<void*>(image.va(0xc0b3ad8)),0,uint64_t(3001));
    for(uint32_t i=0;i<24;++i)put(reinterpret_cast<void*>(image.va(0xc0b3940)),8*i,uint64_t(1000+i));
    for(uint32_t i=0;i<25;++i)put(reinterpret_cast<void*>(image.va(0xc0b3a00)),8*i,uint64_t(2000+i));
    alignas(16)std::array<uint8_t,1024> nativeStorage{},portStorage{};
    alignas(16)std::array<uint8_t,32> nativeVoxel{},portedVoxel{};
    std::array<void*,8> nativeEntries{};std::array<std::span<uint8_t>,8> portEntries{};
    std::array<uint8_t,0xb0> entryGraph{};put(material.data(),0x40,reinterpret_cast<uint64_t>(entryGraph.data()));
    fxMaterial=material;
    std::array<uint32_t,2> viewIds{};
    size_t entryChecks=0,entryDifferences=0,zero=0,aliases=0,type5=0,aligned=0,stateChecks=0,special=0,fxChecks=0,fxViews=0,fxAliases=0,fxCalls=0,clearCalls=0,skipFx=0,rereads=0;
    size_t voxelChecks=0,voxelAliases=0,voxelSnapshots=0;
    for(const unsigned binding:{0u,1u,2u})
    for(uint32_t n=0;n<200000;++n) {
        const bool withState=binding==1,withVoxel=binding==2;voxelBinding=withVoxel;
        for(auto& byte:nativeStorage)byte=uint8_t(rng());portStorage=nativeStorage;
        casterCount=withState?1+n%8:n%9;const uint8_t type=n%7==0?2:n%4==0?5:uint8_t(rng());put(entryGraph.data(),0xa7,type);
        const size_t outputOffset=16*(rng()%20);casterOutput=reinterpret_cast<uint64_t>(nativeStorage.data()+outputOffset);
        for(size_t i=0;i<std::max(casterCount,1u);++i) {
            const size_t offset=16*(rng()%(i?64:36));nativeEntries[i]=nativeStorage.data()+offset;
            portEntries[i]={portStorage.data()+offset,i?16u:0x1bcu};
            aliases+=offset>=outputOffset&&offset<outputOffset+casterCount*16;
        }
        const uint32_t flags=binding?0x11:rng();casterInputFlags=flags;casterAligned=n%2;
        casterFlags=casterAligned&&(flags&31)?(flags&0xffffffe1u)|1:flags;
        const bool force=n%3==0;const uint32_t mode=n%7==0?41:n%3==0?56:rng()%60;
        fxMode=mode;fxValue=rng();fxExtended=n%3;
        const uint32_t entryMode=n%19==0?UINT32_MAX:n%9;
        const bool writesFx=entryMode>=2&&entryMode<=5;zeroExtra=entryMode<=1&&type==2;
        fxCalls+=writesFx;clearCalls+=zeroExtra;skipFx+=!writesFx&&!zeroExtra;
        put(reinterpret_cast<void*>(image.va(0xc0b177c)),0,mode);
        put(reinterpret_cast<void*>(image.va(0xc1444cc)),0,fxValue);
        put(reinterpret_cast<void*>(image.va(0xc0afca0)),0,uint8_t(fxExtended));
        for(auto& byte:nativeFx)byte=uint8_t(rng());portedFx=nativeFx;
        for(auto& id:viewIds)id=rng();
        const bool extra=n%3!=0,aliased=n%4==0;const size_t firstOffset=4*(rng()%96),secondOffset=4*(rng()%96);
        put(nativeEntries[0],0x88,uint64_t(extra));
        put(nativeEntries[0],0x78,reinterpret_cast<uint64_t>(aliased?nativeFx.data()+firstOffset:reinterpret_cast<uint8_t*>(&viewIds[0])));
        put(nativeEntries[0],0x80,reinterpret_cast<uint64_t>(aliased?nativeFx.data()+secondOffset:reinterpret_cast<uint8_t*>(&viewIds[1])));
        std::memcpy(portEntries[0].data()+0x78,reinterpret_cast<uint8_t*>(nativeEntries[0])+0x78,24);
        if(n%13==0)put(nativeEntries[0],0x1b8,uint32_t(0)),put(portEntries[0].data(),0x1b8,uint32_t(0));
        fxFirstBuffer={aliased?portedFx.data()+firstOffset:reinterpret_cast<uint8_t*>(&viewIds[0]),4};
        fxSecondBuffer={aliased?portedFx.data()+secondOffset:reinterpret_cast<uint8_t*>(&viewIds[1]),4};
        fxViews+=writesFx&&extra;fxAliases+=writesFx&&extra&&aliased;
        if(binding) {
            uint64_t sourceFlags=(uint64_t(rng())<<32)|rng();sourceFlags&=~(uint64_t(127)<<40);
            sourceFlags|=uint64_t(n%2?24:rng()%24)<<40;
            put(nativeEntries[0],0x28,sourceFlags);std::memcpy(portEntries[0].data()+0x28,&sourceFlags,8);
            put(material.data(),0x60,(uint64_t(rng())<<32)|rng());
            put(reinterpret_cast<void*>(image.va(0xc0b15fe)),0,uint8_t(force));
            put(reinterpret_cast<void*>(image.va(0xc0b177c)),0,mode);special+=withState&&((sourceFlags>>40)&127)==24;
            const bool forceDefault=n%5==0;uint32_t runtime=rng();if(!forceDefault)runtime&=~0x80u;
            put(material.data(),0x68,runtime);put(reinterpret_cast<void*>(image.va(0xc0b12ba)),0,uint8_t(forceDefault));
        }
        mutateRaster=withState&&n%17==0;nativeFirstEntry=reinterpret_cast<uint8_t*>(nativeEntries[0]);rereads+=mutateRaster;
        mutateVoxelDepth=withVoxel&&n%11==0;voxelSnapshots+=mutateVoxelDepth;
        if(withVoxel)for(auto& byte:nativeVoxel)byte=uint8_t(rng());portedVoxel=nativeVoxel;
        const bool voxelAlias=withVoxel&&n%3!=2;const size_t voxelOffset=n%3==0?0:32;
        voxelAliases+=voxelAlias;
        voxelOutput=reinterpret_cast<uint64_t>(voxelAlias?nativeFirstEntry+voxelOffset:nativeVoxel.data());
        auto expectedState=withState?tse::msm2CasterState(portEntries[0],material,force,mode):tse::Msm2CasterState{};
        if(mutateRaster) {
            std::array<uint8_t,0x35> predicted;std::copy_n(portEntries[0].data(),predicted.size(),predicted.begin());
            uint64_t flags;std::memcpy(&flags,predicted.data()+0x28,8);flags=(flags&~(uint64_t(127)<<40))|(uint64_t(24)<<40);
            put(predicted.data(),0x28,flags);expectedState.blend=tse::msm2CasterState(predicted,material,force,mode).blend;
        }
        calls.clear();casterState={};voxelDepth=UINT32_MAX;uint64_t actualReturn=0;
        if(binding)actualReturn=binder(material.data(),withVoxel?3:4,entryMode,nativeEntries.data(),casterCount);
        else entryWriter(material.data(),entryMode,nativeEntries.data(),casterCount,flags);
        CasterServices services;services.first=portEntries[0];services.output={portStorage.data()+outputOffset,casterCount*16};
        services.voxelUniform={voxelAlias?portEntries[0].data()+voxelOffset:portedVoxel.data(),32};
        if(withVoxel) {
            const auto result=tse::msm2BindGraphlessVoxel({portEntries.data(),casterCount},portEntries[0],material,type,entryMode,n%5==0,services);
            ++voxelChecks;entryDifferences+=result!=actualReturn;
        }else if(withState) {
            const auto result=tse::msm2BindGraphlessCaster({portEntries.data(),casterCount},portEntries[0],material,type,entryMode,n%5==0,force,mode,services);
            ++stateChecks;entryDifferences+=result!=actualReturn;
        }else tse::msm2BindCasterEntries({portEntries.data(),casterCount},portEntries[0],type,flags,services,entryMode);
        entryChecks+=2;entryDifferences+=calls!=services.order;
        std::vector<uint32_t> expectedOrder;if(withState)expectedOrder={16,17};
        if(withVoxel)expectedOrder={19,17,16,13,20};
        if(writesFx||zeroExtra)expectedOrder.insert(expectedOrder.end(),{13,18});expectedOrder.insert(expectedOrder.end(),{13,14});
        entryDifferences+=calls!=expectedOrder;
        if(withState) {
            uint32_t cache;std::memcpy(&cache,reinterpret_cast<void*>(image.va(0xc0bc790)),4);stateChecks+=3;
            entryDifferences+=casterState.raster!=expectedState.raster||casterState.blend!=expectedState.blend||cache!=expectedState.blend;
            stateChecks+=2;entryDifferences+=services.selected.raster!=casterState.raster||services.selected.blend!=casterState.blend;
        }
        if(withVoxel) {
            uint32_t cache;std::memcpy(&cache,reinterpret_cast<void*>(image.va(0xc0bc790)),4);
            voxelChecks+=6+2+(nativeStorage.size()+nativeFx.size())/4;
            entryDifferences+=voxelDepth!=1||services.selectedDepth!=voxelDepth||cache!=12||
                casterState.blend!=12||services.selected.blend!=casterState.blend||services.selected.raster!=casterState.raster;
            for(size_t off=0;off<32;off+=4) {
                uint32_t aw,ew;std::memcpy(&aw,nativeVoxel.data()+off,4);std::memcpy(&ew,portedVoxel.data()+off,4);
                ++voxelChecks;if(aw!=ew&&entryDifferences++<12)std::printf("voxel material n%u +%zx:%08x/%08x\n",n,off,aw,ew);
            }
        }
        for(size_t off=0;off<nativeStorage.size();off+=4) {
            uint32_t aw,ew;std::memcpy(&aw,nativeStorage.data()+off,4);std::memcpy(&ew,portStorage.data()+off,4);
            ++entryChecks;if(aw!=ew&&entryDifferences++<12)std::printf("caster entries n%u +%zx:%08x/%08x\n",n,off,aw,ew);
        }
        for(size_t off=0;off<nativeFx.size();off+=4) {
            uint32_t aw,ew;std::memcpy(&aw,nativeFx.data()+off,4);std::memcpy(&ew,portedFx.data()+off,4);
            ++fxChecks;if(aw!=ew&&entryDifferences++<12)std::printf("caster Fx n%u +%zx:%08x/%08x\n",n,off,aw,ew);
        }
        zero+=!casterCount;type5+=type==5;aligned+=casterAligned&&(flags&31);
    }
    size_t entryGuards=0;const auto before=portStorage;
    std::array<std::span<uint8_t>,1> malformed{{{portStorage.data(),15}}};
    try {tse::msm2CasterEntries(portStorage,malformed,5,1,true);}catch(const std::invalid_argument&) {++entryGuards;}
    malformed[0]={portStorage.data(),16};
    try {tse::msm2CasterEntries({portStorage.data(),15},malformed,5,1,true);}catch(const std::invalid_argument&) {++entryGuards;}
    entryDifferences+=entryGuards!=2||portStorage!=before;
    const auto fxPrior=portedFx;size_t fxGuards=0;
    tse::Msm2CasterFxInput malformedFx{{nativeStorage.data(),0x1bc},material,fxFirstBuffer,fxSecondBuffer,0,0};
    auto rejectFx=[&](auto input,std::span<uint8_t> output){try{tse::msm2CasterFx(output,input);}
        catch(const std::invalid_argument&){++fxGuards;}};
    rejectFx(malformedFx,{portedFx.data(),0xbf});
    auto shortFx=malformedFx;shortFx.firstEntry={nativeStorage.data(),0x1bb};rejectFx(shortFx,portedFx);
    shortFx=malformedFx;shortFx.material={material.data(),0x77};rejectFx(shortFx,portedFx);
    put(nativeStorage.data(),0x88,uint64_t(1));malformedFx.firstBuffer={};rejectFx(malformedFx,portedFx);
    entryDifferences+=fxGuards!=4||portedFx!=fxPrior;
    CasterServices rejectedServices;size_t bindGuards=0;
    put(material.data(),0x68,uint32_t(0x80));
    try {tse::msm2BindGraphlessCaster({},portEntries[0],material,0,0,false,false,0,rejectedServices);}
    catch(const std::invalid_argument&) {++bindGuards;}
    try {tse::msm2BindGraphlessCaster({},portEntries[0],{material.data(),0x6b},0,0,true,false,0,rejectedServices);}
    catch(const std::invalid_argument&) {++bindGuards;}
    entryDifferences+=bindGuards!=2||!rejectedServices.order.empty();
    size_t voxelGuards=0;CasterServices rejectedVoxel;
    const auto rejectVoxel=[&](auto operation) {try{operation();}catch(const std::invalid_argument&){++voxelGuards;}};
    rejectVoxel([&]{tse::msm2BindGraphlessVoxel({},portEntries[0],{material.data(),0x6b},0,0,true,rejectedVoxel);});
    rejectVoxel([&]{tse::msm2BindGraphlessVoxel({},portEntries[0],material,0,0,false,rejectedVoxel);});
    rejectVoxel([&]{tse::msm2BindVoxelMaterial({},portEntries[0].first(0x2f),0,0,0x11,rejectedVoxel);});
    malformed[0]={portEntries[0].data(),15};
    rejectVoxel([&]{tse::msm2BindVoxelMaterial(malformed,portEntries[0],0,0,0x11,rejectedVoxel);});
    malformed[0]={portStorage.data(),16};
    rejectVoxel([&]{tse::msm2BindVoxelMaterial(malformed,{portStorage.data()+16,0x30},0,0,0x11,rejectedVoxel);});
    entryDifferences+=voxelGuards!=5||!rejectedVoxel.order.empty();
    const auto voxelPrior=portedVoxel;rejectedVoxel.voxelUniform={portedVoxel.data(),31};
    rejectVoxel([&]{tse::msm2BindVoxelMaterial({},portEntries[0],0,0,0x11,rejectedVoxel);});
    entryDifferences+=voxelGuards!=6||portedVoxel!=voxelPrior||rejectedVoxel.order!=std::vector<uint32_t>{19,17,16,13,20};
    std::printf("native ModelCaster entries:600000 retained cases/%zu words+order+flag checks/%zu differences,%zu zero/%zu aliases/%zu type5/%zu aligned,guards%zu/2\n%s\n",
                entryChecks,entryDifferences,zero,aliases,type5,aligned,entryGuards,entryDifferences?"FAIL":"PASS");
    std::printf("native graphless binding:200000 whole2ae8f20 roots/%zu state+cache+result checks,%zu special24/%zu post-raster rereads;entry modes clear%zu/Fx%zu/skip%zu\n",stateChecks,special,rereads,clearCalls,fxCalls,skipFx);
    std::printf("native graphless binding guards:%zu/2, no service calls\n",bindGuards);
    std::printf("native caster Fx/clear:600000 composed cases/%zu retained words,%zu views/%zu buffer aliases,guards%zu/4\n",fxChecks,fxViews,fxAliases,fxGuards);
    std::printf("native voxel binding:200000 whole2ae8f20(pass3) roots/%zu storage+state+cache+order+uniform checks,%zu uniform aliases/%zu pre-callback snapshots,guards%zu/6\n",voxelChecks,voxelAliases,voxelSnapshots,voxelGuards);
    differences+=entryDifferences;
    // Whole2b08dc0 composes the original selectors/binder. Only required streaming
    // readiness and terminal GPU operations adapt; callbacks deliberately change
    // buffer owners/material fields and late subset state to test native ordering.
    reinterpret_cast<Initialize>(image.va(0x271d80))();
    jump(image,0x2cc5990,reinterpret_cast<void*>(&batchBegin));
    std::array<uint8_t,12> bufferReadyCode;std::memcpy(bufferReadyCode.data(),reinterpret_cast<void*>(image.va(0x2b3e450)),12);
    jump(image,0x2b3e450,reinterpret_cast<void*>(&batchBufferReady));
    jump(image,0x2c64680,reinterpret_cast<void*>(&batchFlush));
    jump(image,0x29785f0,reinterpret_cast<void*>(&batchClear));
    vtable[20]=reinterpret_cast<uint64_t>(&batchDraw);
    using VoxelBatch=void(MSABI*)(const void*,int32_t);
    const auto batch=reinterpret_cast<VoxelBatch>(image.va(0x2b08dc0));
    std::array<std::array<uint8_t,0x100>,3> batchMaterial{},batchGraph{},batchTexture{},batchOverride{},furTexture{};
    std::array<std::array<uint8_t,0x38>,3> fur{};
    std::array<std::array<uint8_t,0x1bc>,8> batchNative{},batchPort{};
    std::array<std::array<uint32_t,4>,8> buffers{},subsets{};
    alignas(16)std::array<uint8_t,16> batchNativeUniform{},batchPortUniform{};
    std::array<uint64_t,16> list{};
    std::array<std::span<uint8_t>,8> portableList{};
    batchList=list;voxelBatch=true;selectingVoxel=true;voxelBinding=true;mutateRaster=false;
    casterCount=1;casterInputFlags=0x11;
    size_t batchChecks=0,batchDifferences=0,batchEntries=0,batchDrawCount=0,batchEmpty=0,batchRepeats=0,batchReadyCalls=0,batchLate=0,batchNoTable=0;
    for(uint32_t n=0;n<100000;++n) {
        batchCase=n;batchRow=0;batchEnding=false;
        const bool force=n%3==0,missingTable=n%17==0;casterAligned=n%2;casterFlags=casterAligned?1:0x11;
        mutateVoxelDepth=n%11==0;
        for(size_t j=0;j<3;++j) {
            for(auto source:{std::span<uint8_t>(batchMaterial[j]),std::span<uint8_t>(batchGraph[j]),std::span<uint8_t>(batchTexture[j]),
                std::span<uint8_t>(batchOverride[j]),std::span<uint8_t>(furTexture[j]),std::span<uint8_t>(fur[j])})
                for(auto& byte:source)byte=uint8_t(rng());
            put(batchGraph[j].data(),0xa7,uint8_t(j==0?2:j==1?5:0));
            uint32_t runtime=rng();if(!force)runtime&=~0x80u;put(batchMaterial[j].data(),0x68,runtime);
            put(batchMaterial[j].data(),0x40,reinterpret_cast<uint64_t>(batchGraph[j].data()));
            put(batchMaterial[j].data(),0x80,reinterpret_cast<uint64_t>(batchTexture[j].data()));
            put(batchMaterial[j].data(),0x88,n%3?reinterpret_cast<uint64_t>(n%5?batchOverride[j].data():batchTexture[j].data()):uint64_t(0));
            put(fur[j].data(),0x30,reinterpret_cast<uint64_t>(furTexture[j].data()));
            batchMaterials[j]=reinterpret_cast<uint64_t>(batchMaterial[j].data());batchFurs[j]=reinterpret_cast<uint64_t>(fur[j].data());
        }
        for(size_t j=0;j<8;++j) {
            for(auto& word:buffers[j])word=rng();buffers[j][0]=(missingTable?0:uint32_t(j))|(rng()&0xfffc0000u);
            batchBuffers[j]=reinterpret_cast<uint64_t>(buffers[j].data());
            for(auto& word:subsets[j])word=rng();if(n%10==0)subsets[j][0]=0;
            for(auto& byte:batchNative[j])byte=uint8_t(rng());
            put(batchNative[j].data(),8,(missingTable?0:uint32_t(j))|(rng()&0xfffc0000u));
            put(batchNative[j].data(),0x10,n%4?batchBuffers[j]:uint64_t(0));
            put(batchNative[j].data(),0x48,batchMaterials[j%3]);put(batchNative[j].data(),0x78,batchFurs[j%3]);
            batchPort[j]=batchNative[j];
        }
        for(size_t j=0;j<8;++j) {
            const size_t source=n%4==0?0:(j*3+n)%8;list[2*j]=rng();list[2*j+1]=reinterpret_cast<uint64_t>(batchNative[source].data());
            portableList[j]=batchPort[source];
        }
        for(auto& byte:nativeFx)byte=uint8_t(rng());portedFx=nativeFx;
        for(auto& byte:nativeVoxel)byte=uint8_t(rng());portedVoxel=nativeVoxel;
        for(auto& byte:batchNativeUniform)byte=uint8_t(rng());batchPortUniform=batchNativeUniform;
        const auto beforeMaterials=batchMaterial,beforeGraphs=batchGraph,beforeTextures=batchTexture,beforeOverrides=batchOverride,beforeFurTextures=furTexture;
        const auto beforeFurs=fur;const auto beforeBuffers=buffers,beforeSubsets=subsets;const auto beforeList=list;
        const int32_t count=n%23==0?INT32_MIN:n%23==1?-7:n%23==2?0:int32_t(1+n%8);
        batchRange=n%11?std::array<uint32_t,2>{3,5}:std::array<uint32_t,2>{0x7fffffffu,1};const auto initialRange=batchRange;
        put(reinterpret_cast<void*>(image.va(0x9f167a8)),0,batchRange[0]);put(reinterpret_cast<void*>(image.va(0x9f16790)),0,batchRange[1]);
        put(reinterpret_cast<void*>(image.va(0x9f167c0)),0,missingTable?uint64_t(0):reinterpret_cast<uint64_t>(subsets.data()));
        put(reinterpret_cast<void*>(image.va(0xc0b12ba)),0,uint8_t(force));
        put(reinterpret_cast<void*>(image.va(0xbd56460)),0,(uint64_t(rng())<<32)|rng());
        // c0bc790 is the adjacent blend cache, not a fifth device pointer.
        const uint8_t active=uint8_t(n%4);put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,active);
        put(reinterpret_cast<void*>(context),8*active,device);
        casterVertex=(uint64_t(rng())<<32)|rng();voxelGeometry=(uint64_t(rng())<<32)|rng();casterPixel=(uint64_t(rng())<<32)|rng();
        voxelBaseMapPixel=(uint64_t(rng())<<32)|rng();
        casterOutput=reinterpret_cast<uint64_t>(batchNativeUniform.data());voxelOutput=reinterpret_cast<uint64_t>(nativeVoxel.data());
        casterState={};voxelDepth=UINT32_MAX;calls.clear();batchViews.clear();batchDraws.clear();actual={};
        batch(list.data(),count);
        FurVoxelServices services;services.entries=portableList;services.fallback=defaultTexture;
        services.descriptors={reinterpret_cast<const uint8_t*>(subsets.data()),sizeof(subsets)};
        services.force=force;services.missingTable=missingTable;services.range=initialRange;
        services.output=batchPortUniform;services.voxelUniform=portedVoxel;
        tse::msm2FurVoxelize(portableList,count,services);
        auto words=[&](const auto& a,const auto& e) {
            static_assert(sizeof(a)==sizeof(e));
            for(size_t off=0;off<sizeof(a);off+=4) {
                uint32_t av,ev;std::memcpy(&av,reinterpret_cast<const uint8_t*>(&a)+off,4);
                std::memcpy(&ev,reinterpret_cast<const uint8_t*>(&e)+off,4);++batchChecks;
                if(av!=ev&&batchDifferences++<12)std::printf("fur voxel batch n%u +%zx:%08x/%08x\n",n,off,av,ev);
            }
        };
        words(batchNative,batchPort);words(nativeVoxel,portedVoxel);words(batchNativeUniform,batchPortUniform);words(nativeFx,portedFx);
        words(batchMaterial,beforeMaterials);words(batchGraph,beforeGraphs);words(batchTexture,beforeTextures);words(batchOverride,beforeOverrides);
        words(furTexture,beforeFurTextures);words(fur,beforeFurs);words(buffers,beforeBuffers);words(subsets,beforeSubsets);words(list,beforeList);
        batchChecks+=5;batchDifferences+=calls!=services.order||batchViews!=services.views||batchDraws!=services.draws||batchRange!=services.range||services.materialCache;
        if(count>0) {
            uint32_t cache;std::memcpy(&cache,reinterpret_cast<void*>(image.va(0xc0bc790)),4);batchChecks+=4;
            batchDifferences+=cache!=services.cached||voxelDepth!=services.depth||casterState.raster!=services.state.raster||casterState.blend!=services.state.blend;
        }
        batchEntries+=std::max(count,0);batchEmpty+=count<=0;batchRepeats+=count>1&&n%4==0;
        batchDrawCount+=batchDraws.size();batchReadyCalls+=std::count(calls.begin(),calls.end(),25);batchLate+=count>0&&n%13==0;batchNoTable+=count>0&&missingTable;
        if(batchDifferences){std::printf("batch first failure n%u count%d calls%zu/%zu views%zu/%zu draws%zu/%zu\n",n,count,calls.size(),services.order.size(),batchViews.size(),services.views.size(),batchDraws.size(),services.draws.size());break;}
    }
    size_t batchGuards=0;FurVoxelServices rejectedBatch;
    auto rejectBatch=[&](auto list,int32_t count){try{tse::msm2FurVoxelize(list,count,rejectedBatch);}
        catch(const std::invalid_argument&){++batchGuards;}};
    rejectBatch(std::span<const std::span<uint8_t>>{},1);
    std::array<std::span<uint8_t>,1> shortBatch{{{batchPort[0].data(),0x7f}}};rejectBatch(std::span<const std::span<uint8_t>>(shortBatch),1);
    batchDifferences+=batchGuards!=2||!rejectedBatch.order.empty();
    // Borrowed view/descriptor extents must fail before the terminal draw. Prior
    // material binding remains observable, exactly as for other required services.
    batchCase=1;put(batchPort[0].data(),8,uint32_t(0));put(batchPort[0].data(),0x10,uint64_t(0));
    std::array<std::span<uint8_t>,1> oneEntry{{batchPort[0]}};
    for(const bool shortView:{true,false}) {
        FurVoxelServices services;services.entries=oneEntry;services.fallback=defaultTexture;services.force=true;
        services.descriptors={reinterpret_cast<const uint8_t*>(subsets.data()),sizeof(subsets)};
        services.range={8,0};services.output=batchPortUniform;services.voxelUniform=portedVoxel;
        services.viewBytes=shortView?15:16;services.descriptorBytes=shortView?16:15;
        try{tse::msm2FurVoxelize(oneEntry,1,services);}catch(const std::invalid_argument&){++batchGuards;}
        batchDifferences+=!services.draws.empty();
    }
    batchDifferences+=batchGuards!=4;
    differences+=batchDifferences;
    std::printf("native fur voxel batch:100000 whole2b08dc0 roots/%zu storage+source+order+draw checks/%zu differences;"
        "%zu entries/%zu draws/%zu nonpositive/%zu repeated/%zu ready calls/%zu late subsets/%zu null tables;guards%zu/4\n%s\n",
        batchChecks,batchDifferences,batchEntries,batchDrawCount,batchEmpty,batchRepeats,batchReadyCalls,batchLate,batchNoTable,batchGuards,batchDifferences?"FAIL":"PASS");
    std::fflush(stdout);
    // Original2b3e450 and2c901e0 execute together, including the published40
    // flag observed through an aliased block-count owner. Original2c7dd60 and its
    // literal-false2c836a0 and device router2c572b0 execute; only wait/progress
    // and the terminal device vf48 upload are controlled services.
    std::memcpy(reinterpret_cast<void*>(image.va(0x2b3e450)),bufferReadyCode.data(),bufferReadyCode.size());
    jump(image,0x2ccb310,reinterpret_cast<void*>(&readyWait));
    jump(image,0x3083450,reinterpret_cast<void*>(&readyAdvance));
    std::array<uint64_t,49> transferVtable{};transferVtable[48]=reinterpret_cast<uint64_t>(&readyCopy);
    const uint64_t transferObject=reinterpret_cast<uint64_t>(transferVtable.data());readyCopyDevice=reinterpret_cast<uint64_t>(&transferObject);
    put(reinterpret_cast<void*>(image.va(0xc0afc60)),0,readyCopyDevice);
    using BufferReady=bool(MSABI*)(void*);const auto bufferReady=reinterpret_cast<BufferReady>(image.va(0x2b3e450));
    std::array<uint8_t,0x80> nativeBuffer{},portableBuffer{};
    std::array<std::array<uint8_t,0x20>,2> allocations{};
    const std::span<uint8_t> registry(reinterpret_cast<uint8_t*>(image.va(0xc0b5030)),0x50);
    size_t readyChecks=0,readyDifferences=0,readyImmediate=0,readyWaits=0,readySpins=0,readyCopies=0,readyAliases=0,readyFalse=0;
    for(uint32_t n=0;n<200000;++n) {
        readyCase=n;readyNative=nativeBuffer;readyProgress=0;readyThreshold=1+n%5;
        for(auto& byte:nativeBuffer)byte=uint8_t(rng());nativeBuffer[4]=uint8_t(n);
        for(auto& allocation:allocations)for(auto& byte:allocation)byte=uint8_t(rng());
        for(size_t i=0;i<2;++i)readyAllocations[i]=reinterpret_cast<uint64_t>(allocations[i].data());
        const bool alias=n%4==1||n%11==0;put(nativeBuffer.data(),8,alias?reinterpret_cast<uint64_t>(nativeBuffer.data()):readyAllocations[n%2]);
        const int16_t slot=n%7?int16_t(n%4):int16_t(n%2?-1:INT16_MIN);
        put(nativeBuffer.data(),0x2e,slot);portableBuffer=nativeBuffer;
        for(auto& fence:readyFences)fence=(uint64_t(rng())<<32)|rng();
        readyWaitCount=rng();readyWaitOwner=(uint64_t(rng())<<32)|rng();
        put(reinterpret_cast<void*>(image.va(0xbd56528)),0,reinterpret_cast<uint64_t>(readyFences.data()));
        put(reinterpret_cast<void*>(image.va(0xbd56538)),0,readyWaitCount);put(reinterpret_cast<void*>(image.va(0x9f16be0)),0,readyWaitOwner);
        const uint8_t syncDisabled=uint8_t(n%3),syncState=uint8_t(n%4);
        put(reinterpret_cast<void*>(image.va(0xc0b12b9)),0,syncDisabled);put(reinterpret_cast<void*>(image.va(0xc0b1aed)),0,syncState);
        const uint8_t active=uint8_t(n%4);put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,active);put(reinterpret_cast<void*>(context),8*active,device);
        for(auto& byte:registry)byte=uint8_t(rng());
        const auto beforeAllocations=allocations;std::array<uint8_t,0x50> beforeRegistry;std::copy(registry.begin(),registry.end(),beforeRegistry.begin());
        calls.clear();readyPackets.clear();BufferReadyServices services;services.buffer=portableBuffer;services.registry=registry;
        for(size_t step=0;step<3;++step) {
            readyImmediate+=!(nativeBuffer[4]&1);
            const bool a=bufferReady(nativeBuffer.data()),e=tse::msm2BufferReady(portableBuffer,services);
            ++readyChecks;readyDifferences+=a!=e;readyFalse+=!a;
            for(size_t off=0;off<nativeBuffer.size();off+=4) {
                ++readyChecks;const auto av=get<uint32_t>(nativeBuffer,off),ev=get<uint32_t>(portableBuffer,off);
                if(av!=ev&&readyDifferences++<12)std::printf("buffer ready n%u step%zu +%zx:%08x/%08x\n",n,step,off,av,ev);
            }
            readyChecks+=2;readyDifferences+=calls!=services.order||readyPackets.size()!=services.packets.size();
            for(size_t i=0;i<std::min(readyPackets.size(),services.packets.size());++i) {
                const auto& a=readyPackets[i];const auto& e=services.packets[i];readyChecks+=10;
                readyDifferences+=a.resource!=e.resource||a.source!=e.source||a.box!=e.box;
            }
        }
        readyChecks+=2;readyDifferences+=allocations!=beforeAllocations||!std::equal(registry.begin(),registry.end(),beforeRegistry.begin());
        readyChecks+=2;readyDifferences+=*reinterpret_cast<const uint8_t*>(image.va(0xc0b12b9))!=syncDisabled||
            *reinterpret_cast<const uint8_t*>(image.va(0xc0b1aed))!=syncState;
        readyAliases+=alias;readyWaits+=std::count(calls.begin(),calls.end(),41);
        readySpins+=std::count(calls.begin(),calls.end(),42);readyCopies+=readyPackets.size();
        if(readyDifferences){std::printf("buffer first failure n%u calls%zu/%zu copies%zu/%zu\n",n,calls.size(),services.order.size(),readyPackets.size(),services.packets.size());break;}
    }
    size_t readyGuards=0;BufferReadyServices invalidBufferServices;invalidBufferServices.buffer=portableBuffer;invalidBufferServices.registry=registry;
    auto rejectReady=[&](auto operation){try{operation();}catch(const std::invalid_argument&){++readyGuards;}};
    rejectReady([&]{tse::msm2BufferReady(std::span<uint8_t>(portableBuffer).first(0x2f),invalidBufferServices);});
    portableBuffer[4]=0x11;put(portableBuffer.data(),0x2e,int16_t(0));invalidBufferServices.fenceCount=0;
    rejectReady([&]{tse::msm2BufferReady(portableBuffer,invalidBufferServices);});
    readyDifferences+=!invalidBufferServices.order.empty();
    portableBuffer[4]=0x31;put(portableBuffer.data(),8,readyAllocations[0]);invalidBufferServices.allocationBytes=7;
    rejectReady([&]{tse::msm2BufferReady(portableBuffer,invalidBufferServices);});
    readyDifferences+=!(portableBuffer[4]&0x40)||!invalidBufferServices.order.empty();
    rejectReady([&]{tse::msm2BufferCopyGpu(registry.first(0x4f),0,0,0);});
    readyDifferences+=readyGuards!=4||!readyAliasCopies;
    std::printf("native streamed buffer readiness:200000 retained chains/600000 original2b3e450 calls/%zu state+copy+order checks/%zu differences;"
        "%zu immediate/%zu waits/%zu progress/%zu copies/%zu alias sources/%zu alias copies/%zu false;guards%zu/4\n%s\n",
        readyChecks,readyDifferences,readyImmediate,readyWaits,readySpins,readyCopies,readyAliases,readyAliasCopies,readyFalse,readyGuards,readyDifferences?"FAIL":"PASS");
    differences+=readyDifferences;
    return differences?1:0;
}
