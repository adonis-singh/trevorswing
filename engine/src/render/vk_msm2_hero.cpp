#include "vk_msm2_hero.h"
#include "vk_msm2_composite.h"

#include "msm2/programs.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace tse::vk {
Programs::Sampler msm2Sampler(Programs::At at,const std::array<uint32_t,13>& retained) {
    const auto d=msm2DeviceSampler(retained);
    const auto address=[](uint32_t value) {
        switch(value) {
            case 1:return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            case 2:return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case 3:return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case 4:return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            default:throw std::invalid_argument("native sampler address mode unsupported");
        }
    };
    // D3D filter: min bit4, mag bit2, mip bit0, anisotropic bit6, comparison bit7.
    if((d[0]&~0xd5u)||((d[0]&0x40u)&&((d[0]&0x15u)!=0x15u||d[5]<1||d[5]>16))||d[6]<1||d[6]>8)
        throw std::invalid_argument("native sampler filter/compare unsupported");
    Programs::Sampler s{at,(d[0]&0x10u)?VK_FILTER_LINEAR:VK_FILTER_NEAREST,
        (d[0]&1)?VK_SAMPLER_MIPMAP_MODE_LINEAR:VK_SAMPLER_MIPMAP_MODE_NEAREST,
        address(d[1]),VkCompareOp(d[6]-1),(d[0]&0x40u)?float(d[5]):0.f};
    s.addressV=address(d[2]);s.addressW=address(d[3]);
    s.magFilter=(d[0]&4)?VK_FILTER_LINEAR:VK_FILTER_NEAREST;
    s.bias=std::bit_cast<float>(d[4]);s.minLod=std::bit_cast<float>(d[11]);s.maxLod=std::bit_cast<float>(d[12]);
    s.comparison=bool(d[0]&0x80u);
    const std::array<uint32_t,4> colour{d[7],d[8],d[9],d[10]};
    if(colour==std::array<uint32_t,4>{0,0,0,0})s.border=VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    else if(colour==std::array<uint32_t,4>{0,0,0,0x3f800000})s.border=VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    else if(colour==std::array<uint32_t,4>{0x3f800000,0x3f800000,0x3f800000,0x3f800000})s.border=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    else {
        s.border=VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;
        s.customBorder=std::array<float,4>{std::bit_cast<float>(colour[0]),std::bit_cast<float>(colour[1]),
            std::bit_cast<float>(colour[2]),std::bit_cast<float>(colour[3])};
    }
    return s;
}
namespace {
constexpr VkFormat kFormats[] = {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32_UINT,
                                 VK_FORMAT_R32G32_UINT, VK_FORMAT_R32_UINT};
VkFormat format(uint32_t dxgi) {
    switch (dxgi) {
        case 2: return VK_FORMAT_R32G32B32A32_SFLOAT;
        case 10: return VK_FORMAT_R16G16B16A16_SFLOAT;
        case 16: return VK_FORMAT_R32G32_SFLOAT;
        case 28: return VK_FORMAT_R8G8B8A8_UNORM;
        case 29: return VK_FORMAT_R8G8B8A8_SRGB;
        case 34: return VK_FORMAT_R16G16_SFLOAT;
        case 41: return VK_FORMAT_R32_SFLOAT;
        case 49: return VK_FORMAT_R8G8_UNORM;
        case 54: return VK_FORMAT_R16_SFLOAT;
        case 61: return VK_FORMAT_R8_UNORM;
        case 71: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case 72: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
        case 80: return VK_FORMAT_BC4_UNORM_BLOCK;
        case 83: return VK_FORMAT_BC5_UNORM_BLOCK;
        case 95: return VK_FORMAT_BC6H_UFLOAT_BLOCK;
        case 98: return VK_FORMAT_BC7_UNORM_BLOCK;
        case 99: return VK_FORMAT_BC7_SRGB_BLOCK;
        default: throw std::runtime_error("MSM2 hero texture DXGI " + std::to_string(dxgi));
    }
}
std::vector<uint32_t> constants(const Msm2Hero::Material& material) {
    std::vector<uint32_t> words(std::max<size_t>(516, (material.data.constants.size()+3)&~size_t(3)));
    std::memcpy(words.data(),material.data.constants.data(),material.data.constants.size()*4);
    return words;
}
std::vector<uint32_t> heap() {
    std::vector<uint32_t> words(24);
    for(uint32_t i=0;i<32;++i) words[i/2] |= i<<(16*(i%2));
    for(uint32_t i=0;i<16;++i) words[16+i/2] |= i<<(16*(i%2));
    return words;
}

}

std::unique_ptr<Programs::Targets> createHeroTargets(Programs& gpu, uint32_t width, uint32_t height,VkFormat depthFormat) {
    return gpu.createTargets(width, height, kFormats,depthFormat);
}
void msm2VoxelRasterDepth(Programs::Draw& draw,const Msm2FixedStates& fixed,uint32_t index) {
    if(index!=2&&index!=23)throw std::invalid_argument("native voxel raster identity unsupported");
    const auto& raster=fixed.raster[index];const auto& depth=fixed.depth[1];
    if(raster[0]!=3||raster[1]!=1||raster[2]!=1||raster[3]||raster[4]||raster[5]||raster[6]!=1||
       raster[7]!=1||raster[8]||raster[9]||raster[10]||raster[11]>1||
       depth!=std::array<uint32_t,13>{1,0,8,0,65535,1,1,1,8,1,1,1,8})
        throw std::invalid_argument("native voxel raster/depth descriptor unsupported");
    draw.cull=VK_CULL_MODE_NONE;draw.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
    draw.conservativeRaster=bool(raster[11]);draw.depthCompare=VkCompareOp(depth[2]-1);draw.depthWrite=bool(depth[1]);
    draw.stencilReference.reset();draw.depthBias.reset();
}

