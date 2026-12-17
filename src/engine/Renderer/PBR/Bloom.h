#pragma once
#include <vulkan/vulkan_raii.hpp>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>
#include "../../Vulkan/Device.h"
#include "../../Vulkan/Window.h"

namespace VKRENDERER
{
	struct BloomMip
	{
		std::optional<vk::raii::ImageView> view;
		vk::Extent2D extent{ 1, 1 };
	};

	class Bloom
	{
	public:
		static constexpr vk::Format BLOOM_FORMAT = vk::Format::eR16G16B16A16Sfloat;
		static constexpr uint32_t MIP_COUNT = 5;

		VkImage image = VK_NULL_HANDLE;
		VmaAllocation allocation = nullptr;
		std::optional<vk::raii::ImageView> fullView;
		std::optional<vk::raii::Sampler> sampler;
		std::vector<BloomMip> mips;

		void init(
			Device& device,
			VmaAllocator allocator,
			vk::Extent2D hdrExtent,
			vk::ImageView hdrImageView,
			vk::Sampler hdrSampler,
			const std::string& fullscreenVertSpv,
			const std::string& downsampleFragSpv,
			const std::string& upsampleFragSpv);

		void render(
			vk::raii::CommandBuffer& cmdBuffer,
			Window& window,
			vk::Extent2D hdrExtent,
			float threshold = 1.0f,
			float filterRadius = 0.005f);

		void destroy(VmaAllocator allocator);

	private:
		std::optional<vk::raii::DescriptorPool> m_descPool;
		std::optional<vk::raii::DescriptorSetLayout> m_descLayout;
		std::vector<vk::raii::DescriptorSet> m_downsampleSets;
		std::vector<vk::raii::DescriptorSet> m_upsampleSets;

		std::optional<vk::raii::PipelineLayout> m_downsampleLayout;
		std::optional<vk::raii::Pipeline> m_downsamplePipeline;
		std::optional<vk::raii::PipelineLayout> m_upsampleLayout;
		std::optional<vk::raii::Pipeline> m_upsamplePipeline;

		static std::vector<char> readSpv(const std::string& path);
		static void transitionMip(
			vk::raii::CommandBuffer& cmdBuffer,
			VkImage img,
			uint32_t mipLevel,
			vk::ImageLayout oldLayout,
			vk::ImageLayout newLayout,
			vk::AccessFlags2 srcAccess,
			vk::AccessFlags2 dstAccess,
			vk::PipelineStageFlags2 srcStage,
			vk::PipelineStageFlags2 dstStage);
	};
}