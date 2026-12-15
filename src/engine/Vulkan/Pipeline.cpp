#include "Pipeline.h"


namespace VKRENDERER
{
	Pipeline::Pipeline() {}
	Pipeline::~Pipeline() {}

	vk::raii::ShaderModule Pipeline::createShaderModule(vk::raii::Device& ld, const std::vector<char>& code)
	{
		vk::ShaderModuleCreateInfo shaderModuleCreateInfo = vk::ShaderModuleCreateInfo()
			.setCodeSize(code.size())
			.setPCode(reinterpret_cast<const uint32_t*>(code.data()));
		return vk::raii::ShaderModule(ld, shaderModuleCreateInfo);
	}

	void Pipeline::createGraphicsPipeline(vk::raii::Device& ld, vk::Format surfaceFormat, vk::Format depthFormat)
	{
		// reading spv files...
		auto vertShaderCode = readFile("shaders/main.vert.spv");
		auto fragShaderCode = readFile("shaders/main.frag.spv");

		// creating shader module...
		vk::raii::ShaderModule vertexShader = createShaderModule(ld, vertShaderCode);
		vk::raii::ShaderModule fragmentShader = createShaderModule(ld, fragShaderCode);

		// Shader Stage Create Infos...
		vk::PipelineShaderStageCreateInfo vertexShaderStageCreateInfo = vk::PipelineShaderStageCreateInfo()
			.setStage(vk::ShaderStageFlagBits::eVertex)
			.setModule(*vertexShader)
			.setPName("main");
		vk::PipelineShaderStageCreateInfo fragmentShaderStageCreateInfo = vk::PipelineShaderStageCreateInfo()
			.setStage(vk::ShaderStageFlagBits::eFragment)
			.setModule(*fragmentShader)
			.setPName("main");
		vk::PipelineShaderStageCreateInfo shaderStage[] = { vertexShaderStageCreateInfo, fragmentShaderStageCreateInfo };

		// Vertex input for shaders(Vertex and Index buffers and other data) with appropriate memory allocation
		auto bindingDescription = Vertex::getBindingDescription();
		auto attributeDescription = Vertex::getAttributeDescription();
		vk::PipelineVertexInputStateCreateInfo vertexInputCreateInfo = vk::PipelineVertexInputStateCreateInfo()
			.setVertexBindingDescriptions(bindingDescription)
			.setVertexAttributeDescriptions(attributeDescription);


		vk::PipelineInputAssemblyStateCreateInfo inputAssemblyCreateInfo = vk::PipelineInputAssemblyStateCreateInfo()
			.setTopology(vk::PrimitiveTopology::eTriangleList)
			.setPrimitiveRestartEnable(vk::False);

		constexpr uint32_t MAX_BINDLESS_TEXTURES = 512;

		// Binding = 0 for bindless textures
		vk::DescriptorSetLayoutBinding texBinding{};
		texBinding.binding = 0;
		texBinding.descriptorType = vk::DescriptorType::eCombinedImageSampler;
		texBinding.descriptorCount = MAX_BINDLESS_TEXTURES;
		texBinding.stageFlags = vk::ShaderStageFlagBits::eFragment;
		texBinding.pImmutableSamplers = nullptr;

		// Binding = 1 for SceneUBO uniform buffer
		vk::DescriptorSetLayoutBinding uboBinding{};
		uboBinding.binding = 1;
		uboBinding.descriptorType = vk::DescriptorType::eUniformBuffer;
		uboBinding.descriptorCount = 1;
		uboBinding.stageFlags = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;
		uboBinding.pImmutableSamplers = nullptr;

		// Binding = 2 for MaterialData storage buffer
		vk::DescriptorSetLayoutBinding matBinding{};
		matBinding.binding = 2;
		matBinding.descriptorType = vk::DescriptorType::eStorageBuffer;
		matBinding.descriptorCount = 1;
		matBinding.stageFlags = vk::ShaderStageFlagBits::eFragment;
		matBinding.pImmutableSamplers = nullptr;

		// Binding = 3: Irradiance Cubemap
		vk::DescriptorSetLayoutBinding irrBinding = vk::DescriptorSetLayoutBinding()
			.setBinding(3)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(1)
			.setStageFlags(vk::ShaderStageFlagBits::eFragment);

		// Binding = 4: Prefiltered Specular Cubemap
		vk::DescriptorSetLayoutBinding prefBinding = vk::DescriptorSetLayoutBinding()
			.setBinding(4)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(1)
			.setStageFlags(vk::ShaderStageFlagBits::eFragment);

		// Binding = 5: BRDF Integration LUT (2D)
		vk::DescriptorSetLayoutBinding brdfBinding = vk::DescriptorSetLayoutBinding()
			.setBinding(5)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(1)
			.setStageFlags(vk::ShaderStageFlagBits::eFragment);

		// Binding = 6: Shadow Map (Depth Texture)
		vk::DescriptorSetLayoutBinding shadowBinding = vk::DescriptorSetLayoutBinding()
			.setBinding(6)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(1)
			.setStageFlags(vk::ShaderStageFlagBits::eFragment);

		std::array<vk::DescriptorSetLayoutBinding, 7> bindings = {
			texBinding, uboBinding, matBinding, irrBinding, prefBinding, brdfBinding, shadowBinding
		};
		std::array<vk::DescriptorBindingFlags, 7> bindingFlags = {
			vk::DescriptorBindingFlagBits::ePartiallyBound,
			vk::DescriptorBindingFlags{},
			vk::DescriptorBindingFlags{},
			vk::DescriptorBindingFlags{},
			vk::DescriptorBindingFlags{},
			vk::DescriptorBindingFlags{},
			vk::DescriptorBindingFlags{}
		};

		vk::DescriptorSetLayoutBindingFlagsCreateInfo bindingFlagsInfo =
			vk::DescriptorSetLayoutBindingFlagsCreateInfo().setBindingFlags(bindingFlags);

		vk::DescriptorSetLayoutCreateInfo layoutCreateInfo = vk::DescriptorSetLayoutCreateInfo()
			.setPNext(&bindingFlagsInfo)
			.setBindings(bindings);
		descriptorSetLayout = ld.createDescriptorSetLayout(layoutCreateInfo);

		// Dynamic viewport and Scissors
		std::vector<vk::DynamicState> dynamicState = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
		vk::PipelineDynamicStateCreateInfo dynamicStateCreateInfo = vk::PipelineDynamicStateCreateInfo()
			.setDynamicStates(dynamicState);
		vk::PipelineViewportStateCreateInfo viewPortStateCreateInfo = vk::PipelineViewportStateCreateInfo()
			.setViewportCount(1)
			.setScissorCount(1);
		
		// Rasterizer 
		vk::PipelineRasterizationStateCreateInfo resterizerStateCreateInfo = vk::PipelineRasterizationStateCreateInfo()
			.setDepthClampEnable(vk::False)
			.setRasterizerDiscardEnable(vk::False)
			.setPolygonMode(vk::PolygonMode::eFill)
			.setLineWidth(1.0f)
			.setCullMode(vk::CullModeFlagBits::eFront)
			.setFrontFace(vk::FrontFace::eClockwise)
			.setDepthBiasEnable(vk::False);

		// Depth Stencil
		vk::PipelineDepthStencilStateCreateInfo depthStencilCreateInfo = vk::PipelineDepthStencilStateCreateInfo()
			.setDepthTestEnable(vk::True)
			.setDepthWriteEnable(vk::True)
			.setDepthCompareOp(vk::CompareOp::eLess)
			.setDepthBoundsTestEnable(vk::False)
			.setStencilTestEnable(vk::False);

		// MultiSampling
		vk::PipelineMultisampleStateCreateInfo multisampleCreateInfo = vk::PipelineMultisampleStateCreateInfo()
			.setSampleShadingEnable(vk::False)
			.setRasterizationSamples(vk::SampleCountFlagBits::e1);

		// Color Blending 
		vk::PipelineColorBlendAttachmentState colorBlendAttachment = vk::PipelineColorBlendAttachmentState()
			.setColorWriteMask(
				vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA
			)
			.setBlendEnable(vk::False);
		vk::PipelineColorBlendStateCreateInfo colorBlendCreateInfo = vk::PipelineColorBlendStateCreateInfo()
			.setLogicOpEnable(vk::False)
			.setAttachments(colorBlendAttachment);

		// Pipeline Layout
		vk::PushConstantRange pushConstantRange = vk::PushConstantRange()
			.setStageFlags(vk::ShaderStageFlagBits::eVertex)
			.setOffset(0)
			.setSize(sizeof(glm::mat4) + sizeof(uint32_t));

		vk::PipelineLayoutCreateInfo pipelineLayoutCreateInfo = vk::PipelineLayoutCreateInfo()
			.setPushConstantRanges(pushConstantRange)
			.setSetLayouts(*descriptorSetLayout);

		graphicsPipeLineLayout = vk::raii::PipelineLayout(ld, pipelineLayoutCreateInfo);

		// Dynamic Rendering
		vk::PipelineRenderingCreateInfo renderingCreateInfo = vk::PipelineRenderingCreateInfo()
			.setColorAttachmentFormats(surfaceFormat)
			.setDepthAttachmentFormat(depthFormat);
		// Final Graphics Pipeline Creation
		vk::GraphicsPipelineCreateInfo graphicsPipelineCreateInfo = vk::GraphicsPipelineCreateInfo()
			.setPNext(&renderingCreateInfo)
			.setStages(shaderStage)
			.setPVertexInputState(&vertexInputCreateInfo)
			.setPInputAssemblyState(&inputAssemblyCreateInfo)
			.setPViewportState(&viewPortStateCreateInfo)
			.setPRasterizationState(&resterizerStateCreateInfo)
			.setPDepthStencilState(&depthStencilCreateInfo)
			.setPMultisampleState(&multisampleCreateInfo)
			.setPColorBlendState(&colorBlendCreateInfo)
			.setPDynamicState(&dynamicStateCreateInfo)
			.setLayout(*graphicsPipeLineLayout);

		// Creating graphics Pipeline
		graphicsPipeline = vk::raii::Pipeline(ld, nullptr, graphicsPipelineCreateInfo);
	}

