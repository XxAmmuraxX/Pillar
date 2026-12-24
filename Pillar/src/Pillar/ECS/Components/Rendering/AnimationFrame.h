#pragma once

#include "Pillar/Assets/AssetID.h"
#include <glm/glm.hpp>

namespace Pillar {

	/**
	 * @brief Represents a single frame in an animation sequence
	 * 
	 * Each frame specifies:
	 * - The texture file to display
	 * - How long to display it (in seconds)
	 * - UV coordinates for texture sampling
	 */
	struct AnimationFrame
	{
		AssetID TextureID;                   // Image file; AssetRegistry::Resolve finds the ID of a path
		float Duration = 0.1f;               // Frame duration in seconds
		glm::vec2 UVMin = { 0.0f, 0.0f };   // UV coordinates (top-left)
		glm::vec2 UVMax = { 1.0f, 1.0f };   // UV coordinates (bottom-right)

		AnimationFrame() = default;

		AnimationFrame(AssetID texture, float duration = 0.1f)
			: TextureID(texture), Duration(duration) {}

		AnimationFrame(AssetID texture, float duration,
			const glm::vec2& uvMin, const glm::vec2& uvMax)
			: TextureID(texture), Duration(duration), UVMin(uvMin), UVMax(uvMax) {}
	};

} // namespace Pillar
