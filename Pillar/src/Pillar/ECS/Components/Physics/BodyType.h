#pragma once

#include <cstdint>

namespace Pillar {

	// How an object takes part in the physics, flat or 3D.
	enum class BodyType : uint8_t
	{
		Static,    // Never moves by itself
		Kinematic, // Moves as the game says, and pushes what is in its way: lifts, doors
		Dynamic    // Falls, bounces and gets pushed
	};

} // namespace Pillar
