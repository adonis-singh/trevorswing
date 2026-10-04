#include "msm2_hero.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <limits>
#include <stdexcept>

#include "msm2/programs.h"
#include "msm2/installed_image.h"
#include "msm2/anim_initanim.h"
#include "msm2/ledge.h"
#include "tse/renderer.h"
#include "lights.h"

namespace tse {
namespace {
// 2ae35c0's default BRDF input block (5d43fc0/5d43fa0), also used by graphless fur initialization.
constexpr std::array<uint32_t,16> defaultMaterialBrdf{0,0,0,0,0,0,0,0,0xffffff00,0x00ff0033,0,0,0x00ffffff,0,0,0};
}
std::array<uint32_t,152> msm2ShadowViewport(std::array<uint32_t,152> viewport,
                                          const std::array<float,16>& matrix) {
    for(size_t prior=0;prior<2;++prior) {
        const size_t origin=prior?60:12,clip=prior?32:16;
        const float gx=std::bit_cast<float>(viewport[origin]),
                    gy=-std::bit_cast<float>(viewport[origin+2]),gz=std::bit_cast<float>(viewport[origin+1]);
        for(size_t component=0;component<4;++component) {
            viewport[clip+component]=std::bit_cast<uint32_t>(matrix[component]);
            viewport[clip+4+component]=std::bit_cast<uint32_t>(matrix[8+component]);
            viewport[clip+8+component]=std::bit_cast<uint32_t>(-matrix[4+component]);
            viewport[clip+12+component]=std::bit_cast<uint32_t>(
                ((gx*matrix[component]+gy*matrix[4+component])+gz*matrix[8+component])+matrix[12+component]);
        }
    }
    return viewport;
}
Msm2ShadowProgram msm2ShadowProgram(const msm2::assets::Archives& archives,const std::string& graph,
                                   const std::string& install,const std::string& cache,uint32_t passIndex) {
    using msm2::programs::Slot;
    const auto source=msm2::programs::GraphPassSource(archives,graph,passIndex);
    Msm2ShadowProgram out{source.flags,source.shadowResources,{},{},{}};
    // 2aef9b8..9e8 uses C0BC55C VS_CustomMaterialMulti or C0BC564 LS_CustomMaterialMulti
    // only when the shadow VS descriptor's native availability word is zero.
    auto vs=msm2::programs::HasProgram(archives,graph,Slot::ShadowVs,passIndex)?
        msm2::programs::GraphProgram(archives,graph,Slot::ShadowVs,passIndex):
        msm2::programs::ExeProgram(install,(source.flags&0xc0)?"LS_CustomMaterialMulti":"VS_CustomMaterialMulti");
    out.vs=msm2::programs::CachedTranslate(cache,vs);
    for(auto [slot,destination]:{std::pair{Slot::ShadowPs,&out.ps},std::pair{Slot::ShadowDs,&out.ds}})
        if(msm2::programs::HasProgram(archives,graph,slot,passIndex))
            *destination=msm2::programs::CachedTranslate(cache,msm2::programs::GraphProgram(archives,graph,slot,passIndex));
    return out;
}
Msm2ShadowPassGpu msm2ShadowPassGpu(std::span<const uint8_t> passes,uint32_t passIndex,uint32_t renderMode) {
    constexpr size_t stride=0x280;
    if(passes.empty()||passes.size()%stride||passes.size()/stride>255)
        throw std::invalid_argument("MSM2 shadow pass requires placed graph passes");
    const auto pass=passes.subspan(std::min(size_t(passIndex),passes.size()/stride-1)*stride,stride);
    auto read=[&]<class T>(size_t offset) { T value;std::memcpy(&value,pass.data()+offset,sizeof(value));return value; };
    const bool displaced=(read.template operator()<uint64_t>(0x38)&0xc0)!=0;
    return {{{read.template operator()<uint64_t>(0x1a0),read.template operator()<uint64_t>(0x1d0),
              read.template operator()<uint64_t>(0x1b8),0,uint64_t(displaced?0x23u:4u)<<32}},
            read.template operator()<uint64_t>(renderMode==27?0x50:0x188),
            uint32_t((read.template operator()<uint64_t>(0x20)>>32)&3),
            displaced?read.template operator()<uint32_t>(0x44):0};
}
Msm2ShadowPassGpu msm2GraphlessCasterPass(uint32_t runtimeFlags,bool forceDefault,
                                        uint64_t vertexState,uint64_t pixelState) {
    if((runtimeFlags&0x80)&&!forceDefault)
        throw std::invalid_argument("native ready graph requires its graph shadow selection");
    return {{{vertexState,0,0,0,uint64_t(4)<<32}},pixelState,0,0};
}
Msm2ShadowProgram msm2GraphlessCasterProgram(const std::string& install,const std::string& cache) {
    // Installed initializers277390/274d20 populate c0bc50c/c0ba9ac.
    return {0,0,msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"VS_ModelShadowCaster")),
                msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"PS_ShadowCaster")),{}};
}
Msm2VoxelPassGpu msm2GraphlessVoxelPass(const Msm2VoxelPassInput& in) {
    if((in.runtimeFlags&0x80)&&!in.forceDefault)
        throw std::invalid_argument("native ready graph requires its voxel graph selection");
    auto source=in.overrideTexture.value_or(in.primaryTexture);
    if(source.size()<0x82)throw std::invalid_argument("native voxel primary texture metadata unresolved");
    uint16_t flags;std::memcpy(&flags,source.data()+0x80,2);
    if((flags&0x70)!=0x10&&(flags&0x70)!=0x20)source=in.defaultTexture;
    if(source.size()<0x50)throw std::invalid_argument("native voxel default texture view unresolved");
    return {{{in.programStates[0],0,0,in.programStates[1],uint64_t(4)<<32}},in.programStates[2],source.subspan(0x40,16)};
}
Msm2VoxelProgram msm2GraphlessVoxelProgram(const std::string& install,const std::string& cache) {
    return {msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"VS_DefaultMaterialForward")),
            msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"GS_DefaultMaterialVoxel")),
            msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"PS_DefaultMaterialVoxel"))};
}
uint32_t msm2CasterEntries(std::span<uint8_t> output,std::span<const std::span<uint8_t>> entries,
                           uint8_t shaderType,uint32_t flags,bool aligned) {
    if(entries.size()>UINT32_MAX/16 || output.size()<entries.size()*16)
        throw std::invalid_argument("native caster output extent unsupported");
    for(auto source:entries)if(source.size()<16)
        throw std::invalid_argument("native caster entry extent unsupported");
    if(aligned&&(flags&0x1f))flags=(flags&0xffffffe1u)|1;
    for(size_t i=0;i<entries.size();++i) {
        auto source=entries[i];
        uint32_t word;std::memcpy(&word,source.data(),4);word|=shaderType==5?0x8000u:0u;
        std::memcpy(source.data(),&word,4);
        std::array<uint8_t,16> value;std::memcpy(value.data(),source.data(),16);
        std::memcpy(output.data()+16*i,value.data(),16);
    }
    return flags;
}
void msm2BindCasterEntries(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> first,
                           uint8_t shaderType,uint32_t flags,Msm2CasterServices& services,uint32_t entryMode) {
    if(entries.size()>UINT32_MAX/16 || first.size()<16 || (!entries.empty()&&first.data()!=entries[0].data()))
        throw std::invalid_argument("native caster pointer list unsupported");
    for(auto source:entries)if(source.size()<16)
        throw std::invalid_argument("native caster entry extent unsupported");
    if(entryMode>=2 && entryMode<=5)services.bindFx(first,flags);
    else if(entryMode<=1 && shaderType==2) {
        uint32_t extraFlags=flags;
        if(services.aligned()&&(extraFlags&0x1f))extraFlags=(extraFlags&0xffffffe1u)|1;
        const auto extra=services.uniform(0xc0,11,extraFlags,2); //whole2adfea0
        if(extra.size()<0xc0)throw std::invalid_argument("native caster extra uniform too short");
        std::fill_n(extra.data(),0xc0,uint8_t(0)); //original3133b60(0xc0) writes24 zero qwords
    }
    if(services.aligned()&&(flags&0x1f))flags=(flags&0xffffffe1u)|1;
    const auto output=services.uniform(uint32_t(entries.size()*16),1,flags,2);
    msm2CasterEntries(output,entries,shaderType,flags,false);
}
Msm2CasterState msm2CasterState(std::span<const uint8_t> entry,std::span<const uint8_t> material,
                               bool forceDoubleSided,uint32_t renderMode) {
    if(entry.size()<0x35 || material.size()<0x68)
        throw std::invalid_argument("native caster state sources too short");
    uint64_t flags,materialFlags;std::memcpy(&flags,entry.data()+0x28,8);std::memcpy(&materialFlags,material.data()+0x60,8);
    const uint32_t index=((forceDoubleSided||(materialFlags&1))?2u:0u)+uint32_t((flags>>59)&1);
    uint32_t blend=uint32_t((flags>>40)&0x7f);
    if(blend==24) {
        if(materialFlags&8)blend=0;
        else if(materialFlags&0x40)blend=2;
        else if(materialFlags&0x100)blend=16;
        else blend=(materialFlags&0x80)||(entry[0x34]&2)?1:0;
    }
    return {(renderMode==41?7u:4u)+std::min(index,2u),blend};
}
void msm2CasterFx(std::span<uint8_t> output,const Msm2CasterFxInput& in) {
    if(output.size()<0xc0 || in.firstEntry.size()<0x1bc || in.material.size()<0x78)
        throw std::invalid_argument("native caster Fx records too short");
    const auto read=[]<class T>(std::span<const uint8_t> source,size_t offset) {
        T value;std::memcpy(&value,source.data()+offset,sizeof(value));return value;
    };
    if(read.operator()<uint64_t>(in.firstEntry,0x88) && (in.firstBuffer.size()<4||in.secondBuffer.size()<4))
        throw std::invalid_argument("native caster Fx buffer registry IDs unresolved");
    const auto write=[&](size_t offset,uint32_t value) {std::memcpy(output.data()+offset,&value,4);};
    const auto copy=[&](size_t dst,size_t src,size_t bytes) {
        std::array<uint8_t,32> value;std::memcpy(value.data(),in.firstEntry.data()+src,bytes);
        std::memcpy(output.data()+dst,value.data(),bytes);
    };
    // Preserve original load/store order, including its 32-byte vector chunks.
    copy(0,0x14c,8);copy(8,0x154,4);write(0xc,in.renderMode==56?in.modeValue4CC:0);
    copy(0x10,0xc8,32);copy(0x30,0xe8,32);copy(0x70,0x108,8);copy(0x78,0x110,4);
    copy(0x80,0x114,8);copy(0x88,0x11c,4);copy(0x90,0x120,8);copy(0x98,0x128,4);copy(0x9c,0x168,4);
    write(0x6c,read.operator()<uint32_t>(in.material,0x74));copy(0x68,0x188,4);
    copy(0x60,0x194,4);copy(0x64,0x198,4);copy(0x50,0x180,4);copy(0x54,0x184,4);
    copy(0x58,0x18c,4);copy(0x5c,0x190,4);write(0xa0,read.operator()<uint16_t>(in.firstEntry,0x1b4));
    write(0x8c,UINT32_MAX);
    if(read.operator()<uint64_t>(in.firstEntry,0x88)) {
        write(0xa8,1);write(0xa4,0);write(0x8c,read.operator()<uint32_t>(in.firstBuffer,0));
        write(0xac,read.operator()<uint32_t>(in.secondBuffer,0));
    }else {
        const bool flag=read.operator()<uint8_t>(in.firstEntry,0x158)&8;
        write(0xa4,flag?read.operator()<uint32_t>(in.firstEntry,0x1b8)-1:0);
        write(0xa8,(read.operator()<uint8_t>(in.firstEntry,0x158)&8)?UINT32_MAX:1);
        const auto shifted=[&](size_t offset) {
            const auto value=read.operator()<int32_t>(in.firstEntry,offset);
            return uint32_t(uint64_t(int64_t(value))>>4);
        };
        write(0x8c,shifted(0x19c));write(0xac,shifted(0x1a0));
    }
    write(0xb0,read.operator()<uint8_t>(in.firstEntry,0x1aa));copy(0xb4,0x12c,8);copy(0xbc,0x134,4);
}
void msm2BindCasterFx(const Msm2CasterFxInput& input,uint32_t flags,bool extended,Msm2CasterServices& services) {
    if(services.aligned()&&(flags&0x1f))flags=(flags&0xffffffe1u)|1;
    const auto output=services.uniform(extended?0x180:0xc0,11,flags,2);
    msm2CasterFx(output,input);
}
uint64_t msm2BindGraphlessCaster(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> first,
                                 std::span<const uint8_t> material,uint8_t shaderType,uint32_t entryMode,
                                 bool forceDefault,bool forceDoubleSided,uint32_t renderMode,Msm2CasterServices& services) {
    if(material.size()<0x6c)throw std::invalid_argument("native graphless caster material too short");
    uint32_t runtime;std::memcpy(&runtime,material.data()+0x68,4);
    if((runtime&0x80)&&!forceDefault)throw std::invalid_argument("native ready graph needs its graph binding caller");
    services.raster(msm2CasterState(first,material,forceDoubleSided,renderMode).raster);
    //Original2aea600 rereads entry/material blend classification AFTER raster binding.
    const auto blend=msm2CasterState(first,material,forceDoubleSided,renderMode).blend;
    services.cacheBlend(blend);services.blend(blend,{0x3f800000,0x3f800000,0x3f800000,0x3f800000},UINT32_MAX);
    msm2BindCasterEntries(entries,first,shaderType,0x11,services,entryMode);
    return 0;
}
void msm2BindVoxelMaterial(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> first,
                           uint8_t shaderType,uint32_t entryMode,uint32_t flags,Msm2VoxelServices& services) {
    if(entries.size()>UINT32_MAX/16 || first.size()<0x30 || (!entries.empty()&&first.data()!=entries[0].data()))
        throw std::invalid_argument("native voxel pointer list unsupported");
    for(auto source:entries)if(source.size()<16)
        throw std::invalid_argument("native voxel entry extent unsupported");
    uint64_t header;std::memcpy(&header,first.data()+0x28,8);
    const uint32_t high=uint32_t(header>>48),classification=uint32_t(header>>40)&127;
    const bool flag80=high&0x80,flag40=high&0x40,flag10=high&0x10,flag200=high&0x200,flag800=high&0x800;
    services.depth(1,255);
    services.cacheBlend(12);services.blend(12,{0x3f800000,0x3f800000,0x3f800000,0x3f800000},UINT32_MAX);
    services.raster(((!classification&&!flag80)||flag200)?23:2);
    // Installed constants52f5cb8/52f5cbc/52f9598 are +1/-1/2, represented as raw bits.
    const uint32_t x7=flag10?0xbf800000:0x3f800000,x6=flag10?0x3f800000:0xbf800000;
    const uint32_t x8=(!classification&&!flag80)?0x40000000:0x3f800000,x9=classification?0:x8;
    const auto output=services.uniform(32,8,services.aligned()?1:31,2);
    if(output.size()<32)throw std::invalid_argument("native voxel material uniform too short");
    const auto write=[&](size_t offset,uint32_t word){std::memcpy(output.data()+offset,&word,4);};
    std::memset(output.data()+8,0,8);write(0x1c,0);write(0,x7);write(0x10,x9);write(0x14,x8);
    write(4,flag800?x6:x7);write(0x18,(flag40?4u:0u)|(flag200?3u:0u));
    msm2BindCasterEntries(entries,first,shaderType,flags,services,entryMode);
}
uint64_t msm2BindGraphlessVoxel(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> first,
                                std::span<const uint8_t> material,uint8_t shaderType,uint32_t entryMode,
                                bool forceDefault,Msm2VoxelServices& services) {
    if(material.size()<0x6c)throw std::invalid_argument("native graphless voxel material too short");
    uint32_t runtime;std::memcpy(&runtime,material.data()+0x68,4);
    if((runtime&0x80)&&!forceDefault)throw std::invalid_argument("native ready graph needs its graph binding caller");
    msm2BindVoxelMaterial(entries,first,shaderType,entryMode,0x11,services);
    return 0;
}
void msm2FurVoxelize(std::span<const std::span<uint8_t>> entries,int32_t count,Msm2FurVoxelServices& services) {
    if(count>0&&size_t(count)>entries.size())throw std::invalid_argument("native fur voxel list too short");
    if(count>0)for(int32_t i=0;i<count;++i)if(entries[size_t(i)].size()<0x80)
        throw std::invalid_argument("native fur voxel entry too short");
    const auto read=[]<class T>(std::span<const uint8_t> source,size_t offset){
        T value;std::memcpy(&value,source.data()+offset,sizeof value);return value;
    };
    services.clearMaterial();services.begin();
    for(int32_t i=0;i<count;++i) {
        const auto entry=entries[size_t(i)];
        const auto material=services.material(read.operator()<uint64_t>(entry,0x48));
        services.select(material);services.baseMapPixel();
        const auto buffer=read.operator()<uint64_t>(entry,0x10);
        if(buffer&&services.bufferReady(buffer)) {
            const uint32_t prior=read.operator()<uint32_t>(entry,8);
            // Native reloads entry+10 after readiness; a completion may replace the buffer owner.
            const auto index=services.bufferIndex(read.operator()<uint64_t>(entry,0x10));
            const uint32_t value=(prior&0xfffc0000u)|index;std::memcpy(entry.data()+8,&value,4);
        }
        const auto view=services.baseMapView(read.operator()<uint64_t>(entry,0x78));
        if(view.size()<16)throw std::invalid_argument("native fur voxel base-map view unresolved");
        services.texture(view.first(16));services.bind(material,entry);
        const uint32_t index=read.operator()<uint32_t>(entry,8)&0x3ffff;
        const auto range=services.subsetRange();
        if(int32_t(index)>=std::bit_cast<int32_t>(range[0]+range[1]))continue;
        const auto descriptor=services.subset(index);if(!descriptor)continue;
        if(descriptor->size()<16)throw std::invalid_argument("native fur voxel subset descriptor too short");
        services.draw(read.operator()<uint32_t>(*descriptor,0),1,read.operator()<uint32_t>(*descriptor,8),0,0);
        services.flush();
    }
    services.texture({});services.clearPass();services.end();
}
bool msm2BufferReady(std::span<uint8_t> buffer,Msm2BufferReadyServices& services) {
    if(buffer.size()<0x30)throw std::invalid_argument("native streamed buffer too short");
    const auto read=[]<class T>(std::span<const uint8_t> source,size_t offset){T value;
        std::memcpy(&value,source.data()+offset,sizeof value);return value;};
    const uint8_t initial=buffer[4];
    // Installed2c7dd60's feature query2c836a0 is xor al,al; no synchronization side effects.
    if(!(initial&1))return true;
    if(!(initial&0x10))return false;
    if(!(buffer[4]&0x20)) {
        const auto slot=read.operator()<int16_t>(buffer,0x2e);
        if(slot>=0) {
            const auto state=services.waitState();
            if(size_t(slot)>=state.fences.size())throw std::invalid_argument("native buffer wait slot unresolved");
            services.wait(state.fences[size_t(slot)],state.count,state.owner);
        }else while(!(buffer[4]&0x20))services.progress();
    }
    const uint8_t flags=buffer[4];
    if(!(flags&0x40)) {
        const uint32_t source=read.operator()<uint32_t>(buffer,0x18),destination=read.operator()<uint32_t>(buffer,0x10);
        buffer[4]=flags|0x40;
        const auto allocation=services.allocation(read.operator()<uint64_t>(buffer,8));
        if(allocation.size()<8)throw std::invalid_argument("native buffer allocation unresolved");
        services.copy(destination,std::bit_cast<int32_t>(source),read.operator()<uint32_t>(allocation,4)*16u);
    }
    return true;
}
Msm2BufferCopyGpu msm2BufferCopyGpu(std::span<const uint8_t> registry,uint32_t destination,int32_t source,uint32_t bytes) {
    if(registry.size()<0x50)throw std::invalid_argument("native buffer copy registry unresolved");
    uint64_t resource,base;std::memcpy(&resource,registry.data()+0x40,8);std::memcpy(&base,registry.data()+0x48,8);
    return {resource,base+uint64_t(int64_t(source)),{destination,0,0,destination+bytes,1,1}};
}
std::array<uint32_t,4> msm2SkinKernel(int32_t width,int32_t height,std::array<float,2> projection) {
    const auto dimension=[](int32_t v) { return simd::cvtss_f32(simd::cvtsi32_ss(simd::setzero_ps(),v)); };
    return {std::bit_cast<uint32_t>(simd::div_ss(1.f,dimension(width))),
            std::bit_cast<uint32_t>(simd::div_ss(1.f,dimension(height))),
            std::bit_cast<uint32_t>(simd::div_ss(.5f,projection[0])),
            std::bit_cast<uint32_t>(simd::div_ss(.5f,projection[1]))};
}
void msm2FurGpu(Msm2FurGpu& out,std::span<const uint8_t> fur,float layers,uint32_t length,float windScale) {
    if(fur.size()<0x2c)throw std::invalid_argument("native fur requires placed parameters and wind controls");
    const auto word=[&](size_t offset) {uint32_t value;std::memcpy(&value,fur.data()+offset,4);return value;};
    const float strength=std::bit_cast<float>(word(0x24));
    const auto clamp=[](float value) {return msm2::fmin_sse(msm2::fmax_sse(value,0.f),1.f);};
    out.model={word(0x10),std::bit_cast<uint32_t>(simd::div_ss(1.f,layers)),length,
               std::bit_cast<uint32_t>(clamp(simd::mul_ss(strength,windScale))),
               std::bit_cast<uint32_t>(clamp(std::bit_cast<float>(word(0x28)))),0,0,0};
    constexpr size_t fields[]{0xc,8,0x14,0x18,0x1c,0x20};
    for(size_t i=0;i<std::size(fields);++i)out.material[i]=word(fields[i]);
    out.instances=simd::cvttss_si64(simd::set_ss(layers));
    out.windShader=!(strength<=0.f); // native VCOMISS(0,strength)/CMOVB also selects wind for unordered
}
void msm2FurParameters(std::span<uint8_t> output,std::span<const uint8_t> base,
                       std::span<const uint8_t> first,std::span<const uint8_t> second,uint32_t subsetId) {
    if(output.size()<0x50 || base.size()<0x50)throw std::invalid_argument("native fur parameter base/output too short");
    const auto read=[]<class T>(std::span<const uint8_t> data,size_t offset) {
        T value;std::memcpy(&value,data.data()+offset,sizeof(value));return value;
    };
    // Native307b620 initializes these case-sensitive names at bd511e8..bd51258.
    static const auto names=[] {
        const std::array source{"Fur_LayerCount","Fur_LoDReduction","Fur_Length","Fur_Density","Fur_OffsetScale",
            "Fur_GlossScale","Fur_SpecularScale","Fur_TransmittanceScale","Fur_Wetness","Fur_WindStrength",
            "Fur_WindTurbulence","Fur_BaseMap","Fur_NormalMap","Fur_GlossMap","Fur_ControlMap"};
        std::array<uint32_t,15> result;for(size_t i=0;i<source.size();++i)result[i]=msm2::assets::NameHash(source[i]);return result;
    }();
    for(auto block:{first,second})if(!block.empty()) {
        if(block.size()<12)throw std::invalid_argument("native fur parameter header too short");
        const auto scalars=read.operator()<int16_t>(block,8),textures=read.operator()<int16_t>(block,10);
        const uint32_t offset=read.operator()<uint32_t>(block,4);
        if((scalars>0 && block.size()<0x20+size_t(scalars)*0x20) ||
           (textures>0 && (offset>block.size() || block.size()-offset<size_t(textures)*0x20)))
            throw std::invalid_argument("native fur parameter entries too short");
    }
    // Original overlapping source/output semantics: each 32/32/16-byte chunk
    // loads before that chunk's store, rather than a whole-record memmove.
    std::array<uint8_t,32> chunk;
    for(size_t offset:{size_t(0),size_t(32),size_t(64)}) {
        const size_t bytes=offset==64?16:32;
        std::memcpy(chunk.data(),base.data()+offset,bytes);std::memcpy(output.data()+offset,chunk.data(),bytes);
    }
    for(auto block:{first,second})if(!block.empty()) {
        for(int index=0;index<read.operator()<int16_t>(block,8);++index) {
            const size_t entry=0x20+size_t(index)*0x20;const auto target=read.operator()<uint32_t>(block,entry);
            if(target && target!=subsetId)continue;
            const auto name=read.operator()<uint32_t>(block,entry+4);
            for(size_t field=0;field<11;++field)if(name==names[field]) {
                auto value=read.operator()<uint32_t>(block,entry+16);
                if(field==0) {
                    const auto positive=simd::max_ss(simd::set_ss(std::bit_cast<float>(value)),simd::setzero_ps());
                    value=uint32_t(simd::cvttss_si64(positive));
                }
                std::memcpy(output.data()+field*4,&value,4);break;
            }
        }
        const auto textureOffset=read.operator()<uint32_t>(block,4);
        for(int index=0;index<read.operator()<int16_t>(block,10);++index) {
            const size_t entry=textureOffset+size_t(index)*0x20;const auto target=read.operator()<uint32_t>(block,entry);
            if(target && target!=subsetId)continue;
            const auto name=read.operator()<uint32_t>(block,entry+4);
            for(size_t field=0;field<4;++field)if(name==names[11+field]) {
                const auto value=read.operator()<uint64_t>(block,entry+16);
                std::memcpy(output.data()+0x30+field*8,&value,8);break;
            }
        }
    }
}
void msm2DrawPrefix(std::span<uint8_t> output,const Msm2DrawPrefixInput& input) {
    if(output.size()<16 || input.material.size()<0x74 || input.subset.size()<0x14 ||
       (input.objectIndex==UINT32_MAX&&input.object.size()<0x94))
        throw std::invalid_argument("native draw prefix sources too short");
    const auto alpha=input.alpha;const auto flags=input.flags;
    uint32_t object=input.objectIndex,subset;uint16_t material;
    if(object==UINT32_MAX)std::memcpy(&object,input.object.data()+0x90,4);
    std::memcpy(&material,input.material.data()+0x6c,2);std::memcpy(&subset,input.subset.data()+0x10,4);
    const uint32_t packed=(uint32_t(material)<<18)|subset,zero=0;
    // Original stores flags/subset/object/zero before reading material70, which
    // matters when the borrowed packet aliases the placed material.
    std::memcpy(output.data(),&flags,4);std::memcpy(output.data()+8,&packed,4);
    std::memcpy(output.data()+4,&object,4);std::memcpy(output.data()+12,&zero,4);
    const auto negate=[](float f){return std::bit_cast<float>(std::bit_cast<uint32_t>(f)^0x80000000u);};
    float upper=alpha[0];
    if(!simd::comi_ss(simd::set_ss(alpha[2]),simd::setzero_ps()).zf)upper=negate(upper);
    float scale;std::memcpy(&scale,input.material.data()+0x70,4);
    float lower=simd::mul_ss(alpha[1],scale);
    const auto mix=simd::comi_ss(simd::set_ss(alpha[3]),simd::setzero_ps());
    if(!mix.cf&&!mix.zf) {
        const float negative=negate(lower);
        lower=simd::sub_ss(negative,simd::mul_ss(simd::add_ss(negative,2.f),alpha[3]));
    }
    // Original constants52f8d60=-0,52f9598=2,5d30dac=4096; no clamp or rounded conversion.
    const uint32_t hi=uint32_t(simd::cvttss_si32(simd::set_ss(simd::mul_ss(upper,4096.f)))),
                   lo=uint32_t(simd::cvttss_si32(simd::set_ss(simd::mul_ss(lower,4096.f))));
    const uint32_t value=(hi<<16)|(lo&0xffffu);std::memcpy(output.data()+12,&value,4);
}
Msm2FurLodSettings Msm2FurLodSettings::Defaults() {
    return {true,1,1,20,40,-1,1}; // installed 9f5c22c/250/230/238/23c/700/334
}
std::array<uint32_t,2> msm2FurLod(const Msm2FurLodInput& input) {
    if(!input.settings || input.fur.size()<12 || input.subset.size()<0x40 ||
       input.material.size()<0x7c || input.object.size()<0x7c || input.view.size()<0x1b2c ||
       input.viewActor.size()<0x3c)
        throw std::invalid_argument("native fur LoD requires resolved source records and settings");
    const auto word=[](std::span<const uint8_t> data,size_t offset) {
        uint32_t value;std::memcpy(&value,data.data()+offset,4);return value;
    };
    const auto f=[&](auto data,size_t offset){return std::bit_cast<float>(word(data,offset));};
    float (*const add)(float,float)=simd::add_ss,(*const sub)(float,float)=simd::sub_ss,
          (*const mul)(float,float)=simd::mul_ss,(*const div)(float,float)=simd::div_ss;
    float (*const minimum)(float,float)=msm2::fmin_sse,(*const maximum)(float,float)=msm2::fmax_sse;
    const auto& settings=*input.settings;
    const float count=simd::cvtss_f32(simd::cvtsi64_ss(simd::setzero_ps(),int64_t(word(input.fur,0))));
    const float reduced=maximum(mul(count,f(input.fur,4)),2.f);
    const float authored=std::bit_cast<float>(word(input.material,0x78)&0x7fffffff);
    const float subsetHint=f(input.subset,0x2c);
    float hint=subsetHint>0.f?subsetHint:authored;
    if(input.scaleOverride>0.f)hint=input.scaleOverride;
    const float viewScale=mul(mul(f(input.view,0x1b28),f(input.view,0x1b24)),settings.value334);
    float scale=maximum(settings.value250,0.f);
    if(settings.adaptive && !(scale>=settings.value230)) {
        // Original 2b4b370; unordered comparisons take the same low/high edges.
        float ramp=0.f;
        if(settings.adaptive && !(hint>=settings.value23C)) {
            if(!(hint>settings.value238))ramp=1.f;
            else {
                const float t=div(sub(hint,settings.value238),sub(settings.value23C,settings.value238));
                ramp=minimum(maximum(mul(sub(3.f,add(t,t)),mul(t,t)),0.f),1.f);
            }
        }
        scale=add(scale,mul(ramp,sub(settings.value230,scale)));
    }
    hint=mul(hint,mul(scale,viewScale));
    const float radius=mul(mul(float(std::max(1u,uint32_t(input.subset[0x3f]))),f(input.subset,0x18)),512.f);
    const float dx=sub(f(input.object,0x30),f(input.viewActor,0x30)),
                dy=sub(f(input.object,0x34),f(input.viewActor,0x34)),
                dz=sub(f(input.object,0x38),f(input.viewActor,0x38));
    const float depth=add(add(mul(dy,f(input.viewActor,0x24)),mul(dx,f(input.viewActor,0x20))),
                          mul(dz,f(input.viewActor,0x28)));
    const float objectScale=maximum(maximum(f(input.object,0x78),f(input.object,0x74)),f(input.object,0x70));
    const float distance=maximum(sub(depth,mul(objectScale,radius)),0.f);
    const float offset=settings.value700>=0.f?-settings.value700:std::bit_cast<float>(0x40155555u);
    if(0.f<=settings.value700)hint=0.f;
    const float inverse=hint>0.f?div(std::bit_cast<float>(0x40555555u),hint):0.f;
    float layers=1.f; // native 2b4571e initializes the retained entry-local value
    if(!input.singleLayer) {
        const float fraction=minimum(maximum(sub(mul(distance,inverse),offset),0.f),1.f);
        const float value=add(mul(fraction,sub(reduced,count)),count);
        layers=simd::cvtss_f32(simd::round_ss<2>(simd::setzero_ps(),simd::set_ss(value)));
    }
    return {std::bit_cast<uint32_t>(layers),word(input.fur,8)};
}
std::span<uint8_t> msm2CollectFur(Msm2FurCollectorFrame& frame,const Msm2FurCollectorInput& input,
                                 Msm2FurCollectorServices& services) {
    if(input.lod.material.size()<0x68 || frame.templates.size()<0x70)
        throw std::invalid_argument("native fur collector sources too short");
    uint64_t flags;std::memcpy(&flags,input.lod.material.data()+0x60,8);
    std::span<uint8_t> entry;
    if(flags&(uint64_t(1)<<28)) {
        const auto allocate=[&]() {
            if(frame.arena.size()<0x80)return services.overflow(0x80);
            const auto storage=frame.arena.first(0x80);frame.arena=frame.arena.subspan(0x80);return storage;
        };
        entry=allocate();
        if(entry.size()<0x80 || frame.templates.size()<0x70 || input.lod.fur.size()<0x50)
            throw std::invalid_argument("native fur collector requires live entry and placed fur");
        // Native32/32/32/16 ordered loads/stores preserve partially overlapping templates.
        std::array<uint8_t,32> chunk;
        for(size_t offset:{size_t(0),size_t(32),size_t(64),size_t(96)}) {
            const size_t bytes=offset==96?16:32;
            std::memcpy(chunk.data(),frame.templates.data()+offset,bytes);
            std::memcpy(entry.data()+offset,chunk.data(),bytes);
        }
        auto fur=input.lod.fur;
        uint64_t pointer=reinterpret_cast<uintptr_t>(fur.data());std::memcpy(entry.data()+0x78,&pointer,8);
        if(!input.firstParameters.empty() || !input.secondParameters.empty()) {
            auto override=allocate();
            if(!override.empty()) {
                if(override.size()<0x80)
                    throw std::invalid_argument("native fur collector override storage too short");
                msm2FurParameters(override,fur,input.firstParameters,input.secondParameters,input.subsetId);
                fur=override.first(0x50);pointer=reinterpret_cast<uintptr_t>(fur.data());
                std::memcpy(entry.data()+0x78,&pointer,8);
            }
        }
        auto lod=input.lod;lod.fur=fur;const auto values=msm2FurLod(lod);
        std::memcpy(entry.data()+0x70,values.data(),sizeof values);
        frame.flags|=8;
        services.enqueue(0x25,input.sortKey|0x800000000000ull,entry);
    }
    if(frame.templates.size()<0x70)throw std::invalid_argument("native fur collector cursor unavailable");
    frame.templates=frame.templates.subspan(0x70);
    return entry;
}
msm2::assets::Texture msm2FurLayerMap() {
    // 307eba0 resets a private/default state for this group; 2d9f016 restores the live global state.
    uint32_t random[]{0x75bcd15,0x159a55e5,0x1f123bb5,0x5491333};
    std::vector<uint8_t> base(0x80000);
    for(uint32_t x=0;x<128;++x)for(uint32_t y=0;y<128;++y) {
        const uint32_t bits=msm2::anim::Xorshift128(random)>>8;
        const float value=simd::cvtss_f32(simd::cvtsi64_ss(simd::setzero_ps(),int64_t(bits)));
        const float squared=simd::mul_ss(value,value);
        const uint32_t count=std::min(uint32_t(simd::cvttss_si64(simd::set_ss(
            simd::mul_ss(squared,std::bit_cast<float>(0x2a000002u)))))+1,32u);
        const float inverse=simd::div_ss(1.f,float(count));
        for(uint32_t layer=0;layer<count;++layer) {
            const float coordinate=simd::sub_ss(simd::mul_ss(simd::add_ss(float(layer+1),float(layer+1)),inverse),1.f);
            const float clamped=msm2::fmax_sse(coordinate,0.f);
            const float strength=simd::sub_ss(1.f,simd::mul_ss(simd::mul_ss(clamped,clamped),.8f));
            const float density=simd::mul_ss(msm2::fmin_sse(msm2::fmax_sse(strength,0.f),1.f),255.f);
            base[size_t(layer)*16384+size_t(y)*128+x]|=uint8_t(simd::cvttss_si64(simd::set_ss(density)));
        }
    }
    msm2::assets::Texture texture{128,128,32,4,61,std::vector<uint8_t>(0xaa000)};
    for(size_t layer=0;layer<32;++layer) {
        size_t offset=layer*0x5500;
        std::memcpy(texture.data.data()+offset,base.data()+layer*16384,16384);
        for(uint32_t size=64;size>=16;size>>=1) {
            const size_t previous=offset;offset+=size_t(size*2)*(size*2);
            for(uint32_t y=0;y<size;++y)for(uint32_t x=0;x<size;++x) {
                const size_t at=previous+size_t(y*2)*(size*2)+x*2;
                const uint32_t sum=texture.data[at]+texture.data[at+1]+texture.data[at+size*2]+texture.data[at+size*2+1];
                texture.data[offset+size_t(y)*size+x]=uint8_t(sum>>2);
            }
        }
    }
    return texture;
}
Msm2FurState msm2FurState(std::span<const uint8_t> entry,std::span<const uint8_t> material,
                        bool forceDoubleSided) {
    if(entry.size()<0x38||material.size()<0x61)
        throw std::invalid_argument("native fur fixed states require entry and material");
    uint64_t flags;std::memcpy(&flags,entry.data()+0x28,8);
    const bool stencil=entry[0x2e]&4;
    return {0,uint32_t((forceDoubleSided||(material[0x60]&1))?2:0)+uint32_t((flags>>59)&1),
            stencil?12u:0u,stencil?uint32_t(entry[0x37]):255u};
}
std::array<std::array<uint32_t,13>,5> msm2TextureSamplers(std::span<const uint8_t> header) {
    if(header.size()<0x20)throw std::invalid_argument("native texture sampler requires authored header");
    uint16_t flags;uint32_t bias;std::memcpy(&flags,header.data()+0x12,2);std::memcpy(&bias,header.data()+0x14,4);
    uint32_t filter=21,anisotropy=1;
    switch(header[0x1c]) {
        case 0:filter=0;break;
        case 2:filter=85;anisotropy=2;break;
        case 3:filter=85;anisotropy=4;break;
        case 4:filter=85;anisotropy=8;break;
    }
    if(flags&0x8000)bias=0;
    if(!(header[0x19]&8))bias=std::bit_cast<uint32_t>(simd::add_ss(std::bit_cast<float>(bias),50.f)); // 52fd0f8
    std::array<std::array<uint32_t,13>,5> result;
    result[0]={filter,header[0x1d],header[0x1e],header[0x1f],bias,anisotropy,1,0,0,0,0,
               std::bit_cast<uint32_t>(-std::numeric_limits<float>::max()),std::bit_cast<uint32_t>(std::numeric_limits<float>::max())};
    const uint32_t type=flags&0x70,kind=flags&0xf;
    const bool quality=filter&&(type==0x10||type==0x20);
    for(size_t i=1;i<result.size();++i) {
        result[i]=result[0];
        uint32_t maximum=quality?uint32_t(1u<<i):0;
        if(quality&&(type==0x20||(kind!=1&&kind!=2))) {
            maximum>>=1;
            if(kind==3)maximum=2;
        }
        result[i][0]=maximum?85:filter;
        result[i][5]=maximum;
    }
    return result;
}
std::array<uint32_t,13> msm2DeviceSampler(std::array<uint32_t,13> descriptor) {
    const float bias=std::bit_cast<float>(descriptor[4]);
    // VCOMISS/setb also takes the marker branch for unordered inputs.
    if(simd::comi_ss(simd::setr_ps(25.f,0,0,0),simd::setr_ps(bias,0,0,0)).cf)
        descriptor[4]=std::bit_cast<uint32_t>(simd::sub_ss(bias,50.f));
    return descriptor;
}
namespace {

// Binary32 -> binary16, nearest-even as 0x3079ae0's vcvtps2ph immediate 0 (all inputs covered by the exe oracle).
uint16_t half(float f) {
    const uint32_t u = std::bit_cast<uint32_t>(f), sign = (u >> 16) & 0x8000, e = (u >> 23) & 255, m = u & 0x7fffff;
    if (e == 255) return uint16_t(sign | 0x7c00 | (m ? (m >> 13) | 0x200 : 0));
    if (e > 142) return uint16_t(sign | 0x7c00);
    if (e < 102) return uint16_t(sign);
    if (e < 113) {
        const uint32_t v = m | 0x800000, shift = 126 - e;
        return uint16_t(sign | ((v + ((1u << (shift - 1)) - 1) + ((v >> shift) & 1)) >> shift));
    }
    const uint32_t v = ((e - 112) << 23) | m;
    return uint16_t(sign | ((v + 0xfff + ((v >> 13) & 1)) >> 13));
}

// Wine ucrtbase roundf: ties away from zero, integral large values/NaNs return their original bits.
float roundAway(float f) {
    uint32_t u = std::bit_cast<uint32_t>(f);
    const int e = int((u >> 23) & 255) - 127;
    if (e >= 23) return f;
    if (e < -1) return simd::mul_ss(f, 0.f);
    if (e == -1) return std::bit_cast<float>((u & 0x80000000u) | 0x3f800000u);
    const uint32_t mask = 0x7fffffu >> e;
    u = (u + (0x400000u >> e)) & ~mask;
    return std::bit_cast<float>(u);
}

template<class T> T objectRead(const Msm2SceneObject& a, size_t off) {
    T value; std::memcpy(&value, a.data()+off, sizeof value); return value;
}
template<class T> void objectWrite(Msm2SceneObject& a, size_t off, T value) {
    std::memcpy(a.data()+off, &value, sizeof value);
}
float maximumScale(const Msm2SceneObject& a) {
    auto magnitude = [&](size_t off) { return std::bit_cast<float>(objectRead<uint32_t>(a,off)&0x7fffffffu); };
    return msm2::fmax_sse(msm2::fmax_sse(magnitude(0x78),magnitude(0x74)),magnitude(0x70));
}

}  // namespace

