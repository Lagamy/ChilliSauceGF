#include "Device.h"
#include "Api.h"
#include "Utilities.h"
#include <stdexcept>
#include <set>
#include <format>
#include <vulkan/vulkan_core.h>

namespace Graphics
{
void Device::setup() {
	getPhysicalDevice();
	createLogicalDevice();
}


void Device::destroy() {
	vkDestroyDevice(this->logicalDevice, nullptr);
	this->logicalDevice = VK_NULL_HANDLE;
}


void Device::getPhysicalDevice() {
	// Enumerate Physical devices the vkInstance can access 
	uint32_t deviceCount = 0;
	// Get number of physical devices, so we can create an array of a correct size. 
	vkEnumeratePhysicalDevices(getInstance().get(), &deviceCount, nullptr);

	// If no devices available, then none support Vulkan! 
	if (deviceCount == 0)
	{
		throw std::runtime_error("Can't find GPU that supports Vulkan Instance.");
	}

	// Get a list of all available physical devices
	std::vector<VkPhysicalDevice> availablePhysicalDeviceList(deviceCount);
	vkEnumeratePhysicalDevices(getInstance().get(), &deviceCount, availablePhysicalDeviceList.data());

	this->suitableDevices.clear();
	for (const auto& device : availablePhysicalDeviceList)
	{
		if (checkDeviceSuitable(device))
		{
			SuitableDevice suitableDevice = {};
			suitableDevice.physicalDevice = device;
			vkGetPhysicalDeviceProperties(device, &suitableDevice.properties);
			this->suitableDevices.emplace_back(suitableDevice);
		}
	}

	if (this->suitableDevices.empty())
	{
		throw std::runtime_error("Device: no GPU supports the required queues, extensions and swapchain.");
	}

	// Prefer a discrete GPU, otherwise the first suitable one.
	uint32_t chosenId = 0;
	for (uint32_t i = 0; i < this->suitableDevices.size(); i++)
	{
		if (this->suitableDevices[i].properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
		{
			chosenId = i;
			break;
		}
	}
	selectDevice(chosenId);
}


void Device::selectDevice(uint32_t id_) {
	if (id_ >= this->suitableDevices.size())
	{
		throw std::runtime_error(std::format("Device: suitable device id {} is out of range ({} devices).", id_, this->suitableDevices.size()));
	}
	this->mainDeviceId = id_;
	this->physicalDevice = this->suitableDevices[id_].physicalDevice;
	this->properties = this->suitableDevices[id_].properties;
}


void Device::createLogicalDevice()
{
    this->queueFamilyIndices = getQueueFamilies(this->physicalDevice);

    /*
        Temporary: queues of separate families are rejected till the cross-queue path (QueueTransferSync) is tested properly. A queue that wasn't found doesn't count.
    */
    for (uint8_t family = TRANSFER; family <= COMPUTE; family++)
    {
        int32_t familyIndex = this->queueFamilyIndices.indices[family];
        if (familyIndex >= 0 && familyIndex != this->queueFamilyIndices.indices[GRAPHICS])
        {
            throw std::runtime_error(std::format("Device: a separate {} queue family is not supported yet.", queueToName[family]));
        }
    }

    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;

    // Remove duplicate queue families.
    std::set<uint32_t> uniqueQueueFamilies;
    for (int32_t familyIndex : this->queueFamilyIndices.indices)
    {
        if (familyIndex >= 0)
        {
            uniqueQueueFamilies.insert(familyIndex);
        }
    }

    float priority = 1.0f;

    for (uint32_t queueFamilyIndex : uniqueQueueFamilies)
    {
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamilyIndex;
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &priority;

        queueCreateInfos.emplace_back(queueCreateInfo);
    }

    VkDeviceCreateInfo deviceCreateInfo{};
    deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;

    deviceCreateInfo.queueCreateInfoCount =
        static_cast<uint32_t>(queueCreateInfos.size());
    deviceCreateInfo.pQueueCreateInfos = queueCreateInfos.data();

    deviceCreateInfo.enabledExtensionCount =
        static_cast<uint32_t>(Globals::requiredDeviceExtensions.size());
    deviceCreateInfo.ppEnabledExtensionNames =
        Globals::requiredDeviceExtensions.data();

    VkPhysicalDeviceFeatures deviceFeatures{};
    deviceCreateInfo.pEnabledFeatures = &deviceFeatures;

    VkResult result = vkCreateDevice(
        this->physicalDevice,
        &deviceCreateInfo,
        nullptr,
        &this->logicalDevice
    );

    if (result != VK_SUCCESS)
    {
        throw std::runtime_error("Failed to create Logical Device");
    }

    /* A queue that wasn't found stays VK_NULL_HANDLE, using it throws (throwIfQueueMissing). */
    for (uint8_t id = 0; id < this->queues.size(); id++)
    {
        this->queues[id] = VK_NULL_HANDLE;
        if (this->queueFamilyIndices.indices[id] >= 0)
        {
            vkGetDeviceQueue(this->logicalDevice, this->queueFamilyIndices.indices[id], 0, &this->queues[id]);
        }
    }
}


void Device::throwIfQueueMissing(uint8_t queueFamily_) {
	if (this->queueFamilyIndices.indices[queueFamily_] < 0)
	{
		throw std::runtime_error(std::format("Device: {} has no {} queue.", this->properties.deviceName, queueToName[queueFamily_]));
	}
}


bool Device::checkDeviceSuitable(VkPhysicalDevice device_) {
	/*
	// Information about the device itself (ID, name, type, vendor, etc)
	VkPhysicalDeviceProperties deviceProperties;
	vkGetPhysicalDeviceProperties(device, &deviceProperties);

	// Information about what the device can do (geo shader, tess shader, wide lines, etc)
	VkPhysicalDeviceFeatures deviceFeatures;
	vkGetPhysicalDeviceFeatures(device, &deviceFeatures);
	*/

	QueueFamilyIndices indices = getQueueFamilies(device_);
	bool extensionsSupported = checkDeviceExtensionsSupport(device_);
	SwapchainDetails swapchainDetails = getSwapchainDetails(device_);
	bool swapchainValid = !swapchainDetails.imageFormats.empty() && !swapchainDetails.presentationModes.empty(); // Is Swapchain with our params - possible to create on that device. 
	return indices.isValid() && extensionsSupported && swapchainValid;
}


bool Device::checkDeviceExtensionsSupport(VkPhysicalDevice _device) {
	uint32_t extensionCount;
	vkEnumerateDeviceExtensionProperties(_device, nullptr, &extensionCount, nullptr);

	// if no extensions found - return failure 
	if (extensionCount == 0)
	{
		return false;
	}

	std::vector<VkExtensionProperties> allSupportedExtensions(extensionCount);
	vkEnumerateDeviceExtensionProperties(_device, nullptr, &extensionCount, allSupportedExtensions.data());
	for (const auto& requiredExtension : Globals::requiredDeviceExtensions)
	{
		bool hasExtension = false;
		for (const auto& extension : allSupportedExtensions)
		{
			if (strcmp(requiredExtension, extension.extensionName) == 0)
			{
				hasExtension = true;
				break;
			}
		}

		// If even 1 of required extensions wasn't supported - return failure. 
		if (!hasExtension) return false;
	}
	return true;
}

QueueFamilyIndices Device::getQueueFamilies(VkPhysicalDevice & rDevice)
{
	QueueFamilyIndices indicies;

	// Get all Queue Family Property's info for given device
	uint32_t queueFamiliesCount = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(rDevice, &queueFamiliesCount, nullptr);

	std::vector<VkQueueFamilyProperties> queueFamilyList(queueFamiliesCount);
	vkGetPhysicalDeviceQueueFamilyProperties(rDevice, &queueFamiliesCount, queueFamilyList.data());

	// Go through each family, and check if it has at least 1 of the required types of queues

	int i = 0; // manual index for foreach.
	for (const auto& queueFamily : queueFamilyList)
	{
		// Check if queue family has at least 1 queue 
		if (queueFamily.queueCount > 0)
		{
			// Queue can be multiple types, defined by bitfield(flags). Use biwise AND. 
			// Graphics Queue family index search
			if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT)
			{
				indicies.indices[GRAPHICS] = i;
			}

			// Transfer Queue family index search
			if (queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT)
			{
				indicies.indices[TRANSFER] = i;
			}

			// Compute Queue family index search
			if (queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT)
			{
				indicies.indices[COMPUTE] = i;
			}

			// Presentation capable Queue index search
			VkBool32 presentationSupport = VK_FALSE;

			// Check if [i] Queue of this Device supports Surfaces 
			vkGetPhysicalDeviceSurfaceSupportKHR(rDevice, i, getSurface().get(), &presentationSupport);
			if (presentationSupport == VK_TRUE)
			{
				indicies.indices[PresentationQueueId] = i;
			}
		}
		i++;
	}

	/*
		Transfer and compute prefer the graphics family, so everything runs on one queue and needs no cross-queue synchronization (QueueTransferSync). A dedicated family found above is only the fallback.
		A queue no family supports stays -1.
		A graphics family always supports transfer operations, even when it doesn't report VK_QUEUE_TRANSFER_BIT (spec: VkQueueFlagBits). Compute is only taken from it when it reports VK_QUEUE_COMPUTE_BIT.
	*/
	int32_t graphicsFamily = indicies.indices[GRAPHICS];
	if (graphicsFamily >= 0)
	{
		indicies.indices[TRANSFER] = graphicsFamily;
		if (queueFamilyList[graphicsFamily].queueFlags & VK_QUEUE_COMPUTE_BIT)
		{
			indicies.indices[COMPUTE] = graphicsFamily;
		}
	}
	return indicies;
}
};
