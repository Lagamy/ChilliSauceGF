#include "DynamicPageCreateParams.h"
#include <stdexcept>

namespace Graphics
{
	void DynamicPageCreateParams::validate() const
	{
		if(this->memoryVisability == MEMORY_VISABILITY_UNSET)
		{
			throw std::runtime_error("Dynamic Page Create Params: memoryVisability is required.");
		}
		if(this->bufferUsagesToSupport.empty() && this->imageTypesToSupport.empty())
		{
			throw std::runtime_error("Dynamic Page Create Params: Can't add Page that supports no buffer usages or image types.");
		}
		for(VkBufferUsageFlags usage : this->bufferUsagesToSupport)
		{
			if(usage == 0)
			{
				throw std::runtime_error("Dynamic Page Create Params: Every buffer usage of bufferUsagesToSupport needs at least one usage bit. Images go in imageTypesToSupport.");
			}
		}
		if(this->memoryVisability == CPU_SHARED)
		{
			for(VkBufferUsageFlags usage : this->bufferUsagesToSupport)
			{
				if(usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT)
				{
					throw std::runtime_error("Dynamic Page Create Params: A CPU_SHARED Page can't list TRANSFER_DST_BIT. Its memory is written through the mapping, not by a copy.");
				}
			}
		}
		if(this->memoryVisability == CPU_SHARED && !this->imageTypesToSupport.empty())
		{
			throw std::runtime_error("Dynamic Page Create Params: Can't add CPU_SHARED Page that supports image types. Images are GPU_LOCAL only.");
		}
		for(const PageImageTypes& rImageType : this->imageTypesToSupport)
		{
			if(rImageType.usage == 0 || rImageType.format == VK_FORMAT_UNDEFINED)
			{
				throw std::runtime_error("Dynamic Page Create Params: Every image type needs a usage and a format.");
			}
		}
		if(this->upperBoundForEntrySize == 0)
		{
			throw std::runtime_error("Dynamic Page Create Params: upperBoundForEntrySize is required.");
		}
		if(this->memoryBlockSize == 0)
		{
			throw std::runtime_error("Dynamic Page Create Params: memoryBlockSize is required.");
		}
		if(toBytes(this->upperBoundForEntrySize, this->upperBoundUnit) > toBytes(this->memoryBlockSize, this->memoryBlockSizeUnit))
		{
			throw std::runtime_error("Dynamic Page Create Params: Can't add Page where upper bound Entry size is bigger than single memory block size.");
		}
	}
}
