// Native suit graphs inside the persistent GTA scene renderer, with each hero's own graph/clip lookup and
// current/prior model poses. Exercises readback, asynchronous presentation, resizing and suit/rig replacement.
#include "tse/renderer.h"
#include "msm2/animgraph.h"
#include "msm2/suits.h"
#include "msm2/web_look.h"
#include "msm2/webline_cone.h"
#include "msm2/suit_pose.h"
#include "msm2_hero.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vulkan/vulkan.h>
#include "stb_image_write.h"
#include "queue_gate.h"

namespace {
std::vector<msm2::pose::Matrix> conePose(const msm2::WebLook& look,float stretch) {
    std::vector<msm2::Mat4> joints(look.coneBind.model.size());
    std::memcpy(joints.data(),look.coneBind.model.data(),joints.size()*64);
    const msm2::Mat4 identity{{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}};
    for(const auto hash:msm2::webline::ConeLegJoints) {
        const auto joint=std::find_if(look.cone.joints.begin(),look.cone.joints.end(),[&](const auto& j){return j.hash==hash;});
        if(joint==look.cone.joints.end())throw std::runtime_error("installed cone fixture leg absent");
        const size_t at=size_t(joint-look.cone.joints.begin());
        auto target=joints[at];target.r[3].x*=stretch;target.r[3].z*=stretch;
        msm2::webline::EndConeJointFrame(joints.data()+at,joint->descendants,identity,target);
    }
    std::vector<msm2::pose::Matrix> out(joints.size());std::memcpy(out.data(),joints.data(),out.size()*64);
    return out;
}
void check(VkResult result) {
    if(result!=VK_SUCCESS)throw std::runtime_error("native renderer test Vulkan error "+std::to_string(result));
}
VkQueue queue(const tse::Renderer& renderer) {
    const auto device=renderer.device();VkQueue result;
    vkGetDeviceQueue(static_cast<VkDevice>(device.device),device.queueFamily,0,&result);
    return result;
}
using tse::vk::test::QueueGate;
// Read the actual present() result on its own device, then restore the public sampled-image contract. This is a
// diagnostic readback after the submitted frame, never part of Renderer::present or its performance measurement.
void savePresented(const tse::Renderer& renderer,uint64_t handle,const tse::Camera& camera,const std::string& path) {
    const auto device=renderer.device();const auto dev=static_cast<VkDevice>(device.device);
    const auto image=reinterpret_cast<VkImage>(handle);const auto submitQueue=queue(renderer);
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=size_t(camera.width)*camera.height*4;
    bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;VkBuffer buffer;check(vkCreateBuffer(dev,&bi,nullptr,&buffer));
    VkMemoryRequirements requirements;vkGetBufferMemoryRequirements(dev,buffer,&requirements);
    VkPhysicalDeviceMemoryProperties properties;
    vkGetPhysicalDeviceMemoryProperties(static_cast<VkPhysicalDevice>(device.physicalDevice),&properties);
    uint32_t memoryType=properties.memoryTypeCount;
    constexpr auto hostFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<properties.memoryTypeCount;++i)
        if((requirements.memoryTypeBits&(1u<<i))&&(properties.memoryTypes[i].propertyFlags&hostFlags)==hostFlags) { memoryType=i;break; }
    if(memoryType==properties.memoryTypeCount)throw std::runtime_error("native renderer test: no coherent readback memory");
    VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=requirements.size;mi.memoryTypeIndex=memoryType;
    VkDeviceMemory memory;check(vkAllocateMemory(dev,&mi,nullptr,&memory));check(vkBindBufferMemory(dev,buffer,memory,0));
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.queueFamilyIndex=device.queueFamily;
    VkCommandPool pool;check(vkCreateCommandPool(dev,&pi,nullptr,&pool));
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ai.commandPool=pool;
    ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;VkCommandBuffer cb;check(vkAllocateCommandBuffers(dev,&ai,&cb));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};check(vkBeginCommandBuffer(cb,&begin));
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};barrier.image=image;
    barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;barrier.srcAccessMask=VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.dstStageMask=VK_PIPELINE_STAGE_2_COPY_BIT;barrier.dstAccessMask=VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.imageMemoryBarrierCount=1;dependency.pImageMemoryBarriers=&barrier;
    vkCmdPipelineBarrier2(cb,&dependency);
    VkBufferImageCopy region{};region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    region.imageExtent={uint32_t(camera.width),uint32_t(camera.height),1};
    vkCmdCopyImageToBuffer(cb,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer,1,&region);
    barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barrier.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcStageMask=VK_PIPELINE_STAGE_2_COPY_BIT;barrier.srcAccessMask=VK_ACCESS_2_TRANSFER_READ_BIT;
    barrier.dstStageMask=VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;barrier.dstAccessMask=VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    vkCmdPipelineBarrier2(cb,&dependency);check(vkEndCommandBuffer(cb));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cb;
    check(vkQueueSubmit(submitQueue,1,&submit,VK_NULL_HANDLE));check(vkQueueWaitIdle(submitQueue));
    void* mapped;check(vkMapMemory(dev,memory,0,VK_WHOLE_SIZE,0,&mapped));
    std::vector<uint8_t> rgb(size_t(camera.width)*camera.height*3);const auto* pixels=static_cast<const uint8_t*>(mapped);
    for(size_t p=0;p<rgb.size()/3;++p)std::copy_n(pixels+4*p,3,rgb.data()+3*p);
    const bool saved=stbi_write_png(path.c_str(),camera.width,camera.height,3,rgb.data(),camera.width*3);
    vkUnmapMemory(dev,memory);vkDestroyCommandPool(dev,pool,nullptr);vkDestroyBuffer(dev,buffer,nullptr);vkFreeMemory(dev,memory,nullptr);
    if(!saved)throw std::runtime_error("native renderer test: PNG write failed");
}
std::optional<uint64_t> deviceLocalUsage(const tse::Renderer& renderer) {
    const auto physical=static_cast<VkPhysicalDevice>(renderer.device().physicalDevice);
    uint32_t count=0;check(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,nullptr));
    std::vector<VkExtensionProperties> extensions(count);check(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,extensions.data()));
    if(std::none_of(extensions.begin(),extensions.end(),[](const auto& e) {
        return std::string_view(e.extensionName)==VK_EXT_MEMORY_BUDGET_EXTENSION_NAME;
    }))return std::nullopt;
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
    VkPhysicalDeviceMemoryProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,&budget};
    vkGetPhysicalDeviceMemoryProperties2(physical,&properties);
    uint64_t used=0;for(uint32_t i=0;i<properties.memoryProperties.memoryHeapCount;++i)
        if(properties.memoryProperties.memoryHeaps[i].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)used+=budget.heapUsage[i];
    return used; // physical driver estimate across the device, not a per-renderer allocation ledger
}

}

