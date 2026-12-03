#include "BasePage.h"
#include "Api.h"
#include "MemoryBlock.h"
#include "PoolId.h"
#include "Utilities.h"
#include <vulkan/vulkan_core.h>

namespace Graphics 
{
	VkBufferUsageFlags BasePage::getBufferUsage(BufferTypeEnum bufferType_) const
	{
		VkBufferUsageFlags neededUsage = BufferTypeToUsage[bufferType_];
		for(VkBufferUsageFlags usage : this->bufferUsagesToSupport)
		{
			if((usage & neededUsage) == neededUsage)
			{
				return usage;
			}
		}
		throw std::runtime_error("Page: No listed buffer usage covers the usage of the buffer type.");
	}

	/* Returns whether the resource fits in the free interval and where it starts. Has no page state, so buffers and images use it the same way. */
	static bool resolveAlignedStart(const MemoryInterval& interval_, const VkMemoryRequirements& reqs_, EntryKindEnum kind_, const BlockOccupants& occupants_, VkDeviceSize granularity_, uint64_t& rAlignedStart_)
	{
		/* 
			vkBindBufferMemory / vkBindImageMemory need the offset to be a multiple of the resource's alignment (VUID-vkBindBufferMemory-memoryOffset-01036).
			A buffer (linear) and an optimal tiling image (non-linear) may not share a bufferImageGranularity sized page of one VkDeviceMemory 
			(spec: Buffer-Image Granularity, the end page of the lower resource has to be below the start page of the higher one). 
			No page holds two kinds, so a free interval is only bordered by the occupant ending at start - 1 and the one starting at end + 1. 
			A previous neighbor of the other kind moves the start to the next granularity page. Both values are powers of two (spec), so the alignment stays kept.
		*/
		uint64_t alignedStart = alignUp(interval_.start, reqs_.alignment);
		if(interval_.start > 0)
		{
			auto previous = occupants_.kindByLast.find(interval_.start - 1);
			if(previous != occupants_.kindByLast.end() && previous->second != kind_)
			{
				alignedStart = alignUp(alignedStart, granularity_);
			}
		}
		if(alignedStart > interval_.end || alignedStart + reqs_.size - 1 > interval_.end)
		{
			return false;
		}

		/* A next neighbor of the other kind means the resource has to end before the granularity page the neighbor starts in. */
		auto next = occupants_.kindByFirst.find(interval_.end + 1);
		if(next != occupants_.kindByFirst.end() && next->second != kind_)
		{
			if(alignedStart + reqs_.size > alignDown(interval_.end + 1, granularity_))
			{
				return false;
			}
		}

		rAlignedStart_ = alignedStart;
		return true;
	}

