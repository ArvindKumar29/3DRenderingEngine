#include "Mesh.h"

namespace VKRENDERER
{
	Model Mesh::loadFromFile(const std::string& filePath, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator allocator)
	{
		allVertices.clear();
		allIndices.clear();

		fastgltf::Expected<fastgltf::GltfDataBuffer> data = fastgltf::GltfDataBuffer::FromPath(filePath);
		if (data.error() != fastgltf::Error::None)
			throw std::runtime_error("Could not Load mesh Data!!!");

		fastgltf::Expected<fastgltf::Asset> asset = parser.loadGltf(data.get(), std::filesystem::path(filePath).parent_path(), fastgltf::Options::LoadExternalBuffers);
		if (asset.error() != fastgltf::Error::None)
			throw std::runtime_error("Could not load assets!!!");

		Model model;

		// ============================================================
		// 1. GEOMETRY LOOP (Vertices, Indices, aur model.primitives)
		// ============================================================
		size_t meshIndex = 0;
		std::unordered_map<size_t, std::vector<size_t>> meshToPrimitives;
		for (const auto& mesh : asset.get().meshes)
		{
			for (const auto& primitive : mesh.primitives)
			{
				Primitive prim;
				prim.firstIndex = static_cast<uint32_t>(allIndices.size());
				prim.vertexOffset = static_cast<uint32_t>(allVertices.size());

				std::vector<Vertex> localVerts;
				if (primitive.indicesAccessor.has_value())
				{
					// Index Buffer data
					const auto& indexAccessor = asset.get().accessors[primitive.indicesAccessor.value()];
					prim.indexCount = static_cast<uint32_t>(indexAccessor.count);
					fastgltf::iterateAccessor<uint32_t>(asset.get(), indexAccessor, [&](uint32_t idx) { allIndices.push_back(idx); });

					// Position data
					const auto* posAttr = primitive.findAttribute("POSITION");
					if (posAttr)
					{
						const auto& posAccessor = asset.get().accessors[posAttr->accessorIndex];
						localVerts.resize(posAccessor.count);
						fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), posAccessor, [&](fastgltf::math::fvec3 pos, size_t i) {
							localVerts[i].pos = glm::vec3(pos.x(), pos.y(), pos.z());
							});
					}

					// Normal data
					const auto* normAttr = primitive.findAttribute("NORMAL");
					if (normAttr)
					{
						const auto& normAccessor = asset.get().accessors[normAttr->accessorIndex];
						fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), normAccessor, [&](fastgltf::math::fvec3 n, size_t i) {
							localVerts[i].normal = glm::vec3(n.x(), n.y(), n.z());
							});
					}

