#include "SceneHierarchy.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace VKRENDERER
{
    void SceneHierarchy::draw(SceneGraph& graph, SceneDebugState& state, float dt)
    {
        const uint32_t nodeCount = static_cast<uint32_t>(graph.size());

        // Optional quick sanity animation on selected node
        if (state.animateSelected && state.selectedNode >= 0 &&
            static_cast<uint32_t>(state.selectedNode) < nodeCount)
        {
            state.animTime += dt;
            TransformTRS trs = graph.localTRS[static_cast<size_t>(state.selectedNode)];
            trs.translation.y = std::sin(state.animTime * 2.5f) * 0.25f;
            graph.setLocalTRS(static_cast<uint32_t>(state.selectedNode), trs);
        }

        ImGui::Begin("Scene Hierarchy");

        ImGui::Checkbox("3D Bounds", &state.showBounds);
        ImGui::SameLine();
        ImGui::Checkbox("Pivot Axes", &state.showPivotAxes);
        ImGui::Separator();

        if (nodeCount == 0)
        {
            ImGui::TextDisabled("No nodes loaded in SceneGraph.");
            ImGui::End();
            return;
        }

        // Draw all root nodes (parentIndex == -1)
        for (uint32_t i = 0; i < nodeCount; ++i)
        {
            if (graph.parentIndex[i] == kInvalidParent)
            {
                drawNodeRecursive(graph, i, state);
            }
        }

        ImGui::Separator();
        drawInspector(graph, state);

        ImGui::End();
    }

    void SceneHierarchy::drawNodeRecursive(
        const SceneGraph& graph,
        uint32_t nodeIndex,
        SceneDebugState& state)
    {
        const uint32_t nodeCount = static_cast<uint32_t>(graph.size());

        // Check if this node has any children
        bool hasChildren = false;
        for (uint32_t i = 0; i < nodeCount; ++i)
        {
            if (graph.parentIndex[i] == static_cast<int32_t>(nodeIndex))
            {
                hasChildren = true;
                break;
            }
        }

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (!hasChildren)
        {
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        }
        if (state.selectedNode == static_cast<int32_t>(nodeIndex))
        {
            flags |= ImGuiTreeNodeFlags_Selected;
        }

        const std::string& label = graph.names[nodeIndex].empty()
            ? ("Node_" + std::to_string(nodeIndex))
            : graph.names[nodeIndex];

        const bool opened = ImGui::TreeNodeEx(
            reinterpret_cast<void*>(static_cast<intptr_t>(nodeIndex + 1)),
            flags,
            "%s [%u]",
            label.c_str(),
            nodeIndex);

        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        {
            state.selectedNode = static_cast<int32_t>(nodeIndex);
        }

        if (hasChildren && opened)
        {
            for (uint32_t i = 0; i < nodeCount; ++i)
            {
                if (graph.parentIndex[i] == static_cast<int32_t>(nodeIndex))
                {
                    drawNodeRecursive(graph, i, state);
                }
            }
            ImGui::TreePop();
        }
    }

    void SceneHierarchy::drawInspector(SceneGraph& graph, SceneDebugState& state)
    {
        const uint32_t nodeCount = static_cast<uint32_t>(graph.size());
        if (state.selectedNode < 0 || static_cast<uint32_t>(state.selectedNode) >= nodeCount)
        {
            ImGui::TextDisabled("Select a node to inspect TRS.");
            return;
        }

        const uint32_t idx = static_cast<uint32_t>(state.selectedNode);
        TransformTRS trs = graph.localTRS[idx];

        ImGui::Text("Inspector: %s", graph.names[idx].c_str());
        ImGui::Text("Parent: %d | RenderItem: %d",
            graph.parentIndex[idx],
            graph.nodeToRenderItem[idx]);

        ImGui::Checkbox("Animate Selected (Y Bob)", &state.animateSelected);

        bool changed = false;
        changed |= ImGui::DragFloat3("Translation", &trs.translation.x, 0.05f);

        // Quaternion <-> Euler degrees for clean editing
        glm::vec3 eulerDeg = glm::degrees(glm::eulerAngles(trs.rotation));
        if (ImGui::DragFloat3("Rotation (deg)", &eulerDeg.x, 0.5f))
        {
            trs.rotation = glm::quat(glm::radians(eulerDeg));
            changed = true;
        }

        changed |= ImGui::DragFloat3("Scale", &trs.scale.x, 0.02f, 0.001f, 100.0f);

        if (changed)
        {
            graph.setLocalTRS(idx, trs);
        }

        if (ImGui::Button("Reset TRS"))
        {
            graph.setLocalTRS(idx, TransformTRS{});
            state.animTime = 0.0f;
        }

        const glm::mat4& w = graph.worldMatrices[idx];
        ImGui::Text("World Pos: (%.2f, %.2f, %.2f)", w[3].x, w[3].y, w[3].z);
    }
}