#pragma once 
#include "Pool.h"
#include "MemoryBlock.h"
#include "FreeSpace.h"
#include "BlockOccupants.h"
#include "Buffer.h"
#include "PoolId.h"
#include "Utilities.h"

namespace Graphics 
{

struct BufferCreationResult 
{
	PoolId memoryBlockId; 
	PoolId bufferId; 
};

struct ResourcePlacement
{
	PoolId memoryBlockId;
	VkDeviceSize firstByteOffset;
};

struct BasePage 
{
	VkDeviceSize upperBoundEntrySize;
	VkDeviceSize memoryBlockSize;
    uint32_t memoryProperties;  
    MemoryVisabilityEnum memoryVisability; 
	
	Pool<MemoryBlock> memoryBlocks;
	Pool<FreeSpace> freeSpacePerBlock;  
	Pool<BlockOccupants> occupantsPerBlock; // Same ids as the blocks, tells the kind of the resources next to a free interval (bufferImageGranularity)
	std::vector<PoolId> aliveMemoryBlocks;  
	
	std::vector<VkBufferUsageFlags> bufferUsagesToSupport;
	std::vector<VkMemoryRequirements> memReqs; // One per supported type
	
	Pool<Buffer> buffers;
	Pool<VkDeviceSize> buffersFirstByteOffset;

	VkDeviceSize size; // purely for debug porpuses 
	bool created;
	
	void destroy();
	
	void addBufferInternal(PoolId memoryId_, PoolId bufferId_, VkDeviceSize bufferFirstByteOffset_);
	void removeBufferInternal(PoolId bufferId_);
	ResourcePlacement placeResource(const VkMemoryRequirements& reqs_, EntryKindEnum kind_, const char* name_); // Finds room for a buffer or an image, shared by both
	void releaseResource(PoolId memoryBlockId_, uint64_t firstByte_, VkDeviceSize size_); // Frees its extent, doesn't remove an empty block
	VkBufferUsageFlags getBufferUsage(BufferTypeEnum bufferType_) const; // The first listed usage that contains every bit of the type's usage
	BufferCreationResult addBuffer(const char* uploadName_, VkDeviceSize size_, BufferTypeEnum bufferType_);
	void removeBuffer(PoolId bufferId_, PoolId memoryBlockId_); // Adds free Mem Intervals
	void removeMemoryBlock(PoolId memoryBlockId_); 

	BasePage(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_, MemoryVisabilityEnum memoryVisability_);    
};
}