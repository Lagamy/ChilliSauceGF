#pragma once
#include <vulkan/vulkan_core.h>

namespace Graphics
{
	/*
		One kind of image a dynamic page can hold. The page derives the memory requirements of its blocks from an image created with this usage and format, the same way it does from a ghost buffer for a buffer type.
		usage and format are both required (validate of DynamicPageCreateParams throws on 0 / VK_FORMAT_UNDEFINED).
	*/
	struct PageImageTypes
	{
		VkImageUsageFlags usage = 0;
		VkFormat format = VK_FORMAT_UNDEFINED;
	};
}
