#include "Mesh.h"

namespace VKRENDERER
{
	Model Mesh::loadFromFile(const std::string& filePath, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator allocator)
	{
		fastgltf::Expected<fastgltf::GltfDataBuffer> data = fastgltf::GltfDataBuffer::FromPath(filePath);
		if (data.error() != fastgltf::Error::None)
			throw std::runtime_error("Could not Load mesh Data!!!");
	
		fastgltf::Expected<fastgltf::Asset> asset = parser.loadGltf(data.get(), std::filesystem::path(filePath).parent_path(), fastgltf::Options::LoadExternalBuffers);
		if (asset.error() != fastgltf::Error::None)
			throw std::runtime_error("Could not load assets!!!");
	
		Model model;
	
		size_t meshIndex = 0;
		std::unordered_map<size_t, std::vector<size_t>> meshToPrimitives;
		for (const auto& mesh : asset.get().meshes)
		{
			for (const auto& primitive : mesh.primitives)
			{
				Primitive prim;
				prim.firstIndex = static_cast<uint32_t>(allIndices.size());
				prim.vertexOffset = static_cast<uint32_t>(allVertices.size());

				if (primitive.indicesAccessor.has_value())
				{
					// loading Index Buffer data for the primitive
					const auto& indexAccessor = asset.get().accessors[primitive.indicesAccessor.value()];
					prim.indexCount = static_cast<uint32_t>(indexAccessor.count);
					fastgltf::iterateAccessor<uint32_t>(asset.get(), indexAccessor, [&](uint32_t idx) { allIndices.push_back(idx); });

					std::vector<Vertex> localVerts;
					// Loading Position Data
					const auto* posAttr = primitive.findAttribute("POSITION");
					if (posAttr)
					{
						const auto& posAccessor = asset.get().accessors[posAttr->accessorIndex];
						localVerts.resize(posAccessor.count);
						fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), posAccessor, [&](fastgltf::math::fvec3 pos, size_t i) { localVerts[i].pos = glm::vec3(pos.x(), pos.y(), pos.z()); });
					}

					// Loading Normal data
					const auto* normAttr = primitive.findAttribute("NORMAL");
					if (normAttr)
					{
						const auto& normAccessor = asset.get().accessors[normAttr->accessorIndex];
						fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), normAccessor, [&](fastgltf::math::fvec3 n, size_t i) { localVerts[i].normal = glm::vec3(n.x(), n.y(), n.z()); });
					}
					
					// Loading Texture Coordinates
					const auto* texAttr = primitive.findAttribute("TEXCOORD_0");
					if (texAttr)
					{
						const auto& texAccessor = asset.get().accessors[texAttr->accessorIndex];
						if (texAccessor.type == fastgltf::AccessorType::Vec2)
						{
							fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(
								asset.get(), texAccessor,
								[&](fastgltf::math::fvec2 texCoord, size_t i)
								{
									localVerts[i].texCoord = glm::vec2(texCoord.x(), texCoord.y());
								}
							);
						}
					}

					allVertices.insert(allVertices.end(), localVerts.begin(), localVerts.end());
				}

				model.primitives.push_back(prim);
				meshToPrimitives[meshIndex].push_back(model.primitives.size() - 1);
			}
			meshIndex++;
		}

		model.vb.createVertexBuffer(device, allVertices, cmdBuffer, allocator);
		model.ib.createindexBuffer(device, allIndices, cmdBuffer, allocator);

		for (const auto& img : asset.get().images)
		{
			if (const auto* arraySource = std::get_if<fastgltf::sources::Array>(&img.data))
			{
				model.baseColorTexture.loadFromMemory(
					reinterpret_cast<const unsigned char*>(arraySource->bytes.data()),
					arraySource->bytes.size(),
					device, cmdBuffer, window, allocator
				);
				break;
			}
			if (const auto* viewSource = std::get_if<fastgltf::sources::ByteView>(&img.data))
			{
				model.baseColorTexture.loadFromMemory(
					reinterpret_cast<const unsigned char*>(viewSource->bytes.data()),
					viewSource->bytes.size(),
					device, cmdBuffer, window, allocator
				);
				break;
			}
			if (const auto* bvSource = std::get_if<fastgltf::sources::BufferView>(&img.data))
			{
				const auto& bufferView = asset.get().bufferViews[bvSource->bufferViewIndex];
				const auto& buffer = asset.get().buffers[bufferView.bufferIndex];

				if (const auto* bufArray = std::get_if<fastgltf::sources::Array>(&buffer.data))
				{
					const unsigned char* imgBytes = reinterpret_cast<const unsigned char*>(bufArray->bytes.data()) + bufferView.byteOffset;
					model.baseColorTexture.loadFromMemory(
						imgBytes,
						bufferView.byteLength,
						device, cmdBuffer, window, allocator
					);
					break;
				}
				if (const auto* bufVector = std::get_if<fastgltf::sources::Vector>(&buffer.data))
				{
					const unsigned char* imgBytes = reinterpret_cast<const unsigned char*>(bufVector->bytes.data()) + bufferView.byteOffset;
					model.baseColorTexture.loadFromMemory(
						imgBytes,
						bufferView.byteLength,
						device, cmdBuffer, window, allocator
					);
					break;
				}
			}
		}

		return std::move(model);
	}
}