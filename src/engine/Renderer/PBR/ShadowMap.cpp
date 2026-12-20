#include "ShadowMap.h"
#include <glm/gtc/matrix_transform.hpp>
#include <fstream>
#include <stdexcept>
#include <array>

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
            .setArrayLayers(1)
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
        const glm::mat4& lightSpaceMatrix)
    {
        if (!m_pipeline.has_value() || !m_pipelineLayout.has_value() || !imageView.has_value())
            return;

        if (model.renderItems.empty() || model.primitives.empty())
            return;

        vk::RenderingAttachmentInfo depthAttach = vk::RenderingAttachmentInfo()
            .setImageView(**imageView)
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

            const glm::mat4 worldMat = (static_cast<size_t>(item.nodeIndex) < model.sceneGraph.worldMatrices.size())
                ? model.sceneGraph.worldMatrices[static_cast<size_t>(item.nodeIndex)]
                : (modelMat * item.transform);

            const glm::mat4 lightSpaceModel = lightSpaceMatrix * worldMat;
            cmdBuffer.pushConstants<glm::mat4>(
                **m_pipelineLayout,
                vk::ShaderStageFlagBits::eVertex,
                0,
                lightSpaceModel);
            cmdBuffer.drawIndexed(prim.indexCount, 1, prim.firstIndex, prim.vertexOffset, 0);
        }

        cmdBuffer.endRendering();
    }

    void ShadowMap::destroy(VmaAllocator allocator)
    {
        m_pipeline.reset();
        m_pipelineLayout.reset();
        sampler.reset();
        imageView.reset();
        if (image != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, image, allocation);
            image = VK_NULL_HANDLE;
            allocation = nullptr;
        }
    }
}