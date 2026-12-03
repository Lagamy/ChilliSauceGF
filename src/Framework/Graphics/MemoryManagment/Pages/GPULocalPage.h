#pragma once 
#include "StagingHeap.h"
#include "BasePage.h"
#include "PageImageTypes.h"
#include "Image.h"
#include <vulkan/vulkan_core.h>

namespace Graphics
{
struct ImageCreationResult
{
	PoolId memoryBlockId;
	PoolId imageId; // Slot in imagesFirstByteOffset
	VkDeviceSize size; // memoryReqs.size of the image, what it occupies in the block
};

struct GPULocalPage : BasePage
{
	std::vector<PageImageTypes> imageTypesToSupport;
	Pool<VkDeviceSize> imagesFirstByteOffset; // One slot per bound image, its id is ImageMemoryEntry::imageId. The images themselves belong to their ImagePack

	ImageCreationResult addImage(Image& rImage_); // Creates the VkImage of an initialized Image and binds it into a block, throws when it needs more than a block or can't use the block's memory type
	void removeImage(Image& rImage_, PoolId imageId_, PoolId memoryBlockId_); // Frees its extent, destroys the VkImage and removes the block when it is completely free
	void destroy();

	void init();
	VkMemoryRequirements getGhostImageMemReqs(const PageImageTypes& imageType_) const;
	GPULocalPage(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, const std::vector<PageImageTypes>& imageTypesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_);
};
}
