#include "vlk.h"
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

		// 3. Destroy model, textures, buffers, and IBL resources before VMA allocator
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

		m_ibl.destroy(allocator);
		m_shadowMap.destroy(allocator);
		m_hdrTarget.destroy(allocator);

		// 4. Destroy VMA allocator after all VMA images/buffers are freed
		if (allocator != nullptr)
		{
			vmaDestroyAllocator(allocator);
			allocator = nullptr;
		}

		// 5. Destroy Vulkan RAII handles (descriptors, command pool/buffers, pipelines, swapchain, views)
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
		// Creating Window
		uint32_t width = 1920, height = 1080;
		const char* title = "Rendering Engine";
		m_window = window.initWindow(width, height, title);
		inputSystem.Init(m_window);

		// Creating Vulkan Instance and Setting up Validation Layers
		vulkanInstance.init(ctx);

		// Creating surface for rendering
		window.initSurface(vulkanInstance.instance, m_window);
		m_Surface = &window.surface;

		// Choosing appropriate physical device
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

		// Initializing VMA Allocator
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

		// Creating Depth Resources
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

		// Tracy GPU initialization
		tracyContext = TracyVkContext(
			*vulkanInstance.instance,
			*device.physicalDevice,
			*device.logicalDevice,
			*device.graphicsQueue,
			*cmdPool.cmdBuffer,
			vmaVulkanFunctions.vkGetInstanceProcAddr,
			vmaVulkanFunctions.vkGetDeviceProcAddr
		);

		// Model loading
		model = std::move(mesh.loadFromFile("assets/GLB/ABeautifulGame.glb", device, *m_cmdBuffer, window, allocator));

		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eNearest)
			.setMinFilter(vk::Filter::eNearest)
			.setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
			.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);
		depthSampler = vk::raii::Sampler(device.logicalDevice, samplerInfo);

		pipeline.createSyncObjects(device.logicalDevice, static_cast<uint32_t>(window.swapChainImages.size()));
		ui.init(window, device, vulkanInstance.instance);

		depthTextureID = ImGui_ImplVulkan_AddTexture(*depthSampler, *window.depthSampleView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

		// Loading IBL pipeline (Cubemap, Skybox, Irradiance, Prefilter, BRDF LUT, Shadow Map, HDR Target)
		m_ibl.initFromEquirectangular("assets/HDR/studio_env.hdr", device, *m_cmdBuffer, window, allocator, "shaders/cubemap.vert.spv", "shaders/equirect_to_cubemap.frag.spv", 512);
		m_ibl.initSkybox(device, allocator, HDRTarget::HDR_FORMAT, vk::Format::eUndefined, "shaders/cubemap.vert.spv", "shaders/skybox.frag.spv");
		m_ibl.initIrradiance(device, *m_cmdBuffer, allocator, "shaders/cubemap.vert.spv", "shaders/irradiance.frag.spv", 32);
		m_ibl.initPrefilter(device, *m_cmdBuffer, allocator, "shaders/cubemap.vert.spv", "shaders/prefilter.frag.spv", 128, 5);
		m_ibl.initBrdfLut(device, *m_cmdBuffer, allocator, "shaders/fullscreen.vert.spv", "shaders/brdf_lut.frag.spv", 512);
		m_shadowMap.init(device, allocator, "shaders/shadow.vert.spv", 2048);
		m_hdrTarget.init(device, allocator, window.swapChainExtent, window.swapChainSurfaceFormat.format, "shaders/fullscreen.vert.spv", "shaders/tonemap.frag.spv");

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
				.setDescriptorCount(1)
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

		// Scene UBO (binding = 1)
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

		vk::DescriptorBufferInfo bufferInfo = vk::DescriptorBufferInfo()
			.setBuffer(sceneUboBuffer)
			.setOffset(0)
			.setRange(sizeof(SceneUBO));

		vk::WriteDescriptorSet uboWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(1)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPBufferInfo(&bufferInfo)
			.setDescriptorType(vk::DescriptorType::eUniformBuffer);

		// Material SSBO (binding = 2)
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
		memcpy(matAllocOut.pMappedData, materials.data(), static_cast<size_t>(matBufSize));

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

		// Irradiance Cubemap (binding = 3)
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

		// Prefilter Specular Cubemap (binding = 4)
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

		// BRDF Integration LUT (binding = 5)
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
		
		// Shadow Map (binding = 6)
		vk::DescriptorImageInfo shadowInfo = vk::DescriptorImageInfo()
			.setSampler(**m_shadowMap.sampler)
			.setImageView(**m_shadowMap.imageView)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

		vk::WriteDescriptorSet shadowWriteSet = vk::WriteDescriptorSet()
			.setDstSet(*descriptorSet)
			.setDstBinding(6)
			.setDstArrayElement(0)
			.setDescriptorCount(1)
			.setPImageInfo(&shadowInfo)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler);

		std::array<vk::WriteDescriptorSet, 7> writes = {
			writeSet, uboWriteSet, matWriteSet, irrWriteSet, prefWriteSet, brdfWriteSet, shadowWriteSet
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
			ui.renderFrame(camera, depthTextureID);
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

			SceneUBO sceneData{};
			sceneData.view = camera.getViewMatrix();
			sceneData.proj = camera.getProjectionMatrix();
			sceneData.cameraPos = glm::vec4(camera.getPosition(), 1.0f);

			sceneData.lightSpaceMatrix = ShadowMap::computeLightSpaceMatrix(
				glm::vec3(0.5f, 1.0f, 0.3f),
				glm::vec3(0.0f),
				25.0f,
				1.0f,
				100.0f);
			memcpy(sceneUboMapped, &sceneData, sizeof(SceneUBO));

			// Shadow Map Pass: transition depth image -> render shadow map -> transition to shader read
			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_shadowMap.image,
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eDepthAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eDepthStencilAttachmentWrite | vk::AccessFlagBits2::eDepthStencilAttachmentRead,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
				vk::ImageAspectFlagBits::eDepth);

			m_shadowMap.render(cmdPool.cmdBuffer, model, modelMatrix, sceneData.lightSpaceMatrix);

			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_shadowMap.image,
				vk::ImageLayout::eDepthAttachmentOptimal,
				vk::ImageLayout::eShaderReadOnlyOptimal,
				vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
				vk::AccessFlagBits2::eShaderRead,
				vk::PipelineStageFlagBits2::eLateFragmentTests,
				vk::PipelineStageFlagBits2::eFragmentShader,
				vk::ImageAspectFlagBits::eDepth);

			// Transition offscreen HDR color image and depth image layouts
			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_hdrTarget.colorImage,
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::ImageAspectFlagBits::eColor);

			window.transitionImageLayout(cmdPool.cmdBuffer, static_cast<vk::Image>(window.depthImage),
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eDepthAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eDepthStencilAttachmentWrite | vk::AccessFlagBits2::eDepthStencilAttachmentRead,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
				vk::ImageAspectFlagBits::eDepth);

			// Rendering Skybox into HDR target first
			vk::RenderingAttachmentInfo skyColorAttachment = vk::RenderingAttachmentInfo()
				.setImageView(**m_hdrTarget.colorImageView)
				.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
				.setLoadOp(vk::AttachmentLoadOp::eClear)
				.setStoreOp(vk::AttachmentStoreOp::eStore)
				.setClearValue(vk::ClearValue().setColor(vk::ClearColorValue(std::array<float, 4>{ 0.05f, 0.05f, 0.05f, 1.0f })));

			vk::RenderingInfo skyRenderingInfo = vk::RenderingInfo()
				.setRenderArea(vk::Rect2D(vk::Offset2D(0, 0), window.swapChainExtent))
				.setLayerCount(1)
				.setColorAttachments(skyColorAttachment);

			cmdPool.cmdBuffer.beginRendering(skyRenderingInfo);
			vk::Viewport skyViewport(0.0f, 0.0f,
				static_cast<float>(window.swapChainExtent.width),
				static_cast<float>(window.swapChainExtent.height),
				0.0f, 1.0f);
			vk::Rect2D skyScissor(vk::Offset2D(0, 0), window.swapChainExtent);
			cmdPool.cmdBuffer.setViewport(0, skyViewport);
			cmdPool.cmdBuffer.setScissor(0, skyScissor);
			m_ibl.renderSkybox(cmdPool.cmdBuffer, camera.getViewMatrix(), camera.getProjectionMatrix());
			cmdPool.cmdBuffer.endRendering();

			// Render meshes + grid into HDR target
			cmdPool.recordCommandBuffer(device.logicalDevice,
				device.physicalDevice,
				**m_hdrTarget.colorImageView,
				window.depthImageView,
				window.swapChainExtent,
				pipeline,
				model, descriptorSet, camera.getViewMatrix(),
				camera.getProjectionMatrix(), modelMatrix, camera);

			window.transitionImageLayout(cmdPool.cmdBuffer, static_cast<vk::Image>(window.depthImage),
				vk::ImageLayout::eDepthAttachmentOptimal,
				vk::ImageLayout::eShaderReadOnlyOptimal,
				vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
				vk::AccessFlagBits2::eShaderRead,
				vk::PipelineStageFlagBits2::eLateFragmentTests,
				vk::PipelineStageFlagBits2::eFragmentShader,
				vk::ImageAspectFlagBits::eDepth);

			// HDR image -> ShaderReadOnly for Tone Mapping pass
			window.transitionImageLayout(cmdPool.cmdBuffer,
				m_hdrTarget.colorImage,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::ImageLayout::eShaderReadOnlyOptimal,
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::AccessFlagBits2::eShaderRead,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::PipelineStageFlagBits2::eFragmentShader,
				vk::ImageAspectFlagBits::eColor);

			// Swapchain image -> ColorAttachmentOptimal for Tone Map + UI
			window.transitionImageLayout(cmdPool.cmdBuffer,
				window.swapChainImages[imageIndex],
				vk::ImageLayout::eUndefined,
				vk::ImageLayout::eColorAttachmentOptimal,
				vk::AccessFlags2(),
				vk::AccessFlagBits2::eColorAttachmentWrite,
				vk::PipelineStageFlagBits2::eTopOfPipe,
				vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				vk::ImageAspectFlagBits::eColor);

			// ACES Tone Map onto swapchain image
			m_hdrTarget.renderToneMap(
				cmdPool.cmdBuffer,
				*window.swapChainImageViews[imageIndex],
				window.swapChainExtent,
				1.0f);

			// UI Rendering on top of tone-mapped swapchain image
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