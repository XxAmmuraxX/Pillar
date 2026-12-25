#pragma once

#include "WalkPlan.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cmath>

// What walking by steps and walking by muscles have in common. Only used inside the engine.
namespace Pillar {

	class Scene;

	// The objects of one leg, and how they were built
	struct LegChain
	{
		entt::entity Tip = entt::null;
		entt::entity Root = entt::null; // What the first part hangs from: the body, or a bone of its back
		uint32_t Count = 0; // Of parts
		std::array<entt::entity, LegSolver::MostParts> Parts{};
		std::array<glm::vec3, LegSolver::MostParts> BuiltPlaces{}; // Of each part, below the one before
		std::array<glm::quat, LegSolver::MostParts> BuiltTurns{};  // Seen from the body
		glm::quat BuiltTip{ 1.0f, 0.0f, 0.0f, 0.0f };

		// While its parts are bodies of their own
		uint32_t AddedBodies = 0; // A bit for each part that got one
		std::array<glm::quat, LegSolver::MostParts> StartTurns{}; // Of the parts when their joints were made. The first one as the body sees it
		glm::quat BackTurn{ 1.0f, 0.0f, 0.0f, 0.0f };             // Of what the first part hangs from, seen from the body

		glm::vec3 BuiltTipPlace{ 0.0f }; // Below the last part
	};

	// Where a creature is, and which ways it can go
	struct WalkFrame
	{
		BodyPose Pose;
		glm::vec3 A{ 1.0f, 0.0f, 0.0f }, B{ 0.0f, 0.0f, 1.0f }, Up{ 0.0f, 1.0f, 0.0f };

		WalkFrame() = default;
		WalkFrame(WalkKind kind, const BodyPose& pose, const glm::vec3& up);

		glm::vec3 ToWorld(const glm::vec3& plan) const { return Pose.Position + A * plan.x + B * plan.y + Up * plan.z; }
		glm::vec3 ToPlan(const glm::vec3& way) const { return { glm::dot(way, A), glm::dot(way, B), glm::dot(way, Up) }; }
		glm::vec3 Level(const glm::vec3& v) const { return v - Up * glm::dot(v, Up); }
	};

	inline glm::vec3 NormalOr(const glm::vec3& v, const glm::vec3& other)
	{
		const float length = glm::length(v);
		return length > 1e-5f && std::isfinite(length) ? v / length : other;
	}
	// The smallest turn from one direction to another
	glm::quat TurnBetween(const glm::vec3& from, const glm::vec3& to);

	// False, with a warning, if this can't be a leg. The last few parts can be left out of what bends: a foot that
	// stays stiff.
	bool MeasureLeg(Scene& scene, entt::entity body, entt::entity tip, WalkKind kind, LegChain& chain, WalkPlan::Leg& plan, uint32_t footParts = 0);

	// Makes each part of the leg a body that hangs from the one before, as if it was a real one. The size is how
	// much bigger the leg is in the world than it was built. Parts that have physics of their own are left alone.
	void AddLegBodies(Scene& scene, PhysicsSystem& physics, entt::entity body, LegChain& chain, WalkKind kind, float size, float partMass, bool hasMuscles = false);
	void RemoveLegBodies(Scene& scene, LegChain& chain);

} // namespace Pillar
