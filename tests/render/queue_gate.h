#pragma once
#include <vulkan/vulkan.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>
namespace tse::vk::test {
// Hold the actual queue across submitted frames. A timed release prevents a
// lifetime regression from deadlocking; expiry is always a test failure.
class QueueGate {
    VkDevice device;VkQueue submitQueue;VkSemaphore semaphore=VK_NULL_HANDLE;
    std::mutex mutex;std::condition_variable wake;
    bool released=false,expired=false;VkResult signalResult=VK_SUCCESS;
    std::jthread watchdog;
    static void check(VkResult result) {
        if(result!=VK_SUCCESS)throw std::runtime_error("queue gate Vulkan error "+std::to_string(result));
    }
    void signal() {
        VkSemaphoreSignalInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO};info.semaphore=semaphore;info.value=1;
        signalResult=vkSignalSemaphore(device,&info);released=true;wake.notify_all();
    }
public:
    QueueGate(VkDevice device,VkQueue queue):device(device),submitQueue(queue) {
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};type.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo create{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,&type};check(vkCreateSemaphore(device,&create,nullptr,&semaphore));
        const uint64_t value=1;const VkPipelineStageFlags stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        timeline.waitSemaphoreValueCount=1;timeline.pWaitSemaphoreValues=&value;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO,&timeline};submit.waitSemaphoreCount=1;
        submit.pWaitSemaphores=&semaphore;submit.pWaitDstStageMask=&stage;check(vkQueueSubmit(submitQueue,1,&submit,VK_NULL_HANDLE));
        watchdog=std::jthread([this]{
            std::unique_lock lock(mutex);
            if(!wake.wait_for(lock,std::chrono::seconds(5),[this]{return released;})){expired=true;signal();}
        });
    }
    void requirePending() {
        std::lock_guard lock(mutex);uint64_t completed=0;check(vkGetSemaphoreCounterValue(device,semaphore,&completed));
        if(expired||released||completed)throw std::runtime_error("GPU queue gate completed before release");
    }
    void release(){std::lock_guard lock(mutex);if(!released)signal();check(signalResult);}
    ~QueueGate(){
        {std::lock_guard lock(mutex);if(!released)signal();}
        watchdog.join();vkQueueWaitIdle(submitQueue);vkDestroySemaphore(device,semaphore,nullptr);
    }
};
}
