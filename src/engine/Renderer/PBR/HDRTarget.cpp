#include "HDRTarget.h"
#include <fstream>
#include <stdexcept>
#include <array>

namespace VKRENDERER
{
    std::vector<char> HDRTarget::readSpv(const std::string& path)
    {
        std::ifstream file(path, std::ios::ate | std::ios::binary);
        if (!file.is_open())
        {
            throw std::runtime_error("Failed to open SPIR-V shader: " + path);
        }
        size_t fileSize = static_cast<size_t>(file.tellg());
        std::vector<char> buffer(fileSize);
        file.seekg(0);
        file.read(buffer.data(), static_cast<std::streamsize>(fileSize));
        return buffer;
    }

    void HDRTarget::init(
        Device& device,
        VmaAllocator allocator,
        vk::Extent2D targetExtent,
        vk::Format swapchainFormat,
        const std::string& fullscreenVertSpv,
        const std::string& tonemapFragSpv)
    {
        extent = targetExtent;

        // 1. Offscreen RGBA16F HDR color image
        vk::ImageCreateInfo imgInfo = vk::ImageCreateInfo()
            .setImageType(vk::ImageType::e2D)
            .setFormat(HDR_FORMAT)
            .setExtent(vk::Extent3D(extent.width, extent.height, 1))
            .setMipLevels(1)
            .setArrayLayers(1)
            .setSamples(vk::SampleCountFlagBits::e1)
            .setTiling(vk::ImageTiling::eOptimal)
            .setUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        if (vmaCreateImage(
            allocator,
            reinterpret_cast<const VkImageCreateInfo*>(&imgInfo),
            &allocInfo,
            &colorImage,
            &colorAllocation,
            nullptr) != VK_SUCCESS)
        {
            throw std::runtime_error("Failed to create offscreen HDR color image!");
        }

        vk::ImageViewCreateInfo viewInfo = vk::ImageViewCreateInfo()
            .setImage(colorImage)
            .setViewType(vk::ImageViewType::e2D)
            .setFormat(HDR_FORMAT)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
        colorImageView.emplace(device.logicalDevice, viewInfo);

        vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
            .setMagFilter(vk::Filter::eLinear)
            .setMinFilter(vk::Filter::eLinear)
            .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeW(vk::SamplerAddressMode::eClampToEdge);
        sampler.emplace(device.logicalDevice, samplerInfo);

        // 2. Descriptor set for reading HDR image in tonemap pass
        vk::DescriptorSetLayoutBinding hdrBinding = vk::DescriptorSetLayoutBinding()
            .setBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1)
            .setStageFlags(vk::ShaderStageFlagBits::eFragment);

        vk::DescriptorSetLayoutCreateInfo dslInfo = vk::DescriptorSetLayoutCreateInfo()
            .setBindings(hdrBinding);
        m_descLayout.emplace(device.logicalDevice, dslInfo);

        vk::DescriptorPoolSize poolSize(vk::DescriptorType::eCombinedImageSampler, 1);
        vk::DescriptorPoolCreateInfo poolInfo = vk::DescriptorPoolCreateInfo()
            .setMaxSets(1)
            .setPoolSizes(poolSize);
        m_descPool.emplace(device.logicalDevice, poolInfo);

        vk::DescriptorSetAllocateInfo allocSetInfo = vk::DescriptorSetAllocateInfo()
            .setDescriptorPool(**m_descPool)
            .setDescriptorSetCount(1)
            .setSetLayouts(**m_descLayout);
        auto sets = device.logicalDevice.allocateDescriptorSets(allocSetInfo);
        m_descSet.emplace(std::move(sets.front()));

        vk::DescriptorImageInfo descImgInfo = vk::DescriptorImageInfo()
            .setSampler(**sampler)
            .setImageView(**colorImageView)
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

        vk::WriteDescriptorSet write = vk::WriteDescriptorSet()
            .setDstSet(**m_descSet)
            .setDstBinding(0)
            .setDstArrayElement(0)
            .setDescriptorCount(1)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(descImgInfo);
        device.logicalDevice.updateDescriptorSets(write, nullptr);

        // 3. Tone-map fullscreen pipeline targeting swapchain format
        vk::PushConstantRange pcRange = vk::PushConstantRange()
            .setStageFlags(vk::ShaderStageFlagBits::eFragment)
            .setOffset(0)
            .setSize(sizeof(float));

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setSetLayouts(**m_descLayout)
            .setPushConstantRanges(pcRange);
        m_pipelineLayout.emplace(device.logicalDevice, plInfo);

        auto vertCode = readSpv(fullscreenVertSpv);
        auto fragCode = readSpv(tonemapFragSpv);