std::array<uint32_t,4> msm2PackedBounds(std::array<float,3> centre,std::array<float,3> extent,
                                      float radius,float positionScale) {
    // Native 2b59d90 uses 1/256 / scale, Wine roundf, then CVTTSS2SI.
    const float inverse=simd::div_ss(.00390625f,positionScale);
    const auto rounded=[](float f){return simd::cvttss_si32(simd::set_ss(roundAway(f)));};
    std::array<uint32_t,4> out{};
    for(size_t i=0;i<3;++i) {
        out[i]=uint32_t(std::clamp(rounded(simd::mul_ss(inverse,centre[i])),-32768,32767));
        out[3]|=uint32_t(std::clamp(rounded(simd::mul_ss(inverse,extent[i])),0,255))<<(8*i);
    }
    const float scaled=simd::mul_ss(simd::mul_ss(inverse,.5f),radius);
    const int quantized=simd::cvttss_si32(simd::round_ss<2>(simd::setzero_ps(),simd::set_ss(scaled)));
    out[3]|=uint32_t(std::clamp(quantized,0,255))<<24;
    return out;
}

std::array<uint32_t,152> msm2Viewport(const Camera& current, const Camera& previous,
                                     const Msm2ViewportSettings& settings) {
    std::array<uint32_t,152> out{};
    auto store = [&](size_t offset,std::span<const float> words) {
        std::memcpy(out.data()+offset/4,words.data(),words.size_bytes());
    };
    auto four = [&](size_t offset,std::array<float,4> words) { store(offset,words); };
    auto camera = [&](const Camera& c,size_t transformOffset,size_t clipOffset,size_t screenOffset,
                      std::array<float,2> jitter) {
        if(c.width<=0 || c.height<=0 || !(c.vfovDeg>0 && c.vfovDeg<180))
            throw std::runtime_error("MSM2 viewport invalid camera dimensions/FOV");
        auto norm=[](Vec3 v) {
            const float length=std::sqrt((v.x*v.x+v.y*v.y)+v.z*v.z);
            if(!(length>0)) throw std::runtime_error("MSM2 viewport invalid camera direction");
            return Vec3{v.x/length,v.y/length,v.z/length};
        };
        auto cross=[](Vec3 a,Vec3 b) { return Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; };
        auto native=[](Vec3 a) { return std::array<float,3>{a.x,a.z,-a.y}; };
        const Vec3 f=norm({c.target.x-c.eye.x,c.target.y-c.eye.y,c.target.z-c.eye.z});
        const Vec3 r=norm(cross(f,c.up)),u=cross(r,f);
        const auto forward=native(f),right=native(r),up=native(u),eye=native(c.eye);
        const float tv=std::tan(c.vfovDeg*.5f*3.14159265f/180.f),th=tv*float(c.width)/float(c.height);
        for(size_t row=0;row<3;++row) {
            const auto& axis=row==0?right:row==1?up:forward;
            four(transformOffset+16*row,{axis[0],axis[1],axis[2],0});
            four(clipOffset+16*row,{right[row]/th-jitter[0]*forward[row],
                                  up[row]/tv+jitter[1]*forward[row],0,forward[row]});
        }
        four(transformOffset+48,{eye[0],eye[1],eye[2],1});
        four(clipOffset+48,{0,0,settings.nearClip,0});
        // Shader reconstruction: view xy = depth * (ScreenToViewA.xy * pixelUV + .zw).
        four(screenOffset,{2*th,-2*tv,th*(jitter[0]-1),tv*(1-jitter[1])});
        return std::array<float,4>{1/th,-1/tv,-jitter[0],-jitter[1]};
    };
    if(!(settings.nearClip>0 && settings.farClip>settings.nearClip))
        throw std::runtime_error("MSM2 viewport invalid clip interval");
    four(464,camera(current,0,64,496,settings.jitter));
    four(480,camera(previous,192,128,256,settings.previousJitter));
    four(272,{1,0,0,0});four(512,{1,0,settings.nearClip,1/settings.nearClip});
    four(288,{1,float(current.width)/float(current.height),0,0});
    four(432,{0,0,0,1e6f}); // GTA's main view supplies no custom clipping plane.
    four(528,{float(current.width),float(current.height),1,0});
    four(544,{1.f/current.width,1.f/current.height,2.f/current.width,2.f/current.height});
    four(560,{settings.nearClip,settings.farClip,settings.frameRandom,settings.viewRandom});
    four(576,{1,0,0,0});
    out[456/4]=settings.temporalIndex,out[460/4]=settings.miscFlags;
    return out;
}

