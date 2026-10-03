// Installed core/knot G-buffer programs over native procedural streams. Indexed
// and independently expanded triangles must agree, including scene refraction,
// world depth, previous spline motion and a persistent batch.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <numeric>

#include "tse/renderer.h"
#include "msm2/ledge.h"
#include "msm2/web_look.h"
#include "msm2/webline_cone.h"
#include "msm2/programs.h"
#include "vk_msm2_hero.h"
#include "stb_image_write.h"

using namespace tse;
using namespace tse::vk;
namespace {
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }
msm2::SplineTube expand(const msm2::SplineTube& source) {
    auto out=source;
    const size_t count=source.idx.size();
    if(count>65535)throw std::runtime_error("web fixture expansion exceeds u16");
    out.verts.resize(count*16);out.color.resize(count*4);out.uv1.resize(count*2);
    if(!source.previousVerts.empty())out.previousVerts.resize(count*16);
    std::iota(out.idx.begin(),out.idx.end(),uint16_t(0));
    for(size_t i=0;i<count;++i) {
        const size_t v=source.idx[i];
        std::memcpy(out.verts.data()+i*16,source.verts.data()+v*16,16);
        std::memcpy(out.color.data()+i*4,source.color.data()+v*4,8);
        std::memcpy(out.uv1.data()+i*2,source.uv1.data()+v*2,4);
        if(!source.previousVerts.empty())std::memcpy(out.previousVerts.data()+i*16,source.previousVerts.data()+v*16,16);
    }
    return out;
}
void save(const HeroTargets& t,uint32_t width,uint32_t height,const std::string& path) {
    std::vector<uint8_t> rgb(size_t(width)*height*3);
    for(size_t p=0;p<size_t(width)*height;++p) {
        if(t.colour[2][p*2+1]==0) {
            rgb[p*3]=24;rgb[p*3+1]=32;rgb[p*3+2]=48;continue;
        }
        const uint32_t c=t.colour[3][p*2];
        for(uint32_t k=0;k<3;++k) {
            const uint32_t maximum=k==2?127:255;
            const float q=float((c>>(8*k))&maximum)/maximum,x=q*q;
            const float srgb=x<=.0031308f?x*12.92f:1.055f*std::pow(x,1/2.4f)-.055f;
            rgb[p*3+k]=uint8_t(std::clamp(std::lround(srgb*255),0l,255l));
        }
    }
    if(!stbi_write_png(path.c_str(),width,height,3,rgb.data(),width*3))throw std::runtime_error("web PNG");
}
}
int main(int argc,char** argv) {
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2";
    msm2::assets::Archives archives(install);
    const auto look=msm2::LoadWebLook(archives);
    Msm2MaterialLoader loader(archives,"data/engine/cache/msm2_programs");
    const std::array materials{loader.load(look.innerMaterial),loader.load(
        "material/visualeffects/global/equipment/gbl_webline_spline_core/webline_knot_rings.material")};
    const Msm2LightingLookups lookups(archives,install);
    const auto dither=msm2ObjectDither(install);
    Context context({},true);Programs gpu(context);DrawGpu residency(gpu);
    const std::array gpuMaterials{residency.load(gpu,materials[0]),residency.load(gpu,materials[1])};
    constexpr uint32_t width=640,height=384;
    auto targets=createHeroTargets(gpu,width,height);
    std::vector<uint32_t> vp(152),world(296),volumes(1024);
    world[1]=bits(1);world[8]=bits(1);world[9]=bits(1);world[230]=bits(1);
    std::vector<uint8_t> framebuffer(size_t(width)*height*16);
    for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<width;++x) {
        const float colour[]{.1f+.3f*x/width,.1f+.3f*y/height,.2f,1};
        std::memcpy(framebuffer.data()+(size_t(y)*width+x)*16,colour,16);
    }
    HeroFrame frame{width,height,{}, {},{}, {},{}};frame.reversedDepth=true;
    using K=Programs::BufferKind;
    frame.globals.buffers={{{0,0},K::Uniform,&vp},{{0,6},K::Uniform,&world},{{0,7},K::Uniform,&volumes}};
    frame.globals.images={{{1,107},VK_FORMAT_R8_UNORM,VK_IMAGE_VIEW_TYPE_2D_ARRAY,
        lookups.noise.width,lookups.noise.height,1,lookups.noise.layers,lookups.noise.mips,&lookups.noise.data},
        {{1,32},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,width,height,1,1,1,&framebuffer}};
    std::vector<std::unique_ptr<Programs::Texture>> globals;
    for(auto& image:frame.globals.images) { globals.push_back(gpu.createTexture(image));image.resident=globals.back().get(); }
    const Msm2Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    uint64_t checks=0;int failures=0;
    for(int f=0;f<6;++f) {
        const msm2::Vec3 points[]={{-1,.1f,0},{-.35f,.3f+.1f*f,.05f},{.35f,.15f,.1f},{1,.2f,0}};
        std::array<msm2::Vec3,4> oldPoints;std::copy_n(points,4,oldPoints.begin());
        for(auto& p:oldPoints)p.x+=.125f;
        const auto oldTube=msm2::BuildRopeTube(oldPoints.data(),4,look.innerRadius,look.tileDistance,f%2);
        const msm2::SplineTubeHistory history{oldPoints.data(),4,oldTube.center,oldTube.scale};
        const auto tube=msm2::BuildRopeTube(points,4,look.innerRadius,look.tileDistance,f%2,f?&history:nullptr);
        Msm2Mesh mesh(tube),expanded(expand(tube));HeroGpu::Mesh meshGpu(gpu,mesh);
        const auto& material=materials[f/3];
        const auto packedMaterial=msm2MaterialGpu(material.data,Msm2MaterialSettings::Defaults());
        frame.materials.assign(packedMaterial.begin(),packedMaterial.end());
        auto matrix=identity;matrix[12]=tube.center.x;matrix[13]=tube.center.y;matrix[14]=tube.center.z;
        Msm2SceneObject object{};msm2InitSceneObject(object,matrix);
        msm2::ledge::CurveXform placement{};std::memcpy(&placement,object.data(),128);
        msm2::Mat4 nativeMatrix;std::memcpy(&nativeMatrix,matrix.data(),64);
        msm2::ledge::SetHeader(placement,nativeMatrix,{},msm2::Len(tube.extent),tube.extent,0);
        std::memcpy(object.data(),&placement,128);
        const auto packedObject=msm2ObjectGpu(object,{0,0,false,nullptr,&dither});
        frame.objects.assign(packedObject.begin(),packedObject.end());frame.dynamics.clear();
        auto previousMatrix=matrix;
        if(f)previousMatrix[12]=history.center.x,previousMatrix[13]=history.center.y,previousMatrix[14]=history.center.z;
        for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)frame.dynamics.push_back(bits(previousMatrix[row*4+column]));
        Camera camera{{.1f*(f-2),1.8f,.35f},{0,0,.3f},45,int(width),int(height)};
        auto previousCamera=camera;
        if(f==2)previousCamera.eye.x+=.15f;
        if(f==3)previousCamera.target.x+=.1f;
        if(f==4)previousCamera.up={std::sin(.35f),0,std::cos(.35f)};
        if(f==5)previousCamera.vfovDeg+=5.5f;
        const auto viewport=msm2Viewport(camera,previousCamera,{.05f,1000});vp.assign(viewport.begin(),viewport.end());
        HeroTargets actual{{},{},targets.get()},expected;
        const auto before=gpu.stats();
        gpu.beginBatch();gpu.clearTargets(*targets,true,0);
        drawHeroMesh(gpu,mesh,material,frame,actual,0,0,&meshGpu,&gpuMaterials[f/3],&residency);
        gpu.endBatch();
        if(gpu.stats().imageUploads!=before.imageUploads||gpu.stats().imageReadbacks!=before.imageReadbacks||
           gpu.stats().submissions!=before.submissions+1)throw std::runtime_error("web batch round trip");
        gpu.readTargets(*targets,actual.colour,actual.depth);
        drawHeroMesh(gpu,expanded,material,frame,expected,0);
        size_t covered=0,different=0;double maxMotionError=0;
        const auto forward=msm2::Norm({camera.target.x-camera.eye.x,camera.target.y-camera.eye.y,camera.target.z-camera.eye.z});
        const auto right=msm2::Norm({forward.y,-forward.x,0});
        const msm2::Vec3 up{right.y*forward.z,-right.x*forward.z,right.x*forward.y-right.y*forward.x};
        const double tanY=std::tan(camera.vfovDeg*3.141592653589793/360),tanX=tanY*width/height;
        const auto previousForward=msm2::Norm({previousCamera.target.x-previousCamera.eye.x,
                                             previousCamera.target.y-previousCamera.eye.y,
                                             previousCamera.target.z-previousCamera.eye.z});
        const msm2::Vec3 suppliedUp{previousCamera.up.x,previousCamera.up.y,previousCamera.up.z};
        const auto cross=[](const msm2::Vec3& a,const msm2::Vec3& b) {
            return msm2::Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        };
        const auto previousRight=msm2::Norm(cross(previousForward,suppliedUp));
        const auto previousUp=cross(previousRight,previousForward);
        const double previousTanY=std::tan(previousCamera.vfovDeg*3.141592653589793/360),previousTanX=previousTanY*width/height;
        for(size_t t=0;t<actual.colour.size();++t)for(size_t w=0;w<actual.colour[t].size();++w)
            ++checks,different+=actual.colour[t][w]!=expected.colour[t][w];
        for(size_t p=0;p<actual.depth.size();++p) {
            ++checks;different+=actual.depth[p]!=expected.depth[p];
            if(actual.colour[2][p*2+1]) {
                ++covered;
                const float linear=std::bit_cast<float>(actual.colour[0][p]),z=std::bit_cast<float>(actual.depth[p]);
                const float relative=std::abs(linear-.05f/z)/linear;
                if(!std::isfinite(relative)||relative>8e-6f)throw std::runtime_error("web depth differs from scene projection");
                // Independently project a constant old-world X translation.
                // Expected history is not reconstructed from either GPU buffer.
                const double x=double(p%width)+.5,y=double(p/width)+.5,delta=f?.125:0;
                const double currentX=(2*x/width-1)*tanX*linear,currentY=(1-2*y/height)*tanY*linear;
                const std::array<double,3> old{
                    camera.eye.x+forward.x*linear+right.x*currentX+up.x*currentY+delta-previousCamera.eye.x,
                    camera.eye.y+forward.y*linear+right.y*currentX+up.y*currentY-previousCamera.eye.y,
                    camera.eye.z+forward.z*linear+right.z*currentX+up.z*currentY-previousCamera.eye.z};
                auto dot=[&](const msm2::Vec3& axis){return old[0]*axis.x+old[1]*axis.y+old[2]*axis.z;};
                const double depth=dot(previousForward);
                const double oldX=(dot(previousRight)/depth/previousTanX+1)*width*.5;
                const double oldY=(1-dot(previousUp)/depth/previousTanY)*height*.5;
                // createHeroTargets stores native velocity as R32G32_SFLOAT.
                const double error=std::max(std::abs(std::bit_cast<float>(actual.colour[1][p*2])-(x-oldX)),
                                            std::abs(std::bit_cast<float>(actual.colour[1][p*2+1])-(y-oldY)));
                maxMotionError=std::max(maxMotionError,error);
            }
        }
        // Packed positions and native float projection bound
        // this fixture to0.06 pixel; a missing/wrong previous stream exceeds it.
        std::printf("web frame%d material%u: %zu covered/%zu differing words, motion error%.6gpx\n",f,f/3,covered,different,maxMotionError);
        failures+=different!=0||covered<100||maxMotionError>.06;
        if(argc>1&&!failures) {
            std::filesystem::create_directories(argv[1]);save(actual,width,height,std::string(argv[1])+"/frame"+std::to_string(f)+".png");
        }
    }
    // Installed rigid knot geometry, not a knot material over a procedural tube.
    // Expand each triangle independently while retaining its native packed vertex
    // bytes/subset flags. Indexed, resident and expanded paths share only authored inputs.
    for(size_t k=0;k<look.knotModels.size();++k) {
        const auto& model=look.knotModels[k];
        if(model.meshes.size()!=1)throw std::runtime_error("knot fixture needs one installed LOD0 mesh");
        const auto& source=model.meshes[0];
        if((source.flags&1)||!source.uv[0].empty()||!source.uv[1].empty()||source.idx.size()>65535)
            throw std::runtime_error("knot fixture unexpected skin/UV/index layout");
        auto triangles=source;
        triangles.verts.resize(source.idx.size()*16);
        std::iota(triangles.idx.begin(),triangles.idx.end(),uint16_t(0));
        for(size_t i=0;i<source.idx.size();++i)
            std::memcpy(triangles.verts.data()+i*16,source.verts.data()+source.idx[i]*16,16);
        triangles.record[1]=uint32_t(triangles.idx.size());
        Msm2Mesh mesh(source),expanded(triangles);HeroGpu::Mesh resident(gpu,mesh);
        const auto material=loader.load(model.materials.at(source.material));
        const auto gpuMaterial=residency.load(gpu,material);
        const auto packedMaterial=msm2MaterialGpu(material.data,Msm2MaterialSettings::Defaults());
        frame.materials.assign(packedMaterial.begin(),packedMaterial.end());
        const float angle=float(k)*.17f;
        const Msm2Matrix matrix{2.5f*std::cos(angle),2.5f*std::sin(angle),0,0,
            -2.5f*std::sin(angle),2.5f*std::cos(angle),0,0,0,0,1.75f,0,0,0,0,1};
        Msm2SceneObject description{};msm2InitSceneTemplate(description);msm2InitSceneObject(description,matrix);
        const uint16_t seed=uint16_t(k*2713);std::memcpy(description.data()+0x9a,&seed,2);
        const auto object=msm2RigidObjectGpu(description,model,dither);
        frame.objects.assign(object.begin(),object.end());frame.dynamics.clear();
        for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)frame.dynamics.push_back(bits(matrix[row*4+column]));
        const Camera camera{{0,-.55f,.07f},{0,0,0},45,int(width),int(height)};
        const Msm2ViewportSettings settings{.05f,1000};
        const auto viewport=msm2Viewport(camera,camera,settings);vp.assign(viewport.begin(),viewport.end());
        HeroTargets actual{{},{},targets.get()},expected;
        const auto before=gpu.stats();gpu.beginBatch();gpu.clearTargets(*targets,true,0);
        drawHeroMesh(gpu,mesh,material,frame,actual,0,0,&resident,&gpuMaterial,&residency);
        gpu.endBatch();
        if(gpu.stats().imageUploads!=before.imageUploads||gpu.stats().imageReadbacks!=before.imageReadbacks||
           gpu.stats().submissions!=before.submissions+1)throw std::runtime_error("knot batch round trip");
        gpu.readTargets(*targets,actual.colour,actual.depth);
        drawHeroMesh(gpu,expanded,material,frame,expected,0);
        size_t different=0,covered=0;
        for(size_t t=0;t<actual.colour.size();++t)for(size_t w=0;w<actual.colour[t].size();++w)
            ++checks,different+=actual.colour[t][w]!=expected.colour[t][w];
        for(size_t p=0;p<actual.depth.size();++p) {
            ++checks;different+=actual.depth[p]!=expected.depth[p];covered+=actual.colour[2][p*2+1]!=0;
        }
        std::printf("installed knot%zu: %zu covered/%zu differing words\n",k,covered,different);
        failures+=different!=0||covered<100;
        if(argc>1&&!failures)save(actual,width,height,std::string(argv[1])+"/knot"+std::to_string(k)+".png");
    }
    // Installed cone: current/prior native joint matrices through resident skin
    // output vs independent CPU-readback draws. Each of its authored meshes and
    // materials is retained; no procedural substitute or endpoint-derived pose.
    const auto skinProgram=msm2::programs::Translate(msm2::programs::ExeProgram(install,"CS_ModelSkinning"));
    std::vector<Msm2Mesh> coneMeshes;
    std::vector<HeroGpu::Mesh> coneGpu;
    std::vector<Msm2Hero::Material> coneMaterials;
    std::vector<DrawGpu::Material> coneGpuMaterials;
    for(const auto& mesh:look.cone.meshes) {
        coneMeshes.emplace_back(mesh);coneGpu.emplace_back(gpu,coneMeshes.back());
    }
    for(const auto& path:look.cone.materials) {
        coneMaterials.push_back(loader.load(path));coneGpuMaterials.push_back(residency.load(gpu,coneMaterials.back()));
    }
    for(int f=0;f<6;++f) {
        auto current=look.coneBind.model,previous=look.coneBind.model;
        const msm2::Mat4 unit{{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}};
        for(const auto hash:msm2::webline::ConeLegJoints) {
            const auto it=std::find_if(look.cone.joints.begin(),look.cone.joints.end(),[&](const auto& j){return j.hash==hash;});
            if(it==look.cone.joints.end())throw std::runtime_error("cone fixture missing leg");
            const size_t at=size_t(it-look.cone.joints.begin());
            for(auto* pose:{&current,&previous}) {
                std::vector<msm2::Mat4> matrices(pose->size());std::memcpy(matrices.data(),pose->data(),pose->size()*64);
                auto target=matrices[at];
                const float scale=1+.1f*(pose==&current?f:std::max(0,f-1));
                target.r[3].x*=scale;target.r[3].z*=scale;
                msm2::webline::EndConeJointFrame(matrices.data()+at,it->descendants,unit,target);
                std::memcpy(pose->data(),matrices.data(),pose->size()*64);
            }
        }
        const auto now=msm2SkinMatrices(look.cone,current),prior=msm2SkinMatrices(look.cone,previous);
        const Msm2Matrix matrix{2.5f,0,0,0,0,2.5f,0,0,0,0,2.5f,0,0,0,0,1};
        Msm2SceneObject placed{};msm2InitSceneObject(placed,matrix);placed[0xa0]=1;
        const auto object=msm2ObjectGpu(placed,{look.cone.sceneFields[0],look.cone.sceneFields[1],false,nullptr,&dither});
        frame.objects.assign(object.begin(),object.end());frame.materials.clear();frame.dynamics.clear();
        for(const auto& mat:coneMaterials) {
            const auto record=msm2MaterialGpu(mat.data,Msm2MaterialSettings::Defaults());
            frame.materials.insert(frame.materials.end(),record.begin(),record.end());
        }
        auto oldMatrix=matrix;oldMatrix[12]=f?-.025f:0;
        for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)frame.dynamics.push_back(bits(oldMatrix[row*4+column]));
        const Camera camera{{.22f,-.65f,.35f},{0,0,.12f},45,int(width),int(height)};
        const auto viewport=msm2Viewport(camera,camera,{.05f,1000});vp.assign(viewport.begin(),viewport.end());
        HeroTargets actual{{},{},targets.get()},expected{{},{},targets.get()};
        const auto before=gpu.stats();gpu.beginBatch();gpu.clearTargets(*targets,true,0);
        for(size_t m=0;m<coneMeshes.size();++m) {
            const auto mat=look.cone.meshes[m].material;
            skinHeroMesh(gpu,skinProgram,coneMeshes[m],now,false,&coneGpu[m]);
            skinHeroMesh(gpu,skinProgram,coneMeshes[m],prior,true,&coneGpu[m]);
            drawHeroMesh(gpu,coneMeshes[m],coneMaterials[mat],frame,actual,mat,0,&coneGpu[m],&coneGpuMaterials[mat],&residency);
        }
        gpu.endBatch();
        if(gpu.stats().imageUploads!=before.imageUploads||gpu.stats().imageReadbacks!=before.imageReadbacks||
           gpu.stats().bufferReadbacks!=before.bufferReadbacks||gpu.stats().submissions!=before.submissions+1)
            throw std::runtime_error("cone resident batch round trip");
        gpu.readTargets(*targets,actual.colour,actual.depth);
        auto cpuMeshes=coneMeshes;
        for(auto& mesh:cpuMeshes) {
            skinHeroMesh(gpu,skinProgram,mesh,now,false);skinHeroMesh(gpu,skinProgram,mesh,prior,true);
        }
        gpu.clearTargets(*targets,true,0);
        for(size_t m=0;m<cpuMeshes.size();++m) {
            const auto mat=look.cone.meshes[m].material;
            drawHeroMesh(gpu,cpuMeshes[m],coneMaterials[mat],frame,expected,mat);
        }
        gpu.readTargets(*targets,expected.colour,expected.depth);
        size_t different=0,covered=0;
        for(size_t t=0;t<actual.colour.size();++t)for(size_t w=0;w<actual.colour[t].size();++w)
            ++checks,different+=actual.colour[t][w]!=expected.colour[t][w];
        for(size_t p=0;p<actual.depth.size();++p) {
            ++checks;different+=actual.depth[p]!=expected.depth[p];covered+=actual.colour[2][p*2+1]!=0;
        }
        std::array<size_t,8> kinds{};size_t lightable=0;
        for(size_t p=0;p<actual.depth.size();++p)if(actual.colour[2][p*2+1]) {
            const auto flags=actual.colour[2][p*2+1];++kinds[flags>>29];lightable+=((flags>>22)&7)!=0;
        }
        std::printf("installed cone%d: %zu meshes/%zu joints, %zu covered/%zu differing words, lightable%zu kinds",f,coneMeshes.size(),now.size(),covered,different,lightable);
        for(size_t kind=0;kind<kinds.size();++kind)if(kinds[kind])std::printf(" %zu:%zu",kind,kinds[kind]);
        std::puts("");
        failures+=different!=0||covered<100;
        if(argc>1&&!failures)save(actual,width,height,std::string(argv[1])+"/cone"+std::to_string(f)+".png");
    }
    std::printf("web indexed/expanded/resident: %llu words, %d failures -> %s\n",(unsigned long long)checks,failures,failures?"FAIL":"PASS");
    return failures?1:0;
}
