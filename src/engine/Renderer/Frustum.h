#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include "PBR/DebugLineRenderer.h" // uses existing VKRENDERER::AABB

namespace VKRENDERER
{
	struct Frustum
	{
		std::array<glm::vec4, 6> planes{};

		static Frustum fromViewProj(const glm::mat4& vp)
		{
			Frustum f{};
			const glm::vec4 row0(vp[0][0], vp[1][0], vp[2][0], vp[3][0]);
			const glm::vec4 row1(vp[0][1], vp[1][1], vp[2][1], vp[3][1]);
			const glm::vec4 row2(vp[0][2], vp[1][2], vp[2][2], vp[3][2]);
			const glm::vec4 row3(vp[0][3], vp[1][3], vp[2][3], vp[3][3]);

			f.planes[0] = row3 + row0; // Left
			f.planes[1] = row3 - row0; // Right
			f.planes[2] = row3 + row1; // Bottom
			f.planes[3] = row3 - row1; // Top
			f.planes[4] = row2;        // Near (Vulkan [0, w])
			f.planes[5] = row3 - row2; // Far

			for (auto& p : f.planes)
			{
				const float len = glm::length(glm::vec3(p));
				if (len > 1e-6f)
					p /= len;
			}
			return f;
		}

		bool intersectsAABB(const AABB& box) const
		{
			const glm::vec3 c = 0.5f * (box.min + box.max);
			const glm::vec3 e = 0.5f * (box.max - box.min);

			for (const auto& p : planes)
			{
				const glm::vec3 n(p.x, p.y, p.z);
				const float r = e.x * std::abs(n.x) + e.y * std::abs(n.y) + e.z * std::abs(n.z);
				const float s = glm::dot(n, c) + p.w;
				if (s < -r)
					return false;
			}
			return true;
		}
	};

	struct CullStats
	{
		uint32_t totalItems{ 0 };
		uint32_t visibleItems{ 0 };
		uint32_t culledItems{ 0 };
	};
}