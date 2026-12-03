#include "FrameCommandPool.h"
#include "Api.h"
#include "Utilities.h"

namespace Graphics
{
void FrameCommandPool::create(VkCommandBufferLevel level_, QueueFamilyEnum queueFamilyEnum_)
{
	this->queueFamilyEnum = queueFamilyEnum_; 
    this->level = level_; 

    /* A queue that wasn't found gets no pool, no pass can be added to it. */
    if (getMainDevice().queueFamilyIndices.indices[queueFamilyEnum_] < 0)
    {
        return;
    }

    VkCommandPoolCreateInfo poolCreateInfo = {};
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCreateInfo.queueFamilyIndex = getMainDevice().queueFamilyIndices.indices[queueFamilyEnum_]; 

    VkResult result = vkCreateCommandPool(getMainDevice().logicalDevice, &poolCreateInfo, nullptr, &this->vkHandle);
    if (result != VK_SUCCESS)
    {
        throw std::runtime_error("Failed to create a Command Pool!");
    }

	// Allocate command buffers from blueprints 
	this->allocateCmdBuffersFromPasses();
}

void FrameCommandPool::destroy()
{
    vkDestroyCommandPool(getMainDevice().logicalDevice, this->vkHandle, nullptr);
    this->vkHandle = VK_NULL_HANDLE;
}

void FrameCommandPool::allocateCmdBuffersFromPasses()
{
    if(!this->commandBuffers.commandsToRecord.empty())
    {
        // Allocate CommandBuffers from the pool in GPU, and recieve handles for them. 
	
        this->commandBuffers.buffers.resize(this->commandBuffers.commandsToRecord.size());
    
        VkCommandBufferAllocateInfo commandBufferAllocateInfo = {};
        commandBufferAllocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        commandBufferAllocateInfo.commandPool = vkHandle; // Will only work on a queue of its Pool its from.  
        commandBufferAllocateInfo.level = this->level;
        commandBufferAllocateInfo.commandBufferCount = static_cast<uint32_t>(this->commandBuffers.buffers.size());

        VkResult result = vkAllocateCommandBuffers(getMainDevice().logicalDevice, &commandBufferAllocateInfo, this->commandBuffers.buffers.data());
        if (result != VK_SUCCESS)
        {
            throw std::runtime_error("Failed to create Command Buffer/s!");
        }
    }
}

void FrameCommandPool::rerecordEnabledCmdBuffers()
{
	if(this->vkHandle == VK_NULL_HANDLE)
	{
		return;
	}
	vkResetCommandPool(getMainDevice().logicalDevice, this->vkHandle, 0); 
	for(const auto& enabledCmdBufId : this->commandBuffers.enabled)
	{
		Globals::renderer.passesGraph.record(this->commandBuffers.commandsToRecord[enabledCmdBufId], this->commandBuffers.buffers[enabledCmdBufId]);
	}
}

const VkCommandPool& FrameCommandPool::get() {
    return this->vkHandle; 
}
}
