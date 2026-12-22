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
        int selectedNode = -1;
        bool showBounds = true;
        bool showPivotAxes = true;
        bool animateSelectedBob = false;

        bool enableIBL = true;
        bool enableShadows = true;
        bool enableBloom = true;
        bool enableGrid = true;
        bool enableNormalMapping = true;

        float exposure = 1.0f;
        float iblIntensity = 1.0f;
        float bloomStrength = 0.04f;
        int debugViewMode = 0; // 0: Final, 1: Albedo, 2: Normals, 3: Roughness, 4: Metallic
    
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