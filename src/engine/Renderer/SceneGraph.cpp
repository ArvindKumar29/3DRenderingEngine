#include "SceneGraph.h"
#include <glm/gtc/matrix_transform.hpp>

namespace VKRENDERER
{
    glm::mat4 TransformTRS::toMatrix() const
    {
        const glm::mat4 t = glm::translate(glm::mat4(1.0f), translation);
        const glm::mat4 r = glm::mat4_cast(rotation);
        const glm::mat4 s = glm::scale(glm::mat4(1.0f), scale);
        return t * r * s;
    }

    NodeHandle SceneGraph::addNode(
        const std::string& name,
        int32_t parent,
        const TransformTRS& trs,
        int32_t renderItemIndex)
    {
        const NodeHandle id = static_cast<NodeHandle>(worldMatrices.size());
        names.push_back(name);
        parentIndex.push_back(parent);
        firstChild.push_back(UINT32_MAX);
        localTRS.push_back(trs);

        const glm::mat4 localMat = trs.toMatrix();
        localMatrices.push_back(localMat);
        worldMatrices.push_back(localMat);
        dirty.push_back(1);
        nodeToRenderItem.push_back(renderItemIndex);
        return id;
    }

    void SceneGraph::setLocalTRS(NodeHandle node, const TransformTRS& trs)
    {
        localTRS[node] = trs;
        localMatrices[node] = trs.toMatrix();
        markDirty(node);
    }

    void SceneGraph::setLocalMatrix(NodeHandle node, const glm::mat4& local)
    {
        localMatrices[node] = local;
        markDirty(node);
    }

    void SceneGraph::markDirty(NodeHandle node)
    {
        if (node >= dirty.size() || dirty[node])
            return;

        // Iterative subtree dirtying using an explicit stack
        std::vector<NodeHandle> stack;
        stack.reserve(16);
        stack.push_back(node);

        while (!stack.empty())
        {
            const NodeHandle curr = stack.back();
            stack.pop_back();
            dirty[curr] = 1;

            for (NodeHandle i = curr + 1; i < static_cast<NodeHandle>(parentIndex.size()); ++i)
            {
                if (parentIndex[i] == static_cast<int32_t>(curr))
                {
                    stack.push_back(i);
                }
            }
        }
    }

    void SceneGraph::updateWorldTransforms(const glm::mat4& rootMatrix)
    {
        const size_t count = worldMatrices.size();
        for (size_t i = 0; i < count; ++i)
        {
            const int32_t p = parentIndex[i];
            const bool parentDirty = (p >= 0) ? (dirty[static_cast<size_t>(p)] != 0) : false;

            if (dirty[i] || parentDirty)
            {
                if (p < 0)
                {
                    worldMatrices[i] = rootMatrix * localMatrices[i];
                }
                else
                {
                    worldMatrices[i] = worldMatrices[static_cast<size_t>(p)] * localMatrices[i];
                }
                dirty[i] = 1; // Propagate to children in this single topological pass
            }
        }

        for (size_t i = 0; i < count; ++i)
        {
            dirty[i] = 0;
        }
    }

    void SceneGraph::clear()
    {
        names.clear();
        parentIndex.clear();
        firstChild.clear();
        localTRS.clear();
        localMatrices.clear();
        worldMatrices.clear();
        dirty.clear();
        nodeToRenderItem.clear();
    }
}