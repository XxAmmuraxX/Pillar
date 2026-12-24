#pragma once

#include "Pillar/Core.h"
#include "System.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace Pillar {

	struct Physics3DStats
	{
		uint32_t Bodies = 0;           // Scenery included
		uint32_t AwakeBodies = 0;      // Things at rest fall asleep and then cost almost nothing.
		uint32_t Steps = 0;            // Taken in the last update
		float StepMilliseconds = 0.0f; // Spent on those steps
		float TotalMilliseconds = 0.0f; // The same, plus keeping scene and physics in step
	};

	// 3D physics: things that fall, land, stack and push each other.
	//
	// It looks after every object with a Rigidbody3DComponent or Collider3DComponent. Components can
	// be added, changed and removed at any time. Moving an object by its TransformComponent moves it
	// in the physics too:
	//   - a dynamic object or scenery is simply put there;
	//   - a kinematic object travels there, so it carries and pushes what it meets.
	//
	// The physics takes 60 steps a second, whatever the frame rate. Between two steps, objects are
	// drawn in between the two places, so that they move smoothly on any screen.
	//
	// Units are metres, kilograms and seconds. Objects between 0.1 and 10 metres work best.
	class PIL_API Physics3DSystem : public System
	{
	public:
		explicit Physics3DSystem(const glm::vec3& gravity = { 0.0f, -9.81f, 0.0f }, uint32_t maxBodies = 65536);
		~Physics3DSystem() override;

		void OnAttach(Scene* scene) override;
		void OnDetach() override;
		void OnUpdate(float deltaTime) override;

		void SetGravity(const glm::vec3& gravity);
		const glm::vec3& GetGravity() const { return m_Gravity; }

		// All of these take an object with a Rigidbody3DComponent, also one that was made just now.
		// For anything else they do nothing and return zero. Directions and points are in the world.

		// Metres per second. A kinematic object keeps moving at this speed until it gets another one, or
		// is moved by its transform.
		void SetLinearVelocity(entt::entity entity, const glm::vec3& velocity);
		glm::vec3 GetLinearVelocity(entt::entity entity) const;
		// Radians per second. The direction is the axis it turns around.
		void SetAngularVelocity(entt::entity entity, const glm::vec3& velocity);
		glm::vec3 GetAngularVelocity(entt::entity entity) const;

		// A steady push, such as an engine or wind, in newtons. Lasts for one update, so call it in
		// every frame. It pushes equally hard at any frame rate.
		void AddForce(entt::entity entity, const glm::vec3& force);
		void AddForce(entt::entity entity, const glm::vec3& force, const glm::vec3& point);
		void AddTorque(entt::entity entity, const glm::vec3& torque);
		// A single kick, such as a jump or a hit. The speed changes at once, by impulse / mass.
		void AddImpulse(entt::entity entity, const glm::vec3& impulse);
		void AddImpulse(entt::entity entity, const glm::vec3& impulse, const glm::vec3& point);

		float GetMass(entt::entity entity) const; // 0 if it can't be pushed.
		bool IsAwake(entt::entity entity) const;
		void WakeUp(entt::entity entity);

		const Physics3DStats& GetStats() const { return m_Stats; }

	private:
		// Everything about the physics engine underneath stays out of this header.
		struct World;
		World& GetWorld() const;

		mutable std::unique_ptr<World> m_World; // Made when the first object needs it.
		glm::vec3 m_Gravity;
		uint32_t m_MaxBodies;
		Physics3DStats m_Stats;
	};

} // namespace Pillar
