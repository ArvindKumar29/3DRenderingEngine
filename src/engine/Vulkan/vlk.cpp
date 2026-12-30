#include "vlk.h"
#include <cstring>
#include <tracy/Tracy.hpp>
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace VKRENDERER
{
	vlk::vlk()
	{}

	vlk::~vlk()
	{
		ZoneScoped;
		if (*device.logicalDevice != VK_NULL_HANDLE)
		{
			device.logicalDevice.waitIdle();
		}

		// 1. Destroy Tracy GPU context before destroying command buffers / allocator / device
		if (tracyContext != nullptr)
		{
			TracyVkDestroy(tracyContext);
			tracyContext = nullptr;
		}

		// 2. Shutdown ImGui before destroying descriptor pools / VMA allocator / device
		ImGui_ImplVulkan_Shutdown();
		ImGui_ImplGlfw_Shutdown();
		ImGui::DestroyContext();
		ui.pool = nullptr;

		// 3. Destroy model, textures, buffers, and PBR resources before VMA allocator
		model.destroy(allocator);

		for (auto& tex : model.textures)
		{
			tex.imageView = nullptr;
			tex.sampler = nullptr;
			if (tex.image != VK_NULL_HANDLE)
			{
				vmaDestroyImage(allocator, tex.image, tex.allocation);
				tex.image = VK_NULL_HANDLE;
				tex.allocation = nullptr;
			}
		}
		model.textures.clear();

		model.baseColorTexture.imageView = nullptr;
		model.baseColorTexture.sampler = nullptr;
		if (model.baseColorTexture.image != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, model.baseColorTexture.image, model.baseColorTexture.allocation);
			model.baseColorTexture.image = VK_NULL_HANDLE;
			model.baseColorTexture.allocation = nullptr;
		}

		texture.imageView = nullptr;
		texture.sampler = nullptr;
		if (texture.image != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, texture.image, texture.allocation);
			texture.image = VK_NULL_HANDLE;
			texture.allocation = nullptr;
		}

		fallbackWhiteTex.imageView = nullptr;
		fallbackWhiteTex.sampler = nullptr;
		if (fallbackWhiteTex.image != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, fallbackWhiteTex.image, fallbackWhiteTex.allocation);
			fallbackWhiteTex.image = VK_NULL_HANDLE;
			fallbackWhiteTex.allocation = nullptr;
		}

		fallbackNormalTex.imageView = nullptr;
		fallbackNormalTex.sampler = nullptr;
		if (fallbackNormalTex.image != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, fallbackNormalTex.image, fallbackNormalTex.allocation);
			fallbackNormalTex.image = VK_NULL_HANDLE;
			fallbackNormalTex.allocation = nullptr;
		}

		if (sceneUboBuffer != VK_NULL_HANDLE)
		{
			vmaDestroyBuffer(allocator, sceneUboBuffer, sceneUboAllocation);
			sceneUboBuffer = VK_NULL_HANDLE;
			sceneUboAllocation = nullptr;
			sceneUboMapped = nullptr;
		}

		if (materialBuffer != VK_NULL_HANDLE)
		{
			vmaDestroyBuffer(allocator, materialBuffer, materialAllocation);
			materialBuffer = VK_NULL_HANDLE;
			materialAllocation = nullptr;
		}

		if (window.depthImage != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, window.depthImage, window.depthImageAllocation);
			window.depthImage = VK_NULL_HANDLE;
			window.depthImageAllocation = nullptr;
		}

		m_msaa.destroy(allocator);
		m_bloom.destroy(allocator);
		m_hdrTarget.destroy(allocator);
		m_shadowMap.destroy(allocator);
		m_ibl.destroy(allocator);
		m_debugLines.destroy(allocator);

		if (objectBuffer != VK_NULL_HANDLE)
		{
			vmaDestroyBuffer(allocator, objectBuffer, objectAllocation);
			objectBuffer = VK_NULL_HANDLE;
			objectAllocation = nullptr;
			objectMapped = nullptr;
		}

		if (indirectBuffer != VK_NULL_HANDLE)
		{
			vmaDestroyBuffer(allocator, indirectBuffer, indirectAllocation);
			indirectBuffer = VK_NULL_HANDLE;
			indirectAllocation = nullptr;
			indirectMapped = nullptr;
		}

		// 4. Destroy VMA allocator after all VMA images/buffers are freed
		if (allocator != nullptr)
		{
			vmaDestroyAllocator(allocator);
			allocator = nullptr;
		}

		// 5. Destroy Vulkan RAII handles
		descriptorSet = nullptr;
		descriptorPool = nullptr;

		m_cmdBuffer = nullptr;
		m_cmdPool = nullptr;
		cmdPool.cmdBuffer = nullptr;
		cmdPool.cmdPool = nullptr;

		pipeline.imageAvailableSemaphores = nullptr;
		pipeline.renderFinishedSemaphores.clear();
		pipeline.renderFence = nullptr;

		m_GraphicsPipeline = nullptr;
		pipeline.graphicsPipeline = nullptr;
		pipeline.graphicsPipeLineLayout = nullptr;
		pipeline.gridPipeline = nullptr;
		pipeline.gridPipelineLayout = nullptr;
		pipeline.descriptorSetLayout = nullptr;

		window.swapChainImageViews.clear();
		m_SwapChain = nullptr;
		window.swapChain = nullptr;

		window.depthImageView = nullptr;
		window.depthSampleView = nullptr;
		window.depthImageMemory = nullptr;
		depthSampler = nullptr;
		imageSampler = nullptr;

		// 6. Destroy device, surface, and instance
		device.graphicsQueue = nullptr;
		device.logicalDevice = nullptr;
		device.physicalDevice = nullptr;
		pd = nullptr;

		m_Surface = nullptr;
		window.surface = nullptr;

		vulkanInstance.instance = nullptr;

		// 7. Destroy GLFW window and terminate GLFW last
		if (m_window)
		{
			glfwDestroyWindow(m_window);
			m_window = nullptr;
		}
		glfwTerminate();
	}

	void vlk::init()
	{
		ZoneScoped;
		uint32_t width = 1920, height = 1080;
		const char* title = "Rendering Engine";
		m_window = window.initWindow(width, height, title);
		inputSystem.Init(m_window);

		vulkanInstance.init(ctx);

		window.initSurface(vulkanInstance.instance, m_window);
		m_Surface = &window.surface;

		device.getPhysicalDevice(vulkanInstance.instance, window.surface, deviceExtensions);
		pd = device.physicalDevice;
		vk::PhysicalDeviceProperties pdProperties = pd.getProperties();
		spdlog::info("Selected Device Info:");
		spdlog::info("Name: {}", pdProperties.deviceName.data());
		spdlog::info("Type: {}", pdProperties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu);
		spdlog::info("Vulkan API Version: {}.{}.{}",
			VK_VERSION_MAJOR(pdProperties.apiVersion),
			VK_VERSION_MINOR(pdProperties.apiVersion),
			VK_VERSION_PATCH(pdProperties.apiVersion));

		device.createLogicalDevice(deviceExtensions);
		window.createSwapChain(device.physicalDevice, device.logicalDevice);
		m_SwapChain = &window.swapChain;

		VmaVulkanFunctions vmaVulkanFunctions = {};
		vmaVulkanFunctions.vkGetInstanceProcAddr =
			reinterpret_cast<PFN_vkGetInstanceProcAddr>(vulkanInstance.instance.getProcAddr("vkGetInstanceProcAddr"));
		vmaVulkanFunctions.vkGetDeviceProcAddr =
			reinterpret_cast<PFN_vkGetDeviceProcAddr>(vulkanInstance.instance.getProcAddr("vkGetDeviceProcAddr"));

		VmaAllocatorCreateInfo allocatorInfo = {};
		allocatorInfo.physicalDevice = *device.physicalDevice;
		allocatorInfo.device = *device.logicalDevice;
		allocatorInfo.instance = *vulkanInstance.instance;
		allocatorInfo.vulkanApiVersion = VK_API_VERSION_1_3;
		allocatorInfo.pVulkanFunctions = &vmaVulkanFunctions;

		vmaCreateAllocator(&allocatorInfo, &allocator);

		window.depthFormat = vk::Format::eD32Sfloat;
		window.createDepthResources(device, allocator);
		window.createImageViews(device.logicalDevice);

		pipeline.createGraphicsPipeline(device.logicalDevice, HDRTarget::HDR_FORMAT, window.depthFormat);
		pipeline.createGridPipeline(device.logicalDevice, HDRTarget::HDR_FORMAT, window.depthFormat);
		m_GraphicsPipeline = &pipeline.graphicsPipeline;

		cmdPool.createCommandPool(device.logicalDevice, device.graphicsQueueIndex);
		cmdPool.creatCommandBuffer(device.logicalDevice);
		m_cmdBuffer = &cmdPool.cmdBuffer;
		m_cmdPool = &cmdPool.cmdPool;

		tracyContext = TracyVkContext(
			*vulkanInstance.instance,
			*device.physicalDevice,
			*device.logicalDevice,
			*device.graphicsQueue,
			*cmdPool.cmdBuffer,
			vmaVulkanFunctions.vkGetInstanceProcAddr,
			vmaVulkanFunctions.vkGetDeviceProcAddr
		);

		model = std::move(mesh.loadFromFile("assets/GLB/ABeautifulGame.glb", device, *m_cmdBuffer, window, allocator));

		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eNearest)
			.setMinFilter(vk::Filter::eNearest)
			.setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
			.setBorderColor(vk::BorderColor::eFloatOpaqueWhite)
			.setCompareEnable(vk::False);
		depthSampler = vk::raii::Sampler(device.logicalDevice, samplerInfo);

		pipeline.createSyncObjects(device.logicalDevice, static_cast<uint32_t>(window.swapChainImages.size()));
		ui.init(window, device, vulkanInstance.instance);

		m_ibl.initFromEquirectangular("assets/HDR/studio_env.hdr", device, *m_cmdBuffer, window, allocator, "shaders/cubemap.vert.spv", "shaders/equirect_to_cubemap.frag.spv", 512);
		m_ibl.initSkybox(device, allocator, HDRTarget::HDR_FORMAT, vk::Format::eUndefined, "shaders/cubemap.vert.spv", "shaders/skybox.frag.spv");
		m_ibl.initIrradiance(device, *m_cmdBuffer, allocator, "shaders/cubemap.vert.spv", "shaders/irradiance.frag.spv", 32);
		m_ibl.initPrefilter(device, *m_cmdBuffer, allocator, "shaders/cubemap.vert.spv", "shaders/prefilter.frag.spv", 128, 5);
		m_ibl.initBrdfLut(device, *m_cmdBuffer, allocator, "shaders/fullscreen.vert.spv", "shaders/brdf_lut.frag.spv", 512);
		m_debugLines.init(device, allocator, HDRTarget::HDR_FORMAT, window.depthFormat, vk::SampleCountFlagBits::e4, "shaders/debug_line.vert.spv", "shaders/debug_line.frag.spv");

		m_shadowMap.init(device, allocator, "shaders/shadow.vert.spv", 2048);

		if (!m_shadowMap.cascadeViews.empty())
		{
			depthTextureID = ImGui_ImplVulkan_AddTexture(*depthSampler, *m_shadowMap.cascadeViews[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		}

		m_hdrTarget.init(device, allocator, window.swapChainExtent, window.swapChainSurfaceFormat.format, "shaders/fullscreen.vert.spv", "shaders/tonemap.frag.spv");
		m_bloom.init(device, allocator, window.swapChainExtent, **m_hdrTarget.colorImageView, **m_hdrTarget.sampler, "shaders/fullscreen.vert.spv", "shaders/bloom_downsample.frag.spv", "shaders/bloom_upsample.frag.spv");
		m_hdrTarget.bindBloomTexture(device, **m_bloom.mips[0].view, **m_bloom.sampler);
		m_msaa.init(device, allocator, window.swapChainExtent, HDRTarget::HDR_FORMAT, window.depthFormat);

		constexpr uint32_t MAX_BINDLESS_TEXTURES = 512;

		std::array<vk::DescriptorPoolSize, 3> poolSizes = {
			vk::DescriptorPoolSize()
				.setType(vk::DescriptorType::eCombinedImageSampler)
				.setDescriptorCount(MAX_BINDLESS_TEXTURES),
			vk::DescriptorPoolSize()
				.setType(vk::DescriptorType::eUniformBuffer)
				.setDescriptorCount(1),
			vk::DescriptorPoolSize()
				.setType(vk::DescriptorType::eStorageBuffer)
				.setDescriptorCount(2) // binding 2 for materials, binding 7 for SSBO
		};

		vk::DescriptorPoolCreateInfo poolCreateInfo = vk::DescriptorPoolCreateInfo()
			.setMaxSets(1)
			.setPoolSizes(poolSizes);
		descriptorPool = device.logicalDevice.createDescriptorPool(poolCreateInfo);

		vk::DescriptorSetAllocateInfo descriptorSetAllocateInfo = vk::DescriptorSetAllocateInfo()
			.setDescriptorSetCount(1)
			.setPSetLayouts(&*pipeline.descriptorSetLayout)
			.setDescriptorPool(descriptorPool);

		auto descriptorSets = device.logicalDevice.allocateDescriptorSets(descriptorSetAllocateInfo);
		descriptorSet = std::move(descriptorSets.front());

		const uint8_t whitePixel[4] = { 255, 255, 255, 255 };
		fallbackWhiteTex.loadFromRGBA8(whitePixel, 1, 1, device, *m_cmdBuffer, window, allocator, true);

		const uint8_t flatNormalPixel[4] = { 128, 128, 255, 255 };
		fallbackNormalTex.loadFromRGBA8(flatNormalPixel, 1, 1, device, *m_cmdBuffer, window, allocator, false);

		std::vector<vk::DescriptorImageInfo> imageInfos;
		imageInfos.reserve(2 + model.textures.size());

		imageInfos.push_back(vk::DescriptorImageInfo()
			.setSampler(*fallbackWhiteTex.sampler)
			.setImageView(*fallbackWhiteTex.imageView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal));

		imageInfos.push_back(vk::DescriptorImageInfo()
			.setSampler(*fallbackNormalTex.sampler)
			.setImageView(*fallbackNormalTex.imageView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal));

		for (const auto& tex : model.textures)
		{
			imageInfos.push_back(vk::DescriptorImageInfo()
				.setSampler(*tex.sampler)
				.setImageView(*tex.imageView)
				.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal));
		}

		uint32_t boundTexCount = std::min(static_cast<uint32_t>(imageInfos.size()), MAX_BINDLESS_TEXTURES);
		vk::WriteDescriptorSet writeSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(0)
			.setDstArrayElement(0)
			.setDescriptorCount(boundTexCount)
			.setPImageInfo(imageInfos.data())
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler);

		// Create UBO for scene data
		VkBufferCreateInfo uboInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		uboInfo.size = sizeof(SceneUBO);
		uboInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
		uboInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

		VmaAllocationCreateInfo uboAllocInfo{};
		uboAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		uboAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
			VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VmaAllocationInfo allocOutInfo{};
		vmaCreateBuffer(allocator, &uboInfo, &uboAllocInfo, &sceneUboBuffer, &sceneUboAllocation, &allocOutInfo);
		sceneUboMapped = allocOutInfo.pMappedData;

		vk::DescriptorBufferInfo uboBufferInfo = vk::DescriptorBufferInfo()
			.setBuffer(sceneUboBuffer)
			.setOffset(0)
			.setRange(sizeof(SceneUBO));

		vk::WriteDescriptorSet uboWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(1)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPBufferInfo(&uboBufferInfo)
			.setDescriptorType(vk::DescriptorType::eUniformBuffer);

		std::vector<MaterialData> materials = model.materials;
		if (materials.empty())
		{
			materials.push_back(MaterialData{});
		}

		VkDeviceSize matBufSize = sizeof(MaterialData) * materials.size();

		VkBufferCreateInfo matBufInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		matBufInfo.size = matBufSize;
		matBufInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
		matBufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

		VmaAllocationCreateInfo matAllocInfo{};
		matAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		matAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
			VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VmaAllocationInfo matAllocOut{};
		vmaCreateBuffer(allocator, &matBufInfo, &matAllocInfo, &materialBuffer, &materialAllocation, &matAllocOut);
		std::memcpy(matAllocOut.pMappedData, materials.data(), static_cast<size_t>(matBufSize));

		vk::DescriptorBufferInfo matBufferInfo = vk::DescriptorBufferInfo()
			.setBuffer(materialBuffer)
			.setOffset(0)
			.setRange(matBufSize);

		vk::WriteDescriptorSet matWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(2)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPBufferInfo(&matBufferInfo)
			.setDescriptorType(vk::DescriptorType::eStorageBuffer);

		vk::DescriptorImageInfo irrInfo = vk::DescriptorImageInfo()
			.setSampler(**m_ibl.irradianceSampler)
			.setImageView(**m_ibl.irradianceView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

		vk::WriteDescriptorSet irrWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(3)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPImageInfo(&irrInfo)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler);

		vk::DescriptorImageInfo prefInfo = vk::DescriptorImageInfo()
			.setSampler(**m_ibl.prefilterSampler)
			.setImageView(**m_ibl.prefilterView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

		vk::WriteDescriptorSet prefWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(4)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPImageInfo(&prefInfo)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler);

		vk::DescriptorImageInfo brdfInfo = vk::DescriptorImageInfo()
			.setSampler(**m_ibl.brdfLutSampler)
			.setImageView(**m_ibl.brdfLutView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

		vk::WriteDescriptorSet brdfWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(5)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPImageInfo(&brdfInfo)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler);

		vk::DescriptorImageInfo shadowInfo = vk::DescriptorImageInfo()
			.setSampler(**m_shadowMap.sampler)
			.setImageView(**m_shadowMap.arrayView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

		vk::WriteDescriptorSet shadowWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(6)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPImageInfo(&shadowInfo)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler);

		// SSBO for object data
		VkBufferCreateInfo ssboInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		ssboInfo.size = sizeof(ObjectData) * MAX_INDIRECT_DRAWS;
		ssboInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
		ssboInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

		VmaAllocationCreateInfo ssboAllocInfo{};
		ssboAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		ssboAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
			VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VmaAllocationInfo ssboAllocOutInfo{};
		vmaCreateBuffer(allocator, &ssboInfo, &ssboAllocInfo, &objectBuffer, &objectAllocation, &ssboAllocOutInfo);
		objectMapped = ssboAllocOutInfo.pMappedData;

		vk::DescriptorBufferInfo ssboBufferInfo = vk::DescriptorBufferInfo()
			.setBuffer(objectBuffer)
			.setOffset(0)
			.setRange(sizeof(ObjectData) * MAX_INDIRECT_DRAWS);

		vk::WriteDescriptorSet ssboWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(7)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPBufferInfo(&ssboBufferInfo)
			.setDescriptorType(vk::DescriptorType::eStorageBuffer);

		// Indirect Buffer for indirect draw commands
		VkBufferCreateInfo indirectInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		indirectInfo.size = sizeof(VkDrawIndexedIndirectCommand) * MAX_INDIRECT_DRAWS;
		indirectInfo.usage = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
		indirectInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

		VmaAllocationCreateInfo indirectAllocInfo{};
		indirectAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		indirectAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
			VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VmaAllocationInfo indirectAllocOutInfo{};
		vmaCreateBuffer(allocator, &indirectInfo, &indirectAllocInfo, &indirectBuffer, &indirectAllocation, &indirectAllocOutInfo);
		indirectMapped = indirectAllocOutInfo.pMappedData;

		std::array<vk::WriteDescriptorSet, 8> writes = {
			writeSet, uboWriteSet, matWriteSet, irrWriteSet, prefWriteSet, brdfWriteSet, shadowWriteSet, ssboWriteSet
		};
		device.logicalDevice.updateDescriptorSets(writes, nullptr);
	}

	void vlk::run()
	{
		ZoneScoped;
		init();
		while (!glfwWindowShouldClose(m_window))
		{
			time.updateDeltaTime();
			float dt = time.getDeltaTime();

			inputSystem.updateKeyStates();
			ui.renderFrame(camera, depthTextureID, model.sceneGraph, dt, m_lastCullState, m_freezeFrustum);
			glfwPollEvents();
			if (inputSystem.isKeyHeld(GLFW_KEY_ESCAPE))
				glfwSetWindowShouldClose(m_window, true);
			float moveSpeed = ui.moveSpeed;
			glm::vec3 camPos = camera.getPosition();
			glm::vec3 camRight = glm::normalize(glm::cross(camera.getFront(), WORLD_UP));

			if (inputSystem.isKeyHeld(GLFW_KEY_W))
				camPos += camera.getFront() * moveSpeed * dt;
			if (inputSystem.isKeyHeld(GLFW_KEY_S))
				camPos -= camera.getFront() * moveSpeed * dt;
			if (inputSystem.isKeyHeld(GLFW_KEY_A))
				camPos -= camRight * moveSpeed * dt;
			if (inputSystem.isKeyHeld(GLFW_KEY_D))
				camPos += camRight * moveSpeed * dt;
			camera.setPosition(camPos);

			if (!inputSystem.isKeyHeld(GLFW_KEY_LEFT_SHIFT))
			{
				glm::vec2 mouseDelta = inputSystem.isMouseMoved();
				if (mouseDelta != glm::vec2(0.0f, 0.0f))
				{
					float sensitivity = ui.sensitivity;
					glm::vec3 currentRot = camera.getRotation();
					currentRot.y += mouseDelta.x * sensitivity * dt;
					currentRot.x -= mouseDelta.y * sensitivity * dt;

					if (currentRot.x > 89.0f)  currentRot.x = 89.0f;
					if (currentRot.x < -89.0f) currentRot.x = -89.0f;

					camera.setRotation(currentRot);
				}
			}
			else
			{
				inputSystem.resetMousePosition();
			}
			camera.update();
			renderFrame();

			FrameMark;
		}

		if (*device.logicalDevice != VK_NULL_HANDLE)
		{
			device.logicalDevice.waitIdle();
		}

		window.swapChainImageViews.clear();
		window.swapChain = nullptr;
	}

	void vlk::renderFrame()
	{
		ZoneScoped;
		device.logicalDevice.waitForFences(*pipeline.renderFence, vk::True, UINT64_MAX);

		uint32_t imageIndex = 0;
		try
		{
			auto [result, acquiredIndex] = window.swapChain.acquireNextImage(UINT64_MAX, *pipeline.imageAvailableSemaphores, nullptr);
			if (result == vk::Result::eErrorOutOfDateKHR)
			{
				return;
			}
			imageIndex = acquiredIndex;
		}
		catch (const vk::OutOfDateKHRError&)
		{
			return;
		}

		device.logicalDevice.resetFences(*pipeline.renderFence);

		cmdPool.cmdBuffer.reset();
		vk::CommandBufferBeginInfo beginInfo{};
		cmdPool.cmdBuffer.begin(beginInfo);
		TracyVkCollect(tracyContext, *cmdPool.cmdBuffer);
		{
			TracyVkZone(tracyContext, *cmdPool.cmdBuffer, "Main GPU Render Pass");

			const auto& debugState = ui.sceneDebugState;
			const glm::vec3 lightDir = glm::normalize(glm::vec3(0.5f, 1.0f, 0.3f));

			const glm::mat4 liveView = camera.getViewMatrix();
			const glm::mat4 liveProj = camera.getProjectionMatrix();
			const glm::mat4 liveVP = liveProj * liveView;

			std::array<glm::mat4, ShadowMap::CASCADE_COUNT> cascadeMatrices{};
			std::array<float, ShadowMap::CASCADE_COUNT> cascadeSplits{};

			const float shadowFar = std::min(camera.getFarPlane(), 15.0f);

			ShadowMap::computeCascades(
				liveView,
				liveProj,
				camera.getNearPlane(),
				shadowFar,
				0.75f,
				lightDir,
				cascadeMatrices,
				cascadeSplits);

			SceneUBO sceneData{};
			sceneData.view = liveView;
			sceneData.proj = liveProj;
			sceneData.cameraPos = camera.getPosition();
			sceneData.lightDir = lightDir;
			std::memcpy(sceneData.cascadeMatrices, cascadeMatrices.data(), sizeof(sceneData.cascadeMatrices));
			sceneData.cascadeSplits = glm::vec4(
				cascadeSplits[0],
				cascadeSplits[1],
				cascadeSplits[2],
				cascadeSplits[3]);


			uint32_t flags = 0u;
			if (debugState.enableIBL)           flags |= (1u << 0);
			if (debugState.enableShadows)       flags |= (1u << 1);
			if (debugState.enableNormalMapping) flags |= (1u << 2);

			sceneData.featureFlags = flags;
			sceneData.debugViewMode = static_cast<uint32_t>(debugState.debugViewMode);
			sceneData.exposure = debugState.exposure;
			sceneData.iblIntensity = debugState.iblIntensity;
			sceneData.bloomStrength = debugState.bloomStrength;
			sceneData.cascadeDebug = ui.showCascades ? 1u : 0u;

			std::memcpy(sceneUboMapped, &sceneData, sizeof(SceneUBO));

			model.sceneGraph.updateWorldTransforms(modelMatrix);

			for (auto& item : model.renderItems)
			{
				if (item.nodeIndex < model.sceneGraph.worldMatrices.size())
				{
					item.transform = model.sceneGraph.worldMatrices[item.nodeIndex];
				}
			}

			// Optional hotkey toggle (F) to freeze/unfreeze frustum snapshot
			static bool prevFreezeKey = false;
			const bool currFreezeKey = glfwGetKey(m_window, GLFW_KEY_F) == GLFW_PRESS;
			if (currFreezeKey && !prevFreezeKey)
			{
				m_freezeFrustum = !m_freezeFrustum;
				if (m_freezeFrustum)
				{
					m_frozenViewProj = liveVP;
				}
			}
			prevFreezeKey = currFreezeKey;

			const glm::mat4 cullVP = m_freezeFrustum ? m_frozenViewProj : liveVP;
			const Frustum cullFrustum = Frustum::fromViewProj(cullVP);

			CullStats cullStats{};
			cullStats.totalItems = static_cast<uint32_t>(model.renderItems.size());
			auto* objects = static_cast<ObjectData*>(objectMapped);
			auto* cmds = static_cast<VkDrawIndexedIndirectCommand*>(indirectMapped);
			uint32_t drawCount = 0;
			uint32_t renderedTriangles = 0;
			{
				ZoneScopedN("CPU Frustum Culling");

				for (size_t i = 0; i < model.renderItems.size(); ++i)
				{
					const auto& item = model.renderItems[i];
					if (item.primitiveIndex < model.primitives.size())
					{
						const auto& prim = model.primitives[item.primitiveIndex];
						const glm::vec3 localCenter = 0.5f * (prim.boundsMin + prim.boundsMax);
						const glm::vec3 localExtents = 0.5f * (prim.boundsMax - prim.boundsMin);
						const glm::vec3 worldCenter = glm::vec3(item.transform * glm::vec4(localCenter, 1.0f));
						const glm::mat3 absMat(
							glm::abs(glm::vec3(item.transform[0])),
							glm::abs(glm::vec3(item.transform[1])),
							glm::abs(glm::vec3(item.transform[2]))
						);
						const glm::vec3 worldExtents = absMat * localExtents;
						const AABB worldBox{ worldCenter - worldExtents, worldCenter + worldExtents };

						if (!ui.enableFrustumCulling || cullFrustum.intersectsAABB(worldBox))
						{
							cullStats.visibleItems++;
							if (prim.indexCount > 0 && drawCount < MAX_INDIRECT_DRAWS)
							{
								uint32_t lodIdx = 0;
								if (ui.enableLOD && prim.lodCount > 1)
								{
									if (ui.forceLOD >= 0)
									{
										lodIdx = std::min(static_cast<uint32_t>(ui.forceLOD), prim.lodCount - 1);
									}
									else
									{
										const float radius = glm::length(worldExtents);
										const float dist = glm::max(glm::length(worldCenter - camera.getPosition()), 0.001f);
										const float screenRatio = radius / dist;

										if (screenRatio < 0.03f)      lodIdx = 3;
										else if (screenRatio < 0.08f) lodIdx = 2;
										else if (screenRatio < 0.18f) lodIdx = 1;
										else                          lodIdx = 0;

										lodIdx = std::min(lodIdx, prim.lodCount - 1);
									}
								}

								const auto& lod = prim.lods[lodIdx];
								if (lod.indexCount > 0)
								{
									objects[drawCount].model = item.transform;
									objects[drawCount].materialIndex = prim.materialIndex;

									cmds[drawCount].indexCount = lod.indexCount;
									cmds[drawCount].instanceCount = 1;
									cmds[drawCount].firstIndex = lod.firstIndex;
									cmds[drawCount].vertexOffset = prim.vertexOffset;
									cmds[drawCount].firstInstance = drawCount;

									renderedTriangles += lod.indexCount / 3;
									drawCount++;
								}
							}
						}
						else
						{
							cullStats.culledItems++;
						}
					}
				}
			}
			ui.renderedTriangles = renderedTriangles;
			m_indirectDrawCount = drawCount;
			m_lastCullState = cullStats;
			TracyPlot("Cull/Visible Items", static_cast<int64_t>(m_lastCullState.visibleItems));
			TracyPlot("Cull/Culled Items", static_cast<int64_t>(m_lastCullState.culledItems));
			TracyPlot("LOD/Triangles", static_cast<int64_t>(renderedTriangles));

			// 1. Shadow Map Pass (all 4 cascade layers)
			auto transitionShadowLayers = [&](
				vk::ImageLayout oldLayout,
				vk::ImageLayout newLayout,
				vk::AccessFlags2 srcAccess,
				vk::AccessFlags2 dstAccess,
				vk::PipelineStageFlags2 srcStage,
				vk::PipelineStageFlags2 dstStage)
				{
					vk::ImageMemoryBarrier2 barrier{};
					barrier.srcStageMask = srcStage;
					barrier.srcAccessMask = srcAccess;
					barrier.dstStageMask = dstStage;
					barrier.dstAccessMask = dstAccess;
					barrier.oldLayout = oldLayout;
					barrier.newLayout = newLayout;
					barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
					barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
					barrier.image = m_shadowMap.image;
					barrier.subresourceRange = vk::ImageSubresourceRange(
						vk::ImageAspectFlagBits::eDepth,
						0, 1,
						0, ShadowMap::CASCADE_COUNT);

					vk::DependencyInfo depInfo{};
					depInfo.setImageMemoryBarriers(barrier);
					cmdPool.cmdBuffer.pipelineBarrier2(depInfo);
				};

			if (debugState.enableShadows)
			{
				transitionShadowLayers(
					vk::ImageLayout::eUndefined,
					vk::ImageLayout::eDepthAttachmentOptimal,
					vk::AccessFlags2(),
					vk::AccessFlagBits2::eDepthStencilAttachmentWrite | vk::AccessFlagBits2::eDepthStencilAttachmentRead,
					vk::PipelineStageFlagBits2::eTopOfPipe,
					vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests);

				m_shadowMap.render(cmdPool.cmdBuffer, model, modelMatrix, cascadeMatrices);

				transitionShadowLayers(
					vk::ImageLayout::eDepthAttachmentOptimal,
					vk::ImageLayout::eShaderReadOnlyOptimal,
					vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
					vk::AccessFlagBits2::eShaderRead,
					vk::PipelineStageFlagBits2::eLateFragmentTests,
					vk::PipelineStageFlagBits2::eFragmentShader);
			}

			// 2. Transition 4x MSAA color, 4x MSAA depth, and 1x HDR resolve target
			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_msaa.colorImage,
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::ImageAspectFlagBits::eColor);

			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_msaa.depthImage,
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eDepthAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eDepthStencilAttachmentWrite | vk::AccessFlagBits2::eDepthStencilAttachmentRead,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
				vk::ImageAspectFlagBits::eDepth);

			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_hdrTarget.colorImage,
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::ImageAspectFlagBits::eColor);

			// 3. Skybox into 4x MSAA color (resolved to 1x HDR) + 4x MSAA depth
			vk::RenderingAttachmentInfo msaaColorAttach = vk::RenderingAttachmentInfo()
				.setImageView(**m_msaa.colorImageView)
				.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
				.setLoadOp(vk::AttachmentLoadOp::eClear)
				.setStoreOp(vk::AttachmentStoreOp::eStore)
				.setClearValue(vk::ClearValue().setColor(vk::ClearColorValue(std::array<float, 4>{ 0.05f, 0.05f, 0.05f, 1.0f })))
				.setResolveMode(vk::ResolveModeFlagBits::eAverage)
				.setResolveImageView(**m_hdrTarget.colorImageView)
				.setResolveImageLayout(vk::ImageLayout::eColorAttachmentOptimal);

			vk::RenderingAttachmentInfo msaaDepthAttach = vk::RenderingAttachmentInfo()
				.setImageView(**m_msaa.depthImageView)
				.setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
				.setLoadOp(vk::AttachmentLoadOp::eClear)
				.setStoreOp(vk::AttachmentStoreOp::eDontCare)
				.setClearValue(vk::ClearValue().setDepthStencil(vk::ClearDepthStencilValue(1.0f, 0)));

			vk::RenderingInfo skyRenderingInfo = vk::RenderingInfo()
				.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), window.swapChainExtent))
				.setLayerCount(1)
				.setColorAttachments(msaaColorAttach)
				.setPDepthAttachment(&msaaDepthAttach);

			cmdPool.cmdBuffer.beginRendering(skyRenderingInfo);
			vk::Viewport skyViewport(0.0f, 0.0f,
				static_cast<float>(window.swapChainExtent.width),
				static_cast<float>(window.swapChainExtent.height),
				0.0f, 1.0f);
			vk::Rect2D skyScissor(vk::Offset2D(0, 0), window.swapChainExtent);
			cmdPool.cmdBuffer.setViewport(0, skyViewport);
			cmdPool.cmdBuffer.setScissor(0, skyScissor);
			if (debugState.enableIBL)
			{
				m_ibl.renderSkybox(cmdPool.cmdBuffer, liveView, liveProj);
			}
			cmdPool.cmdBuffer.endRendering();

			// 4. Meshes + Grid into 4x MSAA color (resolved to 1x HDR) + 4x MSAA depth
			cmdPool.recordCommandBuffer(
				cmdPool.cmdBuffer,
				device.logicalDevice,
				device.physicalDevice,
				**m_msaa.colorImageView,
				**m_hdrTarget.colorImageView,
				**m_msaa.depthImageView,
				window.swapChainExtent,
				pipeline,
				model, descriptorSet, liveView,
				liveProj, modelMatrix, camera,
				debugState.enableGrid,
				vk::Buffer(indirectBuffer),
				m_indirectDrawCount,
				ui.enableFrustumCulling);

			if (debugState.selectedNode >= 0 || m_freezeFrustum)
			{
				if (debugState.selectedNode >= 0)
				{
					m_debugLines.appendNodeDebug(
						model,
						static_cast<uint32_t>(debugState.selectedNode),
						debugState.showBounds,
						debugState.showPivotAxes);
				}

				if (m_freezeFrustum)
				{
					m_debugLines.appendFrustum(glm::inverse(m_frozenViewProj), glm::vec3(1.0f, 0.85f, 0.1f));
				}

				vk::RenderingAttachmentInfo dbgColor = vk::RenderingAttachmentInfo()
					.setImageView(**m_msaa.colorImageView)
					.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
					.setLoadOp(vk::AttachmentLoadOp::eLoad)
					.setStoreOp(vk::AttachmentStoreOp::eStore)
					.setResolveMode(vk::ResolveModeFlagBits::eAverage)
					.setResolveImageView(**m_hdrTarget.colorImageView)
					.setResolveImageLayout(vk::ImageLayout::eColorAttachmentOptimal);

				vk::RenderingAttachmentInfo dbgDepth = vk::RenderingAttachmentInfo()
					.setImageView(**m_msaa.depthImageView)
					.setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
					.setLoadOp(vk::AttachmentLoadOp::eLoad)
					.setStoreOp(vk::AttachmentStoreOp::eDontCare);

				cmdPool.cmdBuffer.beginRendering(vk::RenderingInfo()
					.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), window.swapChainExtent))
					.setLayerCount(1)
					.setColorAttachments(dbgColor)
					.setPDepthAttachment(&dbgDepth));

				m_debugLines.uploadAndDraw(cmdPool.cmdBuffer, window.swapChainExtent, liveVP);
				cmdPool.cmdBuffer.endRendering();
			}

			// 5. Resolve/HDR image -> ShaderReadOnly for Bloom + Tone Mapping
			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_hdrTarget.colorImage,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::ImageLayout::eShaderReadOnlyOptimal,
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::AccessFlagBits2::eShaderRead,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::PipelineStageFlagBits2::eFragmentShader,
				vk::ImageAspectFlagBits::eColor);

			if (debugState.enableBloom)
			{
				m_bloom.render(cmdPool.cmdBuffer, window, window.swapChainExtent, 0.5f, 0.012f);
			}

			// 6. Swapchain image -> ColorAttachmentOptimal for Tone Map + UI
			window.transitionImageLayout(cmdPool.cmdBuffer,
				window.swapChainImages[imageIndex],
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::ImageAspectFlagBits::eColor);

			const uint32_t tonemapFlags = debugState.enableBloom ? 1u : 0u;
			m_hdrTarget.renderToneMap(
				cmdPool.cmdBuffer,
				*window.swapChainImageViews[imageIndex],
				window.swapChainExtent,
				debugState.exposure,
				debugState.bloomStrength,
				tonemapFlags);

			// 7. UI Rendering on top of tone-mapped swapchain image (single beginRendering / endRendering)
			vk::RenderingAttachmentInfo uiColorAttachment = vk::RenderingAttachmentInfo()
				.setImageView(*window.swapChainImageViews[imageIndex])
				.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
				.setLoadOp(vk::AttachmentLoadOp::eLoad)
				.setStoreOp(vk::AttachmentStoreOp::eStore);

			vk::RenderingInfo uiRenderingInfo = vk::RenderingInfo()
				.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), window.swapChainExtent))
				.setLayerCount(1)
				.setColorAttachments(uiColorAttachment);

			cmdPool.cmdBuffer.beginRendering(uiRenderingInfo);
			{
				vk::Viewport uiViewport(0.0f, 0.0f,
					static_cast<float>(window.swapChainExtent.width),
					static_cast<float>(window.swapChainExtent.height),
					0.0f, 1.0f);
				vk::Rect2D uiScissor(vk::Offset2D(0, 0), window.swapChainExtent);
				cmdPool.cmdBuffer.setViewport(0, uiViewport);
				cmdPool.cmdBuffer.setScissor(0, uiScissor);
			}
			if (ImDrawData* drawData = ImGui::GetDrawData(); drawData != nullptr && drawData->CmdListsCount > 0)
			{
				ImGui_ImplVulkan_RenderDrawData(drawData, *cmdPool.cmdBuffer);
			}
			cmdPool.cmdBuffer.endRendering();
		}

		window.transitionImageLayout(cmdPool.cmdBuffer, window.swapChainImages[imageIndex],
			vk::ImageLayout::eColorAttachmentOptimal,
			vk::ImageLayout::ePresentSrcKHR,
			vk::AccessFlagBits2::eColorAttachmentWrite,
			vk::AccessFlags2(),
			vk::PipelineStageFlagBits2::eColorAttachmentOutput,
			vk::PipelineStageFlagBits2::eBottomOfPipe,
			vk::ImageAspectFlagBits::eColor);

		cmdPool.cmdBuffer.end();

		vk::PipelineStageFlags waitStages[] = { vk::PipelineStageFlagBits::eColorAttachmentOutput };

		vk::SubmitInfo submitInfo = vk::SubmitInfo()
			.setWaitSemaphores(*pipeline.imageAvailableSemaphores)
			.setWaitDstStageMask(waitStages)
			.setCommandBuffers(*cmdPool.cmdBuffer)
			.setSignalSemaphores(*pipeline.renderFinishedSemaphores[imageIndex]);
		device.graphicsQueue.submit(submitInfo, *pipeline.renderFence);

		vk::PresentInfoKHR presentInfo = vk::PresentInfoKHR()
			.setWaitSemaphores(*pipeline.renderFinishedSemaphores[imageIndex])
			.setSwapchains(*window.swapChain)
			.setImageIndices(imageIndex);
		try
		{
			auto presentResult = device.graphicsQueue.presentKHR(presentInfo);
			if (presentResult == vk::Result::eSuboptimalKHR)
			{
				device.logicalDevice.waitIdle();
			}
		}
		catch (const vk::OutOfDateKHRError&)
		{
			device.logicalDevice.waitIdle();
		}
	}
}