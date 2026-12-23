#pragma once

#include <glm/glm.hpp>

namespace Pillar {

	// Where an object ends up in the world, ready for the GPU. WorldTransformSystem writes it
	// from the TransformComponent; nothing else should, and it is never saved.
	struct WorldTransformComponent
	{
		// The top three rows of the 4x4 matrix. The fourth is always 0 0 0 1, so it isn't stored.
		glm::mat3x4 Rows{ 1.0f };

		WorldTransformComponent() = default;
		explicit WorldTransformComponent(const glm::mat4& matrix)
			: Rows(glm::transpose(matrix)) {}

		glm::mat4 GetMatrix() const { return glm::transpose(glm::mat4(Rows)); }
		glm::vec3 GetPosition() const { return { Rows[0].w, Rows[1].w, Rows[2].w }; }
	};

	static_assert(sizeof(WorldTransformComponent) == 48, "Copied to the GPU as it is");

} // namespace Pillar
