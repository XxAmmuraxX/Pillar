#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace Pillar {

	// The tightest shape without dents or holes that points fit in
	struct ShrinkWrap
	{
		std::vector<glm::vec3> Corners;
		std::vector<std::vector<uint32_t>> Faces; // The corners of each, counterclockwise seen from outside
		float Volume = 0.0f; // Close to 0 if all points lie on a plane

		bool IsValid() const { return !Faces.empty(); }
	};

	// Leaves out corners that would add less than the tolerance, and goes from the most important corner
	// to the least important one until there are enough. Not valid if all points lie on a line.
	ShrinkWrap MakeShrinkWrap(const std::vector<glm::vec3>& points, float tolerance, uint32_t mostCorners = 256);

} // namespace Pillar
