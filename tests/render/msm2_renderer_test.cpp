// Native suit graphs inside the persistent GTA scene renderer, with each hero's own graph/clip lookup and
// current/prior model poses. Exercises readback, asynchronous presentation, resizing and suit/rig replacement.
#include "tse/renderer.h"
#include "msm2/animgraph.h"
#include "msm2/suits.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

int main(int argc,char** argv) {
    using namespace tse;
    const std::string install=argc>1?argv[1]:"/home/adityas/Games/MSM2";
    const std::string output=argc>2?argv[2]:"";
    if(!output.empty())std::filesystem::create_directories(output);
    Cache cache("data/engine/cache");
    const msm2::assets::Archives archives(install);
    const auto catalogue=msm2::LoadSuitCatalogue(archives);
    Renderer renderer(cache,readIplGroups("data/engine/ipl_active.txt"),{},install);
    size_t frames=0;
    for(const auto hero:{msm2::Hero::Peter,msm2::Hero::Miles}) {
        const char* name=hero==msm2::Hero::Peter?"peter":"miles";
        const auto suit=std::find_if(catalogue.begin(),catalogue.end(),[&](const auto& s) { return s.hero==hero; });
        if(suit==catalogue.end())throw std::runtime_error("native renderer: hero missing from installed catalogue");
        const auto look=msm2::ResolveSuit(archives,*suit,nullptr);
        const std::string model=msm2::animgraph::HeroModel(name);
        const msm2::pose::Rig rig(archives.Extract(model),msm2::assets::AssetId(model));
        const auto animsets=msm2::animgraph::Animsets(archives,name);
        const msm2::animgraph::Clips clips(archives,animsets,rig);
        msm2::animgraph::Graph graph(msm2::animgraph::Data::Load(std::string("data/anim/graph/")+name+".tsag"),
                                     [](int) { return 0; });
        graph.Request(msm2::assets::NameHash("Stand_ChargeJump_Idle"),0);
        const auto* instance=graph.Current(0);
        if(!instance)throw std::runtime_error("native renderer: requested instance absent");
        for(uint32_t frame=0;frame<6;++frame) {
            const float time=instance->duration*(.1f+.12f*float(frame));
            const auto current=graph.InstancePose(*instance,time,clips,rig);
            const auto previous=graph.InstancePose(*instance,std::max(0.f,time-1/60.f),clips,rig);
            // Placed above the downtown roof for a shader/pose diagnostic, without a traversal claim.
            const Vec3 feet{116.f+.05f*float(frame),-942,94};
            std::array<float,16> actor{};for(size_t i=0;i<4;++i)actor[i*5]=1;
            actor[12]=feet.x;actor[13]=feet.z;actor[14]=-feet.y;
            auto priorActor=actor;priorActor[12]-=.05f;
            const NativeCharacter character{&rig,&current,&previous,actor,priorActor,&look,1/60.f};
            Camera camera{{feet.x+2.8f,feet.y-4.2f,feet.z+1.8f},{feet.x,feet.y,feet.z+.8f},45,512,288};
            if(frame>=4)camera.width=384,camera.height=256;
            Conditions conditions;conditions.hour=frame>=3?19:13;conditions.minute=frame>=3?30:0;
            conditions.timerMs=1000+frame*17;conditions.wetness=frame==5?.5f:0;
            const auto start=std::chrono::steady_clock::now();
            RenderStats stats;
            if(frame==2||frame==3) {
                if(!renderer.present(camera,conditions,{},&character))throw std::runtime_error("native renderer: no presented image");
                stats=renderer.lastStats();
            } else {
                if(output.empty()) {
                    std::vector<uint8_t> rgb;stats=renderer.render(camera,conditions,rgb,{},&character);
                    if(rgb.size()!=size_t(camera.width)*camera.height*3)throw std::runtime_error("native renderer: output size");
                } else stats=renderer.render(camera,conditions,output+"/"+name+"_"+std::to_string(frame)+".png",{},&character);
            }
            if(!stats.nativeCharacterDraws)throw std::runtime_error("native renderer: native meshes not recorded");
            if(frame&&stats.nativePipelineBuilds)throw std::runtime_error("native renderer: warm/resize frame rebuilt native pipelines");
            ++frames;
            std::printf("%s frame%u: native meshes%u, world lights%u+%u, native pipeline builds%llu, %.1f ms\n",name,frame,stats.nativeCharacterDraws,
                        stats.lights,stats.lodLights,static_cast<unsigned long long>(stats.nativePipelineBuilds),
                        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            std::fflush(stdout);
        }
    }
    std::printf("native persistent renderer: %zu current/prior graph frames, presentation/resize/hero replacement PASS\n",frames);
}
