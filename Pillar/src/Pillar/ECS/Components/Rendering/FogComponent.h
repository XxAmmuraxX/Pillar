#pragma once

#include <glm/glm.hpp>

namespace Pillar {

	// Air that isn't clear: it hides what is far away behind its own light. It is everywhere, and as thick as Density says
	// at the height of this object. Nothing else about the object's place matters. A scene has only one of them.
	struct FogComponent
	{
		glm::vec3 Color{ 0.62f, 0.67f, 0.72f };
		float Intensity = 1.0f; // How bright it is
		float Density = 0.03f;  // How much of the light gets lost in each metre. 0 is clear air.
		float Falloff = 0.0f;   // Above this object it gets thinner by this share in each metre. 0: the same everywhere
		float Start = 0.0f;     // Up to this distance from the camera the air is clear.
		float Most = 1.0f;      // How much it hides at most, however far away something is
		float SunGlow = 0.0f;   // How much of the sun's light it gives back to those who look towards the sun
		float SunFocus = 8.0f;  // How close to the sun one has to look for that. More is closer.

		FogComponent() = default;
		FogComponent(const FogComponent&) = default;
	};

} // namespace Pillar
