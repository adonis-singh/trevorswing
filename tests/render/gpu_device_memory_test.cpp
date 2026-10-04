//Independent Vulkan queries of the actual device used by native GPU-owner startup.
#include "tse/render_device.h"
#include "tse/gpu_buffer.h"
#include <vulkan/vulkan.h>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <vector>
namespace {
void Require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class F>void Invalid(F&& fn){bool rejected=false;try{fn();}catch(const std::invalid_argument&){rejected=true;}Require(rejected,"invalid GPU memory query accepted");}
}
int main()try{
    tse::GraphicsDevice owner;const auto device=owner.handle();
    const auto physical=static_cast<VkPhysicalDevice>(device.physicalDevice);
    VkPhysicalDeviceMemoryProperties types;vkGetPhysicalDeviceMemoryProperties(physical,&types);
    uint32_t usable=0,visible=0,coherent=0;
    for(uint32_t i=0;i<types.memoryTypeCount;++i){
        const auto flags=types.memoryTypes[i].propertyFlags;
        if(flags&VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT)continue;
        ++usable;visible+=bool(flags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);coherent+=bool(flags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    const auto architecture=tse::queryGpuArchitecture(device,0);
    Require(architecture.nodeIndex==0&&architecture.tileBasedRenderer==0&&architecture.uma==uint32_t(visible==usable)&&architecture.cacheCoherentUma==uint32_t(visible==usable&&coherent==usable),"actual architecture type census");
    uint64_t checks=4,queries=0;std::vector<std::unique_ptr<tse::GpuBuffer>> storage;
    //Observe budgets before/after real DEFAULT+UPLOAD allocation, map and final release.
    //Each service sample is independently bracketed by real driver queries; the
    //driver may change its dynamic budget, so exact attribution uses its sampled bounds.
    for(unsigned step=0;step<4;++step){
        if(step==1)storage.push_back(tse::createGpuBuffer(device,{1,0,0,1,1},0xc0,{1,0,4*1024*1024,1,1,1,0,1,0,1,0},0));
        if(step==2){
            storage.push_back(tse::createGpuBuffer(device,{2,0,0,1,1},0xc0,{1,0,4*1024*1024,1,1,1,0,1,0,1,0},0xac3));
            const tse::GpuRange empty{0,0};auto* p=static_cast<uint8_t*>(storage.back()->map(0,&empty));
            for(size_t i=0;i<4*1024*1024;++i)p[i]=uint8_t(i*19+step);
            storage.back()->unmap(0,nullptr);
        }
        if(step==3)storage.clear();
        for(uint32_t segment=0;segment<2;++segment){
            auto raw=[&]{
                VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
                VkPhysicalDeviceMemoryProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,&budget};
                vkGetPhysicalDeviceMemoryProperties2(physical,&properties);
                std::array<uint64_t,2> output{};
                for(uint32_t i=0;i<properties.memoryProperties.memoryHeapCount;++i){
                    const bool local=properties.memoryProperties.memoryHeaps[i].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
                    if(local!=(segment==0))continue;
                    output[0]+=budget.heapBudget[i];output[1]+=budget.heapUsage[i]<budget.heapBudget[i]?budget.heapUsage[i]:budget.heapBudget[i];
                }
                return output;
            };
            const auto before=raw();const auto sample=tse::queryGpuMemoryBudget(device,0,segment);const auto after=raw();
            Require(sample.budget>0,"actual GPU segment budget missing");
            Require(sample.budget>=std::min(before[0],after[0])&&sample.budget<=std::max(before[0],after[0]),"actual driver budget attribution");
            Require(sample.currentUsage>=std::min(before[1],after[1])&&sample.currentUsage<=std::max(before[1],after[1]),"actual driver usage attribution");
            Require(sample.currentUsage<=sample.budget&&sample.currentReservation==0&&sample.availableForReservation==sample.budget/2,"native adapter query packing/reservation contract");
            checks+=6;++queries;
            std::printf("GPU segment%u step%u budget%llu usage%llu available%llu reservation%llu raw[%llu,%llu]-[%llu,%llu]\n",segment,step,
                (unsigned long long)sample.budget,(unsigned long long)sample.currentUsage,(unsigned long long)sample.availableForReservation,(unsigned long long)sample.currentReservation,
                (unsigned long long)before[0],(unsigned long long)before[1],(unsigned long long)after[0],(unsigned long long)after[1]);
        }
    }
    Invalid([&]{tse::queryGpuArchitecture(device,1);});Invalid([&]{tse::queryGpuMemoryBudget(device,1,0);});
    Invalid([&]{tse::queryGpuMemoryBudget(device,0,2);});auto missing=device;missing.physicalDevice=nullptr;
    Invalid([&]{tse::queryGpuArchitecture(missing,0);});missing=device;missing.device=nullptr;Invalid([&]{tse::queryGpuMemoryBudget(missing,0,0);});
    std::printf("GPU architecture/budget:%u usabletypes/%llu real driver samples/%llu attribution+packing checks0,5 invalidguards; native reservation policy/source retained\n",usable,(unsigned long long)queries,(unsigned long long)checks);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_device_memory_test:%s\n",error.what());return 1;}
