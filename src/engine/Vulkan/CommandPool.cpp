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
		vk::CommandBufferAllocateInfo  allocInfo = vk::CommandBufferAllocateInfo()
			.setCommandPool(cmdPool)
			.setLevel(vk::CommandBufferLevel::ePrimary)
			.setCommandBufferCount(1);
		cmdBuffer = std::move(vk::raii::CommandBuffers(ld, allocInfo).front());
	}

	void CommandPool::recordCommandBuffer(vk::raii::Device& ld, vk::raii::PhysicalDevice& pd, vk::ImageView imageView, vk::ImageView depthImageView, vk::Extent2D extent, Pipeline& pipeline, Model& model, vk::raii::DescriptorSet& descriptorSet, glm::mat4 view, glm::mat4 proj, glm::mat4 modelMat, Camera& camera)
	{
		
		// Clear screen and set clear color
		vk::ClearValue clearColor;
		clearColor.color = vk::ClearColorValue(std::array<float, 4>{0.05f, 0.05f, 0.05f, 1.0f});

		// Setting up dynamic rendering
		vk::RenderingAttachmentInfo colorAttachment = vk::RenderingAttachmentInfo()
			.setImageView(imageView)
			.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
			.setLoadOp(vk::AttachmentLoadOp::eClear)
			.setStoreOp(vk::AttachmentStoreOp::eStore)
			.setClearValue(clearColor);

		vk::RenderingAttachmentInfo depthAttachment = vk::RenderingAttachmentInfo()
			.setImageView(depthImageView)
			.setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
			.setLoadOp(vk::AttachmentLoadOp::eClear)
			.setStoreOp(vk::AttachmentStoreOp::eStore)
			.setClearValue(vk::ClearValue().setDepthStencil(vk::ClearDepthStencilValue(1.0f, 0)));

		vk::RenderingInfo renderingInfo = vk::RenderingInfo()
			.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), extent))
			.setLayerCount(1)
			.setColorAttachments(colorAttachment)
			.setPDepthAttachment(&depthAttachment);

		cmdBuffer.beginRendering(renderingInfo);
		cmdBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline.graphicsPipeline);
	
		// Setting viewport and Scissors
		vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f);
		cmdBuffer.setViewport(0, viewport);
		vk::Rect2D scissor(vk::Offset2D(0, 0), extent);
		cmdBuffer.setScissor(0, scissor);
		
		// Binding vertex and Index buffer
		cmdBuffer.bindVertexBuffers(0, static_cast<vk::Buffer>(model.vb.buffer),  { 0 });
		cmdBuffer.bindIndexBuffer(static_cast<vk::Buffer>(model.ib.buffer), 0, vk::IndexType::eUint32);

		// Binding Descriptor set 
		cmdBuffer.bindDescriptorSets(
			vk::PipelineBindPoint::eGraphics,
			pipeline.graphicsPipeLineLayout, // Tera pipeline layout
			0,                               // First set (set = 0)
			*descriptorSet,                  // Tera updated set
			nullptr                          // Dynamic offsets (humare paas nahi hain)
		);

		// Setting up push constants (matching vertex shader PC layout: model=0, view=64, proj=128)
		cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(glm::mat4), &modelMat);
		cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, sizeof(glm::mat4), sizeof(glm::mat4), &view);
		cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, sizeof(glm::mat4) * 2, sizeof(glm::mat4), &proj);

		int i = 0;
		for (const auto& item : model.renderItems)
		{
			const auto& prim = model.primitives[item.primitiveIndex];
			glm::mat4 finalModel = modelMat * item.transform;
			uint32_t texIdx = prim.textureIndex;

			cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(glm::mat4), &finalModel);
			cmdBuffer.pushConstants(*pipeline.graphicsPipeLineLayout, vk::ShaderStageFlagBits::eVertex, sizeof(glm::mat4), sizeof(uint32_t), &texIdx);
			cmdBuffer.drawIndexed(prim.indexCount, 1, prim.firstIndex, prim.vertexOffset, 0);
		}

		// Draw infinite ground grid after opaque meshes, before endRendering()
		if (*pipeline.gridPipeline != VK_NULL_HANDLE)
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
		//cmdBuffer.end();

	}
}