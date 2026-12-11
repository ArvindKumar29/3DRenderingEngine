#include "Mesh.h"
#include <algorithm>
#include <optional>

namespace VKRENDERER
{
	Model Mesh::loadFromFile(const std::string& filePath, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator allocator)
	{
		allVertices.clear();
		allIndices.clear();

		fastgltf::Expected<fastgltf::GltfDataBuffer> data = fastgltf::GltfDataBuffer::FromPath(filePath);
		if (data.error() != fastgltf::Error::None)
			throw std::runtime_error("Could not Load mesh Data!!!");

		fastgltf::Expected<fastgltf::Asset> asset = parser.loadGltf(
			data.get(),
			std::filesystem::path(filePath).parent_path(),
			fastgltf::Options::LoadExternalBuffers);
		if (asset.error() != fastgltf::Error::None)
			throw std::runtime_error("Could not load assets!!!");

		Model model;

		// ============================================================
		// 1. GEOMETRY LOOP (Vertices, Indices, Primitives & Material Index)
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

				// Index 0 in model.materials is the default fallback material;
				// glTF material `i` maps to `i + 1`.
				prim.materialIndex = primitive.materialIndex.has_value()
					? static_cast<uint32_t>(primitive.materialIndex.value()) + 1u
					: 0u;

				std::vector<Vertex> localVerts;
				if (primitive.indicesAccessor.has_value())
				{
					const auto& indexAccessor = asset.get().accessors[primitive.indicesAccessor.value()];
					prim.indexCount = static_cast<uint32_t>(indexAccessor.count);
					fastgltf::iterateAccessor<uint32_t>(asset.get(), indexAccessor, [&](uint32_t idx) {
						allIndices.push_back(idx);
						});

					const auto* posAttr = primitive.findAttribute("POSITION");
					if (posAttr)
					{
						const auto& posAccessor = asset.get().accessors[posAttr->accessorIndex];
						localVerts.resize(posAccessor.count);
						fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), posAccessor, [&](fastgltf::math::fvec3 pos, size_t i) {
							localVerts[i].pos = glm::vec3(pos.x(), pos.y(), pos.z());
							});
					}

