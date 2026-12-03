#include "ImageCreateParams.h"
#include <stdexcept>

namespace Graphics
{
	void ImageCreateParams::validate() const
	{
		if(this->name == nullptr)
		{
			throw std::runtime_error("Image Create Params: name is required.");
		}
		if(this->usage == 0)
		{
			throw std::runtime_error("Image Create Params: usage is required.");
		}
		if(this->format == VK_FORMAT_UNDEFINED)
		{
			throw std::runtime_error("Image Create Params: format is required.");
		}
		if(this->extent.width == 0 || this->extent.height == 0 || this->extent.depth == 0)
		{
			throw std::runtime_error("Image Create Params: every dimension of extent needs to be at least 1 (use depth 1 for a 2D image).");
		}
		if(this->mipLevelCount == 0 || this->arrayLayerCount == 0)
		{
			throw std::runtime_error("Image Create Params: mipLevelCount and arrayLayerCount need to be at least 1.");
		}
	}
}
