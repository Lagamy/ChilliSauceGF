#include "DynamicAllocator.h"
#include "Api.h"
#include "BasePage.h"
#include "Buffer.h"
#include "CPUSharedPage.h"
#include "DynamicPageCreateParams.h"
#include "GPULocalPage.h"
#include "PageInfo.h"
#include "Utilities.h"
#include <stdexcept>

namespace Graphics 
{

void DynamicAllocator::addPage(const DynamicPageCreateParams& rParams_)
{
	rParams_.validate();
	#ifdef ENGINE_DEBUG
		if(this->initialized)
		{
			throw std::runtime_error("Dynamic Memory Allocator: Can't add Page after allocator was created.");
		}
	#endif

	VkDeviceSize upperBoundEntrySizeInBytes = toBytes(rParams_.upperBoundForEntrySize, rParams_.upperBoundUnit);
	VkDeviceSize memoryBlockSizeInBytes = toBytes(rParams_.memoryBlockSize, rParams_.memoryBlockSizeUnit);

	if(rParams_.memoryVisability == CPU_SHARED)
	{
		this->cpuSharedPageInfos.emplace_back(rParams_.bufferUsagesToSupport, rParams_.imageTypesToSupport, upperBoundEntrySizeInBytes, memoryBlockSizeInBytes);
		return;
	}
	this->gpuLocalPageInfos.emplace_back(rParams_.bufferUsagesToSupport, rParams_.imageTypesToSupport, upperBoundEntrySizeInBytes, memoryBlockSizeInBytes);
}

void DynamicAllocator::init()
{
    /* Stable, so of two pages with the same upper bound the one added first is tried first. */
    std::stable_sort(this->cpuSharedPageInfos.begin(), this->cpuSharedPageInfos.end()); 
    std::stable_sort(this->gpuLocalPageInfos.begin(), this->gpuLocalPageInfos.end());
    
    this->cpuSharedPages.reserve(cpuSharedPageInfos.size());
    this->gpuLocalPages.reserve(gpuLocalPageInfos.size());

    for(PageInfo info : this->cpuSharedPageInfos)
    {
        this->cpuSharedPages.emplace_back(info.bufferUsagesToSupport, info.upperBoundEntrySize, info.memoryBlockSize).init();
    }
    
    for(PageInfo info : this->gpuLocalPageInfos)
    {
        this->gpuLocalPages.emplace_back(info.bufferUsagesToSupport, info.imageTypesToSupport, info.upperBoundEntrySize, info.memoryBlockSize).init();
    }

    this->initialized = true; 
}; 


/*
	Creates the buffer and the entry. No data is written and no staging range is taken, so the entry has nothing pending and is usable right away.
*/
PoolId DynamicAllocator::allocateEntry(const char* name_, VkDeviceSize size_, MemoryVisabilityEnum memoryVisability_, BufferTypeEnum uploadType_)
{
    if(memoryVisability_ == CPU_SHARED)
	{
        for(uint32_t i = 0; i < this->cpuSharedPages.size(); i++)
        {
            PageInfo& rPageInfo = this->cpuSharedPageInfos[i]; 
            if(size_ <= rPageInfo.upperBoundEntrySize && rPageInfo.supportsType(uploadType_))
            {
                BufferCreationResult bufferCreationResult = this->cpuSharedPages[i].addBuffer(name_, size_, uploadType_);
                return this->bufferEntries.add(name_, size_, uploadType_, memoryVisability_,i, bufferCreationResult.memoryBlockId, bufferCreationResult.bufferId);
            } 
        }
	}
    else 
	{
        for(uint32_t i = 0; i < this->gpuLocalPages.size(); i++)
        {
            PageInfo& rPageInfo = this->gpuLocalPageInfos[i]; 
            if(size_ <= rPageInfo.upperBoundEntrySize && rPageInfo.supportsType(uploadType_))
            {
                BufferCreationResult bufferCreationResult = this->gpuLocalPages[i].addBuffer(name_, size_, uploadType_);

                return this->bufferEntries.add(name_, size_, uploadType_, memoryVisability_,i, bufferCreationResult.memoryBlockId, bufferCreationResult.bufferId);
            } 
        }
	}
    throw std::runtime_error(std::format("Dynamic Allocator: unable to find page that supports the type of {} and has an upper bound big enough for it.", name_));
}

/*
	The caller picks the GPU_LOCAL page. Unlike a buffer, an image only knows how much memory it takes after it was created (memoryReqs.size, which is what the page's upper bound is compared with), so a page whose upper bound is too small gives the VkImage back and throws.
	The entry's size is that memoryReqs.size.
*/
PoolId DynamicAllocator::allocateImageEntry(Image& rImage_, uint32_t pageId_)
{
    #ifdef ENGINE_DEBUG
        if(pageId_ >= this->gpuLocalPages.size())
        {
            throw std::runtime_error(std::format("Dynamic Allocator: image {} asked for GPU_LOCAL page {}, there are {}.", rImage_.name, pageId_, this->gpuLocalPages.size()));
        }
    #endif
    PageInfo& rPageInfo = this->gpuLocalPageInfos[pageId_];
    if(!rPageInfo.supportsImage(rImage_.metadata.usage, rImage_.metadata.format))
    {
        throw std::runtime_error(std::format("Dynamic Allocator: GPU_LOCAL page {} doesn't list the format and usage of image {}.", pageId_, rImage_.name));
    }

    ImageCreationResult imageCreationResult = this->gpuLocalPages[pageId_].addImage(rImage_);
    if(imageCreationResult.size > rPageInfo.upperBoundEntrySize)
    {
        this->gpuLocalPages[pageId_].removeImage(rImage_, imageCreationResult.imageId, imageCreationResult.memoryBlockId);
        throw std::runtime_error(std::format("Dynamic Allocator: image {} needs {} bytes, more than the upper bound of GPU_LOCAL page {}.", rImage_.name, imageCreationResult.size, pageId_));
    }
    PageImageTypes imageType = {rImage_.metadata.usage, rImage_.metadata.format};
    return this->imageEntries.add(rImage_.name.c_str(), imageCreationResult.size, imageType, GPU_LOCAL, pageId_, imageCreationResult.memoryBlockId, imageCreationResult.imageId);
}

void DynamicAllocator::removeImageEntry(PoolId entryId_, Image& rImage_)
{
    ImageMemoryEntry& rEntry = this->imageEntries[entryId_];
    this->gpuLocalPages[rEntry.pageId].removeImage(rImage_, rEntry.imageId, rEntry.memoryBlockId);
    this->imageEntries.remove(entryId_);
}

/*
	allocateEntry plus, for a GPU_LOCAL entry, a whole-entry staging range, which stays open until the entry's copy is queued (BufferMemoryEntry::queueStagedCopy tags it with the batch).
*/
PoolId DynamicAllocator::reserveEntry(const char* name_, VkDeviceSize size_, MemoryVisabilityEnum memoryVisability_, BufferTypeEnum uploadType_)
{
    PoolId id = this->allocateEntry(name_, size_, memoryVisability_, uploadType_);
    if(memoryVisability_ == GPU_LOCAL)
    {
        this->bufferEntries[id].stagingData = getMemoryManager().stagingAllocator.allocate(UPLOAD, size_);
    }
    return id;
}

PoolId DynamicAllocator::addAndUploadEntry(const char* name_, const void* data_, VkDeviceSize size_, MemoryVisabilityEnum memoryVisability_, BufferTypeEnum uploadType_)
{
    PoolId id = this->reserveEntry(name_, size_, memoryVisability_, uploadType_);
    this->bufferEntries[id].upload(data_, 0, 0, size_);
    return id;
}


void DynamicAllocator::removeGPULocalEntry(PoolId entryId_)
{
    BufferMemoryEntry& rEntry = this->bufferEntries[entryId_]; 
    GPULocalPage& rPage = this->gpuLocalPages[rEntry.pageId];
    rPage.removeBuffer(rEntry.bufferId, rEntry.memoryBlockId); 
}

void DynamicAllocator::removeCPUSharedEntry(PoolId entryId_)
{
    BufferMemoryEntry& rEntry = this->bufferEntries[entryId_]; 
    CPUSharedPage& rPage = this->cpuSharedPages[rEntry.pageId];
    rPage.removeBuffer(rEntry.bufferId, rEntry.memoryBlockId); 
}

void DynamicAllocator::deallocate()
{
	if(this->initialized)
	{
        /* Pages own Pools of MemoryBlock and Buffer, which have no destructors, so each page must be destroyed explicitly. */
        for(CPUSharedPage& rPage : this->cpuSharedPages)
        {
            rPage.destroy();
        }
        for(GPULocalPage& rPage : this->gpuLocalPages)
        {
            rPage.destroy();
        }
        this->initialized = false;
    }; 
}; 
}