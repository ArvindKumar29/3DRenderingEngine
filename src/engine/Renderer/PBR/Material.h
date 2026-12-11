#pragma once
#include <cstdint>
#include <glm/glm.hpp>

namespace VKRENDERER
{
	struct alignas(16) MaterialData
	{
		// 64 Bytes total data (16 x 4)
		glm::vec4 baseColorFactor{ 1.0f, 1.0f, 1.0f, 1.0f }; // 16 bytes (offset 0) white color

		float metallicFactor{ 0.0f };   // 4 bytes (offset 16)
		float roughnessFactor{ 1.0f };  // 4 bytes (offset 20)
		uint32_t albedoTexIndex{ 0 };   // 4 bytes (offset 24) -> slot 0 = 1x1 white fallback
		uint32_t normalTexIndex{ 1 };   // 4 bytes (offset 28) -> slot 1 = 1x1 flat normal fallback

		uint32_t mrTexIndex{ 0 };       // 4 bytes (offset 32) -> metallic-roughness map (fallback white -> factor multiply)
		uint32_t emissiveTexIndex{ 0 }; // 4 bytes (offset 36)
		float normalScale{ 1.0f };      // 4 bytes (offset 40)
		float aoStrength{ 1.0f };       // 4 bytes (offset 44)

		glm::vec3 emissiveFactor{ 0.0f, 0.0f, 0.0f }; // 12 bytes (offset 48)
		float pad0{ 0.0f };                             // 4 bytes  (offset 60) -> total = 64 bytes
	};

	class Material
	{
	public:
		Material();
		MaterialData data;
		
	};
}