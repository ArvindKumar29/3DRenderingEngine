#include "IBL.h"
#include "../Texture.h"
#include "../../Vulkan/Device.h"
#include "../../Vulkan/Window.h"

#include <array>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

namespace VKRENDERER
{
    namespace
    {
        std::vector<char> readSpvFile(const std::string& path)
        {
            std::ifstream file(path, std::ios::ate | std::ios::binary);
            if (!file.is_open())
                throw std::runtime_error("Failed to open SPIR-V file: " + path);

            size_t fileSize = static_cast<size_t>(file.tellg());
            std::vector<char> buffer(fileSize);
            file.seekg(0);
            file.read(buffer.data(), static_cast<std::streamsize>(fileSize));
            file.close();
            return buffer;
        }

        // Unit cube vertices (36 vertices) for rendering inside out from origin
        const std::array<glm::vec3, 36> kCubeVerts = {
            // +X
            glm::vec3(1, -1, -1), glm::vec3(1, -1,  1), glm::vec3(1,  1,  1),
            glm::vec3(1,  1,  1), glm::vec3(1,  1, -1), glm::vec3(1, -1, -1),
            // -X
            glm::vec3(-1, -1,  1), glm::vec3(-1, -1, -1), glm::vec3(-1,  1, -1),
            glm::vec3(-1,  1, -1), glm::vec3(-1,  1,  1), glm::vec3(-1, -1,  1),
            // +Y
            glm::vec3(-1,  1, -1), glm::vec3(1,  1, -1), glm::vec3(1,  1,  1),
            glm::vec3(1,  1,  1), glm::vec3(-1,  1,  1), glm::vec3(-1,  1, -1),
            // -Y
            glm::vec3(-1, -1,  1), glm::vec3(1, -1,  1), glm::vec3(1, -1, -1),
            glm::vec3(1, -1, -1), glm::vec3(-1, -1, -1), glm::vec3(-1, -1,  1),
            // +Z
            glm::vec3(-1, -1,  1), glm::vec3(1, -1,  1), glm::vec3(1,  1,  1),
            glm::vec3(1,  1,  1), glm::vec3(-1,  1,  1), glm::vec3(-1, -1,  1),
            // -Z
            glm::vec3(1, -1, -1), glm::vec3(-1, -1, -1), glm::vec3(-1,  1, -1),
            glm::vec3(-1,  1, -1), glm::vec3(1,  1, -1), glm::vec3(1, -1, -1),
        };
    }

    void IBL::initFromEquirectangular(
        const std::string& hdrPath,
        Device& device,
        vk::raii::CommandBuffer& cmdBuffer,
        Window& window,
        VmaAllocator allocator,
        const std::string& vertSpvPath,
        const std::string& fragSpvPath,
        uint32_t cubemapSize)
    {
        m_cubemapSize = cubemapSize;

        // 1. Load equirectangular .hdr float texture
        Texture hdrEquirect;
        hdrEquirect.loadHDRFromFile(hdrPath.c_str(), device, cmdBuffer, window, allocator);

        // 2. Create 6-layer cubemap image (VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT)
        vk::ImageCreateInfo cubeImgInfo = vk::ImageCreateInfo()
            .setFlags(vk::ImageCreateFlagBits::eCubeCompatible)
            .setImageType(vk::ImageType::e2D)
            .setFormat(m_cubemapFormat)
            .setExtent(vk::Extent3D(m_cubemapSize, m_cubemapSize, 1))
            .setMipLevels(1)
            .setArrayLayers(6)
            .setSamples(vk::SampleCountFlagBits::e1)
            .setTiling(vk::ImageTiling::eOptimal)
            .setUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo cubeAllocInfo{};
        cubeAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        vmaCreateImage(
            allocator,
            reinterpret_cast<const VkImageCreateInfo*>(&cubeImgInfo),
            &cubeAllocInfo,
            &envCubemapImage,
            &envCubemapAllocation,
            nullptr);

        // 3. Create vertex buffer for unit cube
        vk::DeviceSize vbSize = sizeof(glm::vec3) * kCubeVerts.size();
        vk::BufferCreateInfo vbInfo = vk::BufferCreateInfo()
            .setSize(vbSize)
            .setUsage(vk::BufferUsageFlagBits::eVertexBuffer)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo vbAllocInfo{};
        vbAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        vbAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VkBuffer rawCubeVb = VK_NULL_HANDLE;
        VmaAllocation rawCubeVbAlloc = nullptr;
        VmaAllocationInfo vbMapped{};
        vmaCreateBuffer(
            allocator,
            reinterpret_cast<const VkBufferCreateInfo*>(&vbInfo),
            &vbAllocInfo,
            &rawCubeVb,
            &rawCubeVbAlloc,
            &vbMapped);
        memcpy(vbMapped.pMappedData, kCubeVerts.data(), static_cast<size_t>(vbSize));

        // 4. Descriptor set layout & pool for equirectMap (binding = 0)
        vk::DescriptorSetLayoutBinding binding = vk::DescriptorSetLayoutBinding()
            .setBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1)
            .setStageFlags(vk::ShaderStageFlagBits::eFragment);

        vk::DescriptorSetLayoutCreateInfo dslInfo = vk::DescriptorSetLayoutCreateInfo()
            .setBindings(binding);
        vk::raii::DescriptorSetLayout dsl(device.logicalDevice, dslInfo);

