#pragma once

#include "Pillar/Core.h"
#include "System.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace Pillar {

	class PhysicsSystem;

	struct CreatureStats
	{
		uint32_t Creatures = 0;
		uint32_t Asleep = 0;       // Standing still. They cost next to nothing.
		uint32_t Looks = 0;        // How often a foot looked for ground in the last update
		float ThinkMilliseconds = 0.0f; // Where feet go and what bodies do, in all steps of the last update
		float PoseMilliseconds = 0.0f;  // Bending the legs
	};

	// What a creature is doing now
	struct CreatureState
	{
		uint32_t Legs = 0, Planted = 0; // Feet that carry it
		bool IsLimp = false, IsAsleep = false;
		bool HasMuscles = false; // It walks with them right now, and not with springy feet.
		bool HasBrain = false;   // One that fits is moving the muscles.
		float TopSpeed = 0.0f; // What its legs can do, in metres per second
		glm::vec3 Up{ 0.0f, 1.0f, 0.0f };
		glm::vec3 Shift{ 0.0f }; // How far it is from where it would be if it glided. See CreatureComponent::Heft.
	};

	// Looks after everything with a CreatureComponent.
	//
	//   physics.OnUpdate(time);
	//   creatures.OnUpdate(time); // Right after the physics
	//
	// Feet stay where they are put, and are moved one after the other when the body has moved on. Only a
	// foot that is about to step looks for ground, so hundreds of creatures are fine.
	class PIL_API CreatureSystem : public System
	{
	public:
		explicit CreatureSystem(PhysicsSystem* physics);
		~CreatureSystem() override;

		void OnAttach(Scene* scene) override;
		void OnDetach() override;
		void OnUpdate(float deltaTime) override;

		CreatureState GetState(entt::entity creature) const;
		// Where the foot is in the world, also while it is in the air. Takes the object with the LegComponent.
		glm::vec3 GetFootPosition(entt::entity foot) const;
		bool IsPlanted(entt::entity foot) const;
		// How much of the weight of its body is on this foot right now, from 0 to 1. All feet together carry 1.
		float GetLoad(entt::entity foot) const;
		// Whether it is at the place that it should hold on to. See LegComponent::Holds.
		bool IsHolding(entt::entity foot) const;

		// Tears a leg off. It falls down as a limp chain of its own, and the creature goes on without it. Takes
		// the object with the LegComponent. Gives back the top part of the loose leg, or null.
		entt::entity TearOff(entt::entity foot);

		const CreatureStats& GetStats() const { return m_Stats; }

	private:
		struct World;
		std::unique_ptr<World> m_World;
		PhysicsSystem* m_Physics;
		int m_StepWork = 0;
		bool m_IsRead = false; // The numbers belong to an update that is over.
		CreatureStats m_Stats;
	};

} // namespace Pillar
