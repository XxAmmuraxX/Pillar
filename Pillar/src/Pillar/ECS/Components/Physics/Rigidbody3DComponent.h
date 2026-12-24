#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace Pillar {

	enum class BodyType3D : uint8_t
	{
		Static,    // Never moves by itself
		Kinematic, // Moves as the game says, and pushes what is in its way: lifts, doors
		Dynamic    // Falls, bounces and gets pushed
	};

	// Makes an object part of the 3D physics. Its shape comes from a Collider3DComponent. A collider
	// alone is scenery: solid, but fixed in place.
	//
	// These are settings only. To move or push the object, change its TransformComponent or call the
	// functions of Physics3DSystem.
	struct Rigidbody3DComponent
	{
		BodyType3D Type = BodyType3D::Dynamic;
		float Mass = 0.0f; // In kilograms. 0 works it out from the size and density of the collider.
		float GravityScale = 1.0f;
		float LinearDamping = 0.05f;  // How fast it slows down by itself
		float AngularDamping = 0.05f; // The same for turning
		// Along or around the X, Y and Z axis of the world. For a flat character in a 3D world, lock
		// the position on Z and the rotation around X and Y.
		glm::bvec3 LockPosition{ false };
		glm::bvec3 LockRotation{ false };
		bool IsBullet = false;  // For small, fast things that would otherwise jump through walls. Costs more.
		bool IsEnabled = true;  // Off: it stays where it is, and nothing touches it.

		Rigidbody3DComponent() = default;
		Rigidbody3DComponent(BodyType3D type) : Type(type) {}

		bool operator==(const Rigidbody3DComponent& other) const
		{
			return Type == other.Type && Mass == other.Mass && GravityScale == other.GravityScale
				&& LinearDamping == other.LinearDamping && AngularDamping == other.AngularDamping
				&& LockPosition == other.LockPosition && LockRotation == other.LockRotation
				&& IsBullet == other.IsBullet && IsEnabled == other.IsEnabled;
		}
		bool operator!=(const Rigidbody3DComponent& other) const { return !(*this == other); }
	};

} // namespace Pillar