	void Pipeline::createGridPipeline(vk::raii::Device& ld, vk::Format surfaceFormat, vk::Format depthFormat)
	{
		auto vertCode = readFile("shaders/grid.vert.spv");
		auto fragCode = readFile("shaders/grid.frag.spv");

		vk::raii::ShaderModule vertMod = createShaderModule(ld, vertCode);
		vk::raii::ShaderModule fragMod = createShaderModule(ld, fragCode);

		vk::PipelineShaderStageCreateInfo stages[] = {
			vk::PipelineShaderStageCreateInfo()
				.setStage(vk::ShaderStageFlagBits::eVertex)
				.setModule(*vertMod)
				.setPName("main"),
			vk::PipelineShaderStageCreateInfo()
				.setStage(vk::ShaderStageFlagBits::eFragment)
				.setModule(*fragMod)
				.setPName("main")
		};

		// No vertex buffer bindings needed (uses gl_VertexIndex)
		vk::PipelineVertexInputStateCreateInfo vertexInput{};

		vk::PipelineInputAssemblyStateCreateInfo inputAssembly = vk::PipelineInputAssemblyStateCreateInfo()
			.setTopology(vk::PrimitiveTopology::eTriangleList)
			.setPrimitiveRestartEnable(vk::False);

		std::vector<vk::DynamicState> dynamicStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
		vk::PipelineDynamicStateCreateInfo dynamicState = vk::PipelineDynamicStateCreateInfo()
			.setDynamicStates(dynamicStates);

		vk::PipelineViewportStateCreateInfo viewportState = vk::PipelineViewportStateCreateInfo()
			.setViewportCount(1)
			.setScissorCount(1);

		// CullMode = None taaki upar aur neeche dono side se grid dikhe
		vk::PipelineRasterizationStateCreateInfo rasterizer = vk::PipelineRasterizationStateCreateInfo()
			.setDepthClampEnable(vk::False)
			.setRasterizerDiscardEnable(vk::False)
			.setPolygonMode(vk::PolygonMode::eFill)
			.setLineWidth(1.0f)
			.setCullMode(vk::CullModeFlagBits::eNone)
			.setFrontFace(vk::FrontFace::eCounterClockwise)
			.setDepthBiasEnable(vk::False);

		// Depth test ON (chess pieces grid ko occlude karein), depth write OFF
		vk::PipelineDepthStencilStateCreateInfo depthStencil = vk::PipelineDepthStencilStateCreateInfo()
			.setDepthTestEnable(vk::True)
			.setDepthWriteEnable(vk::False)
			.setDepthCompareOp(vk::CompareOp::eLess)
			.setDepthBoundsTestEnable(vk::False)
			.setStencilTestEnable(vk::False);

		vk::PipelineMultisampleStateCreateInfo multisample = vk::PipelineMultisampleStateCreateInfo()
			.setSampleShadingEnable(vk::False)
			.setRasterizationSamples(vk::SampleCountFlagBits::e1);

		// Alpha blending ON for smooth distance fade
		vk::PipelineColorBlendAttachmentState blendAttachment = vk::PipelineColorBlendAttachmentState()
			.setColorWriteMask(
				vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
				vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA
			)
			.setBlendEnable(vk::True)
			.setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
			.setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
			.setColorBlendOp(vk::BlendOp::eAdd)
			.setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
			.setDstAlphaBlendFactor(vk::BlendFactor::eZero)
			.setAlphaBlendOp(vk::BlendOp::eAdd);

		vk::PipelineColorBlendStateCreateInfo colorBlend = vk::PipelineColorBlendStateCreateInfo()
			.setLogicOpEnable(vk::False)
			.setAttachments(blendAttachment);

		// Push constant: view (64B) + proj (64B) + cameraPos (vec3 -> 12B) + gridSize (4B) = 144B (or keep within 128B using vec4!)
		// Better: pack cameraPos.xyz + gridSize into a single vec4 (16B): 64 + 64 + 16 = 144B.
		// Even safer: use mat4 viewProj (64B) + vec4 camPosAndSize (16B) = 80B (fits inside 128B Vulkan minimum!).
		vk::PushConstantRange pcRange = vk::PushConstantRange()
			.setStageFlags(vk::ShaderStageFlagBits::eVertex)
			.setOffset(0)
			.setSize(sizeof(glm::mat4) + sizeof(glm::vec4));

		vk::PipelineLayoutCreateInfo layoutInfo = vk::PipelineLayoutCreateInfo()
			.setPushConstantRanges(pcRange);

		gridPipelineLayout = vk::raii::PipelineLayout(ld, layoutInfo);

		vk::PipelineRenderingCreateInfo renderingInfo = vk::PipelineRenderingCreateInfo()
			.setColorAttachmentFormats(surfaceFormat)
			.setDepthAttachmentFormat(depthFormat);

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
			.setLayout(*gridPipelineLayout);

		gridPipeline = vk::raii::Pipeline(ld, nullptr, pipeInfo);
	}

	std::vector<char> Pipeline::readFile(const std::string& fileName)
	{
		std::ifstream file(fileName, std::ios::ate | std::ios::binary);
		if (!file.is_open())
		{
			spdlog::error("Shader file not found at {}", fileName);
			throw std::runtime_error("No shader file found!!!");
		}
		size_t fileSize = static_cast<size_t>(file.tellg());
		std::vector<char> buffer(fileSize);
		file.seekg(0);
		file.read(buffer.data(), buffer.size());
		file.close();

		return buffer;
	}

	void Pipeline::createSyncObjects(vk::raii::Device& ld, uint32_t swapchainImageCount)
	{
		imageAvailableSemaphores = vk::raii::Semaphore(ld, vk::SemaphoreCreateInfo());

		renderFinishedSemaphores.clear();
		renderFinishedSemaphores.reserve(swapchainImageCount);
		for (uint32_t i = 0; i < swapchainImageCount; ++i)
		{
			renderFinishedSemaphores.emplace_back(ld, vk::SemaphoreCreateInfo());
		}

		renderFence = vk::raii::Fence(ld,
			vk::FenceCreateInfo()
			.setFlags(vk::FenceCreateFlagBits::eSignaled));
	}
}