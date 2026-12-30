#pragma once

//#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include "ValidationLayers.h"
#include <vulkan/vulkan_raii.hpp>
#include <imgui_impl_vulkan.h>
#include <glm/glm.hpp>
#include <spdlog/spdlog.h>
//#include <volk.h>
#define TRACY_VK_USE_SYMBOL_TABLE
#include <tracy/TracyVulkan.hpp>

#include "Instance.h"
#include "Window.h"
#include "Device.h"
#include "Pipeline.h"
#include "CommandPool.h"
#include "../Renderer/Buffers.h"
#include "../Renderer/Input.h"
#include "../Renderer/Vertex.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"
#include "../Renderer/UI.h"
#include "../Renderer/Mesh.h"
#include "../Renderer/Frustum.h"
#include "../Time.h"
#include "vma.h"

// PBR
#include "../Renderer/PBR/Material.h"
#include "../Renderer/PBR/IBL.h"
#include "../Renderer/PBR/ShadowMap.h"
#include "../Renderer/PBR/HDRTarget.h"
#include "../Renderer/PBR/Bloom.h"
#include "../Renderer/PBR/MSAA.h"
#include "../Renderer/SceneHierarchy.h"
#include "../Renderer/PBR/DebugLineRenderer.h"

namespace VKRENDERER
{
	struct SceneUBO
	{
		glm::mat4 view;
		glm::mat4 proj;
		glm::mat4 cascadeMatrices[4];
		glm::vec4 cascadeSplits; // view-space far Z depths for cascades 0..3
		glm::vec3 cameraPos;
		float exposure;
		glm::vec3 lightDir;
		float iblIntensity;
		uint32_t featureFlags;
		uint32_t debugViewMode;
		float bloomStrength;
		uint32_t cascadeDebug; // 0 = off, 1 = show cascade tint
	};
	static_assert(sizeof(SceneUBO) % 16 == 0, "SceneUBO must be 16-byte aligned for std140");

	struct ObjectData
	{
		glm::mat4 model;
		uint32_t materialIndex;
		uint32_t _pad[3];
	};

	class vlk
	{
	public:
		vlk();
		~vlk();
		void run();

	private:
		void init();
		void renderFrame();

		// Vulkan Core
		GLFWwindow* m_window;
		vk::raii::Context ctx;
		vk::raii::SurfaceKHR* m_Surface = nullptr;
		vk::raii::SwapchainKHR* m_SwapChain = nullptr;
		vk::raii::PhysicalDevice pd = nullptr;
		vk::raii::Pipeline* m_GraphicsPipeline = nullptr;
		vk::raii::CommandPool* m_cmdPool = nullptr;
		vk::raii::CommandBuffer* m_cmdBuffer = nullptr;
		vk::raii::DescriptorPool descriptorPool = nullptr;
		vk::raii::DescriptorSet descriptorSet = nullptr;
		vk::raii::Sampler depthSampler = nullptr;
		vk::raii::Sampler imageSampler = nullptr;
		Window window;
		ValidationLayers validationLayers;
		Instance vulkanInstance;
		Device device;

		// Renderer Stuff
		Pipeline pipeline;
		CommandPool cmdPool;
		Input inputSystem;
		Camera camera;
		Texture texture;
		Time time;
		Mesh mesh;
		Model model;
		UI ui;

		// PBR stuff
		Texture fallbackWhiteTex;
		Texture fallbackNormalTex;

		VkBuffer materialBuffer = VK_NULL_HANDLE;
		VmaAllocation materialAllocation = nullptr;

		IBL m_ibl;
		ShadowMap m_shadowMap;
		HDRTarget m_hdrTarget;
		Bloom m_bloom;
		MSAA m_msaa;
		SceneHierarchy m_sceneHierarchyUI;
		SceneDebugState m_sceneDebugState;
		DebugLineRenderer m_debugLines;

		bool m_freezeFrustum{ false };
		glm::mat4 m_frozenViewProj{ 1.0f };
		CullStats m_lastCullState{};

		struct pushConstantData
		{
			glm::mat4 model;
			glm::mat4 view;
			glm::mat4 proj;
		} pc;

		glm::mat4 modelMatrix = glm::mat4(1.0f);

		const std::vector<const char*> deviceExtensions = {
			VK_KHR_SWAPCHAIN_EXTENSION_NAME,
			VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME
		};

		vk::DescriptorSet depthTextureID = nullptr;

		VmaAllocator allocator = nullptr;
		TracyVkCtx tracyContext = nullptr;

		VkBuffer sceneUboBuffer = VK_NULL_HANDLE;
		VmaAllocation sceneUboAllocation = nullptr;
		void* sceneUboMapped = nullptr;

		// Indirect Rendering
		static constexpr uint32_t MAX_INDIRECT_DRAWS = 4096;

		VkBuffer objectBuffer = VK_NULL_HANDLE;
		VmaAllocation objectAllocation = nullptr;
		void* objectMapped = nullptr;

		VkBuffer indirectBuffer = VK_NULL_HANDLE;
		VmaAllocation indirectAllocation = nullptr;
		void* indirectMapped = nullptr;

		uint32_t m_indirectDrawCount = 0;
	};
}