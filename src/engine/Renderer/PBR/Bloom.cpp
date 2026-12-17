#include "Bloom.h"
#include <fstream>
#include <stdexcept>
#include <algorithm>
#include <array>

namespace VKRENDERER
{
	std::vector<char> Bloom::readSpv(const std::string& path)
	{
		std::ifstream file(path, std::ios::ate | std::ios::binary);
		if (!file.is_open())
		{
			throw std::runtime_error("Failed to open bloom SPIR-V shader: " + path);
		}
		size_t fileSize = static_cast<size_t>(file.tellg());
		std::vector<char> buffer(fileSize);
		file.seekg(0);
		file.read(buffer.data(), static_cast<std::streamsize>(fileSize));
		return buffer;
	}

	void Bloom::transitionMip(
		vk::raii::CommandBuffer& cmdBuffer,
		VkImage img,
		uint32_t mipLevel,
		vk::ImageLayout oldLayout,
		vk::ImageLayout newLayout,
		vk::AccessFlags2 srcAccess,
		vk::AccessFlags2 dstAccess,
		vk::PipelineStageFlags2 srcStage,
		vk::PipelineStageFlags2 dstStage)
	{
		vk::ImageMemoryBarrier2 barrier = vk::ImageMemoryBarrier2()
			.setSrcStageMask(srcStage)
			.setSrcAccessMask(srcAccess)
			.setDstStageMask(dstStage)
			.setDstAccessMask(dstAccess)
			.setOldLayout(oldLayout)
			.setNewLayout(newLayout)
			.setImage(img)
			.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, mipLevel, 1, 0, 1));

		vk::DependencyInfo dep = vk::DependencyInfo().setImageMemoryBarriers(barrier);
		cmdBuffer.pipelineBarrier2(dep);
	}

	void Bloom::init(
		Device& device,
		VmaAllocator allocator,
		vk::Extent2D hdrExtent,
		vk::ImageView hdrImageView,
		vk::Sampler hdrSampler,
		const std::string& fullscreenVertSpv,
		const std::string& downsampleFragSpv,
		const std::string& upsampleFragSpv)
	{
		vk::Extent2D mip0Extent{ std::max(1u, hdrExtent.width / 2), std::max(1u, hdrExtent.height / 2) };

		vk::ImageCreateInfo imgInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setFormat(BLOOM_FORMAT)
			.setExtent(vk::Extent3D(mip0Extent.width, mip0Extent.height, 1))
			.setMipLevels(MIP_COUNT)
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
			&image,
			&allocation,
			nullptr) != VK_SUCCESS)
		{
			throw std::runtime_error("Failed to create bloom mip-chain image!");
		}

		vk::ImageViewCreateInfo fullViewInfo = vk::ImageViewCreateInfo()
			.setImage(image)
			.setViewType(vk::ImageViewType::e2D)
			.setFormat(BLOOM_FORMAT)
			.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, MIP_COUNT, 0, 1));
		fullView.emplace(device.logicalDevice, fullViewInfo);

		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eLinear)
			.setMinFilter(vk::Filter::eLinear)
			.setMipmapMode(vk::SamplerMipmapMode::eLinear)
			.setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
			.setMinLod(0.0f)
			.setMaxLod(static_cast<float>(MIP_COUNT - 1));
		sampler.emplace(device.logicalDevice, samplerInfo);

		mips.resize(MIP_COUNT);
		vk::Extent2D curr = mip0Extent;
		for (uint32_t i = 0; i < MIP_COUNT; ++i)
		{
			mips[i].extent = curr;
			vk::ImageViewCreateInfo mvInfo = vk::ImageViewCreateInfo()
				.setImage(image)
				.setViewType(vk::ImageViewType::e2D)
				.setFormat(BLOOM_FORMAT)
				.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, i, 1, 0, 1));
			mips[i].view.emplace(device.logicalDevice, mvInfo);

			curr.width = std::max(1u, curr.width / 2);
			curr.height = std::max(1u, curr.height / 2);
		}

		vk::DescriptorSetLayoutBinding binding = vk::DescriptorSetLayoutBinding()
			.setBinding(0)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(1)
			.setStageFlags(vk::ShaderStageFlagBits::eFragment);
		m_descLayout.emplace(device.logicalDevice, vk::DescriptorSetLayoutCreateInfo().setBindings(binding));

		uint32_t totalSets = MIP_COUNT + (MIP_COUNT - 1);
		vk::DescriptorPoolSize poolSize(vk::DescriptorType::eCombinedImageSampler, totalSets);
		m_descPool.emplace(device.logicalDevice, vk::DescriptorPoolCreateInfo().setMaxSets(totalSets).setPoolSizes(poolSize));

		std::vector<vk::DescriptorSetLayout> layouts(totalSets, **m_descLayout);
		auto allSets = device.logicalDevice.allocateDescriptorSets(
			vk::DescriptorSetAllocateInfo().setDescriptorPool(**m_descPool).setSetLayouts(layouts));

		m_downsampleSets.clear();
		m_upsampleSets.clear();
		for (uint32_t i = 0; i < MIP_COUNT; ++i)
			m_downsampleSets.push_back(std::move(allSets[i]));
		for (uint32_t i = 0; i < MIP_COUNT - 1; ++i)
			m_upsampleSets.push_back(std::move(allSets[MIP_COUNT + i]));

		for (uint32_t i = 0; i < MIP_COUNT; ++i)
		{
			vk::DescriptorImageInfo info = vk::DescriptorImageInfo()
				.setSampler(i == 0 ? hdrSampler : **sampler)
				.setImageView(i == 0 ? hdrImageView : **mips[i - 1].view)
				.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

			vk::WriteDescriptorSet write = vk::WriteDescriptorSet()
				.setDstSet(*m_downsampleSets[i])
				.setDstBinding(0)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
				.setImageInfo(info);
			device.logicalDevice.updateDescriptorSets(write, nullptr);
		}

		for (uint32_t i = 0; i < MIP_COUNT - 1; ++i)
		{
			vk::DescriptorImageInfo info = vk::DescriptorImageInfo()
				.setSampler(**sampler)
				.setImageView(**mips[i + 1].view)
				.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

			vk::WriteDescriptorSet write = vk::WriteDescriptorSet()
				.setDstSet(*m_upsampleSets[i])
				.setDstBinding(0)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
				.setImageInfo(info);
			device.logicalDevice.updateDescriptorSets(write, nullptr);
		}

		struct DownPC { glm::vec2 srcRes; float threshold; int mipLevel; };
		vk::PushConstantRange downPcRange(vk::ShaderStageFlagBits::eFragment, 0, sizeof(DownPC));
		m_downsampleLayout.emplace(
			device.logicalDevice,
			vk::PipelineLayoutCreateInfo().setSetLayouts(**m_descLayout).setPushConstantRanges(downPcRange));

		vk::PushConstantRange upPcRange(vk::ShaderStageFlagBits::eFragment, 0, sizeof(float));
		m_upsampleLayout.emplace(
			device.logicalDevice,
			vk::PipelineLayoutCreateInfo().setSetLayouts(**m_descLayout).setPushConstantRanges(upPcRange));

		auto vertCode = readSpv(fullscreenVertSpv);
		auto downCode = readSpv(downsampleFragSpv);
		auto upCode = readSpv(upsampleFragSpv);

		vk::raii::ShaderModule vertMod(device.logicalDevice, vk::ShaderModuleCreateInfo().setCodeSize(vertCode.size()).setPCode(reinterpret_cast<const uint32_t*>(vertCode.data())));
		vk::raii::ShaderModule downMod(device.logicalDevice, vk::ShaderModuleCreateInfo().setCodeSize(downCode.size()).setPCode(reinterpret_cast<const uint32_t*>(downCode.data())));
		vk::raii::ShaderModule upMod(device.logicalDevice, vk::ShaderModuleCreateInfo().setCodeSize(upCode.size()).setPCode(reinterpret_cast<const uint32_t*>(upCode.data())));

		vk::PipelineVertexInputStateCreateInfo emptyVI{};
		vk::PipelineInputAssemblyStateCreateInfo ia = vk::PipelineInputAssemblyStateCreateInfo().setTopology(vk::PrimitiveTopology::eTriangleList);
		std::vector<vk::DynamicState> dynStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
		vk::PipelineDynamicStateCreateInfo dyn = vk::PipelineDynamicStateCreateInfo().setDynamicStates(dynStates);
		vk::PipelineViewportStateCreateInfo vpState = vk::PipelineViewportStateCreateInfo().setViewportCount(1).setScissorCount(1);
		vk::PipelineRasterizationStateCreateInfo rast = vk::PipelineRasterizationStateCreateInfo().setPolygonMode(vk::PolygonMode::eFill).setLineWidth(1.0f).setCullMode(vk::CullModeFlagBits::eNone);
		vk::PipelineDepthStencilStateCreateInfo ds{};
		vk::PipelineMultisampleStateCreateInfo ms = vk::PipelineMultisampleStateCreateInfo().setRasterizationSamples(vk::SampleCountFlagBits::e1);
		vk::PipelineRenderingCreateInfo rendInfo = vk::PipelineRenderingCreateInfo().setColorAttachmentFormats(BLOOM_FORMAT);

		vk::PipelineColorBlendAttachmentState noBlend = vk::PipelineColorBlendAttachmentState()
			.setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA)
			.setBlendEnable(vk::False);
		vk::PipelineColorBlendStateCreateInfo downCB = vk::PipelineColorBlendStateCreateInfo().setAttachments(noBlend);
		vk::PipelineShaderStageCreateInfo downStages[] = {
			vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eVertex).setModule(*vertMod).setPName("main"),
			vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eFragment).setModule(*downMod).setPName("main")
		};
		m_downsamplePipeline.emplace(
			device.logicalDevice, nullptr,
			vk::GraphicsPipelineCreateInfo()
			.setPNext(&rendInfo).setStages(downStages).setPVertexInputState(&emptyVI)
			.setPInputAssemblyState(&ia).setPViewportState(&vpState).setPRasterizationState(&rast)
			.setPDepthStencilState(&ds).setPMultisampleState(&ms).setPColorBlendState(&downCB)
			.setPDynamicState(&dyn).setLayout(**m_downsampleLayout));

		vk::PipelineColorBlendAttachmentState addBlend = vk::PipelineColorBlendAttachmentState()
			.setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA)
			.setBlendEnable(vk::True)
			.setSrcColorBlendFactor(vk::BlendFactor::eOne)
			.setDstColorBlendFactor(vk::BlendFactor::eOne)
			.setColorBlendOp(vk::BlendOp::eAdd)
			.setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
			.setDstAlphaBlendFactor(vk::BlendFactor::eOne)
			.setAlphaBlendOp(vk::BlendOp::eAdd);
		vk::PipelineColorBlendStateCreateInfo upCB = vk::PipelineColorBlendStateCreateInfo().setAttachments(addBlend);
		vk::PipelineShaderStageCreateInfo upStages[] = {
			vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eVertex).setModule(*vertMod).setPName("main"),
			vk::PipelineShaderStageCreateInfo().setStage(vk::ShaderStageFlagBits::eFragment).setModule(*upMod).setPName("main")
		};
		m_upsamplePipeline.emplace(
			device.logicalDevice, nullptr,
			vk::GraphicsPipelineCreateInfo()
			.setPNext(&rendInfo).setStages(upStages).setPVertexInputState(&emptyVI)
			.setPInputAssemblyState(&ia).setPViewportState(&vpState).setPRasterizationState(&rast)
			.setPDepthStencilState(&ds).setPMultisampleState(&ms).setPColorBlendState(&upCB)
			.setPDynamicState(&dyn).setLayout(**m_upsampleLayout));
	}

	void Bloom::render(
		vk::raii::CommandBuffer& cmdBuffer,
		Window&,
		vk::Extent2D hdrExtent,
		float threshold,
		float filterRadius)
	{
		struct DownPC { glm::vec2 srcRes; float threshold; int mipLevel; };

		cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, **m_downsamplePipeline);
		vk::Extent2D srcExt = hdrExtent;
		for (uint32_t i = 0; i < MIP_COUNT; ++i)
		{
			transitionMip(
				cmdBuffer, image, i,
				vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlags2(), vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eTopOfPipe, vk::PipelineStageFlagBits2::eColorAttachmentOutput);

			vk::RenderingAttachmentInfo att = vk::RenderingAttachmentInfo()
				.setImageView(**mips[i].view)
				.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
				.setLoadOp(vk::AttachmentLoadOp::eClear)
				.setStoreOp(vk::AttachmentStoreOp::eStore)
				.setClearValue(vk::ClearValue().setColor(vk::ClearColorValue(std::array<float, 4>{ 0.0f, 0.0f, 0.0f, 1.0f })));

			vk::RenderingInfo ri = vk::RenderingInfo()
				.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), mips[i].extent))
				.setLayerCount(1)
				.setColorAttachments(att);

			cmdBuffer.beginRendering(ri);
			cmdBuffer.setViewport(0, vk::Viewport(0.0f, 0.0f, static_cast<float>(mips[i].extent.width), static_cast<float>(mips[i].extent.height), 0.0f, 1.0f));
			cmdBuffer.setScissor(0, vk::Rect2D(vk::Offset2D(0, 0), mips[i].extent));
			cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, **m_downsampleLayout, 0, *m_downsampleSets[i], nullptr);

			DownPC pc{ glm::vec2(static_cast<float>(srcExt.width), static_cast<float>(srcExt.height)), threshold, static_cast<int>(i) };
			cmdBuffer.pushConstants<DownPC>(**m_downsampleLayout, vk::ShaderStageFlagBits::eFragment, 0, pc);
			cmdBuffer.draw(3, 1, 0, 0);
			cmdBuffer.endRendering();

			transitionMip(
				cmdBuffer, image, i,
				vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
				vk::AccessFlagBits2::eColorAttachmentWrite, vk::AccessFlagBits2::eShaderRead,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::PipelineStageFlagBits2::eFragmentShader);

			srcExt = mips[i].extent;
		}

		cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, **m_upsamplePipeline);
		for (int i = static_cast<int>(MIP_COUNT) - 2; i >= 0; --i)
		{
			uint32_t dstMip = static_cast<uint32_t>(i);
			transitionMip(
				cmdBuffer, image, dstMip,
				vk::ImageLayout::eShaderReadOnlyOptimal, vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlagBits2::eShaderRead, vk::AccessFlagBits2::eColorAttachmentRead | vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eFragmentShader, vk::PipelineStageFlagBits2::eColorAttachmentOutput);

			vk::RenderingAttachmentInfo att = vk::RenderingAttachmentInfo()
				.setImageView(**mips[dstMip].view)
				.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
				.setLoadOp(vk::AttachmentLoadOp::eLoad)
				.setStoreOp(vk::AttachmentStoreOp::eStore);

			vk::RenderingInfo ri = vk::RenderingInfo()
				.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), mips[dstMip].extent))
				.setLayerCount(1)
				.setColorAttachments(att);

			cmdBuffer.beginRendering(ri);
			cmdBuffer.setViewport(0, vk::Viewport(0.0f, 0.0f, static_cast<float>(mips[dstMip].extent.width), static_cast<float>(mips[dstMip].extent.height), 0.0f, 1.0f));
			cmdBuffer.setScissor(0, vk::Rect2D(vk::Offset2D(0, 0), mips[dstMip].extent));
			cmdBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, **m_upsampleLayout, 0, *m_upsampleSets[dstMip], nullptr);
			cmdBuffer.pushConstants<float>(**m_upsampleLayout, vk::ShaderStageFlagBits::eFragment, 0, filterRadius);
			cmdBuffer.draw(3, 1, 0, 0);
			cmdBuffer.endRendering();

			transitionMip(
				cmdBuffer, image, dstMip,
				vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
				vk::AccessFlagBits2::eColorAttachmentWrite, vk::AccessFlagBits2::eShaderRead,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::PipelineStageFlagBits2::eFragmentShader);
		}
	}

	void Bloom::destroy(VmaAllocator allocator)
	{
		m_upsamplePipeline.reset();
		m_upsampleLayout.reset();
		m_downsamplePipeline.reset();
		m_downsampleLayout.reset();
		m_upsampleSets.clear();
		m_downsampleSets.clear();
		m_descPool.reset();
		m_descLayout.reset();
		mips.clear();
		sampler.reset();
		fullView.reset();
		if (image != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, image, allocation);
			image = VK_NULL_HANDLE;
			allocation = nullptr;
		}
	}
}