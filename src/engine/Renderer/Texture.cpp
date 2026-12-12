#include "Texture.h"

namespace VKRENDERER 
{
	Texture::Texture()
	{}

	Texture::~Texture()
	{}

	void Texture::loadFromFile(const char* filePath, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator& allocator)
	{
		pixels = stbi_load(filePath, &width, &height, &channels, STBI_rgb_alpha);
		if (!pixels)
			throw std::runtime_error("Failed to laod Texture...");
		imageSize = width * height * 4;
		
		vk::BufferCreateInfo vkBufferCreateInfo = vk::BufferCreateInfo()
			.setSize(imageSize)
			.setUsage(vk::BufferUsageFlagBits::eTransferSrc)
			.setSharingMode(vk::SharingMode::eExclusive);

		VmaAllocationCreateInfo allocInfo = {};
		allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VkBuffer stagingBuffer = VK_NULL_HANDLE;
		VmaAllocation stagingAllocation = VK_NULL_HANDLE;
		VmaAllocationInfo stagingAllocInfo = {};

		vmaCreateBuffer(allocator, vkBufferCreateInfo, &allocInfo, &stagingBuffer, &stagingAllocation, &stagingAllocInfo);

		memcpy(stagingAllocInfo.pMappedData, pixels, imageSize);
		stbi_image_free(pixels);

		vk::ImageCreateInfo imageCreateInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setExtent(vk::Extent3D(width, height, 1))
			.setFormat(isSrgb ? vk::Format::eR8G8B8A8Srgb : vk::Format::eR8G8B8A8Unorm)
			.setTiling(vk::ImageTiling::eOptimal)
			.setUsage(vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled)
			.setMipLevels(1)
			.setArrayLayers(1)
			.setSamples(vk::SampleCountFlagBits::e1);

		VmaAllocationCreateInfo imageAllocInfo = {};
		imageAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		vmaCreateImage(allocator, imageCreateInfo, &imageAllocInfo, &image, &allocation, nullptr);

		vk::ImageViewCreateInfo imageViewCreateInfo = vk::ImageViewCreateInfo()
			.setViewType(vk::ImageViewType::e2D)
			.setImage(image)
			.setFormat(isSrgb ? vk::Format::eR8G8B8A8Srgb : vk::Format::eR8G8B8A8Unorm)
			.setSubresourceRange(vk::ImageSubresourceRange()
				.setAspectMask(vk::ImageAspectFlagBits::eColor)
				.setBaseMipLevel(0)
				.setLevelCount(1)
				.setLayerCount(1)
				.setBaseArrayLayer(0)
			);

		imageView = vk::raii::ImageView(device.logicalDevice, imageViewCreateInfo);

		// Sampler
		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eLinear)
			.setMinFilter(vk::Filter::eLinear)
			.setAddressModeU(vk::SamplerAddressMode::eRepeat)
			.setAddressModeV(vk::SamplerAddressMode::eRepeat)
			.setAddressModeW(vk::SamplerAddressMode::eRepeat)
			.setAnisotropyEnable(vk::False)
			.setBorderColor(vk::BorderColor::eIntOpaqueBlack)
			.setUnnormalizedCoordinates(vk::False)
			.setCompareEnable(vk::False)
			.setMipmapMode(vk::SamplerMipmapMode::eLinear);

		sampler = device.logicalDevice.createSampler(samplerInfo);

		vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
			.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
		cmdBuffer.begin(beginInfo);

		window.transitionImageLayout(cmdBuffer, image, 
			vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal, 
			vk::AccessFlagBits2::eNone, vk::AccessFlagBits2::eTransferWrite, 
			vk::PipelineStageFlagBits2::eTopOfPipe, vk::PipelineStageFlagBits2::eTransfer);

