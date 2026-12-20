#pragma once
#include "Buffers.h"
#include "Vertex.h"
#include "Texture.h"
#include "SceneHierarchy.h"
#include "SceneGraph.h"
#include "../Vulkan/Window.h"
#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "PBR/Material.h"

namespace VKRENDERER
{
    struct Primitive {
        uint32_t firstIndex;
        uint32_t indexCount;
        int32_t  vertexOffset;
        glm::mat4 transform = glm::mat4(1.0f);
        uint32_t textureIndex = 0;
        uint32_t materialIndex = 0;

        glm::vec3 boundsMin{ 0.0f };
        glm::vec3 boundsMax{ 0.0f };
    };

    struct RenderItem
    {
        uint32_t primitiveIndex = 0;
        uint32_t nodeIndex = 0;
        glm::mat4 transform{ 1.0f };
        glm::vec3 boundsMin{ 0.0f };
        glm::vec3 boundsMax{ 0.0f };
    };

    struct Model {
        vertexBuffer vb;
        indexBuffer ib;
        Texture baseColorTexture;
        std::vector<Primitive> primitives;
        std::vector<RenderItem> renderItems;
        std::vector<Texture> textures;
        std::vector<MaterialData> materials;
        std::vector<std::pair<uint32_t, uint32_t>> meshPrimitiveRanges;
        SceneGraph sceneGraph;


        Model() = default;
        Model(Model&&) = default;
        Model& operator=(Model&&) = default;
        Model(const Model&) = delete;
        Model& operator=(const Model&) = delete;

        void destroy(VmaAllocator allocator) {
            vb.destroy(allocator);
            ib.destroy(allocator);
        }
    };

    class Mesh
    {
        std::vector<Vertex> allVertices;
        std::vector<uint32_t> allIndices;
        fastgltf::Parser parser;
        int textureIndex = -1;
		uint32_t materialIndex = -1;


    public:
        Model loadFromFile(const std::string& filePath, Device& device, vk::raii::CommandBuffer& cmdBuffer, Window& window, VmaAllocator allocator);
    };
}