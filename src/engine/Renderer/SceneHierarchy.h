#pragma once

#include <cstdint>
#include <imgui.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include "SceneGraph.h"

namespace VKRENDERER
{
    struct SceneDebugState
    {
        int32_t selectedNode = -1;
        bool showBounds = true;
        bool showPivotAxes = true;
        bool animateSelected = false;
        float animTime = 0.0f;
    };

    class SceneHierarchy
    {
    public:
        void draw(SceneGraph& graph, SceneDebugState& state, float dt);

    private:
        void drawNodeRecursive(
            const SceneGraph& graph,
            uint32_t nodeIndex,
            SceneDebugState& state);

        void drawInspector(SceneGraph& graph, SceneDebugState& state);
    };
}