#pragma once

#include "Pillar/Core.h"
#include "System.h"
#include "Pillar/ECS/Components/Creatures/PersonComponent.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace Pillar {

	class PhysicsSystem;

	struct PersonStats
	{
		uint32_t People = 0;
		uint32_t Real = 0;     // That have a real body right now
		float Milliseconds = 0.0f; // For everything but the steps of the physics, in the last update
	};

	// Looks after everyone with a PersonComponent. Three systems work together here, in this order:
	//
	//   people.OnUpdate(time);  // Notices what is about to hit somebody, and moves their muscles
	//   physics.OnUpdate(time);
	//   motions.OnUpdate(time); // Says how the muscles should move next
	class PIL_API PersonSystem : public System
	{
	public:
		explicit PersonSystem(PhysicsSystem* physics);
		~PersonSystem() override;

		void OnAttach(Scene* scene) override;
		void OnDetach() override;
		void OnUpdate(float deltaTime) override;

		// A punch, a kick or a bullet: mass times speed, at a point in the world. 75 changes the speed of a
		// usual person by one metre per second. The part that is closest to the point feels it. Hits that
		// come before the real body is there are kept until it is.
		void Hit(entt::entity person, const glm::vec3& impulse, const glm::vec3& point);
		// Lets the real body take over, even if nothing has happened.
		void MakeReal(entt::entity person);

		// The bone that is closest to a point, of those that get a body. Null if this isn't a person.
		entt::entity FindClosestPart(entt::entity person, const glm::vec3& point) const;
		// How fast they move, all of them together, whoever moves them
		glm::vec3 GetVelocity(entt::entity person) const;
		// False if there is none, or if it was made for something else.
		bool HasBrain(entt::entity person) const;

		const PersonStats& GetStats() const { return m_Stats; }

	private:
		struct World;
		std::unique_ptr<World> m_World;
		PhysicsSystem* m_Physics;
		int m_StepWork = 0;
		PersonStats m_Stats;
	};

} // namespace Pillar
