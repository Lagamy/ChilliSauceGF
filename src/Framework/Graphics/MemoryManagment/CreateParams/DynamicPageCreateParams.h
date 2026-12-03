#pragma once
#include "PageImageTypes.h"
#include "Utilities.h"
#include <cstdint>
#include <vector>

namespace Graphics
{
	/*
		Everything needed to add a page to the DynamicAllocator, filled field by field like a Vulkan create info (start from `= {}`).
		Used by DynamicAllocator::addPage and the Api.h forwarder addPageForDynamicMemoryEntries. validate() throws on a missing or contradicting field.

		memoryVisability (required): starts at MEMORY_VISABILITY_UNSET, validate throws if it is still there.
		bufferUsagesToSupport, imageTypesToSupport (at least one of the two has to list something): the buffer usages (VkBufferUsageFlags, each non zero, a flag set per element, e.g. VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT) and the image types (usage + format) the page can hold. Image types are GPU_LOCAL only (validate throws for a CPU_SHARED page that lists one). Images are not allocated by the page yet, only their memory requirements are read. An entry is served by the page with the smallest upper bound that fits it among the pages that list a buffer usage containing every bit of the usage of its buffer type (BufferTypeToUsage), and the buffers of the page are created with exactly that usage (nothing is added), so list every bit they need: a GPU_LOCAL page needs TRANSFER_DST_BIT for uploads and updates and TRANSFER_SRC_BIT for readbacks and entry copies (VUID-vkCmdCopyBuffer-srcBuffer-00118), a CPU_SHARED page can't list TRANSFER_DST_BIT (validate throws).
		upperBoundForEntrySize + upperBoundUnit (required): the biggest entry the page serves, must not be bigger than the memory block.
		memoryBlockSize + memoryBlockSizeUnit (required): the size of each memory block of the page.
	*/
	struct DynamicPageCreateParams
	{
		MemoryVisabilityEnum memoryVisability = MEMORY_VISABILITY_UNSET;
		std::vector<VkBufferUsageFlags> bufferUsagesToSupport;
		std::vector<PageImageTypes> imageTypesToSupport;
		uint32_t upperBoundForEntrySize = 0;
		StorageUnitEnum upperBoundUnit = BYTE;
		uint32_t memoryBlockSize = 0;
		StorageUnitEnum memoryBlockSizeUnit = BYTE;

		void validate() const; // throws std::runtime_error
	};
}
