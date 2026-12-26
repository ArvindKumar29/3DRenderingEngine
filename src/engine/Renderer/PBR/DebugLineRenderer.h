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

    struct AABB
    {
        glm::vec3 min{ 0.0f };
        glm::vec3 max{ 0.0f };
    };

    inline AABB transformAABB(const glm::vec3& localMin, const glm::vec3& localMax, const glm::mat4& m)
    {
        const glm::vec3 center = 0.5f * (localMin + localMax);
        const glm::vec3 extents = 0.5f * (localMax - localMin);
        const glm::vec3 worldCenter = glm::vec3(m * glm::vec4(center, 1.0f));

        const glm::mat3 absMat(
            glm::abs(glm::vec3(m[0])),
            glm::abs(glm::vec3(m[1])),
            glm::abs(glm::vec3(m[2]))
        );
        const glm::vec3 worldExtents = absMat * extents;

        return { worldCenter - worldExtents, worldCenter + worldExtents };
    }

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

        void appendFrustum(const glm::mat4& invViewProj, const glm::vec3& color);

    private:
        std::vector<DebugLineVertex> m_vertices;
        VkBuffer m_vb = VK_NULL_HANDLE;
        VmaAllocation m_vbAlloc = nullptr;
        void* m_mapped = nullptr;

        std::optional<vk::raii::PipelineLayout> m_layout;
        std::optional<vk::raii::Pipeline> m_pipeline;

        void addLine(const glm::vec3& start, const glm::vec3& end, const glm::vec3& color);
    };
}