#pragma once
#include <vulkan/vulkan_core.h>

namespace Graphics
{
	/*
		Everything needed to create an image inside a dynamic page, filled field by field like a Vulkan create info (start from `= {}`). validate() throws on a missing or contradicting field.
		Same fields as Api.h addImage. There is no tiling: dynamic images are always OPTIMAL (see DynamicAllocator, bufferImageGranularity).

		name, usage, format, extent: required.
		The page that serves the image has to list the same format and a usage that has every bit of this one (PageImageTypes).
	*/
	struct ImageCreateParams
	{
		const char* name = nullptr;
		VkImageUsageFlags usage = 0;
		VkFormat format = VK_FORMAT_UNDEFINED;
		VkExtent3D extent = {0, 0, 0};
		VkImageType imageType = VK_IMAGE_TYPE_2D;
		uint32_t mipLevelCount = 1;
		uint32_t arrayLayerCount = 1;
		VkImageCreateFlags flags = 0;

		void validate() const; // throws std::runtime_error
	};
}
