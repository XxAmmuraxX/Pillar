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
		// Of a spot, in radians, measured from the middle of the beam: full strength up to the
		// inner angle, and none past the outer one.
		float InnerAngle = 0.35f;
		float OuterAngle = 0.5f;

		LampComponent() = default;
		LampComponent(const LampComponent&) = default;
	};

} // namespace Pillar
