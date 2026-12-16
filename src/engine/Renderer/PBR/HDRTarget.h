#pragma once
#include <vulkan/vulkan_raii.hpp>
#include <vk_mem_alloc.h>
#include <optional>
#include <string>
#include <vector>
#include "../../Vulkan/Device.h"

namespace VKRENDERER
{
    class HDRTarget
    {
    public:
        static constexpr vk::Format HDR_FORMAT = vk::Format::eR16G16B16A16Sfloat;

        VkImage colorImage = VK_NULL_HANDLE;
        VmaAllocation colorAllocation = nullptr;
        std::optional<vk::raii::ImageView> colorImageView;
        std::optional<vk::raii::Sampler> sampler;
        vk::Extent2D extent{ 1920, 1080 };

        void init(
            Device& device,
            VmaAllocator allocator,
            vk::Extent2D targetExtent,
            vk::Format swapchainFormat,
            const std::string& fullscreenVertSpv,
            const std::string& tonemapFragSpv);

        void renderToneMap(
            vk::raii::CommandBuffer& cmdBuffer,
            vk::ImageView swapchainImageView,
            vk::Extent2D swapchainExtent,
            float exposure = 1.0f);

        void destroy(VmaAllocator allocator);

    private:
        std::optional<vk::raii::DescriptorPool> m_descPool;
        std::optional<vk::raii::DescriptorSetLayout> m_descLayout;
        std::optional<vk::raii::DescriptorSet> m_descSet;
        std::optional<vk::raii::PipelineLayout> m_pipelineLayout;
        std::optional<vk::raii::Pipeline> m_pipeline;

        static std::vector<char> readSpv(const std::string& path);
    };
}