FurGpu::FurGpu(Programs& gpu,const Msm2Hero::Material& material,const Msm2FixedStates& fixed,
               const msm2::assets::Texture& map):source(&material),layerMap(map) {
    if(!material.fur)throw std::invalid_argument("native fur material absent");
    constexpr std::array<uint32_t,4> slots{0,1,3,4};
    for(size_t i=0;i<textures.size();++i) {
        const auto& texture=material.fur->textures[i];
        if(!texture)throw std::invalid_argument("native fur default texture service required: "+material.path);
        if(texture->layers!=1)throw std::invalid_argument("native fur authored view must be 2D");
        if(!texture->header)throw std::invalid_argument("native fur authored sampler header absent");
        textures[i]=gpu.createTexture({{1,slots[i]},format(texture->dxgiFormat),VK_IMAGE_VIEW_TYPE_2D,
                         texture->width,texture->height,1,1,texture->mips,&texture->data});
        samplers[2+i]=msm2Sampler({3,5+slots[i]},msm2TextureSamplers(*texture->header)[0]);
    }
    if(layerMap.layers!=32 || layerMap.dxgiFormat!=61 || layerMap.mips!=4 ||
       layerMap.width!=128 || layerMap.height!=128)
        throw std::invalid_argument("native FurLayerMap layout differs");
    layers=gpu.createTexture({{1,2},format(layerMap.dxgiFormat),VK_IMAGE_VIEW_TYPE_2D_ARRAY,
                             layerMap.width,layerMap.height,1,layerMap.layers,layerMap.mips,&layerMap.data});
    samplers[0]=msm2Sampler({3,1},fixed.samplers[1]);
    samplers[1]=msm2Sampler({3,3},fixed.samplers[3]);
}

DrawGpu::DrawGpu(Programs& gpu) {
    heap=gpu.createBuffer(tse::vk::heap());lodHint=gpu.createBuffer(std::array<uint32_t,4>{});
}
DrawGpu::Material DrawGpu::load(Programs& gpu,const Msm2Hero::Material& source) {
    Material material;
    if(!source.vs.empty()) {
        auto [cached,fresh]=constants.try_emplace(source.path);
        if(fresh)cached->second=gpu.createBuffer(tse::vk::constants(source));
        material.constants=cached->second.get();
    }
    for(size_t i=0;i<source.textures.size();++i) {
        const auto& texture=source.textures[i];
        auto [cached,fresh]=textures.try_emplace(source.data.slots[i].texture);
        if(fresh) {
            const Programs::Image image{{0,0},format(texture.dxgiFormat),VK_IMAGE_VIEW_TYPE_2D_ARRAY,
                texture.width,texture.height,1,texture.layers,texture.mips,&texture.data};
            cached->second=gpu.createTexture(image);
        }
        material.textures.push_back(cached->second.get());
    }
    return material;
}
HeroGpu::Mesh::Mesh(Programs& gpu,const Msm2Mesh& source) {
    raw=gpu.createBuffer(source.raw);subsets=gpu.createBuffer(source.subsets);
    vertices=gpu.createBuffer(source.vertices);previousVertices=gpu.createBuffer(source.previousVertices);
    std::vector<uint32_t> indexWords((source.indices.size()*2+3)/4);
    std::memcpy(indexWords.data(),source.indices.data(),source.indices.size()*2);
    indices=gpu.createBuffer(indexWords);
    if(!source.skinRecords.empty()) {
        skin=gpu.createBuffer(source.skin);skinRecords=gpu.createBuffer(source.skinRecords);
    }
}
HeroGpu::HeroGpu(Programs& gpu,const Msm2Hero& source):DrawGpu(gpu),hero(&source) {
    for(const auto& sourcePart:source.parts) {
        Part part;
        for(const auto& mesh:sourcePart.meshes)part.meshes.emplace_back(gpu,mesh);
        const std::vector<uint32_t> matrixWords(sourcePart.model.joints.size()*16);
        part.matrices=gpu.createBuffer(matrixWords);part.previousMatrices=gpu.createBuffer(matrixWords);
        for(const auto& material:sourcePart.materials)part.materials.push_back(load(gpu,material));
        parts.push_back(std::move(part));
    }
}

void setHeroPose(HeroFrame& frame, const Msm2Hero& hero, const msm2::pose::Pose& current, const msm2::pose::Pose* previous) {
    frame.skinMatrices.clear(), frame.previousSkinMatrices.clear();
    for (const auto& part : hero.parts) {
        frame.skinMatrices.push_back(msm2SkinMatrices(part.model, current));
        frame.previousSkinMatrices.push_back(msm2SkinMatrices(part.model, previous ? *previous : current));
    }
}

