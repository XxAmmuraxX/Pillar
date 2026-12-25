#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cstdint>

// Only used inside the engine.
namespace Pillar {

	// The way of a foot to a wall or a roof, or back from there. First it comes off the surface where it is, then it goes
	// up and over, and at the end straight onto the other one. It begins and ends softly.
	struct GripWay
	{
		glm::vec3 Off{ 0.0f }, Onto{ 0.0f }; // How far away it gets from either surface
		glm::vec3 Drift{ 0.0f };             // How far it would have moved in all this time. It was in the air already.
		float Haste = 1.7f;                  // How much sooner it is up than there. On the way down, it stays up that much longer.

		static float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
		static float EarlyBump(float t) { return 28.94f * t * t * (1.0f - t) * (1.0f - t) * (1.0f - t); } // Up to 1
		static float LateBump(float t) { return EarlyBump(1.0f - t); }
		// How much of the difference in height is behind it at a time from 0 to 1
		float RiseAt(float t, bool goesUp) const { return Smooth(goesUp ? std::min(t * Haste, 1.0f) : std::max(1.0f - (1.0f - t) * Haste, 0.0f)); }

		glm::vec3 At(const glm::vec3& from, const glm::vec3& to, const glm::vec3& up, float t) const
		{
			const float low = glm::dot(from, up), high = glm::dot(to, up);
			const glm::vec3 over = glm::mix(from, to, Smooth(t));
			return over + up * (glm::mix(low, high, RiseAt(t, high > low)) - glm::dot(over, up)) + Off * EarlyBump(t) + Onto * LateBump(t) + Drift * (t * (1.0f - t) * (1.0f - t));
		}
		float GetLift(float t) const { return glm::length(Off) * EarlyBump(t) + glm::length(Onto) * LateBump(t); }
	};

	// What a foot needs to hold on to a place that the game has picked. See LegComponent::Holds.
	struct Grip
	{
		enum class Phase : uint8_t
		{
			None,   // The leg walks like the others: the place is too far away, or nobody wants it to hold on any more.
			Goes,   // On its way there
			Holds,  // There
			Leaves, // Still there, but it should be somewhere else. It waits for its turn.
			Reaches // In the air, stretched towards a place that is a little too far away
		};
		Phase Now = Phase::None;
		bool IsNew = true; // The game has just picked this place.
		glm::vec3 Given{ 0.0f }, GivenNormal{ 0.0f }; // What the component said

		glm::vec3 Place{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f }; // In the world now. Things may move.
		entt::entity Ground = entt::null;                   // The thing, if the physics knows it
		glm::vec3 OnGround{ 0.0f }, NormalOnGround{ 0.0f, 1.0f, 0.0f }; // In the space of that
		glm::vec3 Raised{ 0.0f };  // Its toes may keep the foot a little away from the place.
		float Stands = 1.0f;       // How much this counts as the ground below the body. 0: far too high up for that, or a wall
		float Floor = 0.0f;        // How high the ground was where the foot stood before. It follows that below the others.

		bool IsOnWay = false;      // This step takes the way below.
		GripWay Way;
		glm::vec3 Speed{ 0.0f };   // Of the foot while it reaches
		std::array<float, 3> Folds{}; // Its leg folds properly meanwhile. After the last three steps, the newest one first

		bool IsPartOfWalk() const { return Now == Phase::None; }
		bool IsOver() const { return Now == Phase::None && !IsOnWay && Folds[0] == 0.0f && Folds[1] == 0.0f && Folds[2] == 0.0f; }
	};

} // namespace Pillar