	ResourcePlacement BasePage::placeResource(const VkMemoryRequirements& reqs_, EntryKindEnum kind_, const char* name_)
	{
		VkDeviceSize granularity = getMainDevice().properties.limits.bufferImageGranularity;

		bool addedNewMemoryBlock = false;
		while(true)
		{
			/* 
				Free intervals are inclusive [start, end]. The resource starts at the start resolveAlignedStart gives for the interval. 
				The padding before it and the space after it stay free. 
			*/
			for(PoolId memBlockId : this->aliveMemoryBlocks)
			{
				FreeSpace& rFreeSpace = this->freeSpacePerBlock[memBlockId]; 
				for(uint32_t i = 0; i < rFreeSpace.aliveIntervals.size(); i++)
				{
					PoolId intervalId = rFreeSpace.aliveIntervals[i];
					MemoryInterval& rMemoryInterval = rFreeSpace.memoryIntervals[intervalId];
					
					uint64_t alignedStart;
					if(!resolveAlignedStart(rMemoryInterval, reqs_, kind_, this->occupantsPerBlock[memBlockId], granularity, alignedStart))
					{
						continue;
					}

					uint64_t intervalStart = rMemoryInterval.start;
					uint64_t intervalEnd = rMemoryInterval.end;
					uint64_t remainderStart = alignedStart + reqs_.size;
					bool hasPadding = alignedStart > intervalStart;
					bool hasRemainder = remainderStart <= intervalEnd;

					rFreeSpace.intervalByFirst.erase(intervalStart); 
					rFreeSpace.intervalByLast.erase(intervalEnd);

					if(hasPadding)
					{
						rMemoryInterval.end = alignedStart - 1;
						rFreeSpace.intervalByFirst.emplace(intervalStart, intervalId);
						rFreeSpace.intervalByLast.emplace(rMemoryInterval.end, intervalId);
					}

					if(hasRemainder)
					{
						if(hasPadding)
						{
							PoolId remainderId = rFreeSpace.memoryIntervals.add(remainderStart, intervalEnd);
							rFreeSpace.aliveIntervals.emplace_back(remainderId);
							rFreeSpace.intervalByFirst.emplace(remainderStart, remainderId);
							rFreeSpace.intervalByLast.emplace(intervalEnd, remainderId);
						}
						else
						{
							rMemoryInterval.start = remainderStart;
							rFreeSpace.intervalByFirst.emplace(remainderStart, intervalId);
							rFreeSpace.intervalByLast.emplace(intervalEnd, intervalId);
						}
					}
					
					if(!hasPadding && !hasRemainder)
					{
						rFreeSpace.aliveIntervals.erase(rFreeSpace.aliveIntervals.begin() + i); 
						rFreeSpace.memoryIntervals.remove(intervalId); 
					}

					this->occupantsPerBlock[memBlockId].add(alignedStart, alignedStart + reqs_.size - 1, kind_);
					this->memoryBlocks[memBlockId].freeSpace -= reqs_.size;
					return {memBlockId, alignedStart};
				}
			}

			if(addedNewMemoryBlock)
			{
				throw std::runtime_error(std::format("Page: Failed to place the resource for {} into a new memory block.", name_));
			}

			/* 
				No interval fits. A new memory block starts as one free interval covering all of it, and the search above is repeated, so it is the only place resources are placed. 
				MemoryBlocks, FreeSpaces and BlockOccupants are separate Pools that are added and removed together, so a block and its FreeSpace and occupants share the same id. 
			*/
			PoolId newMemoryBlockId = this->memoryBlocks.add();
			MemoryBlock& rNewMemoryBlock = this->memoryBlocks[newMemoryBlockId];
			rNewMemoryBlock.create(this->memoryBlockSize, this->memReqs, this->memoryProperties, this->memoryVisability, this->upperBoundEntrySize, newMemoryBlockId); 
			rNewMemoryBlock.freeSpace = this->memoryBlockSize;

			PoolId freeSpaceId = this->freeSpacePerBlock.add(); 
			PoolId occupantsId = this->occupantsPerBlock.add(); 
			#ifdef ENGINE_DEBUG
				if(freeSpaceId != newMemoryBlockId || occupantsId != newMemoryBlockId)
				{
					throw std::runtime_error("Page: MemoryBlock, its FreeSpace and its BlockOccupants ended up with different ids.");
				}
			#endif
			FreeSpace& rNewFreeSpace = this->freeSpacePerBlock[freeSpaceId];
			PoolId wholeBlockIntervalId = rNewFreeSpace.memoryIntervals.add(0, this->memoryBlockSize - 1);
			rNewFreeSpace.aliveIntervals.emplace_back(wholeBlockIntervalId);
			rNewFreeSpace.intervalByFirst.emplace(0, wholeBlockIntervalId);
			rNewFreeSpace.intervalByLast.emplace(this->memoryBlockSize - 1, wholeBlockIntervalId);

			this->aliveMemoryBlocks.emplace_back(newMemoryBlockId); 
			this->size += this->memoryBlockSize; 
			addedNewMemoryBlock = true;
		}
	}

	BufferCreationResult BasePage::addBuffer(const char* uploadName_, VkDeviceSize size_, BufferTypeEnum bufferType_)
	{
		/* 
			The real buffer is created first. Its memory requirements (size and alignment) can differ from the requested size and from the ghost buffers, 
			and vkBindBufferMemory needs the memory after the offset to hold memoryRequirements.size (VUID-vkBindBufferMemory-size-01037). 
		*/
		/* The buffer gets exactly the usage the page lists (the one its ghost buffer was created with), so its memory requirements can't differ from the ones the blocks were made for. */
		VkBufferUsageFlags usage = this->getBufferUsage(bufferType_);
		PoolId bufferId = this->buffers.add(uploadName_, size_, usage, this->memoryVisability == GPU_LOCAL ? getMemoryManager().queueTransferSync.gpuLocalSharingMode : VK_SHARING_MODE_EXCLUSIVE); 
		VkMemoryRequirements bufferReqs = this->buffers[bufferId].memoryReqs;
		if(bufferReqs.size > this->memoryBlockSize)
		{
			this->buffers.remove(bufferId);
			throw std::runtime_error(std::format("Page: Buffer for {} needs more memory than a memory block holds.", uploadName_));
		}

		/* placeResource throws when no block can take the buffer, so the buffer created above is removed first, otherwise it would stay in the pool without memory. */
		ResourcePlacement placement;
		try
		{
			placement = this->placeResource(bufferReqs, BUFFER_ENTRY, uploadName_);
		}
		catch(...)
		{
			this->buffers.remove(bufferId);
			throw;
		}
		this->addBufferInternal(placement.memoryBlockId, bufferId, placement.firstByteOffset);
		return {placement.memoryBlockId, bufferId};
	}

