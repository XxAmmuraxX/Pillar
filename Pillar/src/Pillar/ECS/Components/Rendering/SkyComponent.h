#pragma once

#include <glm/glm.hpp>

namespace Pillar {

	// What a camera sees where there is no mesh. The sun in it is the one of the scene (DirectionalLightComponent), with
	// its direction and its colour. The sky gives no light by itself: DirectionalLightComponent::AmbientColor does that.
	// A scene shows only one of them.
	struct SkyComponent
	{
		glm::vec3 ZenithColor{ 0.30f, 0.47f, 0.76f };  // Straight above
		glm::vec3 HorizonColor{ 0.76f, 0.84f, 0.92f };
		glm::vec3 GroundColor{ 0.35f, 0.33f, 0.30f };  // Below the horizon
		float Intensity = 1.0f;      // Of all three
		float SunSize = 0.0047f;     // Its radius as an angle, in radians. 0 hides it.
		float SunBrightness = 60.0f; // How much brighter it is than what it lights
		float SunGlow = 0.6f;        // How much the air around it shines
		float Clouds = 0.0f;         // How much of the sky they cover, from 0 to 1
		float Time = 0.0f;           // Seconds. Somebody has to count them for clouds that move.

		SkyComponent() = default;
		SkyComponent(const SkyComponent&) = default;
	};

} // namespace Pillar
