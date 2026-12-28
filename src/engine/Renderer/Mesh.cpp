#include "Mesh.h"
#include <meshoptimizer.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <optional>
#include <queue>
#include <unordered_map>

namespace VKRENDERER
{
	namespace
	{
		struct GlbQueueEntry
		{
			size_t gltfNodeIdx;
			int32_t graphParentIdx;
		};

		TransformTRS extractTRS(const fastgltf::Node& node)
		{
			TransformTRS trs{};

			if (const auto* pTransform = std::get_if<fastgltf::TRS>(&node.transform))
			{
				trs.translation = glm::vec3(
					static_cast<float>(pTransform->translation[0]),
					static_cast<float>(pTransform->translation[1]),
					static_cast<float>(pTransform->translation[2]));

				// glTF quaternion is (x, y, z, w); glm::quat takes (w, x, y, z)
				trs.rotation = glm::quat(
					static_cast<float>(pTransform->rotation[3]),
					static_cast<float>(pTransform->rotation[0]),
					static_cast<float>(pTransform->rotation[1]),
					static_cast<float>(pTransform->rotation[2]));

				trs.scale = glm::vec3(
					static_cast<float>(pTransform->scale[0]),
					static_cast<float>(pTransform->scale[1]),
					static_cast<float>(pTransform->scale[2]));
			}

			return trs;
		}
	}

	void flattenGltfSceneToGraph(const fastgltf::Asset& gltfModel, Model& outModel)
	{
		outModel.sceneGraph.clear();

		if (gltfModel.scenes.empty())
			return;

		const size_t sceneIdx = gltfModel.defaultScene.value_or(0);
		if (sceneIdx >= gltfModel.scenes.size())
			return;

		const fastgltf::Scene& scene = gltfModel.scenes[sceneIdx];

		std::queue<GlbQueueEntry> q;
		for (size_t rootNode : scene.nodeIndices)
		{
			q.push({ rootNode, kInvalidParent });
		}

		while (!q.empty())
		{
			const GlbQueueEntry entry = q.front();
			q.pop();

			if (entry.gltfNodeIdx >= gltfModel.nodes.size())
				continue;

			const fastgltf::Node& gltfNode = gltfModel.nodes[entry.gltfNodeIdx];
			const std::string nodeName = gltfNode.name.empty()
				? ("Node_" + std::to_string(entry.gltfNodeIdx))
				: std::string(gltfNode.name);

			const NodeHandle graphNode = outModel.sceneGraph.addNode(
				nodeName,
				entry.graphParentIdx,
				extractTRS(gltfNode),
				-1);

			if (const auto* pMat = std::get_if<fastgltf::math::fmat4x4>(&gltfNode.transform))
			{
				glm::mat4 mat(1.0f);
				std::memcpy(&mat[0][0], pMat->data(), sizeof(glm::mat4));
				outModel.sceneGraph.setLocalMatrix(graphNode, mat);
			}

			for (size_t child : gltfNode.children)
			{
				q.push({ child, static_cast<int32_t>(graphNode) });
			}
		}
	}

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
		// 1. GEOMETRY LOOP (Vertices, Indices, LODs, Primitives & Material Index)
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
				std::vector<uint32_t> localIndices;

				if (primitive.indicesAccessor.has_value())
				{
					const auto& indexAccessor = asset.get().accessors[primitive.indicesAccessor.value()];
					prim.indexCount = static_cast<uint32_t>(indexAccessor.count);
					localIndices.reserve(indexAccessor.count);

					fastgltf::iterateAccessor<uint32_t>(asset.get(), indexAccessor, [&](uint32_t idx) {
						localIndices.push_back(idx);
						allIndices.push_back(idx);
						});
				}

