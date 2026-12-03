#pragma once 
#include "MemoryEntryId.h"
#include "Utilities.h"
#include <cstddef>
#include <vulkan/vulkan.h>
#include <format>
#include <string>

namespace Graphics
{
struct MemoryBlock {
	VkDeviceMemory vkHandle;
	VkDeviceSize size;
	VkDeviceSize freeSpace;
	std::vector<PoolId> bufferIds;
	VkDeviceSize pageUpperBound;
	MemoryVisabilityEnum memVisability; 
	bool isStaging = false; 
	bool isCoherent = true;
	char* pMapped = nullptr; // Set for CPU_SHARED blocks (also staging), mapped from creation until destroy.
	PoolId memBlockId;
	uint32_t memoryTypeIndex = 0; // Index of the memory type the block was allocated from, an image can only be bound to it if its memoryTypeBits has this bit

	
	VkResult createInternal(size_t size_, std::span<VkMemoryRequirements> memReqsSpan_, uint32_t memPropertyIndex_, bool isStatic_);
	void createForStaticOrStaging(size_t size_, std::span<VkMemoryRequirements> memReqsSpan_, uint32_t memPropertyIndex_, MemoryVisabilityEnum memVisability_, bool isStaging_); 
	void create(size_t size_, std::span<VkMemoryRequirements> memReqsSpan_, uint32_t memPropertyIndex_, MemoryVisabilityEnum memVisability_, VkDeviceSize pageUpperBound_, PoolId memBlockId_);

	void uploadData(); // add to Command Buffer operation to copy data from CPU side cache to the GPU Host Visible buffer
	void destroy();

	VkDeviceMemory get() const;
	uint32_t findMemoryTypeIndex(std::span<VkMemoryRequirements> memReqsSpan_, VkMemoryPropertyFlags properties_, bool isStatic_);
	int32_t tryFindMemoryTypeIndex(std::span<VkMemoryRequirements> memReqsSpan_, VkMemoryPropertyFlags properties_);

	MemoryBlock() = default;
};
}