Msm2WorldGpuSettings Msm2WorldGpuSettings::Defaults() {
    // RenderSettingsUser c144400 +238/d0/2a8/2b0/2a0/2a4/6c/70/74/274;
    // RayTracingSettings c144190 +48/4c/1c. Native reflection defaults, not file-image zeros.
    return {64,1.5f,.5f,.32f,.44f,8,100,0,0,60,200,1.35f,0,0,64,false,false,0,0};
}

void msm2WorldGpu(std::array<uint32_t,296>& out,const Msm2WorldGpuInput& input) {
    if(!input.settings) throw std::runtime_error("MSM2 world settings missing");
    const auto& cfg=*input.settings;
    const auto ctx=input.context,view=input.view,at=input.atmosphere,key=input.shadow;
    auto read=[]<class T>(std::span<const uint8_t> s,size_t p) {
        if(p+sizeof(T)>s.size()) throw std::runtime_error("MSM2 world source view too short");
        T v;std::memcpy(&v,s.data()+p,sizeof v);return v;
    };
    auto f=[&](auto s,size_t p) { return read.template operator()<float>(s,p); };
    auto u=[&](auto s,size_t p) { return read.template operator()<uint32_t>(s,p); };
    auto b=[&](auto s,size_t p) { return read.template operator()<uint8_t>(s,p); };
    auto i16=[&](auto s,size_t p) { return read.template operator()<int16_t>(s,p); };
    auto i8=[&](auto s,size_t p) { return read.template operator()<int8_t>(s,p); };
    auto q=[&](auto s,size_t p) { return read.template operator()<uint64_t>(s,p); };
    auto put=[&](size_t p,float v) { out[p/4]=std::bit_cast<uint32_t>(v); };
    auto copy=[&](size_t p,auto s,size_t from,size_t count) {
        if(from+count>s.size()) throw std::runtime_error("MSM2 world source copy too short");
        std::memcpy(out.data()+p/4,s.data()+from,count);
    };
    auto zero=[&](size_t p,size_t count) { std::memset(out.data()+p/4,0,count); };
    float (*mul)(float,float)=simd::mul_ss,(*add)(float,float)=simd::add_ss,(*sub)(float,float)=simd::sub_ss,(*div)(float,float)=simd::div_ss;
    float delta=0,aoSun=.25f,aoSkin=.25f,adaptedScale=1,forceScale=1,blur=0,wx=1,wz=1;
    std::array<uint32_t,3> wind{},eye{};
    if(!view.empty()) {
        for(size_t n=0;n<3;++n)eye[n]=u(view,0x30+4*n),wind[n]=u(view,0x1b7c+4*n);
        delta=f(view,0x1b50);
        blur=std::bit_cast<float>(u(input.targets,0x1680c)); // supplied dimensions are the view's +18e0 target-manager fields
        const auto bounded=[](float v,float fallback) {
            if((std::bit_cast<uint32_t>(v)&0x7f800000u)==0x7f800000u)return fallback;
            return msm2::fmin_sse(msm2::fmax_sse(v,.0001f),100.f);
        };
        aoSun=bounded(f(view,0x1980),aoSun),aoSkin=bounded(f(view,0x1984),aoSkin);
        wx=mul(mul(div(cfg.value4D0,float(u(input.targets,0x16810))),f(view,0x448)),std::bit_cast<float>(0x39888889u));
        wz=mul(mul(div(cfg.value4D0,float(u(input.targets,0x16814))),f(view,0x44c)),std::bit_cast<float>(0x39f2b9d6u));
        forceScale=div(float(u(input.targets,0xad40)),cfg.value638);
        out[1024/4]=input.rippleBlockerId;
    }
    auto exposureSum=[&]() {
        return q(at,0x1d0)||u(at,0x1c4)?add(f(at,0x154),f(at,0x150)):0.f;
    };
    if(!at.empty()) {
        if(!view.empty() && (b(view,0x13fa)||u(view,0x1db4)==3)) {
            aoSkin=aoSun=msm2::crt_expf(mul(sub(sub(f(at,0xb4),add(exposureSum(),f(at,0xb8))),13.f),std::bit_cast<float>(0x3f317218u)));
        }
        adaptedScale=msm2::crt_expf(mul(exposureSum(),std::bit_cast<float>(0xbf317218u)));
    }
    std::copy(eye.begin(),eye.end(),out.begin()+1008/4);
    // Native UCOMISS/JNE also selects the fallback on unordered (NaN), preserving the selected raw bits.
    const float timer=f(ctx,0x560);
    out[1]=timer==0||std::isnan(timer)?u(ctx,0x79c):u(ctx,0x560);put(8,delta);
    out[12/4]=at.empty()?0:u(at,0x38);out[1004/4]=at.empty()?0:u(at,0x6dc);
    out[0]=u(ctx,0x7b0);std::copy(wind.begin(),wind.end(),out.begin()+16/4);
    out[1020/4]=!at.empty()&&!(f(at,0x404)<=0)?u(at,0x3fc):0;
    out[28/4]=cfg.frameIndex;
    out[924/4]=view.empty()?0:u(ctx,0x918);
    put(1180,b(ctx,0x270)?1:f(ctx,0x918));
    put(920,cfg.value6A8>0?div(1.f,cfg.value6A8):0);
    put(1068,cfg.hdrEnabled?sub(mul(msm2::crt_powf(div(mul(cfg.hdrValue2910,1.075f),cfg.hdrValue2918),std::bit_cast<float>(0x3ed55555u)),1.055f),.055f):1);
    if(input.rtProbes.empty())out[1072/4]=out[1076/4]=UINT32_MAX,out[1080/4]=0;
    else copy(1072,input.rtProbes,0xc,12);
    out[1084/4]=0;
    const bool cascades=!key.empty() && !(f(key,0x1c)<1 && (i8(key,0xd)!=0||i8(key,0xe)<1)) && int(i8(key,0xd))+int(i8(key,0xe))>=1;
    if(cascades) {
        copy(304,key,0xc0,96);copy(400,key,0x80,48);
        const int count=int(i8(key,0xd))+int(i8(key,0xe));
        if(input.cascades.size()<size_t(count))throw std::runtime_error("MSM2 world shadow cascade unresolved");
        for(size_t n=0;n<8;++n) {
            const auto& c=input.cascades[std::min(n,size_t(count-1))];
            std::memcpy(out.data()+(448+16*n)/4,c.scale.data(),16);
            std::memcpy(out.data()+(576+16*n)/4,c.bias.data(),16);
            std::memcpy(out.data()+(704+16*n)/4,c.clamp.data(),16);
        }
        out[1064/4]=i8(key,0xe)?uint32_t(int(i8(key,0xd))):UINT32_MAX;
    } else {
        zero(304,144);for(size_t n=0;n<4;++n)put(384+4*n,2);
        put(400,1);put(420,1);put(440,1);zero(448,384);out[1064/4]=UINT32_MAX;
    }
    if(key.empty()) {
        zero(288,12);put(292,1);zero(272,12);
    } else {
        for(size_t n=0;n<3;++n)out[(288+4*n)/4]=u(key,4*n)^0x80000000u;
        copy(272,key,0x10,12);
    }
    if(!key.empty() && (read.template operator()<uint16_t>(key,0x34)&0x7fff)) {
        put(832,mul(float(int(i16(key,0x30))+1),0x1p-12f));put(836,mul(float(int(i16(key,0x32))+1),0x1p-11f));
        put(840,b(ctx,0x26f)?-1.f:mul(float(int(read.template operator()<uint16_t>(key,0x34)&0x7fff)-2),0x1p-12f));
        put(844,div(.5f,f(key,0x2c)));
    } else zero(832,16);
    put(284,msm2::fmax_sse(at.empty()?0:f(at,0x5c),.03f));
    zero(848,16);
    if(!key.empty()&&!input.cloud.empty()) {
        put(848,b(input.cloud,0x164)?1:0);copy(852,input.cloud,0x168,4);copy(856,input.cloud,0x170,4);
    }
    put(268,mul(aoSun,adaptedScale));put(300,aoSkin);out[1028/4]=u(ctx,0x8a8);out[956/4]=u(ctx,0x8ac);
    put(128,forceScale);put(908,mul(.5f,cfg.value638));
    for(const auto [to,from,count]:std::array<std::array<size_t,3>,16>{{
        {224,0x7b8,12},{112,0x7d4,12},{60,0x7e0,4},{48,0x7c8,12},{96,0x804,16},{132,0x7c4,4},
        {64,0x7e4,16},{80,0x7f4,16},{1032,0x824,8},{144,0x82c,32},{176,0x84c,32},{208,0x86c,16},
        {864,0x890,12},{876,0x88c,4},{892,0x888,4},{896,0x89c,12}}})copy(to,ctx,from,count);
    out[136/4]=at.empty()?0:u(at,0x2a8);out[140/4]=at.empty()?0:u(at,0x2ac);
    // Native 0x296ff70 / 0x296ff40: normalize chroma by luminance, then multiply the grid's two colours.
    auto colour=[&](size_t p) {
        std::array<float,3> c{f(at,p),f(at,p+4),f(at,p+8)};
        const float lum=add(add(mul(c[1],.7152f),mul(c[0],.2126f)),mul(c[2],.0722f));
        if(lum>0)for(auto& v:c)v=mul(v,div(f(at,p+12),lum));else c={};
        return c;
    };
    if(b(ctx,0x4bb))zero(880,12),zero(944,12);
    else if(at.empty())for(size_t n=0;n<3;++n)put(880+4*n,1),put(944+4*n,1);
    else {
        const auto first=colour(0x60),second=colour(0x70);
        for(size_t n=0;n<3;++n)put(880+4*n,mul(first[n],second[n])),put(944+4*n,first[n]);
    }
    put(928,blur);out[932/4]=cfg.performanceMode;out[1168/4]=cfg.performanceMode==1||cfg.forceFastSsr?1:0;
    const float limit=msm2::fmin_sse(msm2::fmax_sse(add(cfg.glossThreshold,cfg.glossInterval),0),1);
    const float threshold=cfg.performanceMode==1||cfg.forceFastSsr?add(cfg.glossThreshold,mul(sub(limit,cfg.glossThreshold),.4f)):cfg.glossThreshold;
    put(960,threshold);put(964,div(1,sub(limit,threshold)));copy(968,ctx,0x980,8);copy(912,ctx,0x988,8);
    uint64_t lights=0;
    if(!input.lightLookup.empty())lights=u(input.lightLookup,b(ctx,0x251)?0:0x18);
    put(32,view.empty()?0:float(u(input.targets,0x5f18)));put(36,view.empty()?0:float(u(input.targets,0x5f1c)));
    out[44/4]=uint32_t((lights+31)>>5);
    put(40,div(1024,msm2::fmax_sse(input.lightLookup.empty()?0:f(input.lightLookup,8),1024)));
    copy(240,at.empty()?std::span<const uint8_t>{}:at,at.empty()?0:0x340,at.empty()?0:8);
    if(at.empty())zero(240,16);else copy(248,at,0x338,8);
    put(256,cfg.value6B0);put(260,cfg.value6A0);put(264,cfg.value6A4);put(936,float(cfg.terrainQuadsPerMeter));
    out[940/4]=u(ctx,0x8f0);copy(976,ctx,0x8f4,8);copy(984,ctx,0x8fc,8);
    if(view.empty())zero(992,12);else copy(992,view,0x1b58,12);
    auto rayOrigin=input.debugRayOrigin;float rayExtent=input.debugRayExtent;
    if(!b(ctx,0x91c)) {
        rayExtent=view.empty()?0:40;
        for(size_t n=0;n<3;++n)rayOrigin[n]=view.empty()?0:add(mul(cfg.value1AC,f(view,0x20+4*n)),f(view,0x30+4*n));
    }
    const float extent=msm2::fmax_sse(rayExtent,1);
    put(1040,div(16,extent));for(size_t n=0;n<3;++n)put(1044+4*n,sub(rayOrigin[n],extent));
    out[1056/4]=u(ctx,0x978);put(1172,div(1,f(ctx,0x408)));out[1176/4]=b(ctx,0x3f4)==0;
    const int debug=int32_t(u(ctx,0x360));uint32_t mask=debug==6?2:debug==7?4:debug==5?16:debug==3?8:debug==8?32:UINT32_MAX;
    if(b(ctx,0x365)&&debug!=8)mask=0x120;out[1060/4]=mask;
    const bool fx=q(ctx,0x908)&&b(ctx,0x91e);
    put(1088,fx&&(!b(ctx,0x369)||!u(ctx,0x418)||b(ctx,0x36d))?1:0);put(1096,wx);put(1100,wz);
    if(input.wind.empty())zero(1104,32);
    else {
        copy(1104,input.wind,0,12);put(1116,view.empty()?0:f(view,0x1b94));
        copy(1120,input.wind,0xc,4);copy(1124,input.wind,0x14,4);
        put(1128,div(1,f(input.wind,0xc)));put(1132,div(1,f(input.wind,0x10)));
    }
    put(1136,cfg.value46C);put(1140,div(1,cfg.value470));put(1144,cfg.value474);
    out[1148/4]=at.empty()?0:u(at,0x6e0);copy(1152,ctx,0xb4,8);out[1160/4]=u(ctx,0x3b0);
    uint32_t flags=0;for(size_t n=0;n<8;++n)if(b(ctx,0x41d+n))flags|=1u<<n;
    if(!key.empty()&&!u(key,0x5050))flags&=~64u;
    if(!input.lightLookup.empty()&&!b(input.lightLookup,0xe))flags&=~128u;
    out[1164/4]=flags;
}