	void BasePage::releaseResource(PoolId memoryBlockId_, uint64_t firstByte_, VkDeviceSize size_)
	{
		FreeSpace& rFreeSpace = this->freeSpacePerBlock[memoryBlockId_];
		uint64_t lastByte = firstByte_ + size_ - 1; 

		/* The space the resource occupied becomes free and is merged with free intervals touching it, so two free intervals are never next to each other. */
		bool bordersLeft = firstByte_ > 0 && rFreeSpace.intervalByLast.contains(firstByte_ - 1); 
		bool bordersRight = rFreeSpace.intervalByFirst.contains(lastByte + 1); 

		if(bordersLeft && bordersRight)
		{
			PoolId leftId = rFreeSpace.intervalByLast.at(firstByte_ - 1); 
			PoolId rightId = rFreeSpace.intervalByFirst.at(lastByte + 1); 
			MemoryInterval& rLeft = rFreeSpace.memoryIntervals[leftId]; 
			MemoryInterval& rRight = rFreeSpace.memoryIntervals[rightId]; 

			rFreeSpace.intervalByLast.erase(rLeft.end);
			rFreeSpace.intervalByFirst.erase(rRight.start);
			rFreeSpace.intervalByLast.erase(rRight.end);
			rLeft.end = rRight.end; 
			rFreeSpace.intervalByLast.emplace(rLeft.end, leftId);  

			std::erase(rFreeSpace.aliveIntervals, rightId);
			rFreeSpace.memoryIntervals.remove(rightId); 
		}
		else if(bordersLeft)
		{
			PoolId leftId = rFreeSpace.intervalByLast.at(firstByte_ - 1); 
			MemoryInterval& rLeft = rFreeSpace.memoryIntervals[leftId]; 

			rFreeSpace.intervalByLast.erase(rLeft.end);
			rLeft.end = lastByte; 
			rFreeSpace.intervalByLast.emplace(lastByte, leftId);
		}
		else if(bordersRight)
		{
			PoolId rightId = rFreeSpace.intervalByFirst.at(lastByte + 1); 
			MemoryInterval& rRight = rFreeSpace.memoryIntervals[rightId];

			rFreeSpace.intervalByFirst.erase(rRight.start); 
			rRight.start = firstByte_; 
			rFreeSpace.intervalByFirst.emplace(firstByte_, rightId); 
		}
		else
		{
			PoolId intervalId = rFreeSpace.memoryIntervals.add(firstByte_, lastByte); 
			rFreeSpace.aliveIntervals.emplace_back(intervalId); 
			rFreeSpace.intervalByFirst.emplace(firstByte_, intervalId); 
			rFreeSpace.intervalByLast.emplace(lastByte, intervalId); 
		}

		this->occupantsPerBlock[memoryBlockId_].remove(firstByte_, lastByte);
		this->memoryBlocks[memoryBlockId_].freeSpace += size_; 
	}

	void BasePage::removeBuffer(PoolId bufferId_, PoolId memoryBlockId_)
	{
		uint64_t firstByte = this->buffersFirstByteOffset[bufferId_]; 
		uint64_t occupiedSize = this->buffers[bufferId_].memoryReqs.size; 

		/* The buffer is destroyed before its memory block can be freed, since a freed block must have no buffers bound to it that are still used. */
		this->releaseResource(memoryBlockId_, firstByte, occupiedSize);
		this->removeBufferInternal(bufferId_);
		if(this->memoryBlocks[memoryBlockId_].freeSpace == this->memoryBlocks[memoryBlockId_].size)
		{
			this->removeMemoryBlock(memoryBlockId_); 
		}
	}


	void BasePage::removeMemoryBlock(PoolId memoryBlockId_)
	{
		for(uint32_t i = 0; i < this->aliveMemoryBlocks.size(); i++) // Expensive as hell. 
		{
			if(this->aliveMemoryBlocks[i] == memoryBlockId_)
			{
				this->aliveMemoryBlocks.erase(this->aliveMemoryBlocks.begin() + i);
				i--;  
			}
		}
		this->freeSpacePerBlock.remove(memoryBlockId_); 
		this->occupantsPerBlock.remove(memoryBlockId_); 
		this->memoryBlocks.remove(memoryBlockId_); 
	} 

	void BasePage::addBufferInternal(PoolId memoryId_, PoolId bufferId_, VkDeviceSize bufferFirstByteOffset_)
	{
		PoolId offsetId = this->buffersFirstByteOffset.add(bufferFirstByteOffset_); 
		#ifdef ENGINE_DEBUG
			if(offsetId != bufferId_)
			{
				throw std::runtime_error("Page: Buffer and its first byte offset ended up with different ids.");
			}
		#endif
		vkBindBufferMemory(getMainDevice().logicalDevice, this->buffers[bufferId_].get(), this->memoryBlocks[memoryId_].get(), bufferFirstByteOffset_);
	}

	void BasePage::removeBufferInternal(PoolId bufferId_)
	{
		this->buffersFirstByteOffset.remove(bufferId_);
		this->buffers.remove(bufferId_); 
	}
	
	void BasePage::destroy()
	{
		this->memoryBlocks.clear(); 
		this->freeSpacePerBlock.clear(); 
		this->occupantsPerBlock.clear(); 
		this->buffers.clear();
		this->buffersFirstByteOffset.clear();
		this->size = 0; 
	}

	
	BasePage::BasePage(const std::vector<VkBufferUsageFlags>& bufferUsagesToSupport_, VkDeviceSize upperBoundEntrySize_, VkDeviceSize memoryBlockSize_, MemoryVisabilityEnum memoryVisability_) : upperBoundEntrySize(upperBoundEntrySize_), memoryBlockSize(memoryBlockSize_), memoryProperties(memoryVisability_ == CPU_SHARED ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), memoryVisability(memoryVisability_), bufferUsagesToSupport(bufferUsagesToSupport_) {}
};