void skinHeroMesh(Programs& gpu, const std::vector<uint32_t>& program, Msm2Mesh& m, std::span<const Msm2Matrix> matrices,
                  bool previous, HeroGpu::Mesh* resident, Programs::DeviceBuffer* matrixBuffer) {
    if (m.skinRecords.empty()) return;
    if (matrices.empty()) throw std::runtime_error("MSM2 hero skin has no matrices");
    std::vector<uint32_t> words(matrices.size() * 16);
    std::memcpy(words.data(), matrices.data(), words.size() * 4);
    using K = Programs::BufferKind;
    Programs::Resources r;
    r.buffers = {{{1, 97}, K::UniformTexel, &m.raw}, {{1, 101}, K::UniformTexel, &m.subsets},
                 {{1, 0}, K::UniformTexel, &words}, {{1, 1}, K::UniformTexel, &m.skin},
                 {{1, 2}, K::UniformTexel, &m.skinRecords},
                 {{5, 0}, K::StorageTexel, previous ? &m.previousVertices : &m.vertices, VK_FORMAT_R32G32B32A32_UINT}};
    if (resident) {
        // A null matrix buffer uses the fence-owned host pool for this immutable
        // snapshot. Geometry and skin outputs still stay on the resident mesh.
        const std::array<Programs::DeviceBuffer*, 6> buffers{resident->raw.get(), resident->subsets.get(), matrixBuffer,
                     resident->skin.get(), resident->skinRecords.get(), previous ? resident->previousVertices.get() : resident->vertices.get()};
        for (size_t i = 0; i < buffers.size(); ++i) r.buffers[i].resident = buffers[i];
    }
    gpu.compute(program, uint32_t(m.skinRecords.size() / 8), r);
}