int main(int argc,char** argv) {
    using namespace tse;
    const std::string install=argc>1?argv[1]:"/home/adityas/Games/MSM2";
    const std::string output=argc>2?argv[2]:"";
    const int liveFrames=argc>3?std::stoi(argv[3]):0;
    bool webs=false,cloth=false,knots=false,cones=false;std::string cacheReference;
    for(int i=4;i<argc;++i) {
        const std::string flag=argv[i];
        if(flag=="--web")webs=true;
        else if(flag=="--knots")knots=webs=true;
        else if(flag=="--cloth")cloth=true;
        else if(flag=="--cone")cones=true;
        else if(flag=="--cache-reference"&&i+1<argc)cacheReference=argv[++i];
        else throw std::invalid_argument("native renderer: unknown test option "+flag);
    }
    if(liveFrames<0)throw std::runtime_error("native renderer test: negative benchmark frames");
    if(!output.empty())std::filesystem::create_directories(output);
    Cache cache("data/engine/cache");
    const msm2::assets::Archives archives(install);
    const auto catalogue=msm2::LoadSuitCatalogue(archives);
    const auto webLook=(webs||cones)?std::make_unique<msm2::WebLook>(msm2::LoadWebLook(archives)):nullptr;
    GraphicsDevice owner;
    const auto device=owner.handle();
    Renderer renderer(cache,readIplGroups("data/engine/ipl_active.txt"),{},install,&device);
    if(renderer.device().device!=device.device)throw std::runtime_error("native renderer did not reuse supplied device");
    struct Saved {
        std::unique_ptr<msm2::pose::Rig> rig;
        msm2::SuitLook look;
        msm2::pose::Pose current,previous;
        std::array<float,16> actor,priorActor;
        std::unique_ptr<msm2::pose::SuitPose> parts;
        Camera camera{};
        Conditions conditions{};
        std::vector<uint8_t> rgb;
    };
    std::array<Saved,2> saved;
    size_t frames=0;
    for(const auto hero:{msm2::Hero::Peter,msm2::Hero::Miles}) {
        const char* name=hero==msm2::Hero::Peter?"peter":"miles";
        const auto suit=std::find_if(catalogue.begin(),catalogue.end(),[&](const auto& s) {
            return s.hero==hero&&(!cloth||hero==msm2::Hero::Miles||s.item.find("arachknight")!=std::string::npos);
        });
        if(suit==catalogue.end())throw std::runtime_error("native renderer: hero missing from installed catalogue");
        const auto look=msm2::ResolveSuit(archives,*suit,nullptr);
        const std::string model=msm2::animgraph::HeroModel(name);
        auto ownedRig=std::make_unique<msm2::pose::Rig>(archives.Extract(model),msm2::assets::AssetId(model));
        const auto& rig=*ownedRig;
        auto& retained=saved[hero==msm2::Hero::Peter?0:1];
        const auto animsets=msm2::animgraph::Animsets(archives,name);
        const msm2::animgraph::Clips clips(archives,animsets,rig);
        msm2::animgraph::Graph graph(msm2::animgraph::Data::Load(std::string("data/anim/graph/")+name+".tsag"),
                                     std::make_shared<msm2::animgraph::VariantHistory>());
        graph.Request(msm2::assets::NameHash("Stand_ChargeJump_Idle"),0);
        const auto* instance=graph.Current(0);
        if(!instance)throw std::runtime_error("native renderer: requested instance absent");
        const auto physics=msm2::cloth::LoadPhysicsConfig(archives,msm2::animgraph::HeroActor(name));
        std::unique_ptr<msm2::pose::SuitPose> parts;
        for(uint32_t frame=0;frame<6;++frame) {
            const float time=instance->duration*(.1f+.12f*float(frame));
            const auto current=graph.InstancePose(*instance,time,clips,rig,nullptr);
            const auto previous=graph.InstancePose(*instance,std::max(0.f,time-1/60.f),clips,rig,nullptr);
            // Placed above the downtown roof for a shader/pose diagnostic, without a traversal claim.
            const Vec3 feet{116.f+.05f*float(frame),-942,94};
            std::array<float,16> actor{};for(size_t i=0;i<4;++i)actor[i*5]=1;
            actor[12]=feet.x;actor[13]=feet.z;actor[14]=-feet.y;
            auto priorActor=actor;priorActor[12]-=.05f;
            msm2::pose::Matrix placement;std::memcpy(&placement,actor.data(),64);
            if(!parts) {
                parts=std::make_unique<msm2::pose::SuitPose>(archives,rig,look,previous.model,placement,physics,
                                                          msm2::cloth::HeroGravityModelsPlaced());
                if(cloth&&hero==msm2::Hero::Peter) {
                    bool found=false;for(size_t i=0;i<parts->Parts();++i)found|=parts->Part(i).HasCloth();
                    if(!found)throw std::runtime_error("native renderer: selected cloth suit has no native cloth");
                }
            }
            parts->Advance(current.model,placement,1/60.f,std::nullopt,{},&placement);
            NativeCharacter character{&rig,&current,&previous,actor,priorActor,&look,1/60.f};
            character.suit=parts.get();
            const float ropeX=frame==1?116.f:feet.x; // unchanged native key on1; explicit rebuilds on2..4
            const std::array<msm2::Vec3,4> ropePoints{{{ropeX+.4f,feet.z+1.2f,-feet.y},
                {ropeX+1,feet.z+2,-feet.y-.5f},{ropeX+1.4f,feet.z+3,-feet.y-1},
                {ropeX+2,feet.z+4,-feet.y-1.5f}}};
            NativeWeb web{0x10001,ropePoints,webLook?webLook->innerRadius:0,webLook?webLook->tileDistance:0,false};
            if(knots) {
                const auto k=webLook->knots();
                web.knots=NativeWebKnots{k.flags,{k.minInterval,k.maxInterval,k.minScaleXY,k.maxScaleXY,
                    k.minScaleZ,k.maxScaleZ,k.fadeDistance,k.startOffset,k.endOffset},k.models,webLook->knotListAssetId};
            }
            if(webs&&frame!=5)character.webs={&web,1}; // fixture release, no synthetic traversal input
            const auto coneCurrent=cones?conePose(*webLook,1+.2f*frame):std::vector<msm2::pose::Matrix>{};
            const auto conePrevious=cones?conePose(*webLook,1+.2f*std::max(0,int(frame)-1)):std::vector<msm2::pose::Matrix>{};
            const auto otherCurrent=cones?conePose(*webLook,1.8f-.1f*frame):std::vector<msm2::pose::Matrix>{};
            const auto otherPrevious=cones?conePose(*webLook,1.8f-.1f*std::max(0,int(frame)-1)):std::vector<msm2::pose::Matrix>{};
            auto coneActor=actor;coneActor[12]-=.7f;coneActor[13]+=1.35f;coneActor[14]+=.3f;
            for(size_t row=0;row<3;++row)coneActor[row*4+row]=3;
            auto conePrior=coneActor;conePrior[12]-=.05f;
            auto otherActor=coneActor;otherActor[12]+=1.4f;otherActor[13]-=.2f;
            auto otherPrior=otherActor;otherPrior[12]+=.03f;
            Msm2SceneObject coneObject{},otherObject{};
            msm2InitSceneObject(coneObject,coneActor);coneObject[0xa0]=1;
            msm2InitSceneObject(otherObject,otherActor);otherObject[0xa0]=1;
            const std::array coneSnapshots{
                NativeWebCone{0x30001,webLook?webLook->coneAssetId:0,coneCurrent,conePrevious,coneActor,conePrior,coneObject},
                NativeWebCone{0x30002,webLook?webLook->coneAssetId:0,otherCurrent,otherPrevious,otherActor,otherPrior,otherObject}};
            const size_t coneCount=cones&&frame!=5?(frame==2||frame==3?2:1):0;
            character.cones={coneSnapshots.data(),coneCount};
            Camera camera{{feet.x+2.8f,feet.y-4.2f,feet.z+1.8f},{feet.x,feet.y,feet.z+.8f},45,512,288};
            if(frame==2||frame==3) {
                const double roll=frame==2?.55:-.55;
                const double x=camera.target.x-camera.eye.x,y=camera.target.y-camera.eye.y,z=camera.target.z-camera.eye.z;
                const double horizontal=std::hypot(x,y),length=std::sqrt(x*x+y*y+z*z);
                // Analytic spherical basis, independent of the renderer's supplied-up cross products.
                camera.up={float(-x*z/(horizontal*length)*std::cos(roll)+y/horizontal*std::sin(roll)),
                           float(-y*z/(horizontal*length)*std::cos(roll)-x/horizontal*std::sin(roll)),
                           float(horizontal/length*std::cos(roll))};
            }
            if(frame>=4)camera.width=384,camera.height=256;
            Conditions conditions;conditions.hour=frame>=3?19:13;conditions.minute=frame>=3?30:0;
            conditions.timerMs=1000+frame*17;conditions.wetness=frame==5?.5f:0;
            if(cones&&frame==0) {
                const auto reject=[&](std::span<const NativeWebCone> snapshots) {
                    character.cones=snapshots;
                    bool rejected=false;try {renderer.present(camera,conditions,{},&character);}
                    catch(const std::invalid_argument&) {rejected=true;}
                    if(!rejected)throw std::runtime_error("native renderer: invalid cone snapshot accepted");
                };
                auto bad=coneSnapshots;
                bad[0].modelAssetId^=1;reject({bad.data(),1});
                bad=coneSnapshots;bad[0].previous=conePrevious.empty()?std::span<const msm2::pose::Matrix>{}:
                    std::span<const msm2::pose::Matrix>(conePrevious).first(conePrevious.size()-1);reject({bad.data(),1});
                bad=coneSnapshots;bad[1].identity=bad[0].identity;reject(bad);
                bad=coneSnapshots;bad[0].sceneObject={};reject({bad.data(),1});
                bad=coneSnapshots;bad[0].actor[12]+=.01f;reject({bad.data(),1});
                character.cones={coneSnapshots.data(),coneCount};
                std::printf("%s invalid cone asset/prior/duplicate/object/world guards PASS; rendering resumes\n",name);
            }
            const auto start=std::chrono::steady_clock::now();
            RenderStats stats;
            uint64_t presented=0;
            if(frame==2||frame==3) {
                presented=renderer.present(camera,conditions,{},&character);
                if(!presented)throw std::runtime_error("native renderer: no presented image");
                stats=renderer.lastStats();
            } else {
                if(frame==5) {
                    retained.look=look;retained.current=current;retained.previous=previous;
                    retained.actor=actor;retained.priorActor=priorActor;retained.camera=camera;retained.conditions=conditions;
                    stats=renderer.render(camera,conditions,retained.rgb,{},&character);
                    if(!output.empty()&&!stbi_write_png((output+"/"+name+"_5.png").c_str(),camera.width,camera.height,3,
                                                       retained.rgb.data(),camera.width*3))
                        throw std::runtime_error("native suit cache baseline PNG write");
                }else if(output.empty()) {
                    std::vector<uint8_t> rgb;stats=renderer.render(camera,conditions,rgb,{},&character);
                    if(rgb.size()!=size_t(camera.width)*camera.height*3)throw std::runtime_error("native renderer: output size");
                } else stats=renderer.render(camera,conditions,output+"/"+name+"_"+std::to_string(frame)+".png",{},&character);
            }
            if(!stats.nativeCharacterDraws)throw std::runtime_error("native renderer: native meshes not recorded");
            if(stats.nativeShadowDraws!=4*stats.nativeCharacterDraws)
                throw std::runtime_error("native renderer: suit meshes absent from atlas cascades");
            if(stats.nativeConeDraws!=coneCount*(webLook?webLook->cone.meshes.size():0))
                throw std::runtime_error("native renderer: independent cone draw/release count");
            if(knots?(frame==5?stats.nativeWebDraws!=0:stats.nativeWebDraws<2):
                     stats.nativeWebDraws!=uint32_t(webs&&frame!=5))
                throw std::runtime_error("native renderer: web draw/source gate");
            if(stats.nativeWebRebuilds!=uint32_t(webs&&frame!=1&&frame!=5)||
               stats.nativeWebHistoryDraws!=uint32_t(webs&&frame>=2&&frame!=5))
                throw std::runtime_error("native renderer: web cache/prior/release/hero lifetime");
            if(frame&&stats.nativePipelineBuilds)throw std::runtime_error("native renderer: warm/resize frame rebuilt native pipelines");
            if(frame&&stats.nativeTextureUploads)throw std::runtime_error("native renderer: warm/resize frame uploaded static native textures");
            if(stats.sceneSamples!=(presented?1u:8u)||stats.obscuranceSteps!=(presented?1u:32u))
                throw std::runtime_error("native renderer: live/snapshot sampling policy");
            ++frames;
            std::printf("%s frame%u: native meshes%u/webs%u/rebuilds%u/prior%u/cones%u/shadows%u, world lights%u+%u, native pipeline builds%llu/textures%llu, buffers%llu, samples%u/AO%u, %.1f ms\n",name,frame,stats.nativeCharacterDraws,stats.nativeWebDraws,stats.nativeWebRebuilds,stats.nativeWebHistoryDraws,stats.nativeConeDraws,stats.nativeShadowDraws,
                        stats.lights,stats.lodLights,static_cast<unsigned long long>(stats.nativePipelineBuilds),
                        static_cast<unsigned long long>(stats.nativeTextureUploads),
                        static_cast<unsigned long long>(stats.nativeBufferAllocations),stats.sceneSamples,stats.obscuranceSteps,
                        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            std::fflush(stdout);
            if(presented&&!output.empty())savePresented(renderer,presented,camera,output+"/"+name+"_"+std::to_string(frame)+".png");
        }
        if(cones) {
            const auto current=liveFrames?graph.InstancePose(*instance,instance->duration*.4f,clips,rig,nullptr):retained.current;
            const auto previous=liveFrames?graph.InstancePose(*instance,instance->duration*.38f,clips,rig,nullptr):retained.previous;
            std::array<float,16> actor{};for(size_t i=0;i<4;++i)actor[i*5]=1;
            actor[12]=116;actor[13]=94;actor[14]=942;
            if(!liveFrames)actor=retained.actor;
            msm2::pose::Matrix placement;std::memcpy(&placement,actor.data(),64);
            if(liveFrames)parts->Advance(current.model,placement,1/60.f,std::nullopt,{},&placement);
            const auto now=conePose(*webLook,1.4f),prior=conePose(*webLook,1.3f);
            Msm2SceneObject placed{};msm2InitSceneObject(placed,actor);placed[0xa0]=1;
            const NativeWebCone cone{0x30003,webLook->coneAssetId,now,prior,actor,actor,placed};
            NativeCharacter character{&rig,&current,&previous,actor,actor,&look,1/60.f,{},parts.get(),{&cone,1}};
            const Camera camera{{118.8f,-946.2f,95.8f},{116,-942,94.8f},45,384,256};
            Conditions conditions;conditions.hour=13;
            renderer.present(camera,conditions,{},&character);check(vkQueueWaitIdle(queue(renderer))); // static assets ready
            QueueGate gate(static_cast<VkDevice>(renderer.device().device),queue(renderer));
            renderer.present(camera,conditions,{},&character);
            if(renderer.lastStats().nativeConeDraws!=webLook->cone.meshes.size())throw std::runtime_error("held cone missing draw");
            character.cones={};renderer.present(camera,conditions,{},&character);
            if(renderer.lastStats().nativeConeDraws)throw std::runtime_error("released cone still drawn");
            gate.requirePending();gate.release();check(vkQueueWaitIdle(queue(renderer)));
            std::printf("%s cone GPU gate: draw/release while queue held PASS\n",name);
        }
        if(liveFrames) {
            const Camera camera{{118.8f,-946.2f,95.8f},{116,-942,94.8f},45,1280,720};
            Conditions conditions;conditions.hour=13;
            std::chrono::steady_clock::time_point start;
            for(int frame=-3;frame<liveFrames;++frame) {
                const float time=instance->duration*(.1f+.12f*float((frame+3)%6));
                const auto current=graph.InstancePose(*instance,time,clips,rig,nullptr);
                const auto previous=graph.InstancePose(*instance,std::max(0.f,time-1/60.f),clips,rig,nullptr);
                std::array<float,16> actor{};for(size_t i=0;i<4;++i)actor[i*5]=1;
                actor[12]=116;actor[13]=94;actor[14]=942;
                msm2::pose::Matrix placement;std::memcpy(&placement,actor.data(),64);
                parts->Advance(current.model,placement,1/60.f,std::nullopt,{},&placement);
                const NativeCharacter character{&rig,&current,&previous,actor,actor,&look,1/60.f,{},parts.get()};
                conditions.timerMs=2000+(frame+3)*17;
                if(frame==liveFrames-1) {
                    retained.current=current;retained.previous=previous;retained.actor=actor;retained.priorActor=actor;
                    retained.camera=camera;retained.conditions=conditions;
                }
                if(frame==0) { check(vkQueueWaitIdle(queue(renderer)));start=std::chrono::steady_clock::now(); }
                if(!renderer.present(camera,conditions,{},&character)||renderer.lastStats().sceneSamples!=1||
                    renderer.lastStats().obscuranceSteps!=1||!renderer.lastStats().nativeCharacterDraws||
                    renderer.lastStats().nativePipelineBuilds||renderer.lastStats().nativeTextureUploads||
                    (frame>=0&&renderer.lastStats().nativeBufferAllocations))
                    throw std::runtime_error("native renderer: live benchmark draw/cache/sample failure");
            }
            check(vkQueueWaitIdle(queue(renderer)));
            const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            std::printf("%s live1280x720: %d completed frames, %.2f ms/frame (3 warmups excluded)\n",name,liveFrames,elapsed/liveFrames);
        }
        retained.parts=std::move(parts);retained.rig=std::move(ownedRig);
    }
    if(liveFrames) {
        // Switch already-warm1280x720 suit owners using their actual last model-space
        // poses. This isolates completed renderer cost; no new simulation step.
        const auto start=std::chrono::steady_clock::now();
        for(int frame=0;frame<liveFrames;++frame) {
            const auto& s=saved[frame%2];const NativeCharacter source{s.rig.get(),&s.current,&s.previous,s.actor,
                s.priorActor,&s.look,1/60.f,{},s.parts.get()};
            renderer.present(s.camera,s.conditions,{},&source);
            const auto stats=renderer.lastStats();
            if(stats.nativeSuitCacheEntries!=2||stats.nativeSuitCacheHit!=1||stats.nativePipelineBuilds||
               stats.nativeTextureUploads||stats.nativeBufferAllocations||!stats.nativeCharacterDraws||
               stats.sceneSamples!=1||stats.obscuranceSteps!=1)
                throw std::runtime_error("native completed warm suit switch rebuilt or omitted resources");
        }
        check(vkQueueWaitIdle(queue(renderer)));
        const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::printf("cached alternating1280x720:%d completed render-only frames,%.2f ms/frame,static builds/uploads/host allocations0\n",
                    liveFrames,elapsed/liveFrames);
    }
    if(!liveFrames) {
        const auto character=[](const Saved& s) {return NativeCharacter{s.rig.get(),&s.current,&s.previous,s.actor,
                                              s.priorActor,&s.look,1/60.f,{},s.parts.get()};};
        const auto pixels=[&](const std::string& name,const std::vector<uint8_t>& rgb) {
            if(cacheReference.empty())return false;
            // Compare the uncached renderer at the same frame/history position.
            // Comparing an earlier frame also changes native world/shadow history.
            std::ifstream file(cacheReference+"/"+name+".rgb",std::ios::binary);
            if(!file)throw std::runtime_error("native cache independent reference missing:"+name);
            const std::vector<uint8_t> reference{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
            if(reference!=rgb)throw std::runtime_error("native cached image differs from same-row uncached reference:"+name);
            return true;
        };
        uint64_t checked=0;
        for(uint32_t frame=0;frame<6;++frame) {
            const auto& s=saved[frame%2];const auto source=character(s);std::vector<uint8_t> rgb;
            const auto start=std::chrono::steady_clock::now();
            const auto stats=renderer.render(s.camera,s.conditions,rgb,{},&source);
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            if(rgb.size()!=size_t(s.camera.width)*s.camera.height*3||stats.nativeSuitCacheEntries!=2||stats.nativeSuitCacheHit!=1||
               stats.nativePipelineBuilds||stats.nativeTextureUploads||!stats.nativeCharacterDraws) {
                std::printf("cache failure hero%u: RGB size%zu,entries%u/hit%u/pipelines%llu/textures%llu/draws%u\n",
                    frame,rgb.size(),stats.nativeSuitCacheEntries,stats.nativeSuitCacheHit,
                    (unsigned long long)stats.nativePipelineBuilds,(unsigned long long)stats.nativeTextureUploads,stats.nativeCharacterDraws);
                if(!output.empty())stbi_write_png((output+"/cache-failure.png").c_str(),s.camera.width,s.camera.height,3,rgb.data(),s.camera.width*3);
                throw std::runtime_error("native cached hero replacement changed pixels/assets/cache ownership");
            }
            if(pixels("cached"+std::to_string(frame),rgb))checked+=rgb.size();
            if(!output.empty()&&!stbi_write_png((output+"/cached"+std::to_string(frame)+".png").c_str(),s.camera.width,
                s.camera.height,3,rgb.data(),s.camera.width*3))throw std::runtime_error("native cached hero PNG write");
            std::printf("cached hero%u: %u meshes/entries%u/hit%u/pipelines0/textures0, %.2f completed snapshot ms\n",
                frame,stats.nativeCharacterDraws,stats.nativeSuitCacheEntries,stats.nativeSuitCacheHit,ms);
        }
        const auto usage=deviceLocalUsage(renderer);
        if(usage)std::printf("two-suit physical device-local usage:%llu bytes (driver estimate)\n",(unsigned long long)*usage);
        else std::printf("two-suit physical device-local usage unavailable\n");
        check(vkQueueWaitIdle(queue(renderer)));
        for(uint32_t frame=0;frame<6;++frame) {
            const auto& s=saved[frame%2];const auto source=character(s);
            const auto start=std::chrono::steady_clock::now();
            renderer.present(s.camera,s.conditions,{},&source);check(vkQueueWaitIdle(queue(renderer)));
            const auto stats=renderer.lastStats();
            if(stats.nativeSuitCacheHit!=1||stats.nativePipelineBuilds||stats.nativeTextureUploads||
               stats.nativeBufferAllocations||stats.sceneSamples!=1||stats.obscuranceSteps!=1||!stats.nativeCharacterDraws)
                throw std::runtime_error("native cached live hero replacement rebuilt resources or omitted draw");
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            std::printf("cached live hero%u: %dx%d completed frame %.2f ms, pipelines/textures/buffer allocations0\n",
                        frame,s.camera.width,s.camera.height,ms);
        }
        QueueGate gate(static_cast<VkDevice>(renderer.device().device),queue(renderer));
        for(const auto& s:saved) {
            const auto source=character(s);renderer.present(s.camera,s.conditions,{},&source);
            if(renderer.lastStats().nativeSuitCacheHit!=1||renderer.lastStats().nativeTextureUploads||
               renderer.lastStats().nativePipelineBuilds)throw std::runtime_error("held cached hero rebuilt static assets");
        }
        gate.requirePending();gate.release();check(vkQueueWaitIdle(queue(renderer)));
        std::printf("native two-suit cache: 6 alternating replacements/%llu independently compared RGB bytes0; two held switch submissions PASS\n",
                    (unsigned long long)checked);
        if(cacheReference.empty())std::printf("native cached image comparison unavailable: no same-row uncached reference supplied\n");
        // A third authored style of this tested Peter suit exercises real LRU
        // eviction. Never invent a model/key or substitute another material.
        const auto base=std::find_if(catalogue.begin(),catalogue.end(),[&](const auto& s) {
            return s.hero==msm2::Hero::Peter&&(!cloth||s.item.find("arachknight")!=std::string::npos);
        });
        std::optional<msm2::SuitLook> style;
        for(const auto& v:base->variants) {
            auto candidate=msm2::ResolveSuit(archives,*base,&v);
            const auto same=[](const auto& a,const auto& b){return a.slot==b.slot&&a.material==b.material;};
            if(candidate.materials.size()!=saved[0].look.materials.size()||
               !std::equal(candidate.materials.begin(),candidate.materials.end(),saved[0].look.materials.begin(),same)) {
                style=std::move(candidate);break;
            }
        }
        if(style) {
            auto& s=saved[0];msm2::pose::Matrix placement;std::memcpy(&placement,s.actor.data(),64);
            const auto physics=msm2::cloth::LoadPhysicsConfig(archives,msm2::animgraph::HeroActor("peter"));
            msm2::pose::SuitPose parts(archives,*s.rig,*style,s.previous.model,placement,physics,msm2::cloth::HeroGravityModelsPlaced());
            parts.Advance(s.current.model,placement,1/60.f,std::nullopt,{},&placement);
            auto source=character(s);source.look=&*style;source.suit=&parts;std::vector<uint8_t> rgb;
            auto stats=renderer.render(s.camera,s.conditions,rgb,{},&source);
            if(stats.nativeSuitCacheEntries!=2||stats.nativeSuitCacheHit||!stats.nativeCharacterDraws)
                throw std::runtime_error("third authored style did not evict least-recently-used suit");
            pixels("lru_style",rgb);
            for(uint32_t hero:{1u,0u}) {
                const auto& original=saved[hero];const auto input=character(original);
                stats=renderer.render(original.camera,original.conditions,rgb,{},&input);
                if(stats.nativeSuitCacheEntries!=2||stats.nativeSuitCacheHit!=(hero==1)||!stats.nativeCharacterDraws)
                    throw std::runtime_error("native suit LRU hit/reload differs");
                pixels("lru"+std::to_string(hero),rgb);
            }
            std::printf("native suit LRU: actual third authored style evictsPeter;Miles hit/Peter reload;entries2\n");
        }else std::printf("native suit LRU eviction uncovered:no distinct authored style on selected suit\n");

    }
    std::printf("native persistent renderer: %zu current/prior graph frames, presentation/resize/hero replacement PASS\n",frames);
}
