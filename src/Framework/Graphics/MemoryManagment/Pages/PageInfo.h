#pragma once 
#include <cstdint> 
#include <vector>
#include "Utilities.h"
#include "PageImageTypes.h"

namespace Graphics 
{
struct PageInfo 
{ 
	VkDeviceSize upperBoundEntrySize;
	VkDeviceSize memoryBlockSize; 
	std::vector<VkBufferUsageFlags> bufferUsagesToSupport;
	std::vector<PageImageTypes> imageTypesToSupport;

    bool operator<(const PageInfo& other) const
    {
        return upperBoundEntrySize < other.upperBoundEntrySize;
    }

    /* An entry of the type fits when one of the listed usages has every usage bit of the type, since the page's ghost buffer of that usage then covers the memory types of the entry's buffer. */
    bool supportsType(BufferTypeEnum type_) const
    {
        VkBufferUsageFlags neededUsage = BufferTypeToUsage[type_];
        for(VkBufferUsageFlags usage : this->bufferUsagesToSupport)
        {
            if((usage & neededUsage) == neededUsage)
            {
                return true;
            }
        }
        return false;
    }

    /* An image fits when the page lists its exact format (the format can change the memory types, depth / stencil) and a usage that has every usage bit of the image, like supportsType. */
    bool supportsImage(VkImageUsageFlags usage_, VkFormat format_) const
    {
        for(const PageImageTypes& rImageType : this->imageTypesToSupport)
        {
            if(rImageType.format == format_ && (rImageType.usage & usage_) == usage_)
            {
                return true;
            }
        }
        return false;
    }

    PageInfo(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, const std::vector<PageImageTypes>& imageTypesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_) : upperBoundEntrySize(upperBoundEntrySize_), memoryBlockSize(memoryBlockSize_), bufferUsagesToSupport(bufferUsagesToSupport_), imageTypesToSupport(imageTypesToSupport_){};
};
} 