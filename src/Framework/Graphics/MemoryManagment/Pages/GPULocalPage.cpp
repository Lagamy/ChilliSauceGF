#include "GPULocalPage.h"
#include "BasePage.h"
#include "Api.h"
#include "Utilities.h"
#include <format>
#include <stdexcept>

namespace Graphics 
{
	void GPULocalPage::init()
	{
		VkSharingMode sharingMode = getMemoryManager().queueTransferSync.gpuLocalSharingMode;
		/* One ghost buffer per supported usage, so a memory block of the page gets a memory type all of them can be bound to. Ghost buffers only exist to read memoryReqs. Buffer has no destructor, so they must be destroyed here. */
		for(VkBufferUsageFlags usage : this->bufferUsagesToSupport)
		{
			Buffer ghostBuffer;
			ghostBuffer.create("Ghost buffer for memType inclusion in memReqs", 1, usage, sharingMode);
			this->memReqs.emplace_back(ghostBuffer.memoryReqs);
			ghostBuffer.destroy();
		}

		/* One ghost image per supported image type, for the same reason as the ghost buffers above. */
		for(const PageImageTypes& rImageType : this->imageTypesToSupport)
		{
			this->memReqs.emplace_back(this->getGhostImageMemReqs(rImageType));
		}
	}

	/*
		Creates a 1x1 ghost image with the usage and format of the image type and reads its memoryReqs. Of the image create fields only tiling, the create flags, TRANSIENT_ATTACHMENT / HOST_TRANSFER usage and the exact depth/stencil format change memoryTypeBits (Vulkan spec, Resource Creation, Resource Memory Association). Tiling is always OPTIMAL and no flags are set. The sharing mode doesn't change them, so EXCLUSIVE is used.
		vkCreateImage is only valid for a usage and format the device supports with that tiling, so it is checked first and a readable error is thrown.
	*/
	VkMemoryRequirements GPULocalPage::getGhostImageMemReqs(const PageImageTypes& imageType_) const
	{
		VkImageFormatProperties formatProperties;
		VkResult supportResult = vkGetPhysicalDeviceImageFormatProperties(getMainDevice().physicalDevice, imageType_.format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, imageType_.usage, 0, &formatProperties);
		if(supportResult != VK_SUCCESS)
		{
			throw std::runtime_error(std::format("Dynamic Allocator: format {} doesn't support usage {} with optimal tiling on this device, so a page can't hold it.", static_cast<uint32_t>(imageType_.format), static_cast<uint32_t>(imageType_.usage)));
		}

		VkImageCreateInfo imageInfo = {};
		imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		imageInfo.imageType = VK_IMAGE_TYPE_2D;
		imageInfo.format = imageType_.format;
		imageInfo.extent = {1, 1, 1};
		imageInfo.mipLevels = 1;
		imageInfo.arrayLayers = 1;
		imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
		imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
		imageInfo.usage = imageType_.usage;
		imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

		VkDevice device = getMainDevice().logicalDevice;
		VkImage ghostImage = VK_NULL_HANDLE;
		if(vkCreateImage(device, &imageInfo, nullptr, &ghostImage) != VK_SUCCESS)
		{
			throw std::runtime_error("Dynamic Allocator: failed to create a ghost image.");
		}
		VkMemoryRequirements memoryReqs;
		vkGetImageMemoryRequirements(device, ghostImage, &memoryReqs);
		vkDestroyImage(device, ghostImage, nullptr);
		return memoryReqs;
	}

	/*
		Same order as BasePage::addBuffer: the real VkImage is created first, since its own memory requirements (size, alignment, memoryTypeBits) decide the placement and can differ from the ghost image's.
		vkBindImageMemory needs memoryOffset to be a multiple of alignment, the memory after it to hold size, and the block's memory type to be set in memoryTypeBits (VUID-vkBindImageMemory-memoryOffset-01048, -size-01049, -pNext-01615).
		The offset and the size are handled by placeResource. The memory type is checked here: a page lists the image types its blocks are made for, so a mismatch is a config error and throws.
		The Image belongs to its ImagePack, so a failure destroys only its VkImage and leaves the metadata.
	*/
	ImageCreationResult GPULocalPage::addImage(Image& rImage_)
	{
		rImage_.create();

		VkMemoryRequirements imageReqs;
		vkGetImageMemoryRequirements(getMainDevice().logicalDevice, rImage_.get(), &imageReqs);
		if(imageReqs.size > this->memoryBlockSize)
		{
			rImage_.destroy();
			throw std::runtime_error(std::format("Page: Image {} needs more memory than a memory block holds.", rImage_.name));
		}

		/* placeResource throws when no block can take the image, so the VkImage created above is destroyed first. */
		ResourcePlacement placement;
		try
		{
			placement = this->placeResource(imageReqs, IMAGE_ENTRY, rImage_.name.c_str());
		}
		catch(...)
		{
			rImage_.destroy();
			throw;
		}

		MemoryBlock& rBlock = this->memoryBlocks[placement.memoryBlockId];
		if((imageReqs.memoryTypeBits & (1u << rBlock.memoryTypeIndex)) == 0)
		{
			this->releaseResource(placement.memoryBlockId, placement.firstByteOffset, imageReqs.size);
			if(rBlock.freeSpace == rBlock.size)
			{
				this->removeMemoryBlock(placement.memoryBlockId);
			}
			rImage_.destroy();
			throw std::runtime_error(std::format("Page: Image {} can't use the memory type of the page's blocks. List an image type with its format and usage in the page.", rImage_.name));
		}

		PoolId imageId = this->imagesFirstByteOffset.add(placement.firstByteOffset);
		vkBindImageMemory(getMainDevice().logicalDevice, rImage_.get(), rBlock.get(), placement.firstByteOffset);
		return {placement.memoryBlockId, imageId, imageReqs.size};
	}

	void GPULocalPage::removeImage(Image& rImage_, PoolId imageId_, PoolId memoryBlockId_)
	{
		uint64_t firstByte = this->imagesFirstByteOffset[imageId_];
		VkMemoryRequirements imageReqs;
		vkGetImageMemoryRequirements(getMainDevice().logicalDevice, rImage_.get(), &imageReqs);

		/* The image is destroyed before its memory block can be freed, like removeBuffer. */
		this->releaseResource(memoryBlockId_, firstByte, imageReqs.size);
		this->imagesFirstByteOffset.remove(imageId_);
		rImage_.destroy();
		if(this->memoryBlocks[memoryBlockId_].freeSpace == this->memoryBlocks[memoryBlockId_].size)
		{
			this->removeMemoryBlock(memoryBlockId_);
		}
	}

	/* The images belong to their ImagePack, which destroys them. */
	void GPULocalPage::destroy()
	{
		this->imagesFirstByteOffset.clear();
		this->BasePage::destroy();
	}

	GPULocalPage::GPULocalPage(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, const std::vector<PageImageTypes>& imageTypesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_) : BasePage(bufferUsagesToSupport_, upperBoundEntrySize_, memoryBlockSize_, GPU_LOCAL), imageTypesToSupport(imageTypesToSupport_){}
};


