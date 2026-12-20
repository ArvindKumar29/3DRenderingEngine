#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <vulkan/vulkan_raii.hpp>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>
#include "../../Vulkan/Device.h"
#include "../SceneGraph.h"
#include "../Mesh.h"

namespace VKRENDERER
{
    struct DebugLineVertex
    {
        glm::vec3 pos;
        glm::vec3 color;
    };

    class DebugLineRenderer
    {
    public:
        static constexpr uint32_t MAX_VERTICES = 4096;

        void init(
            Device& device,
            VmaAllocator allocator,
            vk::Format colorFormat,
            vk::Format depthFormat,
            vk::SampleCountFlagBits samples,
            const std::string& vertSpv,
            const std::string& fragSpv);

        void appendNodeDebug(
            const Model& model,
            uint32_t nodeIndex,
            bool drawBounds,
            bool drawAxes,
            float axisLength = 0.75f);

        void uploadAndDraw(
            vk::raii::CommandBuffer& cmdBuffer,
            vk::Extent2D extent,
            const glm::mat4& viewProj);

        void destroy(VmaAllocator allocator);

    private:
        std::vector<DebugLineVertex> m_vertices;
        VkBuffer m_vb = VK_NULL_HANDLE;
        VmaAllocation m_vbAlloc = nullptr;
        void* m_mapped = nullptr;

        std::optional<vk::raii::PipelineLayout> m_layout;
        std::optional<vk::raii::Pipeline> m_pipeline;
    };
}