void msm2InitSceneObject(Msm2SceneObject& a, const Msm2Matrix& world) {
    std::memcpy(a.data(),world.data(),64);
    std::fill(a.begin()+0x40,a.begin()+0x5c,0);
    msm2::Mat4 matrix;std::memcpy(&matrix,world.data(),64);
    msm2::Vec3 scale;
    const uint8_t cls=msm2::ledge::MatrixClass(matrix,&scale);
    objectWrite(a,0x70,scale);
    objectWrite(a,0x5c,(objectRead<uint32_t>(a,0x5c)&0xffffffe0u)|cls);
    a[0x5f]=0;
    objectWrite(a,0x7c,0x140u);
    objectWrite(a,0x80,uint64_t(0));objectWrite(a,0x88,uint64_t(0));
    objectWrite(a,0x90,UINT64_MAX);objectWrite(a,0x98,uint16_t(0xffff));
    float seed=simd::mul_ss(roundAway(simd::mul_ss(world[12],3.f)),std::bit_cast<float>(0x4179999au));
    seed=simd::add_ss(simd::mul_ss(roundAway(simd::mul_ss(world[13],3.f)),std::bit_cast<float>(0x41cccccdu)),seed);
    seed=simd::add_ss(simd::mul_ss(roundAway(simd::mul_ss(world[14],3.f)),std::bit_cast<float>(0x42366666u)),seed);
    const uint32_t hash=uint32_t(simd::cvttss_si64(simd::set_ss(seed)));
    objectWrite(a,0x9a,uint16_t((hash>>16)^hash));
    objectWrite(a,0x9c,0u);objectWrite(a,0xa0,0xffffff00u);objectWrite(a,0xa4,0xffffu);
    objectWrite(a,0xa8,0x04000000u);objectWrite(a,0xac,0xffu);
    std::fill(a.begin()+0xb0,a.begin()+0xe8,0);
    objectWrite(a,0xe8,0x00ffffffu);objectWrite(a,0xec,uint16_t(0xffff));a[0xef]=0xff;
    objectWrite(a,0xf0,0u);objectWrite(a,0xf4,0x3c000000u);objectWrite(a,0xf8,uint64_t(0x3c003c00));
    std::fill(a.begin()+0x100,a.begin()+0x110,0);
    objectWrite(a,0x110,0xffffu);
    std::fill(a.begin()+0x114,a.begin()+0x130,0);
    objectWrite(a,0x130,UINT32_MAX);
    std::fill(a.begin()+0x134,a.end(),0);
}

