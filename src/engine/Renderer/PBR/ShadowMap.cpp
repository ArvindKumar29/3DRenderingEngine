#include "ShadowMap.h"
#include <glm/gtc/matrix_transform.hpp>
#include <fstream>
#include <stdexcept>
#include <array>
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace VKRENDERER
{
    std::vector<char> ShadowMap::readSpv(const std::string& path)
    {
        std::ifstream file(path, std::ios::ate | std::ios::binary);
        if (!file.is_open())
        {
            throw std::runtime_error("Failed to open shadow shader SPIR-V: " + path);
        }
        size_t fileSize = static_cast<size_t>(file.tellg());
        std::vector<char> buffer(fileSize);
        file.seekg(0);
        file.read(buffer.data(), static_cast<std::streamsize>(fileSize));
        return buffer;
    }

    glm::mat4 ShadowMap::computeLightSpaceMatrix(
        const glm::vec3& lightDir,
        const glm::vec3& sceneCenter,
        float orthoHalfExtent,
        float nearPlane,
        float farPlane)
    {
        // lightDir points FROM surface TOWARD light (matching main.frag L = normalize(vec3(0.5, 1.0, 0.3)))
        glm::vec3 dirToLight = glm::normalize(lightDir);
        glm::vec3 lightPos = sceneCenter + dirToLight * 20.0f;

        glm::vec3 up = (std::abs(glm::dot(dirToLight, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.99f)
            ? glm::vec3(0.0f, 0.0f, 1.0f)
            : glm::vec3(0.0f, 1.0f, 0.0f);

        glm::mat4 lightView = glm::lookAt(lightPos, sceneCenter, up);
        glm::mat4 lightProj = glm::ortho(
            -orthoHalfExtent, orthoHalfExtent,
            -orthoHalfExtent, orthoHalfExtent,
            nearPlane, farPlane);

        // Vulkan clip-space Y flip
        lightProj[1][1] *= -1.0f;

        return lightProj * lightView;
    }

    void ShadowMap::computeCascades(
        const glm::mat4& cameraView,
        const glm::mat4& /*cameraProj*/,
        float nearPlane,
        float farPlane,
        float splitLambda,
        const glm::vec3& lightDir,
        std::array<glm::mat4, CASCADE_COUNT>& outMatrices,
        std::array<float, CASCADE_COUNT>& outSplits)
    {
        std::array<float, CASCADE_COUNT + 1> splitDepths{};
        splitDepths[0] = nearPlane;
        splitDepths[CASCADE_COUNT] = farPlane;

        const float ratio = farPlane / std::max(nearPlane, 0.001f);
        for (uint32_t i = 1; i < CASCADE_COUNT; ++i)
        {
            const float p = static_cast<float>(i) / static_cast<float>(CASCADE_COUNT);
            const float logSplit = nearPlane * std::pow(ratio, p);
            const float linearSplit = nearPlane + p * (farPlane - nearPlane);
            splitDepths[i] = splitLambda * logSplit + (1.0f - splitLambda) * linearSplit;
        }

        const glm::vec3 dirToLight = glm::normalize(lightDir);

        static const std::array<glm::vec3, 8> ndcCorners = {
            glm::vec3(-1.0f, -1.0f, 0.0f),
            glm::vec3(1.0f, -1.0f, 0.0f),
            glm::vec3(1.0f,  1.0f, 0.0f),
            glm::vec3(-1.0f,  1.0f, 0.0f),
            glm::vec3(-1.0f, -1.0f, 1.0f),
            glm::vec3(1.0f, -1.0f, 1.0f),
            glm::vec3(1.0f,  1.0f, 1.0f),
            glm::vec3(-1.0f,  1.0f, 1.0f)
        };

        for (uint32_t c = 0; c < CASCADE_COUNT; ++c)
        {
            const float splitNear = splitDepths[c];
            const float splitFar = splitDepths[c + 1];
            outSplits[c] = splitFar;

            glm::mat4 sliceProj = glm::perspective(glm::radians(45.0f), 1920.0f / 1080.0f, splitNear, splitFar);
            sliceProj[1][1] *= -1.0f;
            const glm::mat4 invSliceVP = glm::inverse(sliceProj * cameraView);

            std::array<glm::vec3, 8> frustumCorners{};
            glm::vec3 center(0.0f);
            for (uint32_t i = 0; i < 8; ++i)
            {
                glm::vec4 corner = invSliceVP * glm::vec4(ndcCorners[i], 1.0f);
                corner /= corner.w;
                frustumCorners[i] = glm::vec3(corner);
                center += frustumCorners[i];
            }
            center /= 8.0f;

            float radius = 0.0f;
            for (const auto& corner : frustumCorners)
            {
                radius = std::max(radius, glm::length(corner - center));
            }
            radius = std::ceil(radius * 16.0f) / 16.0f;

            const glm::vec3 up = (std::abs(glm::dot(dirToLight, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.99f)
                ? glm::vec3(0.0f, 0.0f, 1.0f)
                : glm::vec3(0.0f, 1.0f, 0.0f);

            const glm::vec3 lightPos = center + dirToLight * (radius * 2.0f);
            const glm::mat4 lightView = glm::lookAt(lightPos, center, up);

            glm::vec3 minBounds(FLT_MAX);
            glm::vec3 maxBounds(-FLT_MAX);
            for (const auto& corner : frustumCorners)
            {
                const glm::vec3 ls = glm::vec3(lightView * glm::vec4(corner, 1.0f));
                minBounds = glm::min(minBounds, ls);
                maxBounds = glm::max(maxBounds, ls);
            }

            const float zPad = std::max(radius * 2.0f, 5.0f);
            const float zNear = std::max(0.1f, (-maxBounds.z) - zPad);
            const float zFar = std::max(zNear + 1.0f, (-minBounds.z) + zPad);

            glm::mat4 lightProj = glm::ortho(
                minBounds.x, maxBounds.x,
                minBounds.y, maxBounds.y,
                zNear, zFar);

            // Vulkan clip-space Y flip
            lightProj[1][1] *= -1.0f;

            outMatrices[c] = lightProj * lightView;
        }
    }

    void ShadowMap::init(
        Device& device,
        VmaAllocator allocator,
        const std::string& shadowVertSpvPath,
        uint32_t shadowSize)
    {
        size = shadowSize;

        // 1. Depth image (2048x2048 D32_SFLOAT)
        vk::ImageCreateInfo imgInfo = vk::ImageCreateInfo()
            .setImageType(vk::ImageType::e2D)
            .setFormat(format)
            .setExtent(vk::Extent3D(size, size, 1))
            .setMipLevels(1)
            .setArrayLayers(CASCADE_COUNT)
            .setSamples(vk::SampleCountFlagBits::e1)
            .setTiling(vk::ImageTiling::eOptimal)
            .setUsage(vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        if (vmaCreateImage(
            allocator,
            reinterpret_cast<const VkImageCreateInfo*>(&imgInfo),
            &allocInfo,
            &image,
            &allocation,
            nullptr) != VK_SUCCESS)
        {
            throw std::runtime_error("Failed to create directional shadow map image!");
        }

        // Full 2D array view for shader sampling (binding 6)
        vk::ImageViewCreateInfo arrayViewInfo = vk::ImageViewCreateInfo()
            .setImage(image)
            .setViewType(vk::ImageViewType::e2DArray)
            .setFormat(format)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eDepth, 0, 1, 0, CASCADE_COUNT));
        arrayView.emplace(device.logicalDevice, arrayViewInfo);

        // Per-layer 2D views for rendering each cascade
        cascadeViews.clear();
        cascadeViews.reserve(CASCADE_COUNT);
        for (uint32_t c = 0; c < CASCADE_COUNT; ++c)
        {
            vk::ImageViewCreateInfo layerViewInfo = vk::ImageViewCreateInfo()
                .setImage(image)
                .setViewType(vk::ImageViewType::e2D)
                .setFormat(format)
                .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eDepth, 0, 1, c, 1));
            cascadeViews.emplace_back(device.logicalDevice, layerViewInfo);
        }

        vk::ImageViewCreateInfo viewInfo = vk::ImageViewCreateInfo()
            .setImage(image)
            .setViewType(vk::ImageViewType::e2D)
            .setFormat(format)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1));
        imageView.emplace(device.logicalDevice, viewInfo);

        vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
            .setMagFilter(vk::Filter::eLinear)
            .setMinFilter(vk::Filter::eLinear)
            .setAddressModeU(vk::SamplerAddressMode::eClampToBorder)
            .setAddressModeV(vk::SamplerAddressMode::eClampToBorder)
            .setAddressModeW(vk::SamplerAddressMode::eClampToBorder)
            .setBorderColor(vk::BorderColor::eFloatOpaqueWhite)
            .setMipmapMode(vk::SamplerMipmapMode::eNearest);
        sampler.emplace(device.logicalDevice, samplerInfo);

        // 2. Depth-only pipeline layout + pipeline
        vk::PushConstantRange pcRange = vk::PushConstantRange()
            .setStageFlags(vk::ShaderStageFlagBits::eVertex)
            .setOffset(0)
            .setSize(sizeof(glm::mat4));

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setPushConstantRanges(pcRange);
        m_pipelineLayout.emplace(device.logicalDevice, plInfo);

        auto vertCode = readSpv(shadowVertSpvPath);
        vk::ShaderModuleCreateInfo smInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(vertCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(vertCode.data()));
        vk::raii::ShaderModule vertModule(device.logicalDevice, smInfo);

        vk::PipelineShaderStageCreateInfo vertStage = vk::PipelineShaderStageCreateInfo()
            .setStage(vk::ShaderStageFlagBits::eVertex)
            .setModule(*vertModule)
            .setPName("main");

        // Matches Vertex::getBindingDescription() & attribute 0 (pos)
        auto bindingDesc = Vertex::getBindingDescription();
        auto attrDesc = Vertex::getAttributeDescription();
        std::array<vk::VertexInputAttributeDescription, 1> posOnlyAttr = { attrDesc[0] };

        vk::PipelineVertexInputStateCreateInfo vertexInput = vk::PipelineVertexInputStateCreateInfo()
            .setVertexBindingDescriptions(bindingDesc)
            .setVertexAttributeDescriptions(posOnlyAttr);

        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList)
            .setPrimitiveRestartEnable(vk::False);

        vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f);
        vk::Rect2D scissor(vk::Offset2D(0, 0), vk::Extent2D(size, size));
        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewports(viewport)
            .setScissors(scissor);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setDepthClampEnable(vk::False)
            .setRasterizerDiscardEnable(vk::False)
            .setPolygonMode(vk::PolygonMode::eFill)
            .setLineWidth(1.0f)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eClockwise)
            .setDepthBiasEnable(vk::True)
            .setDepthBiasConstantFactor(1.25f)
            .setDepthBiasSlopeFactor(1.75f);

        vk::PipelineDepthStencilStateCreateInfo depthStencil = vk::PipelineDepthStencilStateCreateInfo()
            .setDepthTestEnable(vk::True)
            .setDepthWriteEnable(vk::True)
            .setDepthCompareOp(vk::CompareOp::eLess)
            .setDepthBoundsTestEnable(vk::False)
            .setStencilTestEnable(vk::False);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setSampleShadingEnable(vk::False)
            .setRasterizationSamples(vk::SampleCountFlagBits::e1);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setAttachmentCount(0);

        vk::PipelineRenderingCreateInfo renderingInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentCount(0)
            .setDepthAttachmentFormat(format);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingInfo)
            .setStages(vertStage)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPDepthStencilState(&depthStencil)
            .setPMultisampleState(&multisample)
            .setPColorBlendState(&colorBlend)
            .setLayout(**m_pipelineLayout);

        m_pipeline.emplace(device.logicalDevice, nullptr, pipeInfo);
    }

    void ShadowMap::render(
        vk::raii::CommandBuffer& cmdBuffer,
        const Model& model,
        const glm::mat4& modelMat,
        const std::array<glm::mat4, CASCADE_COUNT>& cascadeMatrices)
    {
        if (!m_pipeline.has_value() || !m_pipelineLayout.has_value() || cascadeViews.size() < CASCADE_COUNT)
            return;

        if (model.renderItems.empty() || model.primitives.empty())
            return;

        for (uint32_t c = 0; c < CASCADE_COUNT; ++c)
        {
            vk::RenderingAttachmentInfo depthAttach = vk::RenderingAttachmentInfo()
                .setImageView(*cascadeViews[c])
                .setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
                .setLoadOp(vk::AttachmentLoadOp::eClear)
                .setStoreOp(vk::AttachmentStoreOp::eStore)
                .setClearValue(vk::ClearValue().setDepthStencil(vk::ClearDepthStencilValue(1.0f, 0)));

            vk::RenderingInfo renderInfo = vk::RenderingInfo()
                .setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), vk::Extent2D(size, size)))
                .setLayerCount(1)
                .setPDepthAttachment(&depthAttach);

            cmdBuffer.beginRendering(renderInfo);
            cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, **m_pipeline);
            cmdBuffer.bindVertexBuffers(0, static_cast<vk::Buffer>(model.vb.buffer), { 0 });
            cmdBuffer.bindIndexBuffer(static_cast<vk::Buffer>(model.ib.buffer), 0, vk::IndexType::eUint32);

            for (const auto& item : model.renderItems)
            {
                if (item.primitiveIndex >= model.primitives.size())
                    continue;

                const auto& prim = model.primitives[item.primitiveIndex];
                if (prim.indexCount == 0)
                    continue;

                // Keep existing fallback (sceneGraph world matrices vs modelMat * item.transform)
                const glm::mat4 worldMat = (static_cast<size_t>(item.nodeIndex) < model.sceneGraph.worldMatrices.size())
                    ? model.sceneGraph.worldMatrices[static_cast<size_t>(item.nodeIndex)]
                    : (modelMat * item.transform);

                const glm::mat4 lightSpaceModel = cascadeMatrices[c] * worldMat;
                cmdBuffer.pushConstants<glm::mat4>(
                    **m_pipelineLayout,
                    vk::ShaderStageFlagBits::eVertex,
                    0,
                    lightSpaceModel);
                cmdBuffer.drawIndexed(prim.indexCount, 1, prim.firstIndex, prim.vertexOffset, 0);
            }

            cmdBuffer.endRendering();
        }
    }

    void ShadowMap::destroy(VmaAllocator allocator)
    {
        m_pipeline.reset();
        m_pipelineLayout.reset();
        sampler.reset();
        cascadeViews.clear();
        arrayView.reset();
        imageView.reset();
        if (image != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, image, allocation);
            image = VK_NULL_HANDLE;
            allocation = nullptr;
        }
    }
}