					// Texture Coordinates
					const auto* texAttr = primitive.findAttribute("TEXCOORD_0");
					if (texAttr)
					{
						const auto& texAccessor = asset.get().accessors[texAttr->accessorIndex];
						if (texAccessor.type == fastgltf::AccessorType::Vec2)
						{
							fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(
								asset.get(), texAccessor,
								[&](fastgltf::math::fvec2 texCoord, size_t i) {
									localVerts[i].texCoord = glm::vec2(texCoord.x(), texCoord.y());
								}
							);
						}
					}
				}

				allVertices.insert(allVertices.end(), localVerts.begin(), localVerts.end());

				model.primitives.push_back(prim);
				meshToPrimitives[meshIndex].push_back(model.primitives.size() - 1);
			}
			meshIndex++;
		}

		// GPU Buffers sirf ek baar create honge
		model.vb.createVertexBuffer(device, allVertices, cmdBuffer, allocator);
		model.ib.createindexBuffer(device, allIndices, cmdBuffer, allocator);

		// ============================================================
		// 2. NODE TRANSFORMS & RENDER ITEMS (Shared meshes ke liye)
		// ============================================================
		std::vector<bool> isChild(asset.get().nodes.size(), false);
		for (const auto& node : asset.get().nodes)
		{
			for (size_t childIdx : node.children)
			{
				if (childIdx < isChild.size())
					isChild[childIdx] = true;
			}
		}

		auto toGlmMat4 = [](const fastgltf::math::fmat4x4& m) -> glm::mat4
			{
				glm::mat4 out(1.0f);
				for (int col = 0; col < 4; ++col)
					for (int row = 0; row < 4; ++row)
						out[col][row] = m[col][row];
				return out;
			};

		auto applyNodeTransforms = [&](auto& self, size_t nodeIdx, const glm::mat4& parentWorld) -> void
			{
				if (nodeIdx >= asset.get().nodes.size())
					return;

				const auto& node = asset.get().nodes[nodeIdx];
				glm::mat4 localMat = toGlmMat4(fastgltf::getTransformMatrix(node));
				glm::mat4 worldMat = parentWorld * localMat;

				if (node.meshIndex.has_value())
				{
					for (size_t primIdx : meshToPrimitives[node.meshIndex.value()])
					{
						model.renderItems.push_back({ static_cast<uint32_t>(primIdx), worldMat });
					}
				}

				for (size_t childIdx : node.children)
				{
					self(self, childIdx, worldMat);
				}
			};

		for (size_t i = 0; i < asset.get().nodes.size(); ++i)
		{
			if (!isChild[i])
			{
				applyNodeTransforms(applyNodeTransforms, i, glm::mat4(1.0f));
			}
		}

		// ============================================================
		// 3. TEXTURE LOADING HELPER + BINDLESS TEXTURES LOOP
		// ============================================================
		auto loadImageFromIndex = [&](size_t imgIndex, Texture& outTex) -> bool
			{
				if (imgIndex >= asset.get().images.size())
					return false;

				const auto& img = asset.get().images[imgIndex];
				if (const auto* arraySource = std::get_if<fastgltf::sources::Array>(&img.data))
				{
					outTex.loadFromMemory(
						reinterpret_cast<const unsigned char*>(arraySource->bytes.data()),
						arraySource->bytes.size(),
						device, cmdBuffer, window, allocator
					);
					return true;
				}
				if (const auto* viewSource = std::get_if<fastgltf::sources::ByteView>(&img.data))
				{
					outTex.loadFromMemory(
						reinterpret_cast<const unsigned char*>(viewSource->bytes.data()),
						viewSource->bytes.size(),
						device, cmdBuffer, window, allocator
					);
					return true;
				}
				if (const auto* bvSource = std::get_if<fastgltf::sources::BufferView>(&img.data))
				{
					const auto& bufferView = asset.get().bufferViews[bvSource->bufferViewIndex];
					const auto& buffer = asset.get().buffers[bufferView.bufferIndex];

					if (const auto* bufArray = std::get_if<fastgltf::sources::Array>(&buffer.data))
					{
						const unsigned char* imgBytes = reinterpret_cast<const unsigned char*>(bufArray->bytes.data()) + bufferView.byteOffset;
						outTex.loadFromMemory(imgBytes, bufferView.byteLength, device, cmdBuffer, window, allocator);
						return true;
					}
					if (const auto* bufVector = std::get_if<fastgltf::sources::Vector>(&buffer.data))
					{
						const unsigned char* imgBytes = reinterpret_cast<const unsigned char*>(bufVector->bytes.data()) + bufferView.byteOffset;
						outTex.loadFromMemory(imgBytes, bufferView.byteLength, device, cmdBuffer, window, allocator);
						return true;
					}
				}
				return false;
			};

		std::unordered_map<size_t, uint32_t> imageToTexIndex;
		size_t flatPrimIdx = 0;

		for (const auto& mesh : asset.get().meshes)
		{
			for (const auto& primitive : mesh.primitives)
			{
				if (primitive.materialIndex.has_value())
				{
					const auto& mat = asset.get().materials[primitive.materialIndex.value()];
					if (mat.pbrData.baseColorTexture.has_value())
					{
						size_t texIndex = mat.pbrData.baseColorTexture->textureIndex;
						const auto& tex = asset.get().textures[texIndex];
						if (tex.imageIndex.has_value())
						{
							size_t imgIdx = tex.imageIndex.value();
							auto it = imageToTexIndex.find(imgIdx);
							if (it != imageToTexIndex.end())
							{
								model.primitives[flatPrimIdx].textureIndex = it->second;
							}
							else
							{
								Texture newTex;
								if (loadImageFromIndex(imgIdx, newTex))
								{
									uint32_t assignedIdx = static_cast<uint32_t>(model.textures.size());
									model.textures.push_back(std::move(newTex));
									imageToTexIndex[imgIdx] = assignedIdx;
									model.primitives[flatPrimIdx].textureIndex = assignedIdx;
								}
							}
						}
					}
				}
				flatPrimIdx++;
			}
		}

		return std::move(model);
	}
}