std::array<uint16_t,256> msm2ObjectDither(const std::string& dir) {
    const auto data=msm2::assets::InstalledImage(dir).bytes(0xa018890,512);
    std::array<uint16_t,256> out;std::memcpy(out.data(),data.data(),data.size());return out;
}

Msm2FixedStates::Msm2FixedStates(const std::string& dir,bool conservativeRasterization) {
    // Original state initialization 2c88630: blend stride108, raster30, depth34.
    msm2::assets::InstalledImage native(dir);
    const auto b=native.bytes(0x9f5c7c0,sizeof blend),r=native.bytes(0x9f5e080,sizeof raster);
    std::memcpy(blend.data(),b.data(),b.size());std::memcpy(raster.data(),r.data(),r.size());
    const auto d=native.bytes(0x9f5e530,sizeof depth);std::memcpy(depth.data(),d.data(),d.size());
    // Original2c88630 disables the conservative flag in every raster record when unavailable.
    if(!conservativeRasterization)for(auto& state:raster)state.back()=0;
    const auto s=native.bytes(0x9f5ed20,sizeof samplers);std::memcpy(samplers.data(),s.data(),s.size());
}

void msm2InitSceneTemplate(Msm2SceneObject& a) {
    const Msm2Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::fill(a.begin()+0x40,a.begin()+0x80,0);
    msm2InitSceneObject(a,identity);
}

