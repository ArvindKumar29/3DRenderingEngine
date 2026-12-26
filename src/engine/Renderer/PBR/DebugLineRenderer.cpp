#include "DebugLineRenderer.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace VKRENDERER
{
    namespace
    {
        std::vector<char> readSpv(const std::string& path)
        {
            std::ifstream f(path, std::ios::ate | std::ios::binary);
            if (!f.is_open())
                throw std::runtime_error("Failed to open debug line SPV: " + path);
            std::vector<char> buf(static_cast<size_t>(f.tellg()));
            f.seekg(0);
            f.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            return buf;
        }
    }

    void DebugLineRenderer::init(
        Device& device,
        VmaAllocator allocator,
        vk::Format colorFormat,
        vk::Format depthFormat,
        vk::SampleCountFlagBits samples,
        const std::string& vertSpv,
        const std::string& fragSpv)
    {
        m_vertices.reserve(MAX_VERTICES);

        VkBufferCreateInfo bInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bInfo.size = sizeof(DebugLineVertex) * MAX_VERTICES;
        bInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        bInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo aInfo{};
        aInfo.usage = VMA_MEMORY_USAGE_AUTO;
        aInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo outInfo{};
        if (vmaCreateBuffer(allocator, &bInfo, &aInfo, &m_vb, &m_vbAlloc, &outInfo) != VK_SUCCESS)
            throw std::runtime_error("Failed to create DebugLineRenderer VB!");
        m_mapped = outInfo.pMappedData;

        vk::PushConstantRange pcRange(vk::ShaderStageFlagBits::eVertex, 0, sizeof(glm::mat4));
        m_layout.emplace(device.logicalDevice, vk::PipelineLayoutCreateInfo().setPushConstantRanges(pcRange));

        auto vCode = readSpv(vertSpv);
        auto fCode = readSpv(fragSpv);
        vk::raii::ShaderModule vMod(device.logicalDevice,
            vk::ShaderModuleCreateInfo().setCodeSize(vCode.size()).setPCode(reinterpret_cast<const uint32_t*>(vCode.data())));
        vk::raii::ShaderModule fMod(device.logicalDevice,
            vk::ShaderModuleCreateInfo().setCodeSize(fCode.size()).setPCode(reinterpret_cast<const uint32_t*>(fCode.data())));

        vk::PipelineShaderStageCreateInfo stages[] = {
            vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eVertex).setModule(*vMod).setPName("main"),
            vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eFragment).setModule(*fMod).setPName("main")
        };

        vk::VertexInputBindingDescription binding(0, sizeof(DebugLineVertex), vk::VertexInputRate::eVertex);
        std::array<vk::VertexInputAttributeDescription, 2> attrs = {
            vk::VertexInputAttributeDescription(0, 0, vk::Format::eR32G32B32Sfloat, offsetof(DebugLineVertex, pos)),
            vk::VertexInputAttributeDescription(1, 0, vk::Format::eR32G32B32Sfloat, offsetof(DebugLineVertex, color))
        };
        vk::PipelineVertexInputStateCreateInfo vi({}, binding, attrs);
        vk::PipelineInputAssemblyStateCreateInfo ia({}, vk::PrimitiveTopology::eLineList);

        std::array<vk::DynamicState, 2> dynStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
        vk::PipelineDynamicStateCreateInfo dyn({}, dynStates);
        vk::PipelineViewportStateCreateInfo vp({}, 1, nullptr, 1, nullptr);
        vk::PipelineRasterizationStateCreateInfo rast(
            {}, false, false, vk::PolygonMode::eFill, vk::CullModeFlagBits::eNone,
            vk::FrontFace::eCounterClockwise, false, 0.0f, 0.0f, 0.0f, 1.0f);
        vk::PipelineDepthStencilStateCreateInfo ds({}, true, false, vk::CompareOp::eLessOrEqual);
        vk::PipelineMultisampleStateCreateInfo ms({}, samples);
        vk::PipelineColorBlendAttachmentState cbAtt(
            false, {}, {}, {}, {}, {}, {},
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);
        vk::PipelineColorBlendStateCreateInfo cb({}, false, {}, cbAtt);

        vk::PipelineRenderingCreateInfo ri{};
        ri.setColorAttachmentFormats(colorFormat).setDepthAttachmentFormat(depthFormat);

        m_pipeline.emplace(device.logicalDevice, nullptr, vk::GraphicsPipelineCreateInfo()
            .setPNext(&ri).setStages(stages).setPVertexInputState(&vi).setPInputAssemblyState(&ia)
            .setPViewportState(&vp).setPRasterizationState(&rast).setPDepthStencilState(&ds)
            .setPMultisampleState(&ms).setPColorBlendState(&cb).setPDynamicState(&dyn).setLayout(**m_layout));
    }

    void DebugLineRenderer::appendFrustum(const glm::mat4& invViewProj, const glm::vec3& color)
    {
        const glm::vec3 ndcCorners[8] = {
            { -1.f, -1.f, 0.f },{ 1.f, -1.f, 0.f },{ 1.f,  1.f, 0.f },{ -1.f,  1.f, 0.f },
            { -1.f, -1.f, 1.f },{ 1.f, -1.f, 1.f },{ 1.f,  1.f, 1.f },{ -1.f,  1.f, 1.f }
        };

        glm::vec3 w[8];
        for (int i = 0; i < 8; ++i)
        {
            glm::vec4 p = invViewProj * glm::vec4(ndcCorners[i], 1.0f);
            w[i] = glm::vec3(p) / p.w;
        }

        // Visual-only cap so the far plane stays visible in small scenes
        constexpr float maxVisualDepth = 15.0f;
        for (int i = 0; i < 4; ++i)
        {
            glm::vec3 ray = w[i + 4] - w[i];
            float len = glm::length(ray);
            if (len > maxVisualDepth)
            {
                w[i + 4] = w[i] + (ray / len) * maxVisualDepth;
            }
        }

        for (int i = 0; i < 4; ++i)
        {
            int next = (i + 1) % 4;
            addLine(w[i], w[next], color);
            addLine(w[i + 4], w[next + 4], color);
            addLine(w[i], w[i + 4], color);
        }
    }

    void DebugLineRenderer::addLine(const glm::vec3& start, const glm::vec3& end, const glm::vec3& color)
    {
        if (m_vertices.size() + 2 > MAX_VERTICES)
            return;

        m_vertices.push_back(DebugLineVertex{ start, color });
        m_vertices.push_back(DebugLineVertex{ end, color });
    }

    void DebugLineRenderer::appendNodeDebug(
        const Model& model,
        uint32_t nodeIndex,
        bool showBounds,
        bool showAxes,
        float axisLength)
    {
        if (nodeIndex >= model.sceneGraph.worldMatrices.size())
            return;

        const glm::mat4& worldMat = model.sceneGraph.worldMatrices[nodeIndex];

        if (showAxes)
        {
            const glm::vec3 origin(worldMat[3]);
            const glm::vec3 xDir(worldMat[0]);
            const glm::vec3 yDir(worldMat[1]);
            const glm::vec3 zDir(worldMat[2]);

            const glm::vec3 xAxis = glm::length(xDir) > 1e-5f ? glm::normalize(xDir) * axisLength : glm::vec3(axisLength, 0.0f, 0.0f);
            const glm::vec3 yAxis = glm::length(yDir) > 1e-5f ? glm::normalize(yDir) * axisLength : glm::vec3(0.0f, axisLength, 0.0f);
            const glm::vec3 zAxis = glm::length(zDir) > 1e-5f ? glm::normalize(zDir) * axisLength : glm::vec3(0.0f, 0.0f, axisLength);

            m_vertices.push_back({ origin, glm::vec3(1.0f, 0.1f, 0.1f) });
            m_vertices.push_back({ origin + xAxis, glm::vec3(1.0f, 0.1f, 0.1f) });

            m_vertices.push_back({ origin, glm::vec3(0.1f, 1.0f, 0.1f) });
            m_vertices.push_back({ origin + yAxis, glm::vec3(0.1f, 1.0f, 0.1f) });

            m_vertices.push_back({ origin, glm::vec3(0.2f, 0.5f, 1.0f) });
            m_vertices.push_back({ origin + zAxis, glm::vec3(0.2f, 0.5f, 1.0f) });
        }

        if (showBounds)
        {
            bool hasBounds = false;
            AABB nodeBox{};

            for (const auto& item : model.renderItems)
            {
                if (item.nodeIndex != nodeIndex || item.primitiveIndex >= model.primitives.size())
                    continue;

                const auto& prim = model.primitives[item.primitiveIndex];
                const AABB worldPrimBox = transformAABB(prim.boundsMin, prim.boundsMax, worldMat);

                if (!hasBounds)
                {
                    nodeBox = worldPrimBox;
                    hasBounds = true;
                }
                else
                {
                    nodeBox.min = glm::min(nodeBox.min, worldPrimBox.min);
                    nodeBox.max = glm::max(nodeBox.max, worldPrimBox.max);
                }
            }

            if (hasBounds)
            {
                const glm::vec3 mn = nodeBox.min;
                const glm::vec3 mx = nodeBox.max;
                const glm::vec3 corners[8] = {
                    { mn.x, mn.y, mn.z },{ mx.x, mn.y, mn.z },
                    { mx.x, mx.y, mn.z },{ mn.x, mx.y, mn.z },
                    { mn.x, mn.y, mx.z },{ mx.x, mn.y, mx.z },
                    { mx.x, mx.y, mx.z },{ mn.x, mx.y, mx.z }
                };

                static constexpr int edges[12][2] = {
                    { 0,1 },{ 1,2 },{ 2,3 },{ 3,0 },
                    { 4,5 },{ 5,6 },{ 6,7 },{ 7,4 },
                    { 0,4 },{ 1,5 },{ 2,6 },{ 3,7 }
                };

                const glm::vec3 boxColor(1.0f, 0.85f, 0.1f);
                for (const auto& [a, b] : edges)
                {
                    m_vertices.push_back({ corners[a], boxColor });
                    m_vertices.push_back({ corners[b], boxColor });
                }
            }
        }
    }

    void DebugLineRenderer::uploadAndDraw(
        vk::raii::CommandBuffer& cmdBuffer,
        vk::Extent2D extent,
        const glm::mat4& viewProj)
    {
        if (m_vertices.empty() || !m_pipeline.has_value() || m_mapped == nullptr)
        {
            m_vertices.clear();
            return;
        }

        const uint32_t count = std::min(static_cast<uint32_t>(m_vertices.size()), MAX_VERTICES);
        std::memcpy(m_mapped, m_vertices.data(), sizeof(DebugLineVertex) * count);

        cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, **m_pipeline);
        cmdBuffer.setViewport(0, vk::Viewport(0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f));
        cmdBuffer.setScissor(0, vk::Rect2D(vk::Offset2D(0, 0), extent));
        cmdBuffer.bindVertexBuffers(0, vk::Buffer(m_vb), vk::DeviceSize{ 0 });
        cmdBuffer.pushConstants<glm::mat4>(**m_layout, vk::ShaderStageFlagBits::eVertex, 0, viewProj);
        cmdBuffer.draw(count, 1, 0, 0);

        m_vertices.clear();
    }

    void DebugLineRenderer::destroy(VmaAllocator allocator)
    {
        m_pipeline.reset();
        m_layout.reset();
        if (m_vb != VK_NULL_HANDLE)
        {
            vmaDestroyBuffer(allocator, m_vb, m_vbAlloc);
            m_vb = VK_NULL_HANDLE;
            m_vbAlloc = nullptr;
            m_mapped = nullptr;
        }
    }
}