#include "CPUSharedPage.h"

namespace Graphics 
{

	void CPUSharedPage::init()
	{
		/* One ghost buffer per supported usage, so a memory block of the page gets a memory type all of them can be bound to. Ghost buffers only exist to read memoryReqs. Buffer has no destructor, so they must be destroyed here. */
		for(VkBufferUsageFlags usage : this->bufferUsagesToSupport)
		{
			Buffer ghostBuffer;
			ghostBuffer.create("Ghost buffer for memType inclusion in memReqs", 1, usage, VK_SHARING_MODE_EXCLUSIVE);
			this->memReqs.emplace_back(ghostBuffer.memoryReqs);
			ghostBuffer.destroy();
		}
	}
	
	CPUSharedPage::CPUSharedPage(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_) : BasePage(bufferUsagesToSupport_, upperBoundEntrySize_, memoryBlockSize_, CPU_SHARED){}
};


