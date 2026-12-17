#include "MSAA.h"
#include <stdexcept>

namespace VKRENDERER
{
	void MSAA::init(
		Device& device,
		VmaAllocator allocator,
		vk::Extent2D targetExtent,
		vk::Format hdrColorFormat,
		vk::Format dsFormat)
	{
		destroy(allocator);

		extent = targetExtent;
		colorFormat = hdrColorFormat;
		depthFormat = dsFormat;

		VmaAllocationCreateInfo allocInfo{};
		allocInfo.usage = VMA_MEMORY_USAGE_AUTO;

		// 4x MSAA Color Attachment
		vk::ImageCreateInfo colorInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setFormat(colorFormat)
			.setExtent(vk::Extent3D(extent.width, extent.height, 1))
			.setMipLevels(1)
			.setArrayLayers(1)
			.setSamples(SAMPLE_COUNT)
			.setTiling(vk::ImageTiling::eOptimal)
			.setUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransientAttachment)
			.setSharingMode(vk::SharingMode::eExclusive);

		if (vmaCreateImage(
			allocator,
			reinterpret_cast<const VkImageCreateInfo*>(&colorInfo),
			&allocInfo,
			&colorImage,
			&colorAllocation,
			nullptr) != VK_SUCCESS)
		{
			throw std::runtime_error("Failed to create 4x MSAA color image!");
		}

		vk::ImageViewCreateInfo colorViewInfo = vk::ImageViewCreateInfo()
			.setImage(colorImage)
			.setViewType(vk::ImageViewType::e2D)
			.setFormat(colorFormat)
			.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
		colorImageView.emplace(device.logicalDevice, colorViewInfo);

		// 4x MSAA Depth Attachment
		vk::ImageCreateInfo depthInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setFormat(depthFormat)
			.setExtent(vk::Extent3D(extent.width, extent.height, 1))
			.setMipLevels(1)
			.setArrayLayers(1)
			.setSamples(SAMPLE_COUNT)
			.setTiling(vk::ImageTiling::eOptimal)
			.setUsage(vk::ImageUsageFlagBits::eDepthStencilAttachment)
			.setSharingMode(vk::SharingMode::eExclusive);

		if (vmaCreateImage(
			allocator,
			reinterpret_cast<const VkImageCreateInfo*>(&depthInfo),
			&allocInfo,
			&depthImage,
			&depthAllocation,
			nullptr) != VK_SUCCESS)
		{
			throw std::runtime_error("Failed to create 4x MSAA depth image!");
		}

		vk::ImageViewCreateInfo depthViewInfo = vk::ImageViewCreateInfo()
			.setImage(depthImage)
			.setViewType(vk::ImageViewType::e2D)
			.setFormat(depthFormat)
			.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1));
		depthImageView.emplace(device.logicalDevice, depthViewInfo);
	}

	void MSAA::destroy(VmaAllocator allocator)
	{
		depthImageView.reset();
		if (depthImage != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, depthImage, depthAllocation);
			depthImage = VK_NULL_HANDLE;
			depthAllocation = nullptr;
		}

		colorImageView.reset();
		if (colorImage != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, colorImage, colorAllocation);
			colorImage = VK_NULL_HANDLE;
			colorAllocation = nullptr;
		}
	}
}