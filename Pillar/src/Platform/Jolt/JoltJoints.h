#pragma once

#include <Jolt/Jolt.h>

#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

namespace Pillar {

	// Turns joints into Jolt's constraints.
	namespace JoltJoints {

		// Where the joint sits on one of the two bodies, in the body's own space, in the pose in which
		// the joint started. X is the axis, and Y is any direction square to it.
		struct Frame
		{
			glm::vec3 Point{ 0.0f };
			glm::vec3 Axis{ 1.0f, 0.0f, 0.0f }, Side{ 0.0f, 1.0f, 0.0f };
		};

		glm::vec3 AnySideOf(const glm::vec3& axis);

		JPH::Ref<JPH::TwoBodyConstraint> Make(const JointComponent& joint, JPH::Body& other, const Frame& onOther, JPH::Body& self, const Frame& onSelf);
		// Motor and friction can change while the joint is in use. The rotation is that of the object
		// compared to the other one, in the pose in which the joint started.
		void SetMotor(JPH::TwoBodyConstraint& constraint, const JointComponent& joint, const glm::quat& startRotation);

	}

} // namespace Pillar
