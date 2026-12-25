#pragma once

#include "JoltLayers.h"
#include "JoltRuntime.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"

#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <vector>

namespace Pillar {

	// One walking character. Jolt's CharacterVirtual finds a way along walls and up steps. This decides
	// where it wants to go: it speeds up, jumps, falls and goes along with what it stands on.
	//
	// It isn't a body. PhysicsSystem gives it one that follows it, so that everything else can touch it.
	class JoltWalker
	{
	public:
		// Everything that a step needs to know about the world around it
		struct Surroundings
		{
			JPH::PhysicsSystem& Physics;
			JPH::TempAllocator& Scratch;
			const JoltLayers::GroupFilter& GroupFilter;
			const JoltLayers::PairFilter& PairFilter;
			const JoltLayers::FullFilter& FullFilter;
			JoltLayers::Rules Rules;                // Of the character
			const std::vector<JPH::BodyID>& Ignored; // Its own body and what it carries
		};

		// A touch with something solid in the last step
		struct Contact
		{
			JPH::BodyID Other;
			glm::vec3 Point, Normal; // Towards the character
			float Speed;             // How fast they came together
		};

		JoltWalker(JPH::PhysicsSystem& physics, const JPH::Shape& shape, const glm::vec3& position, const glm::quat& rotation);

		// A larger shape waits until there is room for it.
		void SetShape(const JPH::Shape& shape) { m_Wanted = &shape; }

		void Place(const glm::vec3& position); // Puts it there. It keeps its speed.
		void Turn(const glm::quat& rotation) { m_Character->SetRotation(ToJolt(rotation)); }
		glm::vec3 GetPosition() const { return FromJolt(JPH::Vec3(m_Character->GetPosition())); }
		glm::quat GetRotation() const { return FromJolt(m_Character->GetRotation()); }
		glm::vec3 GetBodyPosition() const; // Where its body belongs: a little above the ground

		void SetVelocity(const glm::vec3& velocity)
		{
			m_Velocity = ToJolt(velocity);
			m_StoodOn = JPH::BodyID(); // It may be thrown off the ground.
		}
		glm::vec3 GetVelocity() const { return FromJolt(m_Velocity); }

		// Moves it for one step. Does what the component asks for, and writes down in it how that went.
		// The ground is left to the caller, who knows which object a body belongs to.
		void Step(CharacterComponent& character, const Surroundings& around, float seconds);

		// A step up is one jump of the whole height. What is drawn follows softly: it is still this far below.
		glm::vec3 GetLag() const { return FromJolt(m_Up * m_Lag); }
		JPH::BodyID GetGround() const { return m_Climbs.IsInvalid() ? m_Character->GetGroundBodyID() : m_Climbs; }
		const std::vector<Contact>& GetContacts() const { return m_Contacts; }

	private:
		// Everything can be seen from the ground that carries it. Then a lift stands still, and all the rest
		// goes by. Otherwise a lift that goes down quickly would be in its own way: Jolt looks for
		// obstacles where the lift is now, not where it is after the step.
		struct Frame final : JPH::CharacterContactListener
		{
			JPH::Vec3 Velocity = JPH::Vec3::sZero();
			void OnAdjustBodyVelocity(const JPH::CharacterVirtual*, const JPH::Body&, JPH::Vec3& linear, JPH::Vec3&) override { linear -= Velocity; }
		};

		struct Filters; // Who can be in its way

		void Make(JPH::PhysicsSystem& physics, const JPH::Shape& shape, JPH::Vec3Arg position, JPH::QuatArg rotation);
		JPH::RMat44 PlaceOfShape(JPH::RVec3Arg position) const;
		// What the ground is like at a place where it touches something. An edge says nothing about that, so
		// this looks down a little behind it.
		JPH::Vec3 SlopeAt(JPH::RVec3Arg point, JPH::Vec3Arg normal, const Surroundings& around, const Filters& filters) const;
		// Up, forward and down again. False if there is no step there that it can take.
		bool StepUp(JPH::Vec3Arg forward, float height, float steepest, const Surroundings& around, const Filters& filters);

		JPH::Vec3 Flat(JPH::Vec3Arg v) const { return v - m_Up * v.Dot(m_Up); }

		Frame m_Frame;
		JPH::Ref<JPH::CharacterVirtual> m_Character;
		JPH::RefConst<JPH::Shape> m_Wanted;
		JPH::Vec3 m_Up = JPH::Vec3::sAxisY();
		JPH::Vec3 m_Velocity = JPH::Vec3::sZero();
		// How it moved over the ground in the last step, and which ground that was. None: it was in the air. A
		// lift can start and stop as suddenly as it likes, and still takes it along.
		JPH::Vec3 m_Along = JPH::Vec3::sZero();
		JPH::BodyID m_StoodOn;
		bool m_Rises = false; // The last step took it higher, compared to what it stands on.
		// Its foot is round, so it gets over a high step in several small lifts. In between nothing is below it.
		JPH::BodyID m_Climbs;                         // What it is on its way up to
		JPH::Vec3 m_ClimbPoint = JPH::Vec3::sZero(); // The edge there
		JPH::Vec3 m_Footing = JPH::Vec3::sZero();    // Where its foot last had hold. Steps are measured from here.
		float m_Lag = 0.0f;
		float m_SinceGround = 1000.0f, m_SinceAsked = 1000.0f, m_Wedged = 0.0f; // In seconds
		std::vector<Contact> m_Contacts;
	};

} // namespace Pillar
