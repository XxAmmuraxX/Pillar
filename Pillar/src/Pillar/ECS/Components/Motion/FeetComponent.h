#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pillar {

	// Puts the feet of a character on the ground that is really there: on stairs, slopes and stones.
	// Goes beside an AnimatorComponent. The motion stays as it is, but each leg is bent so that its foot
	// is as far above the ground as the motion has it above level ground. If one foot has to go lower than
	// the leg can reach, the hips go down. It also keeps feet from dragging through the ground while
	// AnimatorComponent::BySpeed mixes two motions.
	//
	// The game puts the object itself on the ground, such as with physics. The ground is anything
	// with a collider. The character's own colliders don't count. Where there is none, all is level.
	struct FeetComponent
	{
		// The feet. The two bones above each one are its leg, and the bone above those are the hips.
		std::vector<std::string> Feet{ "Foot.L", "Foot.R" };
		float Reach = 0.5f;      // How far above and below the object it looks for ground, in metres
		float SmoothTime = 0.1f; // How long a foot takes to follow the ground while it swings, in seconds
		float Tilt = 0.6f;       // How far a foot can turn to lie on a slope, in radians
		float Share = 1.0f;      // 0 to 1: how much of all this it does, for jumping and falling
		uint16_t GroundMask = 0xFFFF; // The categories of things that are ground
	};

} // namespace Pillar