namespace {
void drawMesh(Programs& gpu,Msm2Mesh& m,const Msm2Hero::Material& mat,HeroFrame& frame,
              uint32_t materialIndex,uint32_t objectIndex,HeroGpu::Mesh* resident,
              const DrawGpu::Material* material,const DrawGpu* residency,const Programs::Draw& d,
              const Programs::Resources* special=nullptr,std::span<const uint32_t> caster={},
              std::span<const uint32_t> nativePrefix={}) {
    if ((frame.materials.size() < 24 * size_t(materialIndex + 1) && !(caster.size()&&materialIndex==0x3fff)) ||
        frame.objects.size() < 32 * size_t(objectIndex + 1) ||
        (caster.empty()&&frame.dynamics.size() < 12 * size_t(objectIndex + 1))) throw std::runtime_error("MSM2 hero scene records missing");
    // MatDrawCB entry 0, MultiCustomMaterialCB, and BindlessDescriptorHeapCB (same graph texture/sampler units).
    std::vector<uint32_t> draw{0, objectIndex, materialIndex << 18, 0, 0, 0, 0, 0};
    if(!caster.empty())std::copy(caster.begin(),caster.end(),draw.begin());
    if(!nativePrefix.empty())std::copy(nativePrefix.begin(),nativePrefix.end(),draw.begin());
    auto materialConstants = residency || special ? std::vector<uint32_t>{} : constants(mat);
    auto heapWords = residency || special ? std::vector<uint32_t>{} : heap();
    // Eye-lens graph RDEF: MatBuilderLoDHintCBuffer b12, 16 B, m_LoDHintZero +0 and padding +4.
    std::vector<uint32_t> lodHint(4);
    using K = Programs::BufferKind;
    Programs::Resources r = frame.globals;
    // Native per-draw records replace optional scene bindings at their actual CBV/SRV slots.
    const auto drawSlot=[special](const auto& resource) {
        const auto set=resource.at.set,binding=resource.at.binding;
        return (special&&((set==0&&(binding==2||binding==4))||(set==1&&binding<=4)))||
               (set==0&&(binding==1||binding==12||binding==13||binding==15))||
               (set==1&&(binding==77||binding==78||binding==79||binding==94||binding==96||binding==97||
                         binding==101||binding==102||binding==103||binding==104));
    };
    std::erase_if(r.buffers,drawSlot);std::erase_if(r.images,drawSlot);
    std::erase_if(r.residentImages,drawSlot);std::erase_if(r.storageImages,drawSlot);
    if(!special)r.buffers.insert(r.buffers.end(), {{{0, 12}, K::Uniform, &lodHint},
                                     {{0, 13}, K::Uniform, &materialConstants}, {{0, 15}, K::Uniform, &heapWords}});
    r.buffers.insert(r.buffers.end(), {{{0, 1}, K::Uniform, &draw},
                                     {{1, 77}, K::UniformTexel, &m.raw, VK_FORMAT_R8G8B8A8_UNORM},
                                     {{1, 96}, K::UniformTexel, &m.raw, VK_FORMAT_R16G16B16A16_SFLOAT},
                                     {{1, 78}, K::UniformTexel, &m.vertices, VK_FORMAT_A2B10G10R10_UNORM_PACK32},
                                     {{1, 79}, K::UniformTexel, &m.vertices, VK_FORMAT_R16G16B16A16_SINT},
                                     {{1, 94}, K::UniformTexel, &m.previousVertices, VK_FORMAT_R16G16B16A16_SINT},
                                     {{1, 97}, K::UniformTexel, &m.raw}, {{1, 101}, K::UniformTexel, &m.subsets},
                                     {{1, 102}, K::UniformTexel, &frame.materials}, {{1, 103}, K::UniformTexel, &frame.objects},
                                     {{1, 104}, K::UniformTexel, &frame.dynamics}});
    if (residency) {
        if(!material || !material->constants) throw std::runtime_error("resident hero material constants missing");
        for(auto& buffer:r.buffers) if(buffer.at.set==0) switch(buffer.at.binding) {
            case 12: buffer.resident=residency->lodHint.get();break;
            case 13: buffer.resident=material->constants;break;
            case 15: buffer.resident=residency->heap.get();break;
        }
    }
    if (resident) for (auto& buffer : r.buffers) if (buffer.at.set == 1) {
        switch (buffer.at.binding) {
            case 78: case 79: buffer.resident = resident->vertices.get(); break;
            case 94: buffer.resident = resident->previousVertices.get(); break;
            case 77: case 96: case 97: buffer.resident = resident->raw.get(); break;
            case 101: buffer.resident = resident->subsets.get(); break;
        }
    }
    if(!special)for (size_t i = 0; i < mat.data.slots.size(); ++i) {
        const auto& tex = mat.textures.at(i);
        r.images.push_back({{2, 0, mat.data.slots[i].unit}, format(tex.dxgiFormat), VK_IMAGE_VIEW_TYPE_2D_ARRAY,
                            tex.width, tex.height, 1, tex.layers, tex.mips, &tex.data});
        if (material) r.images.back().resident = material->textures.at(i);
    }
    // Graph draw samplers replace the scene's deferred-light samplers at these native slots.
    std::erase_if(r.samplers,[](const auto& sampler) {
        return (sampler.at.set==3&&sampler.at.binding<16)||(sampler.at.set==4&&sampler.at.binding==0);
    });
    if(!special)for (uint32_t i = 0; i < 16; ++i) {
        Programs::Sampler s{{3, i}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR,
                            VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_COMPARE_OP_NEVER, i % 2 ? 8.f : 0.f};
        if (i == 0) s.filter = VK_FILTER_NEAREST, s.mipmap = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                    s.address = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, s.anisotropy = 0;
        if (i == 2) s.address = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, s.anisotropy = 1;
        if (i == 3) s.anisotropy = 0;
        r.samplers.push_back(s);
        s.at = {4, 0, i};
        r.samplers.push_back(s);
    }
    if(special) {
        r.buffers.insert(r.buffers.end(),special->buffers.begin(),special->buffers.end());
        r.images.insert(r.images.end(),special->images.begin(),special->images.end());
        r.samplers.insert(r.samplers.end(),special->samplers.begin(),special->samplers.end());
        r.residentImages.insert(r.residentImages.end(),special->residentImages.begin(),special->residentImages.end());
        r.storageImages.insert(r.storageImages.end(),special->storageImages.begin(),special->storageImages.end());
        r.nullSampledImages.insert(r.nullSampledImages.end(),special->nullSampledImages.begin(),special->nullSampledImages.end());
    }
    gpu.draw(d,r);
}
}
uint32_t drawHeroVoxelMesh(Programs& gpu,Msm2Mesh& mesh,const Msm2VoxelProgram& program,
                          const HeroVoxelDraw& source,HeroFrame& frame,Programs::Targets& targets,
                          const Msm2FixedStates& fixed,const Programs::Resources& supplemental,
                          HeroGpu::Mesh* resident) {
    if(program.vs.empty()||program.gs.empty()||program.ps.empty())
        throw std::invalid_argument("native voxel programs absent");
    if(source.entry[0]&6)throw std::invalid_argument("procedural voxel vertices require their native source provider");
    if(source.instances>1)throw std::invalid_argument("native voxel packet has only one instance entry");
    if(size_t(source.entry[2]&0x3ffff)*16>=mesh.subsets.size())
        throw std::invalid_argument("native voxel subset record absent");
    if(!targets.colour.empty()||targets.width!=frame.width||targets.height!=frame.height)
        throw std::invalid_argument("native voxel attachment layout differs");
    const auto uniform=[&](uint32_t slot,size_t words) {
        return std::any_of(supplemental.buffers.begin(),supplemental.buffers.end(),[&](const auto& b) {
            return b.at.set==0&&b.at.binding==slot&&!b.at.element&&b.kind==Programs::BufferKind::Uniform&&
                   ((b.resident&&b.resident->bytes>=words*4)||(b.data&&b.data->size()>=words));
        });
    };
    if(!uniform(3,56)||!uniform(8,8)||!uniform(11,48))
        throw std::invalid_argument("native voxel supplemental constants absent");
    if(std::none_of(supplemental.buffers.begin(),supplemental.buffers.end(),[](const auto& b) {
        return b.at.set==1&&b.at.binding==68&&!b.at.element&&b.kind==Programs::BufferKind::UniformTexel&&(b.resident||b.data);
    }))throw std::invalid_argument("native voxel procedural source binding absent");
    if(std::none_of(supplemental.images.begin(),supplemental.images.end(),[](const auto& i) {
        return i.at.set==1&&!i.at.binding&&!i.at.element;
    })&&std::none_of(supplemental.residentImages.begin(),supplemental.residentImages.end(),[](const auto& i) {
        return i.at.set==1&&!i.at.binding&&!i.at.element&&i.type==VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    }))throw std::invalid_argument("native voxel primary texture absent");
    for(uint32_t slot:{2u,4u,5u})if(std::none_of(supplemental.samplers.begin(),supplemental.samplers.end(),[&](const auto& s) {
        return s.at.set==3&&s.at.binding==slot&&!s.at.element;
    }))throw std::invalid_argument("native voxel required sampler absent");
    uint32_t size=0;
    for(uint32_t slot=0;slot<6;++slot) {
        const auto i=std::find_if(supplemental.residentImages.begin(),supplemental.residentImages.end(),[&](const auto& image) {
            return image.at.set==5&&image.at.binding==slot&&!image.at.element;
        });
        if(i==supplemental.residentImages.end()||i->type!=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE||!i->surface||
           i->surface->imageType!=VK_IMAGE_TYPE_3D||i->surface->format!=VK_FORMAT_R32G32_UINT||
           i->surface->width!=i->surface->height||i->surface->width!=i->surface->depth||
           (size&&size!=i->surface->width))throw std::invalid_argument("native voxel six-volume layout differs");
        size=i->surface->width;
    }
    if(!size)throw std::invalid_argument("native voxel volume extent missing");
    Programs::Draw draw{&program.vs,&program.ps,0,frame.width,frame.height,{},&mesh.indices,nullptr,&targets};
    draw.gs=&program.gs;draw.nativeClipY=true;draw.residentIndices=resident?resident->indices.get():nullptr;
    draw.indexCount=source.count;draw.firstIndex=source.firstIndex;draw.baseVertex=source.baseVertex;
    draw.instances=source.instances;draw.firstInstance=source.firstInstance;
    msm2VoxelRasterDepth(draw,fixed,source.rasterIndex);
    if(!source.count||!source.instances)return 0;
    const Msm2Hero::Material noGraph{};
    drawMesh(gpu,mesh,noGraph,frame,source.entry[2]>>18,source.entry[1],resident,nullptr,nullptr,
             draw,&supplemental,{},source.entry);
    return 1;
}
uint32_t drawHeroFurMesh(Programs& gpu,Msm2Mesh& mesh,const FurGpu& material,
                        const Msm2FurGpu& batch,const Msm2FurState& state,const std::array<uint32_t,4>& entry,
                        HeroFrame& frame,HeroTargets& targets,HeroGpu::Mesh* resident) {
    if(!frame.reversedDepth)throw std::invalid_argument("native fur requires its GREATER_EQUAL viewport depth");
    if(state.blend!=0 || state.raster>3 || (state.depth!=0 && state.depth!=12))
        throw std::invalid_argument("native fur fixed state index unsupported");
    if(batch.instances<0 || uint64_t(batch.instances)>UINT32_MAX)
        throw std::invalid_argument("native fur instance count unsupported");
    if(!targets.resident)throw std::invalid_argument("native fur requires retained GPU targets");
    const uint32_t materialIndex=entry[2]>>18,objectIndex=entry[1];
    if(size_t(entry[2]&0x3ffff)*16>=mesh.subsets.size() ||
       frame.materials.size()<24*(size_t(materialIndex)+1) ||
       frame.objects.size()<32*(size_t(objectIndex)+1) || frame.dynamics.size()<12*(size_t(objectIndex)+1))
        throw std::invalid_argument("native fur draw packet source record absent");
    if(!batch.instances)return 0;
    const auto& source=*material.source;
    if(!source.fur || source.fur->vs[batch.windShader].empty() || source.fur->ps.empty())
        throw std::invalid_argument("native fur programs absent");
    // Shader RDEF sizes80/64; original writer defines32/24 bytes respectively.
    // Caller-preserved material words6/7 are copied; unreferenced trailing padding stays zero.
    std::vector<uint32_t> modelWords(20),materialWords(16);
    std::copy(batch.model.begin(),batch.model.end(),modelWords.begin());
    std::copy(batch.material.begin(),batch.material.end(),materialWords.begin());
    Programs::Resources resources;
    resources.buffers={{{0,4},Programs::BufferKind::Uniform,&modelWords},
                       {{0,2},Programs::BufferKind::Uniform,&materialWords}};
    constexpr std::array<uint32_t,4> slots{0,1,3,4};
    for(size_t i=0;i<slots.size();++i) {
        const auto& texture=*source.fur->textures[i];
        resources.images.push_back({{1,slots[i]},format(texture.dxgiFormat),VK_IMAGE_VIEW_TYPE_2D,
                                   texture.width,texture.height,1,1,texture.mips,&texture.data});
        resources.images.back().resident=material.textures[i].get();
    }
    const auto& layers=material.layerMap;
    resources.images.push_back({{1,2},format(layers.dxgiFormat),VK_IMAGE_VIEW_TYPE_2D_ARRAY,
                               layers.width,layers.height,1,layers.layers,layers.mips,&layers.data});
    resources.images.back().resident=material.layers.get();
    resources.samplers.assign(material.samplers.begin(),material.samplers.end());
    Programs::Draw draw{&source.fur->vs[batch.windShader],&source.fur->ps,0,frame.width,frame.height,{},
                         &mesh.indices,nullptr,targets.resident,true,resident?resident->indices.get():nullptr};
    draw.nativeClipY=true;draw.inclusiveDepth=true;draw.instances=uint32_t(batch.instances);
    draw.cull=state.raster<2?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_NONE;
    // Native D3D FrontCounterClockwise applies after its viewport Y flip; negative
    // Vulkan viewport reproduces that framebuffer winding without changing the flag.
    draw.frontFace=(state.raster&1)?VK_FRONT_FACE_CLOCKWISE:VK_FRONT_FACE_COUNTER_CLOCKWISE;
    if(state.depth==12)draw.stencilReference=state.stencilReference;
    drawMesh(gpu,mesh,source,frame,materialIndex,objectIndex,resident,nullptr,nullptr,draw,&resources,{},entry);
    return 1;
}
void drawHeroMesh(Programs& gpu, Msm2Mesh& m, const Msm2Hero::Material& mat, HeroFrame& frame,
                  HeroTargets& targets, uint32_t materialIndex, uint32_t objectIndex,
                  HeroGpu::Mesh* resident, const DrawGpu::Material* material, const DrawGpu* residency) {
    if (mat.vs.empty() || mat.ps.empty()) throw std::runtime_error("MSM2 hero material has no G-buffer pass: " + mat.path);
    Programs::Draw d{&mat.vs, &mat.ps, 0, frame.width, frame.height, {}, &m.indices,
                     targets.resident ? nullptr : &targets.depth, targets.resident, frame.reversedDepth, resident ? resident->indices.get() : nullptr};
    d.nativeClipY=true;
    if (!targets.resident) for (size_t i = 0; i < 5; ++i) d.targets.push_back({kFormats[i], &targets.colour[i],
                                                      targets.colour[i].empty() ? nullptr : &targets.colour[i]});
    drawMesh(gpu,m,mat,frame,materialIndex,objectIndex,resident,material,residency,d);
}
void drawHeroShadowMesh(Programs& gpu,Msm2Mesh& mesh,const Msm2Hero::Material& material,
                        const Msm2ShadowProgram& program,HeroFrame& frame,Programs::Surface& depth,
                        VkRect2D region,uint32_t materialIndex,uint32_t objectIndex,
                        HeroGpu::Mesh* resident,const DrawGpu::Material* gpuMaterial,const DrawGpu* residency,HeroCasterRaster raster) {
    if((program.flags&0xc0)||!program.ds.empty())throw std::invalid_argument("MSM2 displaced shadow pipeline is not hosted");
    const auto bound=[&](uint32_t slot) {
        const auto at=[&](const auto& resource){return resource.at.set==1&&resource.at.binding==slot;};
        return std::any_of(frame.globals.buffers.begin(),frame.globals.buffers.end(),at)||
               std::any_of(frame.globals.images.begin(),frame.globals.images.end(),at)||
               std::any_of(frame.globals.residentImages.begin(),frame.globals.residentImages.end(),at);
    };
    if(((program.resources&1)&&!bound(32))||((program.resources&2)&&!bound(33)))
        throw std::invalid_argument("MSM2 shadow source t32/t33 binding missing");
    Programs::Draw draw{&program.vs,program.ps.empty()?nullptr:&program.ps,0,depth.width,depth.height,{},&mesh.indices};
    draw.residentIndices=resident?resident->indices.get():nullptr;
    draw.borrowedDepth=&depth;draw.region=region;
    draw.depthBias=raster.depthBias;draw.inclusiveDepth=raster.inclusiveDepth;
    drawMesh(gpu,mesh,material,frame,materialIndex,objectIndex,resident,gpuMaterial,residency,draw);
}
void drawHeroGraphlessCasterMesh(Programs& gpu,Msm2Mesh& mesh,const Msm2ShadowProgram& program,
                                const std::array<uint32_t,4>& entry,HeroFrame& frame,
                                Programs::Surface& depth,VkRect2D region,HeroGpu::Mesh* resident,HeroCasterRaster raster) {
    if(program.flags || program.resources || !program.ds.empty() || program.vs.empty() || program.ps.empty())
        throw std::invalid_argument("native graphless caster programs unsupported");
    if(size_t(entry[1]&0x3ffff)*16>=mesh.subsets.size())
        throw std::invalid_argument("native caster subset record absent");
    Programs::Draw draw{&program.vs,&program.ps,0,depth.width,depth.height,{},&mesh.indices};
    draw.residentIndices=resident?resident->indices.get():nullptr;
    draw.borrowedDepth=&depth;draw.region=region;draw.depthBias=raster.depthBias;draw.inclusiveDepth=raster.inclusiveDepth;
    // The original default caster has no graph material bindings. b1 has its
    // own object/subset layout; unused second-instance padding stays zero.
    const Msm2Hero::Material noGraph{};const Programs::Resources resources;
    drawMesh(gpu,mesh,noGraph,frame,entry[1]>>18,entry[0],resident,nullptr,nullptr,draw,&resources,entry);
}