		vk::BufferImageCopy imageCopy = vk::BufferImageCopy()
			.setImageSubresource(vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1))
			.setImageExtent(vk::Extent3D(width, height, 1));

		cmdBuffer.copyBufferToImage(stagingBuffer, image, vk::ImageLayout::eTransferDstOptimal, imageCopy);

		window.transitionImageLayout(cmdBuffer, image,
			vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
			vk::AccessFlagBits2::eTransferWrite, vk::AccessFlagBits2::eShaderRead,
			vk::PipelineStageFlagBits2::eTransfer, vk::PipelineStageFlagBits2::eFragmentShader);

		cmdBuffer.end();

		vk::PipelineStageFlags waitStages[] = { vk::PipelineStageFlagBits::eColorAttachmentOutput };

		vk::SubmitInfo submitInfo = vk::SubmitInfo()
			.setCommandBuffers(*cmdBuffer);

		device.graphicsQueue.submit(submitInfo);
		device.graphicsQueue.waitIdle();

		vmaDestroyBuffer(allocator, stagingBuffer, stagingAllocation);
	}

	void Texture::loadFromMemory(const unsigned char* data, size_t size, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator& allocator, bool isSrgb)
	{
		pixels = stbi_load_from_memory(
			reinterpret_cast<const stbi_uc*>(data),
			static_cast<int>(size),
			&width, &height, &channels, STBI_rgb_alpha
		);
		if (!pixels)
			throw std::runtime_error("Failed to decode embedded Texture...");
		imageSize = static_cast<vk::DeviceSize>(width) * height * 4;

		vk::BufferCreateInfo vkBufferCreateInfo = vk::BufferCreateInfo()
			.setSize(imageSize)
			.setUsage(vk::BufferUsageFlagBits::eTransferSrc)
			.setSharingMode(vk::SharingMode::eExclusive);

		VmaAllocationCreateInfo allocInfo = {};
		allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VkBuffer stagingBuffer = VK_NULL_HANDLE;
		VmaAllocation stagingAllocation = VK_NULL_HANDLE;
		VmaAllocationInfo stagingAllocInfo = {};

		vmaCreateBuffer(allocator, vkBufferCreateInfo, &allocInfo, &stagingBuffer, &stagingAllocation, &stagingAllocInfo);

		memcpy(stagingAllocInfo.pMappedData, pixels, static_cast<size_t>(imageSize));
		stbi_image_free(pixels);

		vk::ImageCreateInfo imageCreateInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setExtent(vk::Extent3D(width, height, 1))
			.setFormat(isSrgb ? vk::Format::eR8G8B8A8Srgb : vk::Format::eR8G8B8A8Unorm)
			.setTiling(vk::ImageTiling::eOptimal)
			.setUsage(vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled)
			.setMipLevels(1)
			.setArrayLayers(1)
			.setSamples(vk::SampleCountFlagBits::e1);

		VmaAllocationCreateInfo imageAllocInfo = {};
		imageAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		vmaCreateImage(allocator, imageCreateInfo, &imageAllocInfo, &image, &allocation, nullptr);

		vk::ImageViewCreateInfo imageViewCreateInfo = vk::ImageViewCreateInfo()
			.setViewType(vk::ImageViewType::e2D)
			.setImage(image)
			.setFormat(isSrgb ? vk::Format::eR8G8B8A8Srgb : vk::Format::eR8G8B8A8Unorm)
			.setSubresourceRange(vk::ImageSubresourceRange()
				.setAspectMask(vk::ImageAspectFlagBits::eColor)
				.setBaseMipLevel(0)
				.setLevelCount(1)
				.setLayerCount(1)
				.setBaseArrayLayer(0)
			);

		imageView = vk::raii::ImageView(device.logicalDevice, imageViewCreateInfo);

		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eLinear)
			.setMinFilter(vk::Filter::eLinear)
			.setAddressModeU(vk::SamplerAddressMode::eRepeat)
			.setAddressModeV(vk::SamplerAddressMode::eRepeat)
			.setAddressModeW(vk::SamplerAddressMode::eRepeat)
			.setAnisotropyEnable(vk::False)
			.setBorderColor(vk::BorderColor::eIntOpaqueBlack)
			.setUnnormalizedCoordinates(vk::False)
			.setCompareEnable(vk::False)
			.setMipmapMode(vk::SamplerMipmapMode::eLinear);

		sampler = device.logicalDevice.createSampler(samplerInfo);

		vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
			.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
		cmdBuffer.begin(beginInfo);

		window.transitionImageLayout(cmdBuffer, image,
			vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
			vk::AccessFlagBits2::eNone, vk::AccessFlagBits2::eTransferWrite,
			vk::PipelineStageFlagBits2::eTopOfPipe, vk::PipelineStageFlagBits2::eTransfer);

		vk::BufferImageCopy imageCopy = vk::BufferImageCopy()
			.setImageSubresource(vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1))
			.setImageExtent(vk::Extent3D(width, height, 1));

		cmdBuffer.copyBufferToImage(stagingBuffer, image, vk::ImageLayout::eTransferDstOptimal, imageCopy);

		window.transitionImageLayout(cmdBuffer, image,
			vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
			vk::AccessFlagBits2::eTransferWrite, vk::AccessFlagBits2::eShaderRead,
			vk::PipelineStageFlagBits2::eTransfer, vk::PipelineStageFlagBits2::eFragmentShader);

		cmdBuffer.end();

		vk::SubmitInfo submitInfo = vk::SubmitInfo()
			.setCommandBuffers(*cmdBuffer);

		device.graphicsQueue.submit(submitInfo);
		device.graphicsQueue.waitIdle();

		vmaDestroyBuffer(allocator, stagingBuffer, stagingAllocation);
	}

	void Texture::loadFromRGBA8(const uint8_t* rgbaData, uint32_t width, uint32_t height, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator allocator, bool isSrgb)
	{
		imageSize = width * height * 4;
		vk::Format imageFormat = isSrgb
			? vk::Format::eR8G8B8A8Srgb
			: vk::Format::eR8G8B8A8Unorm;

		vk::BufferCreateInfo stagingBufInfo = vk::BufferCreateInfo()
			.setSize(imageSize)
			.setUsage(vk::BufferUsageFlagBits::eTransferSrc)
			.setSharingMode(vk::SharingMode::eExclusive);

		VmaAllocationCreateInfo stagingAllocInfo{};
		stagingAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		stagingAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
			VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VkBuffer stagingBuffer = VK_NULL_HANDLE;
		VmaAllocation stagingAllocation = nullptr;
		VmaAllocationInfo stagingAllocOut{};
		vmaCreateBuffer(allocator, stagingBufInfo, &stagingAllocInfo, &stagingBuffer, &stagingAllocation, &stagingAllocOut);
		memcpy(stagingAllocOut.pMappedData, rgbaData, imageSize);

		vk::ImageCreateInfo imgInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setFormat(imageFormat)
			.setExtent(vk::Extent3D(width, height, 1))
			.setMipLevels(1)
			.setArrayLayers(1)
			.setSamples(vk::SampleCountFlagBits::e1)
			.setTiling(vk::ImageTiling::eOptimal)
			.setUsage(vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled)
			.setSharingMode(vk::SharingMode::eExclusive)
			.setInitialLayout(vk::ImageLayout::eUndefined);

		VmaAllocationCreateInfo imgAllocInfo{};
		imgAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

		VkImage rawImg = VK_NULL_HANDLE;
		VmaAllocation rawAlloc = nullptr;
		vmaCreateImage(allocator, imgInfo, &imgAllocInfo, &rawImg, &rawAlloc, nullptr);

		image = rawImg;
		allocation = rawAlloc;

		vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
			.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
		cmdBuffer.begin(beginInfo);

		window.transitionImageLayout(
			cmdBuffer,
			image,
			vk::ImageLayout::eUndefined,
			vk::ImageLayout::eTransferDstOptimal,
			vk::AccessFlags2{},
			vk::AccessFlagBits2::eTransferWrite,
			vk::PipelineStageFlagBits2::eTopOfPipe,
			vk::PipelineStageFlagBits2::eTransfer);

		vk::BufferImageCopy region = vk::BufferImageCopy()
			.setImageSubresource(vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1))
			.setImageExtent(vk::Extent3D(width, height, 1));

		cmdBuffer.copyBufferToImage(stagingBuffer, image, vk::ImageLayout::eTransferDstOptimal, region);

		window.transitionImageLayout(
			cmdBuffer,
			image,
			vk::ImageLayout::eTransferDstOptimal,
			vk::ImageLayout::eShaderReadOnlyOptimal,
			vk::AccessFlagBits2::eTransferWrite,
			vk::AccessFlagBits2::eShaderRead,
			vk::PipelineStageFlagBits2::eTransfer,
			vk::PipelineStageFlagBits2::eFragmentShader);

		cmdBuffer.end();

		vk::SubmitInfo submitInfo = vk::SubmitInfo()
			.setCommandBuffers(*cmdBuffer);
		device.graphicsQueue.submit(submitInfo);
		device.graphicsQueue.waitIdle();

		vmaDestroyBuffer(allocator, stagingBuffer, stagingAllocation);

		vk::ImageViewCreateInfo viewInfo = vk::ImageViewCreateInfo()
			.setImage(image)
			.setViewType(vk::ImageViewType::e2D)
			.setFormat(imageFormat)
			.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
		imageView = vk::raii::ImageView(device.logicalDevice, viewInfo);

		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eLinear)
			.setMinFilter(vk::Filter::eLinear)
			.setAddressModeU(vk::SamplerAddressMode::eRepeat)
			.setAddressModeV(vk::SamplerAddressMode::eRepeat)
			.setAddressModeW(vk::SamplerAddressMode::eRepeat)
			.setAnisotropyEnable(vk::False)
			.setBorderColor(vk::BorderColor::eIntOpaqueBlack)
			.setUnnormalizedCoordinates(vk::False)
			.setCompareEnable(vk::False)
			.setMipmapMode(vk::SamplerMipmapMode::eLinear);
		sampler = device.logicalDevice.createSampler(samplerInfo);
	}

	void Texture::loadHDRFromFile(const char* filePath, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator allocator)
	{
		int texWidth = 0, texHeight = 0, texChannels = 0;
		float* hdrData = stbi_loadf(filePath, &texWidth, &texHeight, &texChannels, STBI_rgb_alpha);
		if (!hdrData)
			throw std::runtime_error("Failed to load HDR environment map...");

		width = texWidth;
		height = texHeight;
		channels = texChannels;
		isSrgb = false;
		imageSize = static_cast<uint32_t>(width) * height * 4u * sizeof(float);

		vk::Format hdrFormat = vk::Format::eR32G32B32A32Sfloat;

		vk::BufferCreateInfo stagingInfo = vk::BufferCreateInfo()
			.setSize(imageSize)
			.setUsage(vk::BufferUsageFlagBits::eTransferSrc)
			.setSharingMode(vk::SharingMode::eExclusive);

		VmaAllocationCreateInfo stagingAllocInfo{};
		stagingAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;
		stagingAllocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
			VMA_ALLOCATION_CREATE_MAPPED_BIT;

		VkBuffer rawStagingBuf = VK_NULL_HANDLE;
		VmaAllocation rawStagingAlloc = nullptr;
		VmaAllocationInfo stagingMapped{};
		vmaCreateBuffer(allocator, stagingInfo, &stagingAllocInfo, &rawStagingBuf, &rawStagingAlloc, &stagingMapped);
		memcpy(stagingMapped.pMappedData, hdrData, imageSize);
		stbi_image_free(hdrData);

		vk::ImageCreateInfo imgInfo = vk::ImageCreateInfo()
			.setImageType(vk::ImageType::e2D)
			.setExtent(vk::Extent3D(static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1))
			.setMipLevels(1)
			.setArrayLayers(1)
			.setFormat(hdrFormat)
			.setTiling(vk::ImageTiling::eOptimal)
			.setUsage(vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled)
			.setSharingMode(vk::SharingMode::eExclusive)
			.setSamples(vk::SampleCountFlagBits::e1);

		VmaAllocationCreateInfo imgAllocInfo{};
		imgAllocInfo.usage = VMA_MEMORY_USAGE_AUTO;

		VkImage rawImg = VK_NULL_HANDLE;
		VmaAllocation rawImgAlloc = nullptr;
		vmaCreateImage(allocator, imgInfo, &imgAllocInfo, &rawImg, &rawImgAlloc, nullptr);

		image = rawImg;
		allocation = rawImgAlloc;

		vk::CommandBufferBeginInfo beginInfo = vk::CommandBufferBeginInfo()
			.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
		cmdBuffer.begin(beginInfo);

		window.transitionImageLayout(
			cmdBuffer,
			image,
			vk::ImageLayout::eUndefined,
			vk::ImageLayout::eTransferDstOptimal,
			vk::AccessFlags2{},
			vk::AccessFlagBits2::eTransferWrite,
			vk::PipelineStageFlagBits2::eTopOfPipe,
			vk::PipelineStageFlagBits2::eTransfer);

		vk::BufferImageCopy copyRegion = vk::BufferImageCopy()
			.setImageSubresource(vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1))
			.setImageExtent(vk::Extent3D(static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1));

		cmdBuffer.copyBufferToImage(rawStagingBuf, image, vk::ImageLayout::eTransferDstOptimal, copyRegion);

		window.transitionImageLayout(
			cmdBuffer,
			image,
			vk::ImageLayout::eTransferDstOptimal,
			vk::ImageLayout::eShaderReadOnlyOptimal,
			vk::AccessFlagBits2::eTransferWrite,
			vk::AccessFlagBits2::eShaderRead,
			vk::PipelineStageFlagBits2::eTransfer,
			vk::PipelineStageFlagBits2::eFragmentShader);

		cmdBuffer.end();

		vk::SubmitInfo submitInfo = vk::SubmitInfo()
			.setCommandBuffers(*cmdBuffer);
		device.graphicsQueue.submit(submitInfo);
		device.graphicsQueue.waitIdle();

		vmaDestroyBuffer(allocator, rawStagingBuf, rawStagingAlloc);

		vk::ImageViewCreateInfo viewInfo = vk::ImageViewCreateInfo()
			.setImage(image)
			.setViewType(vk::ImageViewType::e2D)
			.setFormat(hdrFormat)
			.setSubresourceRange(vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1));
		imageView = vk::raii::ImageView(device.logicalDevice, viewInfo);

		vk::SamplerCreateInfo samplerInfo = vk::SamplerCreateInfo()
			.setMagFilter(vk::Filter::eLinear)
			.setMinFilter(vk::Filter::eLinear)
			.setAddressModeU(vk::SamplerAddressMode::eRepeat)
			.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
			.setMipmapMode(vk::SamplerMipmapMode::eLinear);
		sampler = device.logicalDevice.createSampler(samplerInfo);
	}
}
