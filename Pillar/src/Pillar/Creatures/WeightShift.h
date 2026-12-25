#pragma once

#include "Pillar/Core.h"
#include <glm/glm.hpp>
#include <cstddef>

namespace Pillar {

	// Where a body has to be so that its weight rests on its feet, also on those that only come down later. A body that
	// glides along evenly looks as if it weighed nothing. A real one moves over the feet that stay before another one
	// lifts, and every step pushes it on.
	//
	// It is the balance of a stick on a finger: its tip gets faster in the direction in which it leans away from the
	// finger. Of all ways to move, only one never tips over, and that one depends on where the feet will be. This looks
	// ahead by one round of steps to find it. All places are "plan" ones, as in WalkPlan, and seen from where the body
	// would be if it glided.
	class PIL_API WeightShift
	{
	public:
		static constexpr float Never = 1e6f;
		static constexpr size_t Most = 32; // Feet. Any more are left out.

		struct Foot
		{
			glm::vec2 Place{ 0.0f };    // Where it stands, or where it is about to land, as if it stood there already
			glm::vec2 Next{ 0.0f };     // Where it lands with its next step, seen from where the body is then
			float Share = 1.0f;         // How much it carries compared to the others
			float Stood = Never;        // For how long it has been on the ground, in seconds
			float Lands = 0.0f;         // When it gets there, in seconds. 0: it stands.
			float Lifts = Never;        // And when it leaves again, from now
			float Air = 1.0f;           // How long its next step takes

			// Worked out: how much of the whole weight is on it now, from 0 to 1
			float Load = 0.0f;
		};

		struct Walk
		{
			glm::vec2 Velocity{ 0.0f }; // Of a body that glides, in metres per second
			float Cycle = 1.0f;         // How long it takes until every foot has made a step, in seconds
			bool IsGoing = false;       // If not, feet that are in the air come down, and that is all.
			float Height = 1.0f;        // Of its middle above the ground
			float Gravity = 9.81f;
			float Size = 1.0f;          // The length of its legs
			float Amount = 1.0f;        // 1 is as much as looks right, 0 glides. More exaggerates.
		};

		struct Result
		{
			// Where it should be on its way to. It moves there by this share of the distance in every second, and that is the
			// whole secret: whoever follows this never tips over.
			glm::vec2 Goal{ 0.0f };
			float PerSecond = 1.0f;
			float Carried = 1.0f;       // Which share of the feet carry it now. The less, the more it sinks.
			glm::vec2 Lacking{ 0.0f };  // Towards the feet that don't carry, in metres. It sinks more on that side.
		};
		// Also fills in the loads.
		static Result WorkOut(Foot* feet, size_t count, const Walk& walk);
	};

} // namespace Pillar