					const auto* normAttr = primitive.findAttribute("NORMAL");
					if (normAttr)
					{
						const auto& normAccessor = asset.get().accessors[normAttr->accessorIndex];
						fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), normAccessor, [&](fastgltf::math::fvec3 n, size_t i) {
							localVerts[i].normal = glm::vec3(n.x(), n.y(), n.z());
							});
					}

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
		// 3. TEXTURE LOADING HELPER (sRGB vs UNORM) + MATERIALS
		// ============================================================
		auto loadImageFromIndex = [&](size_t imgIndex, Texture& outTex, bool isSrgb) -> bool
			{
				if (imgIndex >= asset.get().images.size())
					return false;

				const auto& img = asset.get().images[imgIndex];
				if (const auto* arraySource = std::get_if<fastgltf::sources::Array>(&img.data))
				{
					outTex.loadFromMemory(
						reinterpret_cast<const unsigned char*>(arraySource->bytes.data()),
						arraySource->bytes.size(),
						device, cmdBuffer, window, allocator, isSrgb
					);
					return true;
				}
				if (const auto* viewSource = std::get_if<fastgltf::sources::ByteView>(&img.data))
				{
					outTex.loadFromMemory(
						reinterpret_cast<const unsigned char*>(viewSource->bytes.data()),
						viewSource->bytes.size(),
						device, cmdBuffer, window, allocator, isSrgb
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
						outTex.loadFromMemory(imgBytes, bufferView.byteLength, device, cmdBuffer, window, allocator, isSrgb);
						return true;
					}
					if (const auto* bufVector = std::get_if<fastgltf::sources::Vector>(&buffer.data))
					{
						const unsigned char* imgBytes = reinterpret_cast<const unsigned char*>(bufVector->bytes.data()) + bufferView.byteOffset;
						outTex.loadFromMemory(imgBytes, bufferView.byteLength, device, cmdBuffer, window, allocator, isSrgb);
						return true;
					}
				}
				return false;
			};

		constexpr uint32_t BINDLESS_TEX_OFFSET = 2u;
		constexpr uint32_t FALLBACK_WHITE_SLOT = 0u;
		constexpr uint32_t FALLBACK_NORMAL_SLOT = 1u;

		std::unordered_map<uint64_t, uint32_t> imageKeyToBindlessSlot;

		auto getOrLoadTexIndexFromFastgltfIndex = [&](size_t texIdx, bool isSrgb, uint32_t fallbackSlot) -> uint32_t
			{
				if (texIdx >= asset.get().textures.size())
					return fallbackSlot;

				const auto& gltfTex = asset.get().textures[texIdx];
				if (!gltfTex.imageIndex.has_value())
					return fallbackSlot;

				size_t imgIdx = gltfTex.imageIndex.value();
				uint64_t key = (static_cast<uint64_t>(imgIdx) << 1) | (isSrgb ? 1ULL : 0ULL);

				auto it = imageKeyToBindlessSlot.find(key);
				if (it != imageKeyToBindlessSlot.end())
					return it->second;

				Texture newTex;
				if (!loadImageFromIndex(imgIdx, newTex, isSrgb))
					return fallbackSlot;

				uint32_t bindlessSlot = static_cast<uint32_t>(model.textures.size()) + BINDLESS_TEX_OFFSET;
				model.textures.push_back(std::move(newTex));
				imageKeyToBindlessSlot[key] = bindlessSlot;
				return bindlessSlot;
			};

		auto resolveTexSlot = [&](const auto& texInfoOpt, bool isSrgb, uint32_t fallbackSlot) -> uint32_t
			{
				if (!texInfoOpt.has_value())
					return fallbackSlot;

				return getOrLoadTexIndexFromFastgltfIndex(texInfoOpt->textureIndex, isSrgb, fallbackSlot);
			};

		MaterialData defaultMat{};
		defaultMat.baseColorFactor = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
		defaultMat.metallicFactor = 0.0f;
		defaultMat.roughnessFactor = 1.0f;
		defaultMat.albedoTexIndex = FALLBACK_WHITE_SLOT;
		defaultMat.normalTexIndex = FALLBACK_NORMAL_SLOT;
		defaultMat.mrTexIndex = FALLBACK_WHITE_SLOT;
		defaultMat.emissiveTexIndex = FALLBACK_WHITE_SLOT;
		defaultMat.normalScale = 1.0f;
		defaultMat.aoStrength = 1.0f;
		defaultMat.emissiveFactor = glm::vec3(0.0f);
		model.materials.push_back(defaultMat);

		for (const auto& gltfMat : asset.get().materials)
		{
			MaterialData mat{};
			mat.baseColorFactor = glm::vec4(
				gltfMat.pbrData.baseColorFactor[0],
				gltfMat.pbrData.baseColorFactor[1],
				gltfMat.pbrData.baseColorFactor[2],
				gltfMat.pbrData.baseColorFactor[3]
			);
			mat.metallicFactor = gltfMat.pbrData.metallicFactor;
			mat.roughnessFactor = std::clamp(gltfMat.pbrData.roughnessFactor, 0.04f, 1.0f);

			mat.emissiveFactor = glm::vec3(
				gltfMat.emissiveFactor[0],
				gltfMat.emissiveFactor[1],
				gltfMat.emissiveFactor[2]
			);
			mat.normalScale = gltfMat.normalTexture.has_value()
				? gltfMat.normalTexture->scale
				: 1.0f;
			mat.aoStrength = 1.0f;

			mat.albedoTexIndex = resolveTexSlot(gltfMat.pbrData.baseColorTexture, true, FALLBACK_WHITE_SLOT);
			mat.normalTexIndex = resolveTexSlot(gltfMat.normalTexture, false, FALLBACK_NORMAL_SLOT);
			mat.mrTexIndex = resolveTexSlot(gltfMat.pbrData.metallicRoughnessTexture, false, FALLBACK_WHITE_SLOT);
			mat.emissiveTexIndex = resolveTexSlot(gltfMat.emissiveTexture, true, FALLBACK_WHITE_SLOT);

			model.materials.push_back(mat);
		}

		for (auto& prim : model.primitives)
		{
			if (prim.materialIndex < model.materials.size())
			{
				prim.textureIndex = model.materials[prim.materialIndex].albedoTexIndex;
			}
		}

		return model;
	}
}