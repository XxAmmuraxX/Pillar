#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <functional>
#include <vector>

namespace Pillar {

	// Two objects have started or stopped touching.
	struct Touch
	{
		entt::entity Self = entt::null;  // In a message to an object, this is the object itself.
		entt::entity Other = entt::null;
		bool Began = true;               // False: they came apart, or one of them is gone. The numbers are zero then.
		bool IsSensor = false;           // One of the two only watches, so nothing was hit.

		glm::vec3 Point{ 0.0f };         // Where, in the world
		glm::vec3 Normal{ 0.0f };        // Straight out of the other one, towards this one
		float Speed = 0.0f;              // How fast they came together, in metres per second
		float Impulse = 0.0f;            // How hard the hit was, in kg m/s. At the same speed, heavy things hit harder.

		// The same, as the other object sees it
		Touch Turned() const
		{
			Touch touch = *this;
			std::swap(touch.Self, touch.Other);
			touch.Normal = -Normal;
			return touch;
		}
	};

	// Put this on an object to hear what touches it. The object also needs a collider. Objects without
	// a TouchComponent cost nothing extra.
	//
	//   auto& touch = button.AddComponent<TouchComponent>();
	//   touch.OnBegin = [&](const Touch& touch) { door.Open(); };
	//   touch.OnEnd = [&](const Touch& touch) { door.Close(); };
	//
	// PhysicsSystem::OnUpdate calls the functions when the physics is done. They may change, add and
	// delete objects, also the two that touch. They must not detach the physics or replace the scene.
	//
	// What lies still falls asleep, but it still touches: a crate keeps its button pressed all night.
	//
	// This is for code, so it is not saved with the scene.
	struct TouchComponent
	{
		std::function<void(const Touch&)> OnBegin, OnEnd;
		std::vector<entt::entity> Touching; // Everything that touches it now. The physics keeps this up to date.

		bool IsTouching(entt::entity other) const { return std::find(Touching.begin(), Touching.end(), other) != Touching.end(); }
	};

} // namespace Pillar
