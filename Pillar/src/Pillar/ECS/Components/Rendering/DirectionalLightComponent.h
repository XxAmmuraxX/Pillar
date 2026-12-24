#pragma once

#include <glm/glm.hpp>

namespace Pillar {

	// The sun: light from one direction that reaches every mesh, wherever it is. The object's
	// rotation decides the direction: the light shines along its local -Z, the way a camera looks.
	// Its position means nothing. The strongest one of a scene is its sun, and only that one's sky
	// light counts. Others only add their own light.
	struct DirectionalLightComponent
	{
		glm::vec3 Color{ 1.0f, 0.96f, 0.9f };
		float Intensity = 1.0f; // 1 shows a white surface facing the sun as nearly white.
		// Light from the sky, which also reaches the sides the sun doesn't.
		glm::vec3 AmbientColor{ 0.75f, 0.85f, 1.0f };
		float AmbientIntensity = 0.3f;
		bool CastsShadows = true;
		// Nothing farther from the camera shows a shadow. Shorter makes the near ones sharper.
		float ShadowDistance = 60.0f;

		DirectionalLightComponent() = default;
		DirectionalLightComponent(const DirectionalLightComponent&) = default;
	};

} // namespace Pillar
