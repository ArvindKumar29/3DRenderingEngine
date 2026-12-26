#include "CommandPool.h"
#include "..\Renderer\Camera.h"

namespace VKRENDERER
{
	CommandPool::CommandPool()
	{}

	CommandPool::~CommandPool()
	{}

	void CommandPool::createCommandPool(vk::raii::Device& ld, uint32_t queueIndex)
	{
		vk::CommandPoolCreateInfo poolInfo = vk::CommandPoolCreateInfo()
			.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
			.setQueueFamilyIndex(queueIndex);
		cmdPool = vk::raii::CommandPool(ld, poolInfo);
	}

	void CommandPool::creatCommandBuffer(vk::raii::Device& ld)
	{
		vk::CommandBufferAllocateInfo allocInfo = vk::CommandBufferAllocateInfo()
			.setCommandPool(cmdPool)
			.setLevel(vk::CommandBufferLevel::ePrimary)
			.setCommandBufferCount(1);
		cmdBuffer = std::move(vk::raii::CommandBuffers(ld, allocInfo).front());
	}

	void CommandPool::recordCommandBuffer(
		vk::raii::CommandBuffer& cmdBuffer,
		vk::raii::Device& ld,
		vk::raii::PhysicalDevice& pd,
		vk::ImageView imageView,
		vk::ImageView resolveImageView,
		vk::ImageView depthImageView,
		vk::Extent2D extent,
		Pipeline& pipeline,
		Model& model,
		vk::raii::DescriptorSet& descriptorSet,
		glm::mat4 view,
		glm::mat4 proj,
		glm::mat4 modelMat,
		Camera& camera,
		bool enableGrid,
		const std::vector<uint8_t>& visibilityMask,
		bool enableFrustumCulling)
	{
		ZoneScopedN("Record Main Draw Calls");

		(void)ld;
		(void)pd;

		vk::ClearValue clearColor;
		clearColor.color = vk::ClearColorValue(std::array<float, 4>{0.05f, 0.05f, 0.05f, 1.0f});

		// 4x MSAA color attachment resolved into 1x HDR color target + 4x MSAA depth loaded
		vk::RenderingAttachmentInfo colorAttachment = vk::RenderingAttachmentInfo()
			.setImageView(imageView)
			.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
			.setLoadOp(vk::AttachmentLoadOp::eLoad)
			.setStoreOp(vk::AttachmentStoreOp::eStore)
			.setClearValue(clearColor)
			.setResolveMode(vk::ResolveModeFlagBits::eAverage)
			.setResolveImageView(resolveImageView)
			.setResolveImageLayout(vk::ImageLayout::eColorAttachmentOptimal);

		vk::RenderingAttachmentInfo depthAttachment = vk::RenderingAttachmentInfo()
			.setImageView(depthImageView)
			.setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
			.setLoadOp(vk::AttachmentLoadOp::eLoad)
			.setStoreOp(vk::AttachmentStoreOp::eStore)
			.setClearValue(vk::ClearValue().setDepthStencil(vk::ClearDepthStencilValue(1.0f, 0)));

		vk::RenderingInfo renderingInfo = vk::RenderingInfo()
			.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), extent))
			.setLayerCount(1)
			.setColorAttachments(colorAttachment)
			.setPDepthAttachment(&depthAttachment);

		cmdBuffer.beginRendering(renderingInfo);
		cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline.graphicsPipeline);

		vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f);
		cmdBuffer.setViewport(0, viewport);
		vk::Rect2D scissor(vk::Offset2D(0, 0), extent);
		cmdBuffer.setScissor(0, scissor);

		cmdBuffer.bindVertexBuffers(0, static_cast<vk::Buffer>(model.vb.buffer), { 0 });
		cmdBuffer.bindIndexBuffer(static_cast<vk::Buffer>(model.ib.buffer), 0, vk::IndexType::eUint32);

		cmdBuffer.bindDescriptorSets(
			vk::PipelineBindPoint::eGraphics,
			pipeline.graphicsPipeLineLayout,
			0,
			*descriptorSet,
			nullptr
		);

		for (size_t i = 0; i < model.renderItems.size(); ++i)
		{
			const auto& item = model.renderItems[i];

			if (enableFrustumCulling && !visibilityMask.empty())
			{
				if (i < visibilityMask.size() && visibilityMask[i] == 0)
					continue;
			}
			if (item.primitiveIndex >= model.primitives.size())
				continue;

			const auto& prim = model.primitives[item.primitiveIndex];
			if (prim.indexCount == 0)
				continue;

			const glm::mat4 finalModel = (static_cast<size_t>(item.nodeIndex) < model.sceneGraph.worldMatrices.size())
				? model.sceneGraph.worldMatrices[static_cast<size_t>(item.nodeIndex)]
				: (modelMat * item.transform);

			const uint32_t matIndex = prim.materialIndex;

			cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(glm::mat4), &finalModel);
			cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, sizeof(glm::mat4), sizeof(uint32_t), &matIndex);
			cmdBuffer.drawIndexed(prim.indexCount, 1, prim.firstIndex, prim.vertexOffset, 0);
		}

		if (enableGrid && *pipeline.gridPipeline != VK_NULL_HANDLE)
		{
			struct GridPushData
			{
				glm::mat4 viewProj;
				glm::vec4 camPosAndSize;
			} gridPC{
				proj * view,
				glm::vec4(camera.getPosition(), 100.0f)
			};

			cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline.gridPipeline);
			cmdBuffer.pushConstants(
				*pipeline.gridPipelineLayout,
				vk::ShaderStageFlagBits::eVertex,
				0,
				sizeof(GridPushData),
				&gridPC
			);
			cmdBuffer.draw(6, 1, 0, 0);
		}

		cmdBuffer.endRendering();
	}
}