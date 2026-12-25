#pragma once

#include "Pillar/Core.h"
#include "System.h"
#include "Pillar/ECS/Components/Physics/TouchComponent.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Pillar {

	struct PhysicsStats
	{
		uint32_t Bodies = 0;           // Scenery included
		uint32_t AwakeBodies = 0;      // Things at rest fall asleep and then cost almost nothing.
		uint32_t Steps = 0;            // That the last update moved the scene on by
		float StepMilliseconds = 0.0f; // Spent on those steps, on this thread or alongside
		float WaitedMilliseconds = 0.0f; // For a step alongside that wasn't done yet
		float TotalMilliseconds = 0.0f; // That the game was held up: everything but what ran alongside
	};

	// What a line hit first. Can be used as a bool: true if there was anything.
	struct RaycastHit
	{
		entt::entity Entity = entt::null;
		entt::entity Part = entt::null; // The object whose collider was hit: Entity itself, or one below it that belongs to its body
		glm::vec3 Point{ 0.0f };
		glm::vec3 Normal{ 0.0f }; // Points away from the surface
		float Distance = 0.0f;

		explicit operator bool() const { return Entity != entt::null; }
	};

	// Where an object is and how it is turned
	struct BodyPose
	{
		glm::vec3 Position{ 0.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
	};

	// A box that is turned like the object it belongs to
	struct BodyBox
	{
		BodyPose Pose; // Of its middle
		glm::vec3 HalfExtents{ 0.0f };

		glm::vec3 GetClosest(const glm::vec3& point) const // The place in it that is closest to a point
		{
			return Pose.Position + Pose.Rotation * glm::clamp(glm::conjugate(Pose.Rotation) * (point - Pose.Position), -HalfExtents, HalfExtents);
		}
	};

	// Physics for flat and 3D objects, in one world: they fall, land, stack and push each other.
	//
	// It looks after every object with one of these. Components can be added, changed and removed at
	// any time.
	//   - RigidbodyComponent, usually with a ColliderComponent: flat. It moves along X and Y and turns
	//     around Z. Its depth only counts for drawing.
	//   - Rigidbody3DComponent, Collider3DComponent or both: 3D. A collider alone is scenery. Below an
	//     object with a Rigidbody3DComponent it is one more part of that body.
	//
	//   - CharacterComponent and Collider3DComponent: a character that walks, climbs stairs and jumps.
	//
	// All flat objects lie in the plane Z = 0 and are one metre deep, so half a metre to each side.
	// 3D objects that reach in there touch them.
	//
	// Moving an object by its TransformComponent moves it in the physics too:
	//   - a dynamic object or scenery is simply put there;
	//   - a kinematic object travels there, so it carries and pushes what it meets.
	//
	// The physics takes 60 steps a second, whatever the frame rate. Between two steps, objects are
	// drawn in between the two places, so that they move smoothly on any screen.
	//
	// To hear what touches an object, give it a TouchComponent. To connect two, give one of them a
	// JointComponent.
	//
	// Units are metres, kilograms and seconds. Objects between 0.1 and 10 metres work best.
	class PIL_API PhysicsSystem : public System
	{
	public:
		explicit PhysicsSystem(const glm::vec3& gravity = { 0.0f, -9.81f, 0.0f }, uint32_t maxBodies = 65536);
		explicit PhysicsSystem(const glm::vec2& gravity) : PhysicsSystem(glm::vec3(gravity, 0.0f)) {}
		~PhysicsSystem() override;

		void OnAttach(Scene* scene) override;
		void OnDetach() override;
		void OnUpdate(float deltaTime) override;

		void SetGravity(const glm::vec3& gravity);
		void SetGravity(const glm::vec2& gravity) { SetGravity(glm::vec3(gravity, 0.0f)); }
		const glm::vec3& GetGravity() const { return m_Gravity; }

		// Takes each step in the background, while the game draws the one before it. The game then hardly
		// ever waits for the physics. In return, what the game does to objects shows one step (1/60 of a
		// second) later, and what stands on a moving platform follows it that much later.
		//
		// Velocities, forces and impulses can be used at any time and never wait. Raycast and the Find
		// functions do wait if the step isn't done, so the best time for them is just before OnUpdate.
		void SetRunsAlongside(bool runsAlongside) { m_RunsAlongside = runsAlongside; }
		bool RunsAlongside() const { return m_RunsAlongside; }

		// Splits each step in this many small ones for everything that touches. Heavy things then stand
		// on light ones, and tall towers stay up. 5 is a good number. 4 costs about as much as 0, which is
		// the usual way: one step, in which all touches are gone through 10 times.
		void SetSmallSteps(uint32_t count) { m_SmallSteps = count < 20 ? count : 20; }
		uint32_t GetSmallSteps() const { return m_SmallSteps; }

		// All of these take an object with a RigidbodyComponent or Rigidbody3DComponent, also one that
		// was made just now. For anything else they do nothing and return zero. Directions and points are
		// in the world. For flat objects there are short forms with two numbers, or one for turning.

		// Metres per second. A kinematic object keeps moving at this speed until it gets another one, or
		// is moved by its transform.
		void SetLinearVelocity(entt::entity entity, const glm::vec3& velocity);
		void SetLinearVelocity(entt::entity entity, const glm::vec2& velocity) { SetLinearVelocity(entity, glm::vec3(velocity, 0.0f)); }
		glm::vec3 GetLinearVelocity(entt::entity entity) const;
		// Radians per second. The direction is the axis it turns around. Flat objects turn around Z,
		// counterclockwise if it is positive.
		void SetAngularVelocity(entt::entity entity, const glm::vec3& velocity);
		void SetAngularVelocity(entt::entity entity, float velocity) { SetAngularVelocity(entity, glm::vec3(0.0f, 0.0f, velocity)); }
		glm::vec3 GetAngularVelocity(entt::entity entity) const;

		// A steady push, such as an engine or wind, in newtons. Lasts for one update, so call it in
		// every frame. It pushes equally hard at any frame rate.
		void AddForce(entt::entity entity, const glm::vec3& force);
		void AddForce(entt::entity entity, const glm::vec3& force, const glm::vec3& point);
		void AddForce(entt::entity entity, const glm::vec2& force) { AddForce(entity, glm::vec3(force, 0.0f)); }
		void AddForce(entt::entity entity, const glm::vec2& force, const glm::vec2& point) { AddForce(entity, glm::vec3(force, 0.0f), glm::vec3(point, 0.0f)); }
		void AddTorque(entt::entity entity, const glm::vec3& torque);
		void AddTorque(entt::entity entity, float torque) { AddTorque(entity, glm::vec3(0.0f, 0.0f, torque)); }
		// A single kick, such as a jump or a hit. The speed changes at once, by impulse / mass.
		void AddImpulse(entt::entity entity, const glm::vec3& impulse);
		void AddImpulse(entt::entity entity, const glm::vec3& impulse, const glm::vec3& point);
		void AddImpulse(entt::entity entity, const glm::vec2& impulse) { AddImpulse(entity, glm::vec3(impulse, 0.0f)); }
		void AddImpulse(entt::entity entity, const glm::vec2& impulse, const glm::vec2& point) { AddImpulse(entity, glm::vec3(impulse, 0.0f), glm::vec3(point, 0.0f)); }

		// Changes the speed by this much at once, however heavy the object is.
		void AddVelocity(entt::entity entity, const glm::vec3& linear, const glm::vec3& angular = glm::vec3(0.0f));

		// Where the last step has taken the object. Its transform lies a little behind that, because it
		// is drawn between two steps.
		BodyPose GetPose(entt::entity entity) const;

		// The smallest box around all of its colliders, turned like the object. Without a body it has no size.
		BodyBox GetBox(entt::entity entity) const;

		// Puts an object somewhere at once. Changing its transform does the same, but only shows in GetPose
		// and Raycast after the next update. The transform follows then. Its speed stays.
		void SetPose(entt::entity entity, const BodyPose& pose);

		float GetMass(entt::entity entity) const; // 0 if it can't be pushed.
		glm::vec3 GetCenterOfMass(entt::entity entity) const;
		bool IsAwake(entt::entity entity) const;
		void WakeUp(entt::entity entity);

		// How far a joint has moved from the pose in which it started. Hinge: radians. Slider: metres.
		// Takes the object with the JointComponent.
		float GetJointPosition(entt::entity entity) const;
		glm::quat GetJointRotation(entt::entity entity) const; // The same for a ball joint
		// The object at the other end, or null if that is the world.
		entt::entity GetJointPartner(entt::entity entity) const;

		// Called before every step, so 60 times a second at any frame rate. For what steers objects by
		// forces, such as walking or a rudder: it then works the same way on every computer. The work may
		// push things, look around and change components. It must not delete or create objects.
		// Returns a number for RemoveStepWork.
		int AddStepWork(std::function<void(float seconds)> work);
		void RemoveStepWork(int number);
		// How far what is drawn has come from the step before the last (0) to the last one (1)
		float GetShareOfStep() const;

		// The first thing that is hit on a straight line, flat or 3D. Sensors and the ignored object
		// don't count, and neither does what the line starts inside of. The mask says which categories
		// to look for. An object that was made just now is only found after the next update.
		RaycastHit Raycast(const glm::vec3& from, const glm::vec3& to, uint16_t mask = 0xFFFF, entt::entity ignored = entt::null) const;
		// The same, but goes through several things, such as all parts of whoever looks
		RaycastHit Raycast(const glm::vec3& from, const glm::vec3& to, uint16_t mask, const std::vector<entt::entity>& ignored) const;
		RaycastHit Raycast(const glm::vec2& from, const glm::vec2& to, uint16_t mask = 0xFFFF, entt::entity ignored = entt::null) const
		{
			return Raycast(glm::vec3(from, 0.0f), glm::vec3(to, 0.0f), mask, ignored);
		}

		// The same with a ball instead of a line, so it notices what a line slips past. A camera that is
		// moved back this way never looks into a wall. The distance is how far the middle of the ball got,
		// and the point is where it touched. What the ball starts in doesn't hold it up.
		RaycastHit SweepSphere(const glm::vec3& from, const glm::vec3& to, float radius, uint16_t mask = 0xFFFF, entt::entity ignored = entt::null) const;

		// Everything that lies in this ball or box, even if only partly, flat or 3D. For explosions, or to
		// see who is near. It leaves out the same things as Raycast. A box reaches this far from its middle to
		// each side. The forms with two numbers only find what reaches the plane of the flat objects.
		std::vector<entt::entity> FindInSphere(const glm::vec3& middle, float radius, uint16_t mask = 0xFFFF) const;
		std::vector<entt::entity> FindInCircle(const glm::vec2& middle, float radius, uint16_t mask = 0xFFFF) const { return FindInSphere(glm::vec3(middle, 0.0f), radius, mask); }
		std::vector<entt::entity> FindInBox(const glm::vec3& middle, const glm::vec3& halfExtents, uint16_t mask = 0xFFFF, const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) const;
		std::vector<entt::entity> FindInBox(const glm::vec2& middle, const glm::vec2& halfExtents, uint16_t mask = 0xFFFF) const { return FindInBox(glm::vec3(middle, 0.0f), glm::vec3(halfExtents, 0.001f), mask); }

		// What started and stopped touching in the last update, for games that would rather look than be
		// called. Only pairs of which at least one has a TouchComponent, each of them once.
		const std::vector<Touch>& GetTouches() const { return m_Touches; }

		const PhysicsStats& GetStats() const { return m_Stats; }

	private:
		// Everything about the physics engine underneath stays out of this header.
		struct World;
		World& GetWorld() const;
		World& GetWorldToLookAt() const;
		RaycastHit Cast(const glm::vec3& from, const glm::vec3& to, float radius, uint16_t mask, const entt::entity* ignored, size_t ignoredCount) const;
		void Tell(const Touch& touch);

		mutable std::unique_ptr<World> m_World; // Made when the first object needs it.
		glm::vec3 m_Gravity;
		uint32_t m_MaxBodies;
		uint32_t m_SmallSteps = 0;
		bool m_RunsAlongside = false;
		std::vector<Touch> m_Touches;
		std::vector<std::pair<int, std::function<void(float)>>> m_StepWork;
		int m_NextWork = 1;
		PhysicsStats m_Stats;
	};

} // namespace Pillar
