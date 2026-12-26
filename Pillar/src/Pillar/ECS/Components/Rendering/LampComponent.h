#pragma once

#include <glm/glm.hpp>

namespace Pillar {

	enum class LampShape
	{
		Point, // Shines in every direction, like a bulb
		Spot   // Shines in a cone, like a torch
	};

	// A light that sits somewhere and gets weaker with distance. It lights meshes. A spot shines
	// along the object's local -Z, the way a camera looks. The object's scale changes nothing.
	struct LampComponent
	{
		LampShape Shape = LampShape::Point;
		glm::vec3 Color{ 1.0f, 0.85f, 0.6f }; // sRGB
		// 1 is as bright at a distance of 1 as a sun of strength 1. Twice as far is a quarter of that.
		float Intensity = 5.0f;
		// Nothing farther away is lit. The light fades out before it, so there is no visible edge.
		// Small ranges are faster to draw.
		float Range = 10.0f;
		// How large the glowing part is. Near it, the light doesn't get brighter than it would be at
		// this distance from a tiny lamp. 0 is a tiny lamp, which burns a white spot into what touches it.
		float Size = 0.0f;
		// Of a spot, in radians, measured from the middle of the beam: full strength up to the
		// inner angle, and none past the outer one.
		float InnerAngle = 0.35f;
		float OuterAngle = 0.5f;
		// Things keep its light from what is behind them. The larger the lamp is, the softer those shadows are.
		bool CastsShadows = false;
		// Things closer to the lamp than this cast no shadow, such as its housing or the hand around it.
		float ShadowStart = 0.1f;
		// How much of its light one sees on its way through the air, if the camera has LightBeams. 1 is as for all others.
		float InAir = 1.0f;

		LampComponent() = default;
		LampComponent(const LampComponent&) = default;
	};

} // namespace Pillar
