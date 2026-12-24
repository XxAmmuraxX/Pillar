#pragma once

#include <glm/glm.hpp>

namespace Pillar {

	// The sun: light from one direction that reaches every mesh, wherever it is. The object's
	// rotation decides the direction: the light shines along its local -Z, the way a camera looks.
	// Its position means nothing. A scene uses the first one it finds.
	struct DirectionalLightComponent
	{
		glm::vec3 Color{ 1.0f, 0.96f, 0.9f };
		float Intensity = 1.0f; // 1 shows a white surface facing the sun as nearly white.
		// Light from the sky, which also reaches the sides the sun doesn't.
		glm::vec3 AmbientColor{ 0.75f, 0.85f, 1.0f };
		float AmbientIntensity = 0.3f;

		DirectionalLightComponent() = default;
		DirectionalLightComponent(const DirectionalLightComponent&) = default;
	};

} // namespace Pillar
