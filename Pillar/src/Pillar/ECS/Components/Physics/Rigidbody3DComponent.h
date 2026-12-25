#pragma once

#include "BodyType.h"
#include <glm/glm.hpp>

namespace Pillar {

	// Makes an object part of the 3D physics. Its shape comes from a Collider3DComponent. A collider
	// alone is scenery: solid, but fixed in place.
	//
	// These are settings only. To move or push the object, change its TransformComponent or call the
	// functions of PhysicsSystem.
	struct Rigidbody3DComponent
	{
		BodyType Type = BodyType::Dynamic;
		float Mass = 0.0f; // In kilograms. 0 works it out from the size and density of the collider.
		// How far its weight is from its middle at least, in metres. The larger, the harder it is to turn. Thin rods between
		// heavy things tremble, and this calms them without making them thicker. 0: it goes by the collider alone.
		float Bulk = 0.0f;
		float GravityScale = 1.0f;
		float LinearDamping = 0.05f;  // How fast it slows down by itself
		float AngularDamping = 0.05f; // The same for turning
		// Along or around the X, Y and Z axis of the world.
		glm::bvec3 LockPosition{ false };
		glm::bvec3 LockRotation{ false };
		bool IsEnabled = true;  // Off: it stays where it is, and nothing touches it.

		Rigidbody3DComponent() = default;
		Rigidbody3DComponent(BodyType type) : Type(type) {}

		bool operator==(const Rigidbody3DComponent& other) const
		{
			return Type == other.Type && Mass == other.Mass && Bulk == other.Bulk && GravityScale == other.GravityScale
				&& LinearDamping == other.LinearDamping && AngularDamping == other.AngularDamping
				&& LockPosition == other.LockPosition && LockRotation == other.LockRotation
				&& IsEnabled == other.IsEnabled;
		}
		bool operator!=(const Rigidbody3DComponent& other) const { return !(*this == other); }
	};

} // namespace Pillar
