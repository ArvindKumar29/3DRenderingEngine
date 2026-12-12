#pragma once

#include <cstdint>
#include <string>
#include <optional>
#include <vulkan/vulkan_raii.hpp>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>

namespace VKRENDERER
{
    class Device;
    class Window;

    class IBL
    {
    public:
        void initFromEquirectangular(
            const std::string& hdrPath,
            Device& device,
            vk::raii::CommandBuffer& cmdBuffer,
            Window& window,
            VmaAllocator allocator,
            const std::string& vertSpvPath,
            const std::string& fragSpvPath,
            uint32_t cubemapSize = 512);

        void initSkybox(
            Device& device,
            VmaAllocator allocator,
            vk::Format colorFormat,
            vk::Format depthFormat,
            const std::string& vertSpvPath,
            const std::string& fragSpvPath);

        void renderSkybox(
            vk::raii::CommandBuffer& cmdBuffer,
            const glm::mat4& view,
            const glm::mat4& proj) const;


        void destroy(VmaAllocator allocator);

        VkImage envCubemapImage = VK_NULL_HANDLE;
        VmaAllocation envCubemapAllocation = nullptr;
        std::optional<vk::raii::ImageView> envCubemapView;
        std::optional<vk::raii::Sampler> envCubemapSampler;

    private:
        uint32_t m_cubemapSize = 512;
        vk::Format m_cubemapFormat = vk::Format::eR32G32B32A32Sfloat;

        VkBuffer m_skyboxVb = VK_NULL_HANDLE;
        VmaAllocation m_skyboxVbAlloc = nullptr;
        std::optional<vk::raii::DescriptorSetLayout> m_skyboxDsl;
        std::optional<vk::raii::DescriptorPool> m_skyboxPool;
        std::optional<vk::raii::DescriptorSet> m_skyboxDescSet;
        std::optional<vk::raii::PipelineLayout> m_skyboxPipelineLayout;
        std::optional<vk::raii::Pipeline> m_skyboxPipeline;
    };
}