void skinHero(Programs& gpu,const std::vector<uint32_t>& skinProgram,Msm2Hero& hero,HeroFrame& frame,
               HeroGpu* residency) {
    if(residency&&residency->hero!=&hero)throw std::invalid_argument("native skin residency differs");
    if (frame.skinMatrices.size() != hero.parts.size()) throw std::runtime_error("MSM2 hero part pose count differs");
    if (!frame.previousSkinMatrices.empty() && frame.previousSkinMatrices.size() != hero.parts.size())
        throw std::runtime_error("MSM2 hero prior part pose count differs");

    for (size_t p = 0; p < hero.parts.size(); ++p) {
        auto& part = hero.parts[p];
        if (frame.skinMatrices[p].size() != part.model.joints.size()) throw std::runtime_error("MSM2 hero model joint count differs");
        if (!frame.previousSkinMatrices.empty() && frame.previousSkinMatrices[p].size() != part.model.joints.size())
            throw std::runtime_error("MSM2 hero prior model joint count differs");
        auto* gpuPart = residency ? &residency->parts.at(p) : nullptr;
        if (gpuPart && !part.model.joints.empty()) {
            std::vector<uint32_t> words(part.model.joints.size() * 16);
            std::memcpy(words.data(), frame.skinMatrices[p].data(), words.size() * 4);
            gpu.updateBuffer(*gpuPart->matrices, words);
            const auto& prior = frame.previousSkinMatrices.empty() ? frame.skinMatrices[p] : frame.previousSkinMatrices[p];
            std::memcpy(words.data(), prior.data(), words.size() * 4);
            gpu.updateBuffer(*gpuPart->previousMatrices, words);
        }
        for (size_t i = 0; i < part.meshes.size(); ++i) {
            const uint32_t material = part.model.meshes[i].material;
            if (part.materials[material].vs.empty()) continue;
            auto* mesh = gpuPart ? &gpuPart->meshes.at(i) : nullptr;
            skinHeroMesh(gpu, skinProgram, part.meshes[i], frame.skinMatrices[p], false, mesh, gpuPart ? gpuPart->matrices.get() : nullptr);
            if (frame.previousSkinMatrices.empty() && !gpuPart) part.meshes[i].previousVertices = part.meshes[i].vertices;
            else skinHeroMesh(gpu, skinProgram, part.meshes[i], frame.previousSkinMatrices.empty() ? frame.skinMatrices[p] : frame.previousSkinMatrices[p],
                               true, mesh, gpuPart ? gpuPart->previousMatrices.get() : nullptr);
        }
    }
}
uint32_t drawHero(Programs& gpu, const std::vector<uint32_t>& skinProgram, Msm2Hero& hero, HeroFrame& frame, HeroTargets& targets,
                  HeroGpu* residency,bool skinPrepared) {
    for(const auto& part:hero.parts)for(const auto& material:part.materials)if(material.fur)
        throw std::invalid_argument("native fur requires explicit per-mesh batch/state and graphless caster inputs: "+material.path);
    if (residency && (residency->hero != &hero || !targets.resident)) throw std::runtime_error("resident hero/target set differs");
    auto* resident = targets.resident;
    const bool preserveDepth = targets.preserveDepth;
    auto depth = preserveDepth && !resident ? std::move(targets.depth) : std::vector<uint32_t>{};
    if (preserveDepth && ((resident && resident->depth.layout == VK_IMAGE_LAYOUT_UNDEFINED) || (!resident && depth.empty())))
        throw std::runtime_error("MSM2 hero preserved depth is not initialized");
    targets = {{}, std::move(depth), resident, preserveDepth};
    if (resident) gpu.clearTargets(*resident, !preserveDepth, frame.reversedDepth ? 0.f : 1.f);
    if(!skinPrepared)skinHero(gpu,skinProgram,hero,frame,residency);
    else if(!residency)throw std::invalid_argument("prepared native skin must remain resident");
    uint32_t drawn=0,materialBase=0;
    for(size_t p=0;p<hero.parts.size();++p) {
        auto& part=hero.parts[p];auto* gpuPart=residency?&residency->parts.at(p):nullptr;
        for(size_t i=0;i<part.meshes.size();++i) {
            const uint32_t material=part.model.meshes[i].material;
            if(part.materials[material].vs.empty())continue;
            drawHeroMesh(gpu,part.meshes[i],part.materials[material],frame,targets,materialBase+material,uint32_t(p),
                         gpuPart?&gpuPart->meshes.at(i):nullptr,gpuPart?&gpuPart->materials.at(material):nullptr,residency);
            ++drawn;
        }
        materialBase+=uint32_t(part.materials.size());
    }
    return drawn;
}


