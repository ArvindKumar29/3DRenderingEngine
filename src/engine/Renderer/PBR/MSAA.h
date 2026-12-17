#pragma once
#include <vulkan/vulkan_raii.hpp>
#include <vk_mem_alloc.h>
#include <optional>
#include "../../Vulkan/Device.h"

namespace VKRENDERER
{
	class MSAA
	{
	public:
		static constexpr vk::SampleCountFlagBits SAMPLE_COUNT = vk::SampleCountFlagBits::e4;

		VkImage colorImage = VK_NULL_HANDLE;
		VmaAllocation colorAllocation = nullptr;
		std::optional<vk::raii::ImageView> colorImageView;

		VkImage depthImage = VK_NULL_HANDLE;
		VmaAllocation depthAllocation = nullptr;
		std::optional<vk::raii::ImageView> depthImageView;

		vk::Format colorFormat = vk::Format::eR16G16B16A16Sfloat;
		vk::Format depthFormat = vk::Format::eD32Sfloat;
		vk::Extent2D extent{ 1920, 1080 };

		void init(
			Device& device,
			VmaAllocator allocator,
			vk::Extent2D targetExtent,
			vk::Format hdrColorFormat,
			vk::Format dsFormat);

		void destroy(VmaAllocator allocator);
	};
}