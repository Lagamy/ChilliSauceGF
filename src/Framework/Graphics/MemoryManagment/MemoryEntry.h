#pragma once 
#include "PoolId.h"
#include "MemoryEntryId.h"
#include "StagingData.h"
#include "Utilities.h"
#include "Semaphore.h"
#include "PassId.h"
#include "PageImageTypes.h"
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

namespace Graphics {
	/*
		What every resource placed in memory is, whatever its kind: identity, where it lives and the lock / pending batch state. BufferMemoryEntry and ImageMemoryEntry only add what their own interface needs.
		Entries of one page see each other through this part (the page keeps the kind of every placed range).
	*/
	struct MemoryEntry
	{
		std::string name;
		EntryKindEnum kind;
		MemoryVisabilityEnum memoryVisability;
		VkDeviceSize size = 0;
		bool isForDynamic = false;
		uint32_t pageId; // Also needed for static, so I can optimize the updates
		PoolId memoryBlockId; // Dynamic only
		bool readOnly = false; // Declared at creation. A readOnly entry can be locked with MemoryManager::lockEntry.
		bool locked = false; // Set by MemoryManager::lockEntry. Writes (updates, staging and shared containers) throw from then on. Readbacks and removal stay allowed.

		uint64_t uploadBatchId = 0;
		bool isPendingUpload();
		uint64_t readbackBatchId = 0; // Batch of the latest copy reading this entry's resource (a readback, or MemoryManager::copyEntry with this entry as the source). Update and removal wait on it.
		bool isPendingReadback();

		MemoryEntry(const char* name_, EntryKindEnum kind_, MemoryVisabilityEnum memoryVisability_, VkDeviceSize size_);
	};

	struct ImageMemoryEntry : MemoryEntry
	{
		PoolId imageId;
		PageImageTypes imageType; // The usage and format the image was created with

		ImageMemoryEntry(const char* name_, VkDeviceSize size_, const PageImageTypes& imageType_, MemoryVisabilityEnum memoryVisability_, uint32_t pageId_, PoolId memoryBlockId_, PoolId imageId_);
	};

	struct BufferMemoryEntry : MemoryEntry
	{ 
		BufferTypeEnum bufferType;
		StagingData stagingData;

		/*
			Copies of a READ_AND_WRITE entry (see CopyCountModeEnum), CPU_SHARED or GPU_LOCAL. This entry is copy 0, copyEntryIds hold copies 1..copyCount - 1 (hidden entries of the same allocator and visability that have copyCount 1).
			With hasShadow writes go to shadow and bump version, MemoryManager::syncCopiesToFrame copies the shadow into a frame's copy (directly for CPU_SHARED, through staging for GPU_LOCAL) when copyVersions[copy] differs from version.
			copySettled[copy] is set once MemoryManager::isFrameCopyReady saw the copy's first fill complete.
		*/
		uint32_t copyCount = 1;
		bool hasShadow = false; // copyCount > 1: writes go to shadow
		bool waitsBeforeWrite = false; // CPU_SHARED single buffer of a mode other than ONE: a write waits for every frame in flight first, there is no shadow
		std::vector<MemoryEntryId> copyEntryIds;
		std::vector<char> shadow;
		uint64_t version = 1;
		std::vector<uint64_t> copyVersions;
		std::vector<uint8_t> copySettled;
		bool waitsForSharingFrames = false; // CUSTOM_COPY_COUNT_WITH_WAIT with fewer copies than frames: syncCopiesToFrame waits for every frame that uses a copy before overwriting it (CPU_SHARED only). Any CPU_SHARED copy refresh also waits for the tracked ONESHOT submits that read the entry (PassesGraph::waitForEntryUse)

		// For Uniform / Storage
		PoolId descriptorSet;

		// For Upload(only for Update when static)
		bool awaitingCommit = false; // Reserved with MemoryManager::reserveEntry, copy not queued yet. stagingData is the whole-entry range.
		void upload(const void* data_, uint64_t inSrcOffset_, uint64_t inEntryOffset_, uint64_t size_);
		void queueStagedCopy(const StagingData& rStagingData_, uint64_t inEntryOffset_, uint64_t size_);
		uint64_t queueReadbackCopy(const StagingData& rStagingData_, uint64_t inEntryOffset_, uint64_t size_);

		/* For Static */
		const void* data; 
		size_t inBufferFirstByte = 0; 
		VkDeviceSize inGPUFirstByte = 0; // Absolute firstByte(Buffer offset + in buffer First Byte. ) 
		BufferMemoryEntry(const char* name_, const void* data_, VkDeviceSize size_, BufferTypeEnum bufferType_, MemoryVisabilityEnum memoryVisability_, VkDeviceSize currentBuffSize_);  
		/*-----------*/

		/* For Dynamic */
		PoolId bufferId;
		
		BufferMemoryEntry(const char* name_, VkDeviceSize size_,  BufferTypeEnum bufferType_, MemoryVisabilityEnum memoryVisability_, uint32_t pageId_, PoolId memoryBlockId_, PoolId bufferId_);
		/*------------*/

	};
}


