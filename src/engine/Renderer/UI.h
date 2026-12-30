#pragma once

//#define IMGUI_IMPL_VULKAN_USE_VOLK

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>
#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>
//#include <volk.h>
#include "../Vulkan/Device.h"
#include "../Vulkan/Window.h"
#include "Camera.h"
#include "SceneGraph.h"
#include "SceneHierarchy.h"
#include "Frustum.h"

namespace VKRENDERER
{
	class UI
	{
	public:
		UI();
		~UI();
		void init(Window& window, Device& device, vk::raii::Instance& instance);
		void renderFrame(Camera& camera, vk::DescriptorSet& depthTextureID, SceneGraph& sceneGraph, float dt, const CullStats& cullStats, bool isFrustumFrozen);

		vk::raii::DescriptorPool pool = nullptr;

		float sensitivity = 5.0f;
		float moveSpeed = 5.0f;
		SceneDebugState sceneDebugState;
		SceneHierarchy sceneHierarchyUI;
		bool enableFrustumCulling = true;
		bool enableLOD = true;
		int forceLOD = -1; // -1 means auto, otherwise force a specific LOD level
		uint32_t renderedTriangles = 0;
		bool showCascades = false;

	private:
		VkFormat colorAttachmentFormat = VK_FORMAT_UNDEFINED;
		ImGui_ImplVulkan_PipelineInfo pipelineInfo = {};

	};
}