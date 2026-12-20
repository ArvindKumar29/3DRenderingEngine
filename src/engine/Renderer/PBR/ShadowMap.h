#pragma once
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif

#include <vulkan/vulkan_raii.hpp>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>
#include "../../Vulkan/Device.h"
#include "../Mesh.h"

namespace VKRENDERER
{
    class ShadowMap
    {
    public:
        static constexpr uint32_t DEFAULT_SIZE = 2048;

        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        std::optional<vk::raii::ImageView> imageView;
        std::optional<vk::raii::Sampler> sampler;
        vk::Format format = vk::Format::eD32Sfloat;
        uint32_t size = DEFAULT_SIZE;

        void init(
            Device& device,
            VmaAllocator allocator,
            const std::string& shadowVertSpvPath,
            uint32_t shadowSize = DEFAULT_SIZE);

        void destroy(VmaAllocator allocator);

        static glm::mat4 computeLightSpaceMatrix(
            const glm::vec3& lightDir,
            const glm::vec3& sceneCenter = glm::vec3(0.0f),
            float orthoHalfExtent = 12.0f,
            float nearPlane = 0.1f,
            float farPlane = 60.0f);

        void render(
            vk::raii::CommandBuffer& cmdBuffer,
            const Model& model,
            const glm::mat4& modelMat,
            const glm::mat4& lightSpaceMatrix);

    private:
        std::optional<vk::raii::PipelineLayout> m_pipelineLayout;
        std::optional<vk::raii::Pipeline> m_pipeline;

        static std::vector<char> readSpv(const std::string& path);
    };
}