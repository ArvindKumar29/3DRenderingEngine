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

        void initIrradiance(
            Device& device,
            vk::raii::CommandBuffer& cmdBuffer,
            VmaAllocator allocator,
            const std::string& vertSpvPath,
            const std::string& fragSpvPath,
            uint32_t irradianceSize = 32);

        void initPrefilter(
            Device& device,
            vk::raii::CommandBuffer& cmdBuffer,
            VmaAllocator allocator,
            const std::string& vertSpvPath,
            const std::string& fragSpvPath,
            uint32_t prefilterSize = 128,
            uint32_t mipLevels = 5);

        void initBrdfLut(
            Device& device,
            vk::raii::CommandBuffer& cmdBuffer,
            VmaAllocator allocator,
            const std::string& vertSpvPath,
            const std::string& fragSpvPath,
            uint32_t lutSize = 512);

        void destroy(VmaAllocator allocator);

        VkImage envCubemapImage = VK_NULL_HANDLE;
        VmaAllocation envCubemapAllocation = nullptr;
        std::optional<vk::raii::ImageView> envCubemapView;
        std::optional<vk::raii::Sampler> envCubemapSampler;

        VkImage irradianceImage = VK_NULL_HANDLE;
        VmaAllocation irradianceAllocation = nullptr;
        std::optional<vk::raii::ImageView> irradianceView;
        std::optional<vk::raii::Sampler> irradianceSampler;

        VkImage prefilterImage = VK_NULL_HANDLE;
        VmaAllocation prefilterAllocation = nullptr;
        std::optional<vk::raii::ImageView> prefilterView;
        std::optional<vk::raii::Sampler> prefilterSampler;
        uint32_t prefilterMipLevels = 5;

        VkImage brdfLutImage = VK_NULL_HANDLE;
        VmaAllocation brdfLutAllocation = nullptr;
        std::optional<vk::raii::ImageView> brdfLutView;
        std::optional<vk::raii::Sampler> brdfLutSampler;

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
        uint32_t m_irradianceSize = 32;
    };
}