#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace VKRENDERER
{
    using NodeHandle = uint32_t;
    constexpr int32_t kInvalidParent = -1;

    struct TransformTRS
    {
        glm::vec3 translation{ 0.0f };
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 scale{ 1.0f };

        glm::mat4 toMatrix() const;
    };

    class SceneGraph
    {
    public:
        // Parallel SoA arrays (topological / parent-before-child order)
        std::vector<std::string> names;
        std::vector<int32_t> parentIndex;          // -1 for root
        std::vector<uint32_t> firstChild;          // First-child / next-sibling or child ranges
        std::vector<TransformTRS> localTRS;
        std::vector<glm::mat4> localMatrices;
        std::vector<glm::mat4> worldMatrices;
        std::vector<uint8_t> dirty;                // 1 = needs recompute

        // Optional mapping to existing Mesh::RenderItem indices
        std::vector<int32_t> nodeToRenderItem;

        NodeHandle addNode(
            const std::string& name,
            int32_t parent = kInvalidParent,
            const TransformTRS& trs = {},
            int32_t renderItemIndex = -1);

        void setLocalTRS(NodeHandle node, const TransformTRS& trs);
        void setLocalMatrix(NodeHandle node, const glm::mat4& local);
        void markDirty(NodeHandle node);

        // Iterative parent-before-child propagation (no recursion)
        void updateWorldTransforms(const glm::mat4& rootMatrix = glm::mat4(1.0f));

        size_t size() const { return worldMatrices.size(); }
        void clear();
    };
}