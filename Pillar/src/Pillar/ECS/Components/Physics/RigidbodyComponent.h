#pragma once

#include "BodyType.h"

namespace Pillar {

	// Makes an object part of the physics, for 2D games: it moves along X and Y and turns around Z.
	// Its shape comes from a ColliderComponent. How deep it lies (Position.z) only counts for drawing:
	// all flat objects touch each other, and also the 3D objects that reach through the plane Z = 0.
	//
	// These are settings only. To move or push the object, change its TransformComponent or call the
	// functions of PhysicsSystem.
	struct RigidbodyComponent
	{
		// The full name, because the member has the same one.
		Pillar::BodyType BodyType = Pillar::BodyType::Dynamic;
		bool FixedRotation = false; // Never turns: useful for characters
		float GravityScale = 1.0f;
		float LinearDamping = 0.0f;  // How fast it slows down by itself
		float AngularDamping = 0.0f; // The same for turning
		bool IsEnabled = true;       // Off: it stays where it is, and nothing touches it.

		RigidbodyComponent() = default;
		RigidbodyComponent(Pillar::BodyType type) : BodyType(type) {}

		bool operator==(const RigidbodyComponent& other) const
		{
			return BodyType == other.BodyType && FixedRotation == other.FixedRotation && GravityScale == other.GravityScale
				&& LinearDamping == other.LinearDamping && AngularDamping == other.AngularDamping && IsEnabled == other.IsEnabled;
		}
		bool operator!=(const RigidbodyComponent& other) const { return !(*this == other); }
	};

} // namespace Pillar
