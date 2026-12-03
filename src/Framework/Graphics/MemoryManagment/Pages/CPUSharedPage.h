#pragma once 
#include "BasePage.h"

namespace Graphics
{
struct CPUSharedPage : BasePage 
{
	void init(); 
	CPUSharedPage(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_);
};
}