				const auto* posAttr = primitive.findAttribute("POSITION");
				if (posAttr)
				{
					const auto& posAccessor = asset.get().accessors[posAttr->accessorIndex];
					localVerts.resize(posAccessor.count);
					fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), posAccessor, [&](fastgltf::math::fvec3 pos, size_t i) {
						localVerts[i].pos = glm::vec3(pos.x(), pos.y(), pos.z());
						prim.boundsMin = glm::min(prim.boundsMin, localVerts[i].pos);
						prim.boundsMax = glm::max(prim.boundsMax, localVerts[i].pos);
						});
				}

				if (prim.boundsMin.x > prim.boundsMax.x ||
					prim.boundsMin.y > prim.boundsMax.y ||
					prim.boundsMin.z > prim.boundsMax.z)
				{
					prim.boundsMin = glm::vec3(0.0f);
					prim.boundsMax = glm::vec3(0.0f);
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

				// LOD 0 = original glTF indices
				prim.lods[0] = { prim.firstIndex, prim.indexCount, 0.0f };
				prim.lodCount = 1;

				// Generate LOD 1..3 via meshoptimizer simplification
				if (!localIndices.empty() && !localVerts.empty())
				{
					constexpr float ratios[Primitive::MAX_LODS] = { 1.0f, 0.5f, 0.25f, 0.1f };
					std::vector<uint32_t> prevIndices = localIndices;

					for (uint32_t level = 1; level < Primitive::MAX_LODS; ++level)
					{
						size_t targetIndexCount = static_cast<size_t>(prim.lods[0].indexCount * ratios[level]);
						targetIndexCount = (targetIndexCount / 3) * 3;
						if (targetIndexCount < 3)
							break;

						std::vector<uint32_t> lodIndices(prevIndices.size());
						float resultError = 0.0f;

						size_t newCount = meshopt_simplify(
							lodIndices.data(),
							prevIndices.data(),
							prevIndices.size(),
							&localVerts[0].pos.x,
							localVerts.size(),
							sizeof(Vertex),
							targetIndexCount,
							0.05f,
							0,
							&resultError
						);

						if (newCount >= 3 && newCount < prevIndices.size())
						{
							lodIndices.resize(newCount);
							const uint32_t lodFirstIndex = static_cast<uint32_t>(allIndices.size());

							prim.lods[level] = {
								lodFirstIndex,
								static_cast<uint32_t>(newCount),
								resultError
							};

							allIndices.reserve(allIndices.size() + newCount);
							for (uint32_t idx : lodIndices)
							{
								allIndices.push_back(idx);
							}

							prim.lodCount++;
							prevIndices = std::move(lodIndices);
						}
						else
						{
							break;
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
					const size_t meshIdx = node.meshIndex.value();
					for (size_t primIdx : meshToPrimitives[meshIdx])
					{
						RenderItem item{};
						item.primitiveIndex = static_cast<uint32_t>(primIdx);
						item.nodeIndex = static_cast<uint32_t>(nodeIdx);
						item.transform = worldMat;
						model.renderItems.push_back(item);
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
		// 2b. SCENE GRAPH (BFS parent-before-child + RenderItem remap)
		// ============================================================
		model.sceneGraph.clear();
		const auto& gltfAsset = asset.get();
		std::vector<int32_t> gltfToGraphNode(gltfAsset.nodes.size(), -1);

		std::queue<GlbQueueEntry> q;
		if (!gltfAsset.scenes.empty())
		{
			const size_t sceneIdx = gltfAsset.defaultScene.value_or(0);
			if (sceneIdx < gltfAsset.scenes.size())
			{
				for (size_t rootNode : gltfAsset.scenes[sceneIdx].nodeIndices)
				{
					q.push({ rootNode, kInvalidParent });
				}
			}
		}
		else
		{
			for (size_t i = 0; i < gltfAsset.nodes.size(); ++i)
			{
				if (!isChild[i])
					q.push({ i, kInvalidParent });
			}
		}

		while (!q.empty())
		{
			const GlbQueueEntry entry = q.front();
			q.pop();

			if (entry.gltfNodeIdx >= gltfAsset.nodes.size())
				continue;

			const auto& gltfNode = gltfAsset.nodes[entry.gltfNodeIdx];
			const std::string name = gltfNode.name.empty()
				? ("Node_" + std::to_string(entry.gltfNodeIdx))
				: std::string(gltfNode.name);

			const NodeHandle graphIdx = model.sceneGraph.addNode(name, entry.graphParentIdx, extractTRS(gltfNode), -1);
			gltfToGraphNode[entry.gltfNodeIdx] = static_cast<int32_t>(graphIdx);

			if (const auto* pMat = std::get_if<fastgltf::math::fmat4x4>(&gltfNode.transform))
			{
				glm::mat4 m(1.0f);
				std::memcpy(&m[0][0], pMat->data(), sizeof(glm::mat4));
				model.sceneGraph.setLocalMatrix(graphIdx, m);
			}

			for (size_t childIdx : gltfNode.children)
			{
				q.push({ childIdx, static_cast<int32_t>(graphIdx) });
			}
		}

		for (size_t i = 0; i < model.renderItems.size(); ++i)
		{
			auto& item = model.renderItems[i];
			if (item.nodeIndex < gltfToGraphNode.size() && gltfToGraphNode[item.nodeIndex] >= 0)
			{
				const uint32_t mapped = static_cast<uint32_t>(gltfToGraphNode[item.nodeIndex]);
				item.nodeIndex = mapped;
				if (mapped < model.sceneGraph.nodeToRenderItem.size() &&
					model.sceneGraph.nodeToRenderItem[mapped] == -1)
				{
					model.sceneGraph.nodeToRenderItem[mapped] = static_cast<int32_t>(i);
				}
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

		return model;
	}
}