HeroFrameGpu::HeroFrameGpu(Programs& gpu,const Msm2Hero& hero,uint32_t width,uint32_t height,
                            const std::string& install,const std::string& cache)
    :suit(gpu,hero),lightingPrograms(install,cache),
     skinProgram(msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"CS_ModelSkinning"))),
     gbuffer(createHeroTargets(gpu,width,height)),lighting(gpu,width,height) {
    const VkFormat format=VK_FORMAT_R32_UINT;
    shadow=gpu.createTargets(width,height,{&format,1});
}
void HeroFrameGpu::resize(Programs& gpu,uint32_t width,uint32_t height) {
    if(gbuffer->width==width&&gbuffer->height==height)return;
    auto newGbuffer=createHeroTargets(gpu,width,height);
    const VkFormat format=VK_FORMAT_R32_UINT;
    auto newShadow=gpu.createTargets(width,height,{&format,1});
    HeroLighting newLighting(gpu,width,height);
    gbuffer=std::move(newGbuffer);shadow=std::move(newShadow);lighting=std::move(newLighting);
}
void HeroFrameGpu::loadCasters(const msm2::assets::Archives& archives,const std::string& install,const std::string& cache) {
    for(const auto& part:suit.hero->parts)for(const auto& material:part.materials) {
        if(material.vs.empty()||casters.contains(material.data.graph))continue;
        const uint32_t count=msm2::programs::GraphPassCount(archives,material.data.graph);
        if(!count)throw std::invalid_argument("native suit shadow graph has no passes");
        std::vector<Msm2ShadowProgram> passes;
        for(uint32_t index=0;index<count;++index)
            passes.push_back(msm2ShadowProgram(archives,material.data.graph,install,cache,index));
        casters.emplace(material.data.graph,std::move(passes));
    }
}
uint32_t drawHeroCasters(Programs& gpu,Msm2Hero& hero,HeroFrame& frame,HeroFrameGpu& resident,
                         Programs::Surface& depth,VkRect2D region,uint32_t graphPassIndex,HeroCasterRaster raster) {
    if(resident.suit.hero!=&hero)throw std::invalid_argument("native caster residency differs");
    uint32_t drawn=0,materialBase=0;
    for(size_t p=0;p<hero.parts.size();++p) {
        auto& part=hero.parts[p];auto& gpuPart=resident.suit.parts.at(p);
        for(size_t mesh=0;mesh<part.meshes.size();++mesh) {
            const uint32_t materialIndex=part.model.meshes[mesh].material;
            const auto& material=part.materials.at(materialIndex);
            if(material.vs.empty())continue;
            const auto& passes=resident.casters.at(material.data.graph);
            const auto& program=passes.at(std::min(size_t(graphPassIndex),passes.size()-1));
            drawHeroShadowMesh(gpu,part.meshes[mesh],material,program,frame,depth,region,materialBase+materialIndex,
                               uint32_t(p),&gpuPart.meshes.at(mesh),&gpuPart.materials.at(materialIndex),&resident.suit,raster);
            ++drawn;
        }
        materialBase+=uint32_t(part.materials.size());
    }
    return drawn;
}
uint32_t recordHeroFrame(Programs& gpu,Msm2Hero& hero,HeroFrame& frame,HeroFrameGpu& resident,
                         const HeroShadowFrame& shadowFrame,Programs::Surface& atlas,Programs::Surface& cloudNoise,
                         Programs::Surface& worldHdr,Programs::Surface& worldDepth,bool subsurface,
                         std::span<const NativeMeshDraw> additional,bool skinPrepared) {
    if(!gpu.recording())throw std::runtime_error("MSM2 hero frame requires an active GPU batch");
    if(frame.width!=resident.gbuffer->width||frame.height!=resident.gbuffer->height)
        throw std::runtime_error("MSM2 hero frame target size differs");
    gpu.copySurface(worldDepth,resident.gbuffer->depth);
    HeroTargets targets{{},{},resident.gbuffer.get(),true};
    const auto drawn=drawHero(gpu,resident.skinProgram,hero,frame,targets,&resident.suit,skinPrepared);
    if(!additional.empty())frame.globals.residentImages.push_back({{1,32},&worldHdr}); // native web g_FrameBuffer
    for(const auto& draw:additional) {
        if(!draw.currentSkin.empty()) {
            if(!draw.residentMesh || draw.previousSkin.empty())
                throw std::invalid_argument("native additional skin requires resident mesh and current/prior matrices");
            skinHeroMesh(gpu,resident.skinProgram,*draw.mesh,draw.currentSkin,false,draw.residentMesh);
            skinHeroMesh(gpu,resident.skinProgram,*draw.mesh,draw.previousSkin,true,draw.residentMesh);
        }
        drawHeroMesh(gpu,*draw.mesh,*draw.material,frame,targets,draw.materialIndex,draw.objectIndex,
                     draw.residentMesh,draw.gpuMaterial,draw.residency);
    }
    if(!additional.empty())frame.globals.residentImages.pop_back();
    resolveHeroShadow(gpu,shadowFrame,resident.gbuffer->depth,atlas,cloudNoise,*resident.shadow);
    auto lighting=frame.globals;
    auto own=[](const auto& binding) {
        return binding.at.set==1&&(binding.at.binding==32||binding.at.binding==99||binding.at.binding==102);
    };
    std::erase_if(lighting.buffers,own);std::erase_if(lighting.images,own);
    std::erase_if(lighting.storageImages,own);std::erase_if(lighting.residentImages,own);
    lighting.buffers.push_back({{1,102},Programs::BufferKind::UniformTexel,&frame.materials});
    lighting.residentImages.push_back({{1,99},&resident.shadow->colour[0]});
    std::vector<const std::vector<uint32_t>*> materialPrograms(frame.materials.size()/24);
    size_t materialBase=0;
    for(const auto& part:hero.parts) {
        for(const auto& material:part.materials) {
            if(materialBase>=materialPrograms.size())throw std::invalid_argument("MSM2 suit material index absent from frame");
            if(!material.path.empty())materialPrograms[materialBase]=&material.lighting;
            ++materialBase;
        }
    }
    for(const auto& draw:additional) {
        if(draw.materialIndex>=materialPrograms.size())throw std::invalid_argument("MSM2 additional material index absent from frame");
        materialPrograms[draw.materialIndex]=&draw.material->lighting;
    }
    lightHeroFrame(gpu,resident.lightingPrograms,resident.lighting,*resident.gbuffer,lighting,subsurface,materialPrograms);
    compositeHero(gpu,resident.lighting.outputs[0]->colour[0],resident.gbuffer->depth,worldHdr,worldDepth,frame.reversedDepth);
    return drawn;
}

}  // namespace tse::vk
