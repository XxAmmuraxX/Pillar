#pragma once

#include "Pillar/Core.h"
#include "System.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace Pillar {

	class PhysicsSystem;

	struct BodyStats
	{
		uint32_t Necks = 0, Arms = 0, SoftParts = 0;
		uint32_t Asleep = 0;            // Soft parts at rest
		uint32_t Looks = 0;             // How often one of them looked for walls or things to touch in the last update
		float ThinkMilliseconds = 0.0f; // Where heads and hands go, in all steps of the last update
		float PoseMilliseconds = 0.0f;  // Bending everything
	};

	// What a neck is doing now
	struct NeckState
	{
		bool IsGliding = false;       // On its way to its next place. If not, it is perfectly still.
		bool HasArrived = false;      // It is as close to what it looks at as it was asked to get, and looks there.
		float Strain = 0.0f;          // How sharply the neck is bent. From 1 on it looks for a better place.
		glm::vec3 Position{ 0.0f };   // Of the head, in the world
	};

	// What an arm is doing now
	struct ArmState
	{
		bool IsTouching = false;      // A feeling hand lies on something.
		bool HasArrived = false;      // The hand is exactly where it was asked to be.
		bool IsTooShort = false;      // The target is out of reach.
		bool IsOff = false;           // Nobody asks it for anything, or its limb is a leg right now, or limp.
		entt::entity Touched = entt::null;
		glm::vec3 Position{ 0.0f };   // Of the palm, in the world
	};

	// Brings everything with a NeckComponent, an ArmComponent or a SoftComponent to life.
	//
	//   physics.OnUpdate(time);
	//   creatures.OnUpdate(time);
	//   bodies.OnUpdate(time); // Right after the creatures. What the game does to bones comes before the physics.
	//
	// It only bends bones. Nothing that it moves pushes anything.
	class PIL_API BodySystem : public System
	{
	public:
		// Without physics there are no walls, and nothing to feel.
		explicit BodySystem(PhysicsSystem* physics);
		~BodySystem() override;

		void OnAttach(Scene* scene) override;
		void OnDetach() override;
		void OnUpdate(float deltaTime) override;

		// These take the object with the component.
		NeckState GetNeck(entt::entity head) const;
		ArmState GetArm(entt::entity hand) const;

		const BodyStats& GetStats() const { return m_Stats; }

	private:
		struct World;
		std::unique_ptr<World> m_World;
		PhysicsSystem* m_Physics;
		int m_StepWork = 0;
		bool m_IsRead = false; // The numbers belong to an update that is over.
		BodyStats m_Stats;
	};

} // namespace Pillar