        vk::DescriptorPoolSize poolSize = vk::DescriptorPoolSize()
            .setType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1);
        vk::DescriptorPoolCreateInfo poolInfo = vk::DescriptorPoolCreateInfo()
            .setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
            .setMaxSets(1)
            .setPoolSizes(poolSize);
        vk::raii::DescriptorPool pool(device.logicalDevice, poolInfo);

        vk::DescriptorSetAllocateInfo allocInfo = vk::DescriptorSetAllocateInfo()
            .setDescriptorPool(*pool)
            .setSetLayouts(*dsl);
        vk::raii::DescriptorSets descSets(device.logicalDevice, allocInfo);

        vk::DescriptorImageInfo descImgInfo = vk::DescriptorImageInfo()
            .setSampler(*hdrEquirect.sampler)
            .setImageView(*hdrEquirect.imageView)
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

        vk::WriteDescriptorSet writeDesc = vk::WriteDescriptorSet()
            .setDstSet(*descSets[0])
            .setDstBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(descImgInfo);
        device.logicalDevice.updateDescriptorSets(writeDesc, nullptr);

        // 5. Push constant (mat4 viewProj = 64 bytes) & Graphics Pipeline
        vk::PushConstantRange pcRange = vk::PushConstantRange()
            .setStageFlags(vk::ShaderStageFlagBits::eVertex)
            .setOffset(0)
            .setSize(sizeof(glm::mat4));

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setSetLayouts(*dsl)
            .setPushConstantRanges(pcRange);
        vk::raii::PipelineLayout pipelineLayout(device.logicalDevice, plInfo);

        auto vertCode = readSpvFile(vertSpvPath);
        auto fragCode = readSpvFile(fragSpvPath);

        vk::ShaderModuleCreateInfo vertSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(vertCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(vertCode.data()));
        vk::raii::ShaderModule vertModule(device.logicalDevice, vertSmInfo);

        vk::ShaderModuleCreateInfo fragSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(fragCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(fragCode.data()));
        vk::raii::ShaderModule fragModule(device.logicalDevice, fragSmInfo);

        std::array<vk::PipelineShaderStageCreateInfo, 2> stages = {
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eVertex)
                .setModule(*vertModule)
                .setPName("main"),
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eFragment)
                .setModule(*fragModule)
                .setPName("main")
        };

        vk::VertexInputBindingDescription vbBinding = vk::VertexInputBindingDescription()
            .setBinding(0)
            .setStride(sizeof(glm::vec3))
            .setInputRate(vk::VertexInputRate::eVertex);

        vk::VertexInputAttributeDescription posAttr = vk::VertexInputAttributeDescription()
            .setLocation(0)
            .setBinding(0)
            .setFormat(vk::Format::eR32G32B32Sfloat)
            .setOffset(0);

        vk::PipelineVertexInputStateCreateInfo vertexInput = vk::PipelineVertexInputStateCreateInfo()
            .setVertexBindingDescriptions(vbBinding)
            .setVertexAttributeDescriptions(posAttr);

        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList);

        vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(m_cubemapSize), static_cast<float>(m_cubemapSize), 0.0f, 1.0f);
        vk::Rect2D scissor(vk::Offset2D(0, 0), vk::Extent2D(m_cubemapSize, m_cubemapSize));
        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewports(viewport)
            .setScissors(scissor);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setPolygonMode(vk::PolygonMode::eFill)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eCounterClockwise)
            .setLineWidth(1.0f);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setRasterizationSamples(vk::SampleCountFlagBits::e1);

        vk::PipelineColorBlendAttachmentState blendAttachment = vk::PipelineColorBlendAttachmentState()
            .setColorWriteMask(
                vk::ColorComponentFlagBits::eR |
                vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB |
                vk::ColorComponentFlagBits::eA);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setAttachments(blendAttachment);

        vk::PipelineRenderingCreateInfo renderingCreateInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentFormats(m_cubemapFormat);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingCreateInfo)
            .setStages(stages)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPMultisampleState(&multisample)
            .setPColorBlendState(&colorBlend)
            .setLayout(*pipelineLayout);

        vk::raii::Pipeline pipeline(device.logicalDevice, nullptr, pipeInfo);

        // 6. Capture 6 cube faces
        glm::mat4 captureProj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
        captureProj[1][1] *= -1.0f; // Vulkan clip-space Y flip

        const std::array<glm::mat4, 6> captureViews = {
            glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)), // +X
            glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)), // -X
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)), // +Y
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)), // -Y
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)), // +Z
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f)), // -Z
        };

        vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
            .setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
        cmdBuffer.begin(beginInfo);

        // Transition all 6 layers to eColorAttachmentOptimal
        vk::ImageMemoryBarrier2 toAttach = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eTopOfPipe)
            .setSrcAccessMask(vk::AccessFlags2{})
            .setDstStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setDstAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setOldLayout(vk::ImageLayout::eUndefined)
            .setNewLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setImage(envCubemapImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6));

        vk::DependencyInfo depToAttach = vk::DependencyInfo()
            .setImageMemoryBarriers(toAttach);
        cmdBuffer.pipelineBarrier2(depToAttach);

        for (uint32_t face = 0; face < 6; ++face)
        {
            vk::ImageViewCreateInfo faceViewInfo = vk::ImageViewCreateInfo()
                .setImage(envCubemapImage)
                .setViewType(vk::ImageViewType::e2D)
                .setFormat(m_cubemapFormat)
                .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, face, 1));
            vk::raii::ImageView faceView(device.logicalDevice, faceViewInfo);

            vk::RenderingAttachmentInfo colorAttach = vk::RenderingAttachmentInfo()
                .setImageView(*faceView)
                .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
                .setLoadOp(vk::AttachmentLoadOp::eClear)
                .setStoreOp(vk::AttachmentStoreOp::eStore)
                .setClearValue(vk::ClearColorValue(std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}));

            vk::RenderingInfo renderInfo = vk::RenderingInfo()
                .setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), vk::Extent2D(m_cubemapSize, m_cubemapSize)))
                .setLayerCount(1)
                .setColorAttachments(colorAttach);

            cmdBuffer.beginRendering(renderInfo);
            cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);
            cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout, 0, *descSets[0], nullptr);
            cmdBuffer.bindVertexBuffers(0, vk::Buffer(rawCubeVb), vk::DeviceSize{ 0 });

            glm::mat4 viewProj = captureProj * captureViews[face];
            cmdBuffer.pushConstants<glm::mat4>(*pipelineLayout, vk::ShaderStageFlagBits::eVertex, 0, viewProj);
            cmdBuffer.draw(static_cast<uint32_t>(kCubeVerts.size()), 1, 0, 0);
            cmdBuffer.endRendering();
        }

        // Transition all 6 layers to eShaderReadOnlyOptimal
        vk::ImageMemoryBarrier2 toShaderRead = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setSrcAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setDstStageMask(vk::PipelineStageFlagBits2::eFragmentShader)
            .setDstAccessMask(vk::AccessFlagBits2::eShaderRead)
            .setOldLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
            .setImage(envCubemapImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6));

        vk::DependencyInfo depToShaderRead = vk::DependencyInfo()
            .setImageMemoryBarriers(toShaderRead);
        cmdBuffer.pipelineBarrier2(depToShaderRead);

        cmdBuffer.end();

        vk::SubmitInfo submitInfo = vk::SubmitInfo()
            .setCommandBuffers(*cmdBuffer);
        device.graphicsQueue.submit(submitInfo);
        device.graphicsQueue.waitIdle();

        vmaDestroyBuffer(allocator, rawCubeVb, rawCubeVbAlloc);

        // 7. Create final Cubemap ImageView & Sampler
        vk::ImageViewCreateInfo cubeViewInfo = vk::ImageViewCreateInfo()
            .setImage(envCubemapImage)
            .setViewType(vk::ImageViewType::eCube)
            .setFormat(m_cubemapFormat)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6));
        envCubemapView.emplace(device.logicalDevice, cubeViewInfo);

        vk::SamplerCreateInfo cubeSamplerInfo = vk::SamplerCreateInfo()
            .setMagFilter(vk::Filter::eLinear)
            .setMinFilter(vk::Filter::eLinear)
            .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
            .setMipmapMode(vk::SamplerMipmapMode::eLinear);
        envCubemapSampler.emplace(device.logicalDevice, cubeSamplerInfo);

		// 8. Cleanup temporary resources
        hdrEquirect.imageView = nullptr;
        hdrEquirect.sampler = nullptr;
        if (hdrEquirect.image != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, hdrEquirect.image, hdrEquirect.allocation);
            hdrEquirect.image = VK_NULL_HANDLE;
            hdrEquirect.allocation = nullptr;
        }
    }

    void IBL::destroy(VmaAllocator allocator)
    {
        irradianceSampler.reset();
        irradianceView.reset();
        if (irradianceImage != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, irradianceImage, irradianceAllocation);
            irradianceImage = VK_NULL_HANDLE;
            irradianceAllocation = nullptr;
        }

        prefilterSampler.reset();
        prefilterView.reset();
        if (prefilterImage != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, prefilterImage, prefilterAllocation);
            prefilterImage = VK_NULL_HANDLE;
            prefilterAllocation = nullptr;
        }

        brdfLutSampler.reset();
        brdfLutView.reset();
        if (brdfLutImage != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, brdfLutImage, brdfLutAllocation);
            brdfLutImage = VK_NULL_HANDLE;
            brdfLutAllocation = nullptr;
        }

        envCubemapSampler.reset();
        envCubemapView.reset();
        if (envCubemapImage != VK_NULL_HANDLE)
        {
            vmaDestroyImage(allocator, envCubemapImage, envCubemapAllocation);
            envCubemapImage = VK_NULL_HANDLE;
            envCubemapAllocation = nullptr;
        }

        m_skyboxPipeline.reset();
        m_skyboxPipelineLayout.reset();
        m_skyboxDescSet.reset();
        m_skyboxPool.reset();
        m_skyboxDsl.reset();
        if (m_skyboxVb != VK_NULL_HANDLE)
        {
            vmaDestroyBuffer(allocator, m_skyboxVb, m_skyboxVbAlloc);
            m_skyboxVb = VK_NULL_HANDLE;
            m_skyboxVbAlloc = nullptr;
        }

    }

    void IBL::initSkybox(
        Device& device,
        VmaAllocator allocator,
        vk::Format colorFormat,
        vk::Format depthFormat,
        const std::string& vertSpvPath,
        const std::string& fragSpvPath)
    {
        if (!envCubemapView.has_value() || !envCubemapSampler.has_value())
            throw std::runtime_error("initSkybox called before initFromEquirectangular!");

        // 1. Cube vertex buffer
        vk::DeviceSize vbSize = sizeof(glm::vec3) * kCubeVerts.size();
        vk::BufferCreateInfo vbInfo = vk::BufferCreateInfo()
            .setSize(vbSize)
            .setUsage(vk::BufferUsageFlagBits::eVertexBuffer)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo vbAllocInfo{};
        vbAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        vbAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo vbMapped{};
        vmaCreateBuffer(
            allocator,
            reinterpret_cast<const VkBufferCreateInfo*>(&vbInfo),
            &vbAllocInfo,
            &m_skyboxVb,
            &m_skyboxVbAlloc,
            &vbMapped);
        memcpy(vbMapped.pMappedData, kCubeVerts.data(), static_cast<size_t>(vbSize));

        // 2. Descriptor set (binding = 0 -> samplerCube)
        vk::DescriptorSetLayoutBinding binding = vk::DescriptorSetLayoutBinding()
            .setBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1)
            .setStageFlags(vk::ShaderStageFlagBits::eFragment);

        vk::DescriptorSetLayoutCreateInfo dslInfo = vk::DescriptorSetLayoutCreateInfo()
            .setBindings(binding);
        m_skyboxDsl.emplace(device.logicalDevice, dslInfo);

        vk::DescriptorPoolSize poolSize = vk::DescriptorPoolSize()
            .setType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1);
        vk::DescriptorPoolCreateInfo poolInfo = vk::DescriptorPoolCreateInfo()
            .setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
            .setMaxSets(1)
            .setPoolSizes(poolSize);
        m_skyboxPool.emplace(device.logicalDevice, poolInfo);

        vk::DescriptorSetAllocateInfo allocInfo = vk::DescriptorSetAllocateInfo()
            .setDescriptorPool(**m_skyboxPool)
            .setSetLayouts(**m_skyboxDsl);
        vk::raii::DescriptorSets sets(device.logicalDevice, allocInfo);
        m_skyboxDescSet.emplace(std::move(sets[0]));

        vk::DescriptorImageInfo imgInfo = vk::DescriptorImageInfo()
            .setSampler(**envCubemapSampler)
            .setImageView(**envCubemapView)
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

        vk::WriteDescriptorSet writeDesc = vk::WriteDescriptorSet()
            .setDstSet(**m_skyboxDescSet)
            .setDstBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(imgInfo);
        device.logicalDevice.updateDescriptorSets(writeDesc, nullptr);

        // 3. Pipeline layout & graphics pipeline
        vk::PushConstantRange pcRange = vk::PushConstantRange()
            .setStageFlags(vk::ShaderStageFlagBits::eVertex)
            .setOffset(0)
            .setSize(sizeof(glm::mat4));

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setSetLayouts(**m_skyboxDsl)
            .setPushConstantRanges(pcRange);
        m_skyboxPipelineLayout.emplace(device.logicalDevice, plInfo);

        auto vertCode = readSpvFile(vertSpvPath);
        auto fragCode = readSpvFile(fragSpvPath);

        vk::ShaderModuleCreateInfo vertSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(vertCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(vertCode.data()));
        vk::raii::ShaderModule vertModule(device.logicalDevice, vertSmInfo);

        vk::ShaderModuleCreateInfo fragSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(fragCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(fragCode.data()));
        vk::raii::ShaderModule fragModule(device.logicalDevice, fragSmInfo);

        std::array<vk::PipelineShaderStageCreateInfo, 2> stages = {
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eVertex)
                .setModule(*vertModule)
                .setPName("main"),
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eFragment)
                .setModule(*fragModule)
                .setPName("main")
        };

        vk::VertexInputBindingDescription vbBinding = vk::VertexInputBindingDescription()
            .setBinding(0)
            .setStride(sizeof(glm::vec3))
            .setInputRate(vk::VertexInputRate::eVertex);

        vk::VertexInputAttributeDescription posAttr = vk::VertexInputAttributeDescription()
            .setLocation(0)
            .setBinding(0)
            .setFormat(vk::Format::eR32G32B32Sfloat)
            .setOffset(0);

        vk::PipelineVertexInputStateCreateInfo vertexInput = vk::PipelineVertexInputStateCreateInfo()
            .setVertexBindingDescriptions(vbBinding)
            .setVertexAttributeDescriptions(posAttr);

        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList);

        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewportCount(1)
            .setScissorCount(1);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setPolygonMode(vk::PolygonMode::eFill)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eCounterClockwise)
            .setLineWidth(1.0f);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setRasterizationSamples(vk::SampleCountFlagBits::e4);

        vk::PipelineDepthStencilStateCreateInfo depthStencil = vk::PipelineDepthStencilStateCreateInfo()
            .setDepthTestEnable(VK_FALSE)
            .setDepthWriteEnable(VK_FALSE)
            .setDepthCompareOp(vk::CompareOp::eLessOrEqual);

        vk::PipelineColorBlendAttachmentState blendAttachment = vk::PipelineColorBlendAttachmentState()
            .setColorWriteMask(
                vk::ColorComponentFlagBits::eR |
                vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB |
                vk::ColorComponentFlagBits::eA);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setAttachments(blendAttachment);

        std::array<vk::DynamicState, 2> dynamicStates = {
            vk::DynamicState::eViewport,
            vk::DynamicState::eScissor
        };
        vk::PipelineDynamicStateCreateInfo dynamicState = vk::PipelineDynamicStateCreateInfo()
            .setDynamicStates(dynamicStates);

        vk::PipelineRenderingCreateInfo renderingCreateInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentFormats(colorFormat)
            .setDepthAttachmentFormat(depthFormat);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingCreateInfo)
            .setStages(stages)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPMultisampleState(&multisample)
            .setPDepthStencilState(&depthStencil)
            .setPColorBlendState(&colorBlend)
            .setPDynamicState(&dynamicState)
            .setLayout(**m_skyboxPipelineLayout);

        m_skyboxPipeline.emplace(device.logicalDevice, nullptr, pipeInfo);
    }

    void IBL::renderSkybox(
        vk::raii::CommandBuffer& cmdBuffer,
        const glm::mat4& view,
        const glm::mat4& proj) const
    {
        if (!m_skyboxPipeline.has_value() || m_skyboxVb == VK_NULL_HANDLE)
            return;

        // Translation remove karke sirf rotation rakhte hain
        glm::mat4 rotView = glm::mat4(glm::mat3(view));
        glm::mat4 viewProj = proj * rotView;

        cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, **m_skyboxPipeline);
        cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, **m_skyboxPipelineLayout, 0, **m_skyboxDescSet, nullptr);
        cmdBuffer.bindVertexBuffers(0, vk::Buffer(m_skyboxVb), vk::DeviceSize{ 0 });
        cmdBuffer.pushConstants<glm::mat4>(**m_skyboxPipelineLayout, vk::ShaderStageFlagBits::eVertex, 0, viewProj);
        cmdBuffer.draw(static_cast<uint32_t>(kCubeVerts.size()), 1, 0, 0);
    }

    void IBL::initIrradiance(Device& device, vk::raii::CommandBuffer& cmdBuffer, VmaAllocator allocator, const std::string& vertSpvPath, const std::string& fragSpvPath, uint32_t irradianceSize)
    {
        if (!envCubemapView.has_value() || !envCubemapSampler.has_value())
            throw std::runtime_error("initIrradiance called before initFromEquirectangular!");

        m_irradianceSize = irradianceSize;

        // 1. Create 6-layer irradiance cubemap image (32x32 default)
        vk::ImageCreateInfo irrImgInfo = vk::ImageCreateInfo()
            .setFlags(vk::ImageCreateFlagBits::eCubeCompatible)
            .setImageType(vk::ImageType::e2D)
            .setFormat(m_cubemapFormat)
            .setExtent(vk::Extent3D(m_irradianceSize, m_irradianceSize, 1))
            .setMipLevels(1)
            .setArrayLayers(6)
            .setSamples(vk::SampleCountFlagBits::e1)
            .setTiling(vk::ImageTiling::eOptimal)
            .setUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo irrAllocInfo{};
        irrAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        vmaCreateImage(
            allocator,
            reinterpret_cast<const VkImageCreateInfo*>(&irrImgInfo),
            &irrAllocInfo,
            &irradianceImage,
            &irradianceAllocation,
            nullptr);

        // 2. Cube vertex buffer
        vk::DeviceSize vbSize = sizeof(glm::vec3) * kCubeVerts.size();
        vk::BufferCreateInfo vbInfo = vk::BufferCreateInfo()
            .setSize(vbSize)
            .setUsage(vk::BufferUsageFlagBits::eVertexBuffer)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo vbAllocInfo{};
        vbAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        vbAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VkBuffer rawCubeVb = VK_NULL_HANDLE;
        VmaAllocation rawCubeVbAlloc = nullptr;
        VmaAllocationInfo vbMapped{};
        vmaCreateBuffer(
            allocator,
            reinterpret_cast<const VkBufferCreateInfo*>(&vbInfo),
            &vbAllocInfo,
            &rawCubeVb,
            &rawCubeVbAlloc,
            &vbMapped);
        memcpy(vbMapped.pMappedData, kCubeVerts.data(), static_cast<size_t>(vbSize));

        // 3. Descriptor set (binding = 0 -> envCubemap samplerCube)
        vk::DescriptorSetLayoutBinding binding = vk::DescriptorSetLayoutBinding()
            .setBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1)
            .setStageFlags(vk::ShaderStageFlagBits::eFragment);

        vk::DescriptorSetLayoutCreateInfo dslInfo = vk::DescriptorSetLayoutCreateInfo()
            .setBindings(binding);
        vk::raii::DescriptorSetLayout dsl(device.logicalDevice, dslInfo);

        vk::DescriptorPoolSize poolSize = vk::DescriptorPoolSize()
            .setType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1);
        vk::DescriptorPoolCreateInfo poolInfo = vk::DescriptorPoolCreateInfo()
            .setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
            .setMaxSets(1)
            .setPoolSizes(poolSize);
        vk::raii::DescriptorPool pool(device.logicalDevice, poolInfo);

        vk::DescriptorSetAllocateInfo allocInfo = vk::DescriptorSetAllocateInfo()
            .setDescriptorPool(*pool)
            .setSetLayouts(*dsl);
        vk::raii::DescriptorSets descSets(device.logicalDevice, allocInfo);

        vk::DescriptorImageInfo descImgInfo = vk::DescriptorImageInfo()
            .setSampler(**envCubemapSampler)
            .setImageView(**envCubemapView)
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

        vk::WriteDescriptorSet writeDesc = vk::WriteDescriptorSet()
            .setDstSet(*descSets[0])
            .setDstBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(descImgInfo);
        device.logicalDevice.updateDescriptorSets(writeDesc, nullptr);

        // 4. Push constant + Pipeline
        vk::PushConstantRange pcRange = vk::PushConstantRange()
            .setStageFlags(vk::ShaderStageFlagBits::eVertex)
            .setOffset(0)
            .setSize(sizeof(glm::mat4));

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setSetLayouts(*dsl)
            .setPushConstantRanges(pcRange);
        vk::raii::PipelineLayout pipelineLayout(device.logicalDevice, plInfo);

        auto vertCode = readSpvFile(vertSpvPath);
        auto fragCode = readSpvFile(fragSpvPath);

        vk::ShaderModuleCreateInfo vertSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(vertCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(vertCode.data()));
        vk::raii::ShaderModule vertModule(device.logicalDevice, vertSmInfo);

        vk::ShaderModuleCreateInfo fragSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(fragCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(fragCode.data()));
        vk::raii::ShaderModule fragModule(device.logicalDevice, fragSmInfo);

        std::array<vk::PipelineShaderStageCreateInfo, 2> stages = {
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eVertex)
                .setModule(*vertModule)
                .setPName("main"),
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eFragment)
                .setModule(*fragModule)
                .setPName("main")
        };

        vk::VertexInputBindingDescription vbBinding = vk::VertexInputBindingDescription()
            .setBinding(0)
            .setStride(sizeof(glm::vec3))
            .setInputRate(vk::VertexInputRate::eVertex);

        vk::VertexInputAttributeDescription posAttr = vk::VertexInputAttributeDescription()
            .setLocation(0)
            .setBinding(0)
            .setFormat(vk::Format::eR32G32B32Sfloat)
            .setOffset(0);

        vk::PipelineVertexInputStateCreateInfo vertexInput = vk::PipelineVertexInputStateCreateInfo()
            .setVertexBindingDescriptions(vbBinding)
            .setVertexAttributeDescriptions(posAttr);

        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList);

        vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(m_irradianceSize), static_cast<float>(m_irradianceSize), 0.0f, 1.0f);
        vk::Rect2D scissor(vk::Offset2D(0, 0), vk::Extent2D(m_irradianceSize, m_irradianceSize));
        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewports(viewport)
            .setScissors(scissor);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setPolygonMode(vk::PolygonMode::eFill)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eCounterClockwise)
            .setLineWidth(1.0f);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setRasterizationSamples(vk::SampleCountFlagBits::e1);

        vk::PipelineColorBlendAttachmentState blendAttachment = vk::PipelineColorBlendAttachmentState()
            .setColorWriteMask(
                vk::ColorComponentFlagBits::eR |
                vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB |
                vk::ColorComponentFlagBits::eA);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setAttachments(blendAttachment);

        vk::PipelineRenderingCreateInfo renderingCreateInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentFormats(m_cubemapFormat);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingCreateInfo)
            .setStages(stages)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPMultisampleState(&multisample)
            .setPColorBlendState(&colorBlend)
            .setLayout(*pipelineLayout);

        vk::raii::Pipeline pipeline(device.logicalDevice, nullptr, pipeInfo);

        // 5. Render 6 irradiance faces
        glm::mat4 captureProj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
        captureProj[1][1] *= -1.0f;

        const std::array<glm::mat4, 6> captureViews = {
            glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        };

        vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
            .setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
        cmdBuffer.begin(beginInfo);

        vk::ImageMemoryBarrier2 toAttach = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eTopOfPipe)
            .setSrcAccessMask(vk::AccessFlags2{})
            .setDstStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setDstAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setOldLayout(vk::ImageLayout::eUndefined)
            .setNewLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setImage(irradianceImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6));

        cmdBuffer.pipelineBarrier2(vk::DependencyInfo().setImageMemoryBarriers(toAttach));

        for (uint32_t face = 0; face < 6; ++face)
        {
            vk::ImageViewCreateInfo faceViewInfo = vk::ImageViewCreateInfo()
                .setImage(irradianceImage)
                .setViewType(vk::ImageViewType::e2D)
                .setFormat(m_cubemapFormat)
                .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, face, 1));
            vk::raii::ImageView faceView(device.logicalDevice, faceViewInfo);

            vk::RenderingAttachmentInfo colorAttach = vk::RenderingAttachmentInfo()
                .setImageView(*faceView)
                .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
                .setLoadOp(vk::AttachmentLoadOp::eClear)
                .setStoreOp(vk::AttachmentStoreOp::eStore)
                .setClearValue(vk::ClearColorValue(std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}));

            vk::RenderingInfo renderInfo = vk::RenderingInfo()
                .setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), vk::Extent2D(m_irradianceSize, m_irradianceSize)))
                .setLayerCount(1)
                .setColorAttachments(colorAttach);

            cmdBuffer.beginRendering(renderInfo);
            cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);
            cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout, 0, *descSets[0], nullptr);
            cmdBuffer.bindVertexBuffers(0, vk::Buffer(rawCubeVb), vk::DeviceSize{ 0 });

            glm::mat4 viewProj = captureProj * captureViews[face];
            cmdBuffer.pushConstants<glm::mat4>(*pipelineLayout, vk::ShaderStageFlagBits::eVertex, 0, viewProj);
            cmdBuffer.draw(static_cast<uint32_t>(kCubeVerts.size()), 1, 0, 0);
            cmdBuffer.endRendering();
        }

        vk::ImageMemoryBarrier2 toShaderRead = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setSrcAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setDstStageMask(vk::PipelineStageFlagBits2::eFragmentShader)
            .setDstAccessMask(vk::AccessFlagBits2::eShaderRead)
            .setOldLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
            .setImage(irradianceImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6));

        cmdBuffer.pipelineBarrier2(vk::DependencyInfo().setImageMemoryBarriers(toShaderRead));

        cmdBuffer.end();

        vk::SubmitInfo submitInfo = vk::SubmitInfo()
            .setCommandBuffers(*cmdBuffer);
        device.graphicsQueue.submit(submitInfo);
        device.graphicsQueue.waitIdle();

        vmaDestroyBuffer(allocator, rawCubeVb, rawCubeVbAlloc);

        // 6. Create irradiance cubemap ImageView & Sampler
        vk::ImageViewCreateInfo irrViewInfo = vk::ImageViewCreateInfo()
            .setImage(irradianceImage)
            .setViewType(vk::ImageViewType::eCube)
            .setFormat(m_cubemapFormat)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6));
        irradianceView.emplace(device.logicalDevice, irrViewInfo);

        vk::SamplerCreateInfo irrSamplerInfo = vk::SamplerCreateInfo()
            .setMagFilter(vk::Filter::eLinear)
            .setMinFilter(vk::Filter::eLinear)
            .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
            .setMipmapMode(vk::SamplerMipmapMode::eLinear);
        irradianceSampler.emplace(device.logicalDevice, irrSamplerInfo);
    }

    void IBL::initPrefilter(
        Device& device,
        vk::raii::CommandBuffer& cmdBuffer,
        VmaAllocator allocator,
        const std::string& vertSpvPath,
        const std::string& fragSpvPath,
        uint32_t prefilterSize,
        uint32_t mipLevels)
    {
        if (!envCubemapView.has_value() || !envCubemapSampler.has_value())
            throw std::runtime_error("initPrefilter called before initFromEquirectangular!");

        prefilterMipLevels = mipLevels;

        // 1. Create mipmapped 6-layer prefilter cubemap image
        vk::ImageCreateInfo prefImgInfo = vk::ImageCreateInfo()
            .setFlags(vk::ImageCreateFlagBits::eCubeCompatible)
            .setImageType(vk::ImageType::e2D)
            .setFormat(m_cubemapFormat)
            .setExtent(vk::Extent3D(prefilterSize, prefilterSize, 1))
            .setMipLevels(prefilterMipLevels)
            .setArrayLayers(6)
            .setSamples(vk::SampleCountFlagBits::e1)
            .setTiling(vk::ImageTiling::eOptimal)
            .setUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo prefAllocInfo{};
        prefAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        vmaCreateImage(
            allocator,
            reinterpret_cast<const VkImageCreateInfo*>(&prefImgInfo),
            &prefAllocInfo,
            &prefilterImage,
            &prefilterAllocation,
            nullptr);

        // 2. Cube vertex buffer
        vk::DeviceSize vbSize = sizeof(glm::vec3) * kCubeVerts.size();
        vk::BufferCreateInfo vbInfo = vk::BufferCreateInfo()
            .setSize(vbSize)
            .setUsage(vk::BufferUsageFlagBits::eVertexBuffer)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo vbAllocInfo{};
        vbAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        vbAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VkBuffer rawCubeVb = VK_NULL_HANDLE;
        VmaAllocation rawCubeVbAlloc = nullptr;
        VmaAllocationInfo vbMapped{};
        vmaCreateBuffer(
            allocator,
            reinterpret_cast<const VkBufferCreateInfo*>(&vbInfo),
            &vbAllocInfo,
            &rawCubeVb,
            &rawCubeVbAlloc,
            &vbMapped);
        memcpy(vbMapped.pMappedData, kCubeVerts.data(), static_cast<size_t>(vbSize));

        // 3. Descriptor set (binding = 0 -> envCubemap)
        vk::DescriptorSetLayoutBinding binding = vk::DescriptorSetLayoutBinding()
            .setBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1)
            .setStageFlags(vk::ShaderStageFlagBits::eFragment);

        vk::DescriptorSetLayoutCreateInfo dslInfo = vk::DescriptorSetLayoutCreateInfo()
            .setBindings(binding);
        vk::raii::DescriptorSetLayout dsl(device.logicalDevice, dslInfo);

        vk::DescriptorPoolSize poolSize = vk::DescriptorPoolSize()
            .setType(vk::DescriptorType::eCombinedImageSampler)
            .setDescriptorCount(1);
        vk::DescriptorPoolCreateInfo poolInfo = vk::DescriptorPoolCreateInfo()
            .setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
            .setMaxSets(1)
            .setPoolSizes(poolSize);
        vk::raii::DescriptorPool pool(device.logicalDevice, poolInfo);

        vk::DescriptorSetAllocateInfo allocInfo = vk::DescriptorSetAllocateInfo()
            .setDescriptorPool(*pool)
            .setSetLayouts(*dsl);
        vk::raii::DescriptorSets descSets(device.logicalDevice, allocInfo);

        vk::DescriptorImageInfo descImgInfo = vk::DescriptorImageInfo()
            .setSampler(**envCubemapSampler)
            .setImageView(**envCubemapView)
            .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

        vk::WriteDescriptorSet writeDesc = vk::WriteDescriptorSet()
            .setDstSet(*descSets[0])
            .setDstBinding(0)
            .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
            .setImageInfo(descImgInfo);
        device.logicalDevice.updateDescriptorSets(writeDesc, nullptr);

        // 4. Push constants: mat4 viewProj (offset 0, vertex) + float roughness (offset 64, fragment)
        std::array<vk::PushConstantRange, 2> pcRanges = {
            vk::PushConstantRange()
                .setStageFlags(vk::ShaderStageFlagBits::eVertex)
                .setOffset(0)
                .setSize(sizeof(glm::mat4)),
            vk::PushConstantRange()
                .setStageFlags(vk::ShaderStageFlagBits::eFragment)
                .setOffset(sizeof(glm::mat4))
                .setSize(sizeof(float))
        };

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setSetLayouts(*dsl)
            .setPushConstantRanges(pcRanges);
        vk::raii::PipelineLayout pipelineLayout(device.logicalDevice, plInfo);

        auto vertCode = readSpvFile(vertSpvPath);
        auto fragCode = readSpvFile(fragSpvPath);

        vk::ShaderModuleCreateInfo vertSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(vertCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(vertCode.data()));
        vk::raii::ShaderModule vertModule(device.logicalDevice, vertSmInfo);

        vk::ShaderModuleCreateInfo fragSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(fragCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(fragCode.data()));
        vk::raii::ShaderModule fragModule(device.logicalDevice, fragSmInfo);

        std::array<vk::PipelineShaderStageCreateInfo, 2> stages = {
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eVertex)
                .setModule(*vertModule)
                .setPName("main"),
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eFragment)
                .setModule(*fragModule)
                .setPName("main")
        };

        vk::VertexInputBindingDescription vbBinding = vk::VertexInputBindingDescription()
            .setBinding(0)
            .setStride(sizeof(glm::vec3))
            .setInputRate(vk::VertexInputRate::eVertex);

        vk::VertexInputAttributeDescription posAttr = vk::VertexInputAttributeDescription()
            .setLocation(0)
            .setBinding(0)
            .setFormat(vk::Format::eR32G32B32Sfloat)
            .setOffset(0);

        vk::PipelineVertexInputStateCreateInfo vertexInput = vk::PipelineVertexInputStateCreateInfo()
            .setVertexBindingDescriptions(vbBinding)
            .setVertexAttributeDescriptions(posAttr);

        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList);

        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewportCount(1)
            .setScissorCount(1);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setPolygonMode(vk::PolygonMode::eFill)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eCounterClockwise)
            .setLineWidth(1.0f);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setRasterizationSamples(vk::SampleCountFlagBits::e1);

        vk::PipelineColorBlendAttachmentState blendAttachment = vk::PipelineColorBlendAttachmentState()
            .setColorWriteMask(
                vk::ColorComponentFlagBits::eR |
                vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB |
                vk::ColorComponentFlagBits::eA);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setAttachments(blendAttachment);

        std::array<vk::DynamicState, 2> dynamicStates = {
            vk::DynamicState::eViewport,
            vk::DynamicState::eScissor
        };
        vk::PipelineDynamicStateCreateInfo dynamicState = vk::PipelineDynamicStateCreateInfo()
            .setDynamicStates(dynamicStates);

        vk::PipelineRenderingCreateInfo renderingCreateInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentFormats(m_cubemapFormat);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingCreateInfo)
            .setStages(stages)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPMultisampleState(&multisample)
            .setPColorBlendState(&colorBlend)
            .setPDynamicState(&dynamicState)
            .setLayout(*pipelineLayout);

        vk::raii::Pipeline pipeline(device.logicalDevice, nullptr, pipeInfo);

        // 5. Render all mip levels & 6 faces
        glm::mat4 captureProj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
        captureProj[1][1] *= -1.0f;

        const std::array<glm::mat4, 6> captureViews = {
            glm::lookAt(glm::vec3(0.0f), glm::vec3(1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
            glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        };

        vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
            .setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
        cmdBuffer.begin(beginInfo);

        vk::ImageMemoryBarrier2 toAttach = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eTopOfPipe)
            .setSrcAccessMask(vk::AccessFlags2{})
            .setDstStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setDstAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setOldLayout(vk::ImageLayout::eUndefined)
            .setNewLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setImage(prefilterImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, prefilterMipLevels, 0, 6));

        cmdBuffer.pipelineBarrier2(vk::DependencyInfo().setImageMemoryBarriers(toAttach));

        for (uint32_t mip = 0; mip < prefilterMipLevels; ++mip)
        {
            uint32_t mipWidth = std::max(1u, prefilterSize >> mip);
            uint32_t mipHeight = std::max(1u, prefilterSize >> mip);
            float roughness = (prefilterMipLevels > 1)
                ? static_cast<float>(mip) / static_cast<float>(prefilterMipLevels - 1)
                : 0.0f;

            for (uint32_t face = 0; face < 6; ++face)
            {
                vk::ImageViewCreateInfo faceViewInfo = vk::ImageViewCreateInfo()
                    .setImage(prefilterImage)
                    .setViewType(vk::ImageViewType::e2D)
                    .setFormat(m_cubemapFormat)
                    .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, mip, 1, face, 1));
                vk::raii::ImageView faceView(device.logicalDevice, faceViewInfo);

                vk::RenderingAttachmentInfo colorAttach = vk::RenderingAttachmentInfo()
                    .setImageView(*faceView)
                    .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
                    .setLoadOp(vk::AttachmentLoadOp::eClear)
                    .setStoreOp(vk::AttachmentStoreOp::eStore)
                    .setClearValue(vk::ClearColorValue(std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}));

                vk::RenderingInfo renderInfo = vk::RenderingInfo()
                    .setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), vk::Extent2D(mipWidth, mipHeight)))
                    .setLayerCount(1)
                    .setColorAttachments(colorAttach);

                cmdBuffer.beginRendering(renderInfo);
                cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);

                vk::Viewport vp(0.0f, 0.0f, static_cast<float>(mipWidth), static_cast<float>(mipHeight), 0.0f, 1.0f);
                vk::Rect2D sc(vk::Offset2D(0, 0), vk::Extent2D(mipWidth, mipHeight));
                cmdBuffer.setViewport(0, vp);
                cmdBuffer.setScissor(0, sc);

                cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout, 0, *descSets[0], nullptr);
                cmdBuffer.bindVertexBuffers(0, vk::Buffer(rawCubeVb), vk::DeviceSize{ 0 });

                glm::mat4 viewProj = captureProj * captureViews[face];
                cmdBuffer.pushConstants<glm::mat4>(*pipelineLayout, vk::ShaderStageFlagBits::eVertex, 0, viewProj);
                cmdBuffer.pushConstants<float>(*pipelineLayout, vk::ShaderStageFlagBits::eFragment, sizeof(glm::mat4), roughness);
                cmdBuffer.draw(static_cast<uint32_t>(kCubeVerts.size()), 1, 0, 0);
                cmdBuffer.endRendering();
            }
        }

        vk::ImageMemoryBarrier2 toShaderRead = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setSrcAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setDstStageMask(vk::PipelineStageFlagBits2::eFragmentShader)
            .setDstAccessMask(vk::AccessFlagBits2::eShaderRead)
            .setOldLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
            .setImage(prefilterImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, prefilterMipLevels, 0, 6));

        cmdBuffer.pipelineBarrier2(vk::DependencyInfo().setImageMemoryBarriers(toShaderRead));

        cmdBuffer.end();

        vk::SubmitInfo submitInfo = vk::SubmitInfo()
            .setCommandBuffers(*cmdBuffer);
        device.graphicsQueue.submit(submitInfo);
        device.graphicsQueue.waitIdle();

        vmaDestroyBuffer(allocator, rawCubeVb, rawCubeVbAlloc);

        // 6. Create prefilter cubemap ImageView (with all mips) & Sampler
        vk::ImageViewCreateInfo prefViewInfo = vk::ImageViewCreateInfo()
            .setImage(prefilterImage)
            .setViewType(vk::ImageViewType::eCube)
            .setFormat(m_cubemapFormat)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, prefilterMipLevels, 0, 6));
        prefilterView.emplace(device.logicalDevice, prefViewInfo);

        vk::SamplerCreateInfo prefSamplerInfo = vk::SamplerCreateInfo()
            .setMagFilter(vk::Filter::eLinear)
            .setMinFilter(vk::Filter::eLinear)
            .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
            .setMipmapMode(vk::SamplerMipmapMode::eLinear)
            .setMinLod(0.0f)
            .setMaxLod(static_cast<float>(prefilterMipLevels - 1));
        prefilterSampler.emplace(device.logicalDevice, prefSamplerInfo);
    }

    void IBL::initBrdfLut(
        Device& device,
        vk::raii::CommandBuffer& cmdBuffer,
        VmaAllocator allocator,
        const std::string& vertSpvPath,
        const std::string& fragSpvPath,
        uint32_t lutSize)
    {
        vk::Format lutFormat = vk::Format::eR16G16B16A16Sfloat;

        vk::ImageCreateInfo lutImgInfo = vk::ImageCreateInfo()
            .setImageType(vk::ImageType::e2D)
            .setFormat(lutFormat)
            .setExtent(vk::Extent3D(lutSize, lutSize, 1))
            .setMipLevels(1)
            .setArrayLayers(1)
            .setSamples(vk::SampleCountFlagBits::e1)
            .setTiling(vk::ImageTiling::eOptimal)
            .setUsage(vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled)
            .setSharingMode(vk::SharingMode::eExclusive);

        VmaAllocationCreateInfo lutAllocInfo{};
        lutAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

        vmaCreateImage(
            allocator,
            reinterpret_cast<const VkImageCreateInfo*>(&lutImgInfo),
            &lutAllocInfo,
            &brdfLutImage,
            &brdfLutAllocation,
            nullptr);

        vk::DescriptorSetLayoutCreateInfo dslInfo = vk::DescriptorSetLayoutCreateInfo();
        vk::raii::DescriptorSetLayout dsl(device.logicalDevice, dslInfo);

        vk::PipelineLayoutCreateInfo plInfo = vk::PipelineLayoutCreateInfo()
            .setSetLayouts(*dsl);
        vk::raii::PipelineLayout pipelineLayout(device.logicalDevice, plInfo);

        auto vertCode = readSpvFile(vertSpvPath);
        auto fragCode = readSpvFile(fragSpvPath);

        vk::ShaderModuleCreateInfo vertSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(vertCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(vertCode.data()));
        vk::raii::ShaderModule vertModule(device.logicalDevice, vertSmInfo);

        vk::ShaderModuleCreateInfo fragSmInfo = vk::ShaderModuleCreateInfo()
            .setCodeSize(fragCode.size())
            .setPCode(reinterpret_cast<const uint32_t*>(fragCode.data()));
        vk::raii::ShaderModule fragModule(device.logicalDevice, fragSmInfo);

        std::array<vk::PipelineShaderStageCreateInfo, 2> stages = {
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eVertex)
                .setModule(*vertModule)
                .setPName("main"),
            vk::PipelineShaderStageCreateInfo()
                .setStage(vk::ShaderStageFlagBits::eFragment)
                .setModule(*fragModule)
                .setPName("main")
        };

        vk::PipelineVertexInputStateCreateInfo vertexInput = vk::PipelineVertexInputStateCreateInfo();

        vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
            .setTopology(vk::PrimitiveTopology::eTriangleList);

        vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(lutSize), static_cast<float>(lutSize), 0.0f, 1.0f);
        vk::Rect2D scissor(vk::Offset2D(0, 0), vk::Extent2D(lutSize, lutSize));
        vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
            .setViewports(viewport)
            .setScissors(scissor);

        vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
            .setPolygonMode(vk::PolygonMode::eFill)
            .setCullMode(vk::CullModeFlagBits::eNone)
            .setFrontFace(vk::FrontFace::eCounterClockwise)
            .setLineWidth(1.0f);

        vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
            .setRasterizationSamples(vk::SampleCountFlagBits::e1);

        vk::PipelineColorBlendAttachmentState blendAttachment = vk::PipelineColorBlendAttachmentState()
            .setColorWriteMask(
                vk::ColorComponentFlagBits::eR |
                vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB |
                vk::ColorComponentFlagBits::eA);

        vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
            .setAttachments(blendAttachment);

        vk::PipelineRenderingCreateInfo renderingCreateInfo = vk::PipelineRenderingCreateInfo()
            .setColorAttachmentFormats(lutFormat);

        vk::GraphicsPipelineCreateInfo pipeInfo = vk::GraphicsPipelineCreateInfo()
            .setPNext(&renderingCreateInfo)
            .setStages(stages)
            .setPVertexInputState(&vertexInput)
            .setPInputAssemblyState(&inputAssembly)
            .setPViewportState(&viewportState)
            .setPRasterizationState(&rasterizer)
            .setPMultisampleState(&multisample)
            .setPColorBlendState(&colorBlend)
            .setLayout(*pipelineLayout);

        vk::raii::Pipeline pipeline(device.logicalDevice, nullptr, pipeInfo);

        vk::ImageViewCreateInfo lutViewInfo = vk::ImageViewCreateInfo()
            .setImage(brdfLutImage)
            .setViewType(vk::ImageViewType::e2D)
            .setFormat(lutFormat)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
        brdfLutView.emplace(device.logicalDevice, lutViewInfo);

        vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
            .setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
        cmdBuffer.begin(beginInfo);

        vk::ImageMemoryBarrier2 toAttach = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eTopOfPipe)
            .setSrcAccessMask(vk::AccessFlags2{})
            .setDstStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setDstAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setOldLayout(vk::ImageLayout::eUndefined)
            .setNewLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setImage(brdfLutImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));

        cmdBuffer.pipelineBarrier2(vk::DependencyInfo().setImageMemoryBarriers(toAttach));

        vk::RenderingAttachmentInfo colorAttach = vk::RenderingAttachmentInfo()
            .setImageView(**brdfLutView)
            .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setLoadOp(vk::AttachmentLoadOp::eClear)
            .setStoreOp(vk::AttachmentStoreOp::eStore)
            .setClearValue(vk::ClearColorValue(std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}));

        vk::RenderingInfo renderInfo = vk::RenderingInfo()
            .setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), vk::Extent2D(lutSize, lutSize)))
            .setLayerCount(1)
            .setColorAttachments(colorAttach);

        cmdBuffer.beginRendering(renderInfo);
        cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);
        cmdBuffer.draw(3, 1, 0, 0);
        cmdBuffer.endRendering();

        vk::ImageMemoryBarrier2 toShaderRead = vk::ImageMemoryBarrier2()
            .setSrcStageMask(vk::PipelineStageFlagBits2::eColorAttachmentOutput)
            .setSrcAccessMask(vk::AccessFlagBits2::eColorAttachmentWrite)
            .setDstStageMask(vk::PipelineStageFlagBits2::eFragmentShader)
            .setDstAccessMask(vk::AccessFlagBits2::eShaderRead)
            .setOldLayout(vk::ImageLayout::eColorAttachmentOptimal)
            .setNewLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
            .setImage(brdfLutImage)
            .setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));

        cmdBuffer.pipelineBarrier2(vk::DependencyInfo().setImageMemoryBarriers(toShaderRead));

        cmdBuffer.end();

        vk::SubmitInfo submitInfo = vk::SubmitInfo()
            .setCommandBuffers(*cmdBuffer);
        device.graphicsQueue.submit(submitInfo);
        device.graphicsQueue.waitIdle();

        vk::SamplerCreateInfo lutSamplerInfo = vk::SamplerCreateInfo()
            .setMagFilter(vk::Filter::eLinear)
            .setMinFilter(vk::Filter::eLinear)
            .setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
            .setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
            .setMipmapMode(vk::SamplerMipmapMode::eLinear);
        brdfLutSampler.emplace(device.logicalDevice, lutSamplerInfo);
    }
}