std::array<uint32_t,32> msm2RigidObjectGpu(const Msm2SceneObject& description,
                                        const msm2::assets::Model& model,
                                        const std::array<uint16_t,256>& dither) {
    Msm2SceneObject a{};msm2InitSceneTemplate(a);
    msm2::ledge::CurveXform placed;std::memcpy(&placed,a.data(),sizeof placed);
    msm2::Mat4 matrix;std::memcpy(&matrix,description.data(),sizeof matrix);
    const msm2::Vec3 centre{model.boundsSphere[0],model.boundsSphere[1],model.boundsSphere[2]};
    const msm2::Vec3 half{model.boundsHalf[0],model.boundsHalf[1],model.boundsHalf[2]};
    const auto scale=objectRead<msm2::Vec3>(description,0x70);
    msm2::ledge::SetHeaderClassified(placed,matrix,centre,model.boundsSphere[3],half,description[0x5c]&31,scale,0);
    std::memcpy(a.data(),&placed,sizeof placed);
    // 2b16990's model flag mapping does not alter bits32/33 consumed by2b18450.
    objectWrite(a,0x88,objectRead<uint64_t>(description,0x88)&~(uint64_t(1)<<38));
    a[0xa0]=model.sceneKind;
    for(const auto offset:{0x9au,0x9cu,0xa6u})objectWrite(a,offset,objectRead<uint16_t>(description,offset));
    a[0xac]=description[0xac];
    std::memcpy(a.data()+0xf0,description.data()+0xf0,12);
    return msm2ObjectGpu(a,{model.sceneFields[0],model.sceneFields[1],false,nullptr,&dither});
}

Msm2LightingLookups::Msm2LightingLookups(const msm2::assets::Archives& archives,const std::string& dir)
    : noise(msm2::assets::LoadTexture(archives,"required/textures/bluenoise/scalar/bluenoise_scalar_128.texture")),
      skinProfiles(msm2::assets::LoadTexture(archives,"required/textures/char-skin-profiles-srgb_1d.texture")) {
    // TextureDefaultsInit 2d9f630..2d9f6f0: RG table expands to RGBA16F; layers1/2 are copied, layer3 stays zero.
    msm2::assets::InstalledImage native(dir);
    brdf={64,64,4,1,10,std::vector<uint8_t>(0x20000)};
    const auto rg=native.bytes(0x82b19b0,0x4000);
    for(size_t i=0;i<4096;++i) std::memcpy(brdf.data.data()+8*i,rg.data()+4*i,4);
    const auto layer1=native.bytes(0x9f81870,0x8000),layer2=native.bytes(0x9f89870,0x8000);
    std::memcpy(brdf.data.data()+0x8000,layer1.data(),layer1.size());
    std::memcpy(brdf.data.data()+0x10000,layer2.data(),layer2.size());
}

std::array<uint32_t,32> msm2UnshadowedLightGpu(std::span<const uint8_t> light,float zBinScale) {
    if(light.size()<0x158)throw std::runtime_error("MSM2 light entry too short");
    auto read=[&]<class T>(size_t p) { T v;std::memcpy(&v,light.data()+p,sizeof v);return v; };
    auto u=[&](size_t p) { return read.template operator()<uint32_t>(p); };
    auto f=[&](size_t p) { return read.template operator()<float>(p); };
    const uint8_t type=light[0x101];
    if(type>2 || (light[0x100]&1) || read.template operator()<uint16_t>(0x10a) ||
       !(f(0xcc)<=0) || (read.template operator()<uint16_t>(0x14c)&0x7fff) ||
       read.template operator()<uint64_t>(0x138))
        throw std::runtime_error("MSM2 light requires optional volume packing");
    std::array<uint32_t,32> out{};
    auto copy=[&](size_t dst,size_t src,size_t bytes) { std::memcpy(out.data()+dst/4,light.data()+src,bytes); };
    auto put=[&](size_t p,float v) { out[p/4]=std::bit_cast<uint32_t>(v); };
    copy(0,0x80,12);copy(16,0x90,12);copy(32,0xa0,12);
    float radius=f(0xf0),length=f(0xf4);
    if(radius<0) {
        const float twice=std::bit_cast<float>(std::bit_cast<uint32_t>(simd::add_ss(radius,radius))&0x7fffffffu);
        if(twice>length) {
            radius=simd::mul_ss(length,-.5f);length=twice;
            for(size_t i=0;i<3;++i)out[i]=u(0x90+4*i),out[4+i]=u(0x80+4*i)^0x80000000u;
        }
    }
    put(12,radius);put(28,length);copy(44,0xf8,4);copy(48,0xb0,12);
    put(60,simd::div_ss(1.f,msm2::fmax_sse(f(0xdc),std::bit_cast<float>(0x3727c5acu))));
    copy(64,0x70,16);
    if(type==1)copy(80,0xd0,8);else put(80,0),put(84,1);
    copy(88,0x110,8);
    auto bin=[&](float depth) {
        const float scaled=simd::mul_ss(zBinScale,depth);
        return uint32_t(simd::cvttss_si32(simd::round_ss<1>(simd::setzero_ps(),simd::set_ss(scaled))));
    };
    out[24]=((bin(f(0x11c))+1u)<<16)|bin(f(0x118));
    const uint32_t flags=u(0x104);
    out[25]=((flags>>11&1u)<<10)|((flags>>2&1u)<<9)|((flags>>10&1u)<<8)|((flags>>9&1u)<<7)|
            ((flags>>6&1u)<<3)|((flags>>5&1u)<<2)|((flags>>24&1u)<<4)|uint32_t(type==0)|
            (uint32_t(half(f(0xec)))<<16);
    out[26]=UINT32_MAX;copy(120,0x10c,4);
    return out;
}

std::array<uint8_t,0x158> msm2GtaLightEntry(const DeferredLight& light,float hdrScale) {
    const auto& p=light.params;
    const int type=int(p[4][0]);
    if(type!=1&&type!=2&&type!=4)throw std::runtime_error("GTA light emitter family unsupported");
    if(p[6][0]!=0||p[6][1]!=0||p[6][2]!=0||p[6][3]<0)
        throw std::runtime_error("GTA local light needs native clip-volume bridge");
    std::array<uint8_t,0x158> result{};
    auto put=[&]<class T>(size_t offset,T v) { std::memcpy(result.data()+offset,&v,sizeof v); };
    auto axis=[&](size_t offset,Vec4f v) { put(offset,v[0]);put(offset+4,v[2]);put(offset+8,-v[1]); };
    // GTA's primitives are ideal point or line emitters; unlike MSM2's area lights they have no bulb surface.
    if(type==1) {
        put(0x80,1.f);put(0x94,1.f);put(0xa8,1.f);
    } else {
        const Vec3 direction{p[1][0],p[1][1],p[1][2]};
        const Vec3 seed=std::abs(direction.z)<.9f?Vec3{0,0,1}:Vec3{1,0,0};
        const Vec3 cross{direction.y*seed.z-direction.z*seed.y,direction.z*seed.x-direction.x*seed.z,direction.x*seed.y-direction.y*seed.x};
        const float norm=std::sqrt(cross.x*cross.x+cross.y*cross.y+cross.z*cross.z);
        if(!(norm>0))throw std::runtime_error("GTA light has no emitter direction");
        const Vec4f perpendicular{cross.x/norm,cross.y/norm,cross.z/norm,0};
        const Vec4f third{direction.y*perpendicular[2]-direction.z*perpendicular[1],
                          direction.z*perpendicular[0]-direction.x*perpendicular[2],
                          direction.x*perpendicular[1]-direction.y*perpendicular[0],0};
        // Capsule axisX follows its segment; spot axisZ follows its beam. Other zero-radius axes only define a basis.
        const size_t along=type==4?0x80:0xa0,across=type==4?0xa0:0x80;
        axis(along,p[1]);
        axis(across,perpendicular);axis(0x90,third);
    }
    const float length=type==4?p[5][0]:0;
    const Vec4f centre{simd::add_ss(p[0][0],simd::mul_ss(length*.5f,p[1][0])),
                       simd::add_ss(p[0][1],simd::mul_ss(length*.5f,p[1][1])),
                       simd::add_ss(p[0][2],simd::mul_ss(length*.5f,p[1][2])),0};
    axis(0xb0,centre);
    for(size_t c=0;c<3;++c)put(0x70+4*c,simd::mul_ss(simd::mul_ss(p[3][c],p[3][3]),hdrScale));
    put(0x7c,p[8][2]);put(0xf4,length);put(0xdc,p[4][1]);put(0xcc,-1.f);
    result[0x101]=uint8_t(type==1?0:type==2?1:2);
    put(0xd0,p[5][3]);put(0xd4,p[5][2]);
    // No GTA axial cut, optional volume, gobo or local-shadow atlas is hosted by the existing scene renderer.
    put(0x110,-1e20f);put(0x114,1e20f);put(0x11c,10000.f);
    return result;
}

std::array<uint32_t,4> msm2GtaLightBounds(const DeferredLight& light,const Camera& camera) {
    const auto viewport=msm2Viewport(camera,camera,{.25f,10000});
    std::array<double,3> axis[3];
    for(size_t row=0;row<3;++row)for(size_t c=0;c<3;++c)axis[row][c]=std::bit_cast<float>(viewport[4*row+c]);
    const double invTanX=std::bit_cast<float>(viewport[116]),invTanY=-std::bit_cast<float>(viewport[117]);
    double xMin=1e100,yMin=1e100,xMax=-1e100,yMax=-1e100,minDepth=1e100,maxDepth=-1e100;
    for(uint32_t corner=0;corner<8;++corner) {
        const double gta[]{double((corner&1?light.boxMax:light.boxMin)[0])-camera.eye.x,
                           double((corner&2?light.boxMax:light.boxMin)[1])-camera.eye.y,
                           double((corner&4?light.boxMax:light.boxMin)[2])-camera.eye.z};
        const double native[]{gta[0],gta[2],-gta[1]};double ray[3]{};
        for(size_t row=0;row<3;++row)for(size_t c=0;c<3;++c)ray[row]+=axis[row][c]*native[c];
        minDepth=std::min(minDepth,ray[2]);maxDepth=std::max(maxDepth,ray[2]);
        if(ray[2]<=.25)continue;
        const double x=(.5+.5*ray[0]/ray[2]*invTanX)*camera.width;
        const double y=(.5-.5*ray[1]/ray[2]*invTanY)*camera.height;
        xMin=std::min(xMin,x);xMax=std::max(xMax,x);yMin=std::min(yMin,y);yMax=std::max(yMax,y);
    }
    const uint32_t width=(uint32_t(camera.width)+7)/8,height=(uint32_t(camera.height)+7)/8;
    if(maxDepth<=0)return {};
    if(minDepth<=.25)return {0,0,width,height};
    const auto bound=[](double value,uint32_t maximum) { return uint32_t(std::clamp(value,0.,double(maximum))); };
    return {bound(std::floor(xMin/8)-1,width),bound(std::floor(yMin/8)-1,height),
            bound(std::ceil(xMax/8)+1,width),bound(std::ceil(yMax/8)+1,height)};
}

std::array<uint32_t,296> msm2GtaWorld(const LightingConstants& lighting,const Camera& camera,
                                    const Conditions& conditions,uint32_t frame,uint32_t lightCount,float deltaTime) {
    if(!std::isfinite(deltaTime)||deltaTime<=0)throw std::invalid_argument("MSM2 world requires actual positive frame dt");
    std::array<uint8_t,0x1200> context{};
    std::array<uint8_t,0x1e00> view{};
    std::array<uint8_t,0x16820> targets{};
    std::array<uint8_t,0x5100> key{};
    std::array<uint8_t,0x80> lookup{};
    auto put=[]<class T>(auto& data,size_t offset,T value) { std::memcpy(data.data()+offset,&value,sizeof value); };
    const auto viewport=msm2Viewport(camera,camera,{.25f,10000});
    for(size_t c=0;c<3;++c)put(view,0x20+4*c,std::bit_cast<float>(viewport[8+c])),put(view,0x30+4*c,std::bit_cast<float>(viewport[12+c]));
    put(view,0x448,float(camera.width));put(view,0x44c,float(camera.height));
    put(view,0x1980,1.f);put(view,0x1984,1.f);put(view,0x1b50,deltaTime);
    put(targets,0x16810,uint32_t(camera.width));put(targets,0x16814,uint32_t(camera.height));put(targets,0xad40,uint32_t(64));
    put(context,0x408,1.f);put(context,0x8ac,lighting.globalScalars3[2]);put(context,0x8f0,conditions.wetness);
    put(context,0x79c,float(conditions.timerMs)*.001f);put(context,0x890,camera.eye.x);put(context,0x894,camera.eye.z);put(context,0x898,-camera.eye.y);
    // The native writer negates the key vector; GTA's directional vector already points along light travel.
    put(key,0,lighting.gDirectionalLight[0]);put(key,4,lighting.gDirectionalLight[2]);put(key,8,-lighting.gDirectionalLight[1]);
    for(size_t c=0;c<3;++c)put(key,0x10+4*c,simd::mul_ss(lighting.gDirectionalColour[c],lighting.globalScalars3[2]));
    put(lookup,0x18,lightCount);put(lookup,8,10000.f);
    auto settings=Msm2WorldGpuSettings::Defaults();settings.frameIndex=frame;
    Msm2WorldGpuInput input{context,view,targets,{},key,{},lookup,{},{}};input.settings=&settings;
    std::array<uint32_t,296> result{};msm2WorldGpu(result,input);
    // GTA owns the real shadow evaluation (t99 low22 bits) and post exposure; native deferred owns the suit BRDF.
    result[1084/4]=1u<<8;
    result[32/4]=std::bit_cast<uint32_t>(1/8.f);result[36/4]=result[32/4];
    return result;
}

std::array<uint32_t,32> msm2ObjectGpu(const Msm2SceneObject& a, const Msm2ObjectGpuRefs& refs) {
    std::array<uint32_t,32> out{};
    for(size_t column=0;column<3;++column)
        for(size_t row=0;row<4;++row) out[4*column+row]=objectRead<uint32_t>(a,16*row+4*column);
    for(size_t row=0;row<3;++row) {
        float inverse=1;
        if(!(a[0x5c]&16)) {
            const float x=objectRead<float>(a,16*row),y=objectRead<float>(a,16*row+4),z=objectRead<float>(a,16*row+8);
            const float sum=simd::add_ss(simd::add_ss(simd::mul_ss(x,x),simd::mul_ss(y,y)),simd::mul_ss(z,z));
            inverse=simd::div_ss(1.f,msm2::fmax_sse(sum,0x1p-15f)); // 0x3115200
        }
        out[12+row]=std::bit_cast<uint32_t>(inverse);
    }
    const float scale=maximumScale(a);
    out[15]=std::bit_cast<uint32_t>(scale);
    const int16_t a6=objectRead<int16_t>(a,0xa6),c9=objectRead<int16_t>(a,0x9c);
    out[16]=half(simd::mul_ss(float(a[0xac]),std::bit_cast<float>(0x3b808081u)))|
            (uint32_t(uint16_t(a6?a6:refs.modelA4))<<16);
    out[17]=half(simd::mul_ss(float(c9?c9:refs.model80),-0x1p-14f));
    uint16_t volume44=0,volume46=0;
    if(objectRead<uint16_t>(a,0x94)!=0xffff) {
        if(!refs.volume) throw std::runtime_error("MSM2 scene object has an unresolved volume");
        const auto& v=*refs.volume;
        volume44=half(simd::mul_ss(float(v.value44),1.525902189314365386962890625e-05f));
        volume46=half(simd::mul_ss(float(v.value46),1.525902189314365386962890625e-05f));
        out[17]|=(uint32_t(v.valueBE)|(uint32_t(v.valueBF)<<8))<<16;
        out[18]=(v.flags40&0x200000)?v.valueB8>>1:0;
        out[24]=std::bit_cast<uint32_t>(msm2::fmax_sse(simd::mul_ss(float(v.value78),0.0625f),0.f));
    }
    out[19]=objectRead<uint32_t>(a,0x120);out[20]=objectRead<uint32_t>(a,0xf6);
    out[21]=objectRead<uint16_t>(a,0xfa)|(uint32_t(volume44)<<16);
    out[22]=objectRead<uint32_t>(a,0xf0);
    uint16_t dither;
    if(refs.defaultModel) {
        const float f=simd::mul_ss(roundAway(simd::mul_ss(float(a[0x9a]),std::bit_cast<float>(0x432b9a27u))),
                                  std::bit_cast<float>(0x3b15f7ccu));
        const float floor=simd::cvtss_f32(simd::round_ss<simd::kRoundFloor>(simd::setzero_ps(),simd::set_ss(f)));
        dither=half(simd::sub_ss(f,floor));
    } else {
        if(!refs.dither) throw std::runtime_error("MSM2 scene object needs its native dither table");
        dither=(*refs.dither)[a[0x9a]];
    }
    out[23]=objectRead<uint16_t>(a,0xf4)|(uint32_t(dither)<<16);
    out[25]=half(simd::mul_ss(scale,objectRead<float>(a,0x4c)))|(uint32_t(volume46)<<16);
    out[26]=objectRead<uint32_t>(a,0x7c)<<2;
    const uint64_t flags=objectRead<uint64_t>(a,0x88);
    uint32_t kind=uint32_t(a[0xa0])+1;
    if((flags&(uint64_t(1)<<32))&&kind==1) kind=3;
    out[27]=(flags&(uint64_t(1)<<33))?8:kind*4;
    return out;
}

std::array<uint32_t, 24> msm2MaterialGpu(const Msm2MaterialGpuInput& m) {
    std::array<uint32_t, 24> out{};
    float height = 0, pass0 = 0, pass1 = 0;
    uint32_t graphFlag = 0;
    if (m.runtimeFlags & 0x80) {
        graphFlag = uint32_t((m.graphFlags >> 39) & 1) << 27;
        if (m.runtimeFlags & 0x200) {
            if (m.passes.empty()) throw std::runtime_error("MSM2 material parallax graph has no pass");
            if (m.passes[0].flags & 0xc0) height = m.passes[0].value44;
        }
        if (!m.passes.empty()) pass0 = m.passes[0].value48;
        if (m.passes.size() > 1) pass1 = m.passes[1].value48;
    }
    out[0] = half(m.value70) | (uint32_t(half(m.value74)) << 16);
    const float first = simd::mul_ss(float(m.fadeStart), 0.0039215688593685626983642578125f);
    const float last = simd::mul_ss(float(m.fadeEnd), 0.0039215688593685626983642578125f);
    out[1] = half(first) | (uint32_t(half(simd::div_ss(1.f, simd::sub_ss(last, first)))) << 16);
    out[2] = (uint32_t(m.flags) & 0xf7ffffff) | graphFlag;
    if (m.runtimeFlags & 0x4000000) out[2] |= 0x100000;
    out[3] = uint32_t(int32_t(m.valueF4));
    out[4] = (m.flags & (uint64_t(1) << 32)) ? m.valueE0 : 0;
    out[5] = half(std::bit_cast<float>(std::bit_cast<uint32_t>(m.value78) & 0x7fffffff)) | (uint32_t(half(height)) << 16);
    out[6] = m.valueB8;
    out[7] = half(pass0) | (uint32_t(half(pass1)) << 16);
    // 0x2ae7736..0x2ae77f0: 0x2ae35c0's default BRDF input block (0x5d43fc0/0x5d43fa0), not a suit override.
    const auto& brdf = m.brdf ? *m.brdf : defaultMaterialBrdf;
    std::copy(brdf.begin(), brdf.end(), out.begin() + 8);
    return out;
}

Msm2MaterialSettings Msm2MaterialSettings::Defaults() {
    return {24,10,20,20,std::bit_cast<float>(0x3ea3d70au),std::bit_cast<float>(0x3ee147aeu)};
}

std::array<uint32_t, 24> msm2MaterialGpu(const msm2::assets::Material& a, const Msm2MaterialSettings& settings) {
    auto read = [&]<class T>(size_t offset) { T value; std::memcpy(&value, a.sceneHeader.data()+offset, sizeof value); return value; };
    Msm2MaterialGpuInput m;
    m.flags = read.operator()<uint64_t>(8);
    if (m.flags & 0x08000000) throw std::runtime_error("MSM2 specialized material scene initialization is not ported");
    m.value70 = read.operator()<float>(0x30), m.value74 = read.operator()<float>(0x34);
    if (!(m.flags & 8) && (m.flags & 0x1c0) && m.value74 == 0) m.value74 = std::bit_cast<float>(0x3b008081u);
    m.value78 = read.operator()<float>(0x38);
    if (m.value78 <= 0) m.value78 = -settings.value178;
    m.valueB8 = a.sceneHeader[0x3e], m.valueF4 = read.operator()<int16_t>(0x42);
    m.valueE0 = read.operator()<uint32_t>(0x44), m.graphFlags = a.graphFlags;
    m.fadeStart = a.sceneHeader[0x40], m.fadeEnd = a.sceneHeader[0x41];
    if (!m.fadeEnd || m.fadeEnd <= m.fadeStart) {
        auto quantize = [](float f) {
            const float clamped = simd::cvtss_f32(simd::min_ss(simd::max_ss(simd::set_ss(f),simd::set_ss(0)),simd::set_ss(1)));
            return uint8_t(simd::cvttss_si32(simd::set_ss(simd::add_ss(simd::mul_ss(clamped,255.f),0.5f))));
        };
        m.fadeStart = quantize(settings.value1DC);
        m.fadeEnd = quantize(simd::add_ss(settings.value1D8,settings.value1DC));
    }
    // Special material families return before ready-graph initialization in 0x2ae5160.
    if (!(m.flags & 0x18000000)) {
        m.runtimeFlags = 0x80;
        if (m.graphFlags & 0xc0) m.runtimeFlags |= 0x200;
        for (const auto& pass : a.graphPasses) {
            m.passes.push_back({pass.flags,pass.value114,0}); // +0x48 is initialized to zero by 0x2aeedc0.
            if (pass.flags & 0x2000) m.runtimeFlags |= 0x4000000;
        }
        if (m.value78 <= 0) {
            m.value78 = -settings.value178;
            if (!a.graphPasses.empty() && a.graphPasses[0].value118 > 0) m.value78 = a.graphPasses[0].value118;
            else if (m.value78 <= 0 && a.graphPasses.size() > 1) {
                const auto first = a.graphPasses[0].flags, second = a.graphPasses[1].flags;
                if ((first & 0xc0) && !(second & 0xc0)) m.value78 = -settings.value170;
                else if ((first & 0x1000000) && !(second & 0x1000000)) m.value78 = -settings.value158;
                else if ((first & 8) && !(second & 8)) m.value78 = -settings.value174;
            }
        }
        if (!m.valueF4) m.valueF4 = a.graphValueF4;
        if (!a.graphPasses.empty() && a.graphPasses.back().type == 9) m.runtimeFlags &= ~0x80u;
    }
    std::array<uint32_t,16> brdf;
    if (!a.brdfOverride.empty()) {
        if (a.brdfOverride.size()!=32) throw std::runtime_error("MSM2 material BRDF override needs values and mask");
        const auto& base=(m.flags&0x10000000)?defaultMaterialBrdf:a.graphBrdfDefaults;
        for (size_t i=0;i<brdf.size();++i) {
            const uint32_t mask=a.brdfOverride[16+i];
            brdf[i]=(base[i]&~mask)|(a.brdfOverride[i]&mask);
        }
        m.brdf=&brdf;
    }
    return msm2MaterialGpu(m);
}

std::vector<Msm2Matrix> msm2SkinMatrices(const msm2::assets::Model& model, const msm2::pose::Pose& pose) {
    if (pose.hashes.size() != pose.model.size()) throw std::runtime_error("MSM2 entity pose hash/matrix count differs");
    std::map<uint32_t, size_t> byHash;
    for (size_t i = 0; i < pose.hashes.size(); ++i)
        if (!byHash.emplace(pose.hashes[i], i).second) throw std::runtime_error("MSM2 entity pose duplicate joint hash");
    std::vector<msm2::pose::Matrix> ordered(model.joints.size());
    for (size_t i = 0; i < model.joints.size(); ++i) {
        const auto& joint = model.joints[i];
        const auto found = byHash.find(joint.hash);
        if (found == byHash.end()) throw std::runtime_error("MSM2 suit pose missing joint " + joint.name);
        ordered[i]=pose.model[found->second];
    }
    return msm2SkinMatrices(model,ordered);
}

std::vector<Msm2Matrix> msm2SkinMatrices(const msm2::assets::Model& model,
                                       std::span<const msm2::pose::Matrix> matrices) {
    if(matrices.size()!=model.joints.size())throw std::invalid_argument("MSM2 ordered suit matrices/model differs");
    std::vector<Msm2Matrix> out(model.joints.size());
    for(size_t i=0;i<model.joints.size();++i) {
        const auto& joint=model.joints[i];
        msm2::Mat4 inverse, entity;
        std::memcpy(&inverse, joint.inverseBind.data(), sizeof inverse);
        std::memcpy(&entity, &matrices[i], sizeof entity);
        const msm2::Mat4 skin = msm2::Mul(inverse, entity);
        std::memcpy(out[i].data(), &skin, sizeof skin);
    }
    return out;
}

std::array<uint32_t, 16> msm2Subset(const std::array<uint32_t, 32>& m) {
    // 0x2b22105..0x2b22221. The source mesh is the 128-byte 0x78D9CBDE record after buffer placement.
    std::array<uint32_t, 16> out{};
    uint32_t flags = (((m[5] >> 14) & 1) | ((m[31] & 3) << 2)) * 2;
    flags |= (m[5] >> 13) & 1;
    flags = (flags << 3) | ((m[29] & 255) ? 32 : 0) | ((m[17] && (m[5] & 8)) ? 2 : 0);
    out[0] = (m[2] + m[16]) >> 4;
    out[1] = m[18] ? (m[2] + m[18]) >> 2 : UINT32_MAX;
    out[2] = m[17] ? (m[2] + m[17]) >> 2 : UINT32_MAX;
    out[3] = m[21];
    out[4] = UINT32_MAX;
    out[5] = (m[2] + m[3]) >> 1;
    out[6] = m[0];
    out[7] = flags | (uint32_t(half(std::bit_cast<float>(m[27]))) << 16);
    out[8] = m[12], out[9] = m[13], out[10] = m[14], out[11] = m[15];
    out[12] = (m[4] << 12) | ((m[5] >> 16) & 0xfff);
    const float bias = float(int16_t(m[7] >> 16)) * 3.0518509447574615478515625e-05f;
    out[13] = half(bias * -2.0480000972747802734375f) | (uint32_t(half(std::bit_cast<float>(m[11]))) << 16);
    out[14] = (m[2] + m[16]) >> 4;
    out[15] = m[6];
    return out;
}

std::array<uint32_t,16> msm2TubeSubset(const std::array<uint32_t,32>& m,
                                    std::array<float,3> centre,float scale,
                                    uint16_t uvBits,uint32_t previousOffset) {
    // 0x2b17226..0x2b17353: procedural records differ from asset subsets in
    // previous positions, position scale, bounds and the single-multiply bias.
    std::array<uint32_t,16> out{};
    out[0]=out[14]=(m[2]+m[16])>>4;
    out[1]=m[18]?(m[2]+m[18])>>2:UINT32_MAX;
    out[2]=m[17]?(m[2]+m[17])>>2:UINT32_MAX;
    out[4]=previousOffset?(m[2]+previousOffset)>>4:UINT32_MAX;
    out[5]=(m[2]+m[3])>>1;
    out[6]=m[0];out[7]=m[17]&&(m[5]&8)?6:4;
    const float extent=scale*32768.0f;
    const auto bounds=msm2PackedBounds(centre,{extent,extent,extent},extent,scale);
    std::copy(bounds.begin(),bounds.end(),out.begin()+8);
    out[12]=(m[4]<<12)|(uvBits&0xfff);
    const float bias=float(int16_t(m[7]>>16))*std::bit_cast<float>(0xb8831375u);
    out[13]=half(bias)|(uint32_t(half(std::bit_cast<float>(m[11])))<<16);
    out[15]=std::bit_cast<uint32_t>(scale);
    return out;
}

Msm2Mesh::Msm2Mesh(const msm2::assets::ModelMesh& mesh) : skin(mesh.skin), indices(mesh.idx) {
    raw.resize(mesh.verts.size() / 4);
    std::memcpy(raw.data(), mesh.verts.data(), mesh.verts.size());
    vertices = raw;
    previousVertices = raw;
    const auto sub = msm2Subset(mesh.record);
    subsets.assign(sub.begin(), sub.end());
    subsets[0] = subsets[14] = 0;
    for (uint32_t s = 0; s < 2; ++s) {
        subsets[s == 0 ? 2 : 1] = mesh.uv[s].empty() ? UINT32_MAX : uint32_t(raw.size());
        raw.insert(raw.end(), mesh.uv[s].begin(), mesh.uv[s].end());
    }
    const uint32_t n = uint32_t(mesh.verts.size() / 16);
    if (mesh.flags & 1) {
        subsets[7] |= 1;  // the frame skinning pass selects SkinVB rather than the managed/main stream
        for (uint32_t first = 0; first < n; first += 4064) {
            const uint32_t count = std::min(4064u, n - first);
            skinRecords.insert(skinRecords.end(), {first, first, first / 32, mesh.skinClusters, 0, UINT32_MAX, count, 0});
        }
    }
}

Msm2Mesh::Msm2Mesh(const msm2::SplineTube& tube):indices(tube.idx) {
    const uint32_t count=uint32_t(tube.verts.size()/16);
    if(!count)return;
    if(tube.verts.size()%16||tube.color.size()!=size_t(count)*4||tube.uv1.size()!=size_t(count)*2||
       (!tube.previousVerts.empty()&&tube.previousVerts.size()!=tube.verts.size()))
        throw std::invalid_argument("MSM2 tube streams differ in length");
    // The original zeroes its 128B mesh record, writes flags4, colour/UV/index
    // offsets at V*16/V*24/V*28 (plus the optional previous-position16V) and
    // LOD value12. Managed-buffer placement is offset0/subset0 for this draw.
    const uint32_t previousBytes=uint32_t(tube.previousVerts.size());
    std::array<uint32_t,32> record{};
    record[0]=uint32_t(indices.size());record[1]=count;record[3]=count*28+previousBytes;
    record[5]=4;record[11]=std::bit_cast<uint32_t>(12.f);
    record[18]=count*16+previousBytes;record[17]=count*24+previousBytes; // +48 colour, +44 second UV
    const auto sub=msm2TubeSubset(record,{tube.center.x,tube.center.y,tube.center.z},tube.scale,tube.uvBits,
                                   previousBytes?count*16:0);
    subsets.assign(sub.begin(),sub.end());
    const size_t byteCount=size_t(count)*28+previousBytes+indices.size()*2;
    raw.resize((byteCount+15)/16*4);
    auto* bytes=reinterpret_cast<uint8_t*>(raw.data());
    std::memcpy(bytes,tube.verts.data(),tube.verts.size());
    if(previousBytes)std::memcpy(bytes+size_t(count)*16,tube.previousVerts.data(),previousBytes);
    std::memcpy(bytes+size_t(count)*16+previousBytes,tube.color.data(),tube.color.size()*2);
    std::memcpy(bytes+size_t(count)*24+previousBytes,tube.uv1.data(),tube.uv1.size()*2);
    std::memcpy(bytes+size_t(count)*28+previousBytes,indices.data(),indices.size()*2);
    vertices.resize(size_t(count)*4);std::memcpy(vertices.data(),tube.verts.data(),tube.verts.size());
    // Unskinned graph VS addresses previous positions by subset[4] in the
    // managed-buffer address space, not at0 (skinned meshes use a separate VB).
    previousVertices=previousBytes?raw:vertices;
}

Msm2Hero::Material Msm2MaterialLoader::load(const std::string& path) {
    Msm2Hero::Material m;
    m.path=path;
    if(path.empty())return m;
    m.data=msm2::assets::LoadMaterial(archives_,path);
    if(m.data.fur) {
        if(installation_.empty())throw std::invalid_argument("native fur programs require the actual game installation");
        if(!furPrograms_) {
            std::array<std::vector<uint32_t>,3> programs;
            const std::array names{"VS_ModelFurShellGBufferDeferred","VS_ModelFurShellGBufferDeferredWind","PS_FurShellGBufferDeferred"};
            for(size_t i=0;i<names.size();++i)
                programs[i]=msm2::programs::CachedTranslate(cache_,msm2::programs::ExeProgram(installation_,names[i]));
            furPrograms_=std::move(programs);
        }
        m.fur.emplace();m.fur->vs={(*furPrograms_)[0],(*furPrograms_)[1]};m.fur->ps=(*furPrograms_)[2];
        for(size_t i=0;i<m.fur->textures.size();++i)
            if(const auto& texture=m.data.fur->textures[i])m.fur->textures[i]=msm2::assets::LoadTexture(archives_,*texture);
        return m;
    }
    using msm2::programs::Slot;
    if(msm2::programs::HasProgram(archives_,m.data.graph,Slot::GBufferVs)&&
       msm2::programs::HasProgram(archives_,m.data.graph,Slot::GBufferPs)) {
        auto [it,fresh]=programs_.try_emplace(m.data.graph);
        if(fresh) {
            it->second[0]=msm2::programs::CachedTranslate(cache_,msm2::programs::GraphProgram(archives_,m.data.graph,Slot::GBufferVs));
            it->second[1]=msm2::programs::CachedTranslate(cache_,msm2::programs::GraphProgram(archives_,m.data.graph,Slot::GBufferPs));
            const auto lighting=msm2::programs::GraphLightingProgram(archives_,m.data.graph);
            if(!lighting.empty())it->second[2]=msm2::programs::CachedTranslate(cache_,lighting);
        }
        m.vs=it->second[0];m.ps=it->second[1];m.lighting=it->second[2];
        for(const auto& slot:m.data.slots)m.textures.push_back(msm2::assets::LoadTexture(archives_,slot.texture));
    }
    return m;
}

Msm2Hero::Msm2Hero(const msm2::assets::Archives& a, const msm2::SuitLook& look, const std::string& cache,const std::string& installation) {
    Msm2MaterialLoader materials(a,cache,installation);
    for (const auto& part : look.parts) {
        if (part.model.empty()) continue;
        Part p;
        p.skinFlags = part.skinFlags;
        p.path = part.model.ends_with(".actor") ? msm2::assets::ActorModel(a, part.model) : part.model;
        p.model = msm2::assets::LoadModel(a, p.path);
        for (size_t i = 0; i < p.model.materials.size(); ++i) {
            auto path = p.model.materials[i];
            for (const auto& o : look.materials)
                if (p.model.materialNames[i] == o.slot) path = o.material;
            // Native base actors carry a three-vertex binding model with a null material path. There is no graph
            // or draw for that slot; retain its index so actual suit material/mesh indices remain unchanged.
            p.materials.push_back(materials.load(path));
        }
        for (const auto& mesh : p.model.meshes) p.meshes.emplace_back(mesh);
        parts.push_back(std::move(p));
    }
}

Msm2HeroScene msm2HeroScene(const Msm2Hero& hero, std::span<const Msm2HeroObject> objects,
                          const Msm2MaterialSettings& settings, const std::array<uint16_t,256>& dither) {
    if(objects.size()!=hero.parts.size()) throw std::runtime_error("MSM2 hero scene part count differs");
    Msm2HeroScene scene;
    scene.objects.reserve(objects.size()*32),scene.dynamics.reserve(objects.size()*12);
    for(size_t p=0;p<objects.size();++p) {
        const auto& part=hero.parts[p];
        for(const auto& material:part.materials) {
            if(material.path.empty()) { scene.materials.insert(scene.materials.end(),24,0);continue; }
            const auto packed=msm2MaterialGpu(material.data,settings);
            scene.materials.insert(scene.materials.end(),packed.begin(),packed.end());
        }
        Msm2ObjectGpuRefs refs{part.model.sceneFields[0],part.model.sceneFields[1],false,objects[p].volume,&dither};
        const auto packed=msm2ObjectGpu(objects[p].placed,refs);
        scene.objects.insert(scene.objects.end(),packed.begin(),packed.end());
        for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)
            scene.dynamics.push_back(std::bit_cast<uint32_t>(objects[p].previousWorld[row*4+column]));
    }
    return scene;
}

}  // namespace tse