        vk::raii::ShaderModule vertMod(
            device.logicalDevice,
            vk::ShaderModuleCreateInfo().setCodeSize(vertCode.size()).setPCode(reinterpret_cast<const uint32_t*>(vertCode.data())));
        vk::raii::ShaderModule fragMod(
            device.logicalDevice,
            vk::ShaderModuleCreateInfo().setCodeSize(fragCode.size()).setPCode(reinterpret_cast<const uint32_t*>(fragCode.data())));

        vk::PipelineShaderStageCreateInfo stages[] = {
            vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eVertex).setModule(*vertMod).setPName("main"),
            vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eFragment).setModule(*fragMod).setPName("main")
        };

        vk::PipelineVertexInputStateCreateInfo vertexInput{};
        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList)
            .setPrimitiveRestartEnable(vk::False);

        std::vector<vk::DynamicState> dynamicStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
        vk::PipelineDynamicStateCreateInfo dynamicState = vk::PipelineDynamicStateCreateInfo().setDynamicStates(dynamicStates);

        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewportCount(1)
            .setScissorCount(1);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setDepthClampEnable(vk::False)
            .setRasterizerDiscardEnable(vk::False)
            .setPolygonMode(vk::PolygonMode::eFill)
            .setLineWidth(1.0f)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eCounterClockwise)
            .setDepthBiasEnable(vk::False);

        vk::PipelineDepthStencilStateCreateInfo depthStencil = vk::PipelineDepthStencilStateCreateInfo()
            .setDepthTestEnable(vk::False)
            .setDepthWriteEnable(vk::False)
            .setStencilTestEnable(vk::False);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setSampleShadingEnable(vk::False)
            .setRasterizationSamples(vk::SampleCountFlagBits::e1);

        vk::PipelineColorBlendAttachmentState blendAttach = vk::PipelineColorBlendAttachmentState()
            .setColorWriteMask(
                vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA)
            .setBlendEnable(vk::False);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setLogicOpEnable(vk::False)
            .setAttachments(blendAttach);

        vk::PipelineRenderingCreateInfo renderingInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentFormats(swapchainFormat);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingInfo)
            .setStages(stages)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPDepthStencilState(&depthStencil)
            .setPMultisampleState(&multisample)
            .setPColorBlendState(&colorBlend)
            .setPDynamicState(&dynamicState)
            .setLayout(**m_pipelineLayout);

        m_pipeline.emplace(device.logicalDevice, nullptr, pipeInfo);
    }

    void HDRTarget::renderToneMap(
        vk::raii::CommandBuffer& cmdBuffer,
        vk::ImageView swapchainImageView,
        vk::Extent2D swapchainExtent,
        float exposure)
    {
        if (!m_pipeline.has_value() || !m_pipelineLayout.has_value() || !m_descSet.has_value())
            return;

        vk::RenderingAttachmentInfo colorAttach = vk::RenderingAttachmentInfo()
            .setImageView(swapchainImageView)
            .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setLoadOp(vk::AttachmentLoadOp::eClear)
            .setStoreOp(vk::AttachmentStoreOp::eStore)
            .setClearValue(vk::ClearValue().setColor(vk::ClearColorValue(std::array<float, 4>{ 0.0f, 0.0f, 0.0f, 1.0f })));

        vk::RenderingInfo renderInfo = vk::RenderingInfo()
            .setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), swapchainExtent))
            .setLayerCount(1)
            .setColorAttachments(colorAttach);

        cmdBuffer.beginRendering(renderInfo);
        cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, **m_pipeline);

        vk::Viewport vp(0.0f, 0.0f, static_cast<float>(swapchainExtent.width), static_cast<float>(swapchainExtent.height), 0.0f, 1.0f);
        vk::Rect2D sc(vk::Offset2D(0, 0), swapchainExtent);
        cmdBuffer.setViewport(0, vp);
        cmdBuffer.setScissor(0, sc);

        cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, **m_pipelineLayout, 0, **m_descSet, nullptr);
        cmdBuffer.pushConstants<float>(**m_pipelineLayout, vk::ShaderStageFlagBits::eFragment, 0, exposure);
        cmdBuffer.draw(3, 1, 0, 0);
        cmdBuffer.endRendering();
    }

    void HDRTarget::destroy(VmaAllocator allocator)
    {
        m_pipeline.reset();
        m_pipelineLayout.reset();
        m_descSet.reset();
        m_descPool.reset();
        m_descLayout.reset();
        sampler.reset();
        colorImageView.reset();
        if (colorImage != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, colorImage, colorAllocation);
            colorImage = VK_NULL_HANDLE;
            colorAllocation = nullptr;
        }
    }
}