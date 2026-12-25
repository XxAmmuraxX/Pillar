#include "JoltJoints.h"
#include "JoltRuntime.h"

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <algorithm>
#include <cmath>

namespace Pillar::JoltJoints {

	namespace {

		constexpr float Pi = glm::pi<float>();

		// Numbers that make no sense count as 0, as everywhere in the physics.
		float Finite(float value) { return std::isfinite(value) ? value : 0.0f; }
		float Positive(float value) { return std::max(Finite(value), 0.0f); }

		// Jolt counts points from the centre of mass, not from the middle of the object.
		template <typename Settings>
		void Place(Settings& settings, const JPH::Body& other, const Frame& onOther, const JPH::Body& self, const Frame& onSelf)
		{
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPoint1 = ToJolt(onOther.Point) - other.GetShape()->GetCenterOfMass();
			settings.mPoint2 = ToJolt(onSelf.Point) - self.GetShape()->GetCenterOfMass();
		}

		JPH::EMotorState StateOf(JointMotor motor)
		{
			return motor == JointMotor::Holds ? JPH::EMotorState::Position : motor == JointMotor::Runs ? JPH::EMotorState::Velocity : JPH::EMotorState::Off;
		}

		JPH::MotorSettings MotorOf(const JointComponent& joint)
		{
			const float strength = Positive(joint.Strength);
			JPH::MotorSettings motor(std::max(Positive(joint.Firmness), 0.01f), Positive(joint.Damping), strength, strength);
			if (Positive(joint.Stiffness) > 0.0f)
				motor.mSpringSettings = JPH::SpringSettings(JPH::ESpringMode::StiffnessAndDamping, joint.Stiffness, Positive(joint.Brake));
			return motor;
		}

	}

	glm::vec3 AnySideOf(const glm::vec3& axis)
	{
		const glm::vec3 other = std::abs(axis.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
		return glm::normalize(glm::cross(axis, other));
	}

	JPH::Ref<JPH::TwoBodyConstraint> Make(const JointComponent& joint, JPH::Body& other, const Frame& onOther, JPH::Body& self, const Frame& onSelf)
	{
		// Jolt wants the starting pose between the limits.
		const float lower = std::min(Finite(joint.LowerLimit), 0.0f), upper = std::max(Finite(joint.UpperLimit), 0.0f);
		switch (joint.Type)
		{
		case JointType::Hinge:
		{
			JPH::HingeConstraintSettings settings;
			Place(settings, other, onOther, self, onSelf);
			settings.mHingeAxis1 = ToJolt(onOther.Axis);
			settings.mNormalAxis1 = ToJolt(onOther.Side);
			settings.mHingeAxis2 = ToJolt(onSelf.Axis);
			settings.mNormalAxis2 = ToJolt(onSelf.Side);
			if (joint.HasLimits)
			{
				settings.mLimitsMin = std::max(lower, -Pi);
				settings.mLimitsMax = std::min(upper, Pi);
			}
			return settings.Create(other, self);
		}
		case JointType::Slider:
		{
			JPH::SliderConstraintSettings settings;
			Place(settings, other, onOther, self, onSelf);
			settings.mAutoDetectPoint = false;
			settings.mSliderAxis1 = ToJolt(onOther.Axis);
			settings.mNormalAxis1 = ToJolt(onOther.Side);
			settings.mSliderAxis2 = ToJolt(onSelf.Axis);
			settings.mNormalAxis2 = ToJolt(onSelf.Side);
			if (joint.HasLimits)
			{
				settings.mLimitsMin = lower;
				settings.mLimitsMax = upper;
			}
			return settings.Create(other, self);
		}
		case JointType::Ball:
		{
			JPH::SwingTwistConstraintSettings settings;
			settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
			settings.mPosition1 = ToJolt(onOther.Point) - other.GetShape()->GetCenterOfMass();
			settings.mPosition2 = ToJolt(onSelf.Point) - self.GetShape()->GetCenterOfMass();
			settings.mTwistAxis1 = ToJolt(onOther.Axis);
			settings.mPlaneAxis1 = ToJolt(onOther.Side);
			settings.mTwistAxis2 = ToJolt(onSelf.Axis);
			settings.mPlaneAxis2 = ToJolt(onSelf.Side);
			settings.mNormalHalfConeAngle = settings.mPlaneHalfConeAngle = std::min(Positive(joint.SwingLimit), Pi);
			settings.mTwistMaxAngle = std::min(Positive(joint.TwistLimit), Pi);
			settings.mTwistMinAngle = -settings.mTwistMaxAngle;
			return settings.Create(other, self);
		}
		case JointType::Rope:
		{
			JPH::DistanceConstraintSettings settings;
			Place(settings, other, onOther, self, onSelf);
			settings.mMinDistance = 0.0f;
			settings.mMaxDistance = std::max(Positive(joint.Length), 0.001f);
			return settings.Create(other, self);
		}
		default:
		{
			JPH::FixedConstraintSettings settings;
			Place(settings, other, onOther, self, onSelf);
			settings.mAutoDetectPoint = false;
			settings.mAxisX1 = ToJolt(onOther.Axis);
			settings.mAxisY1 = ToJolt(onOther.Side);
			settings.mAxisX2 = ToJolt(onSelf.Axis);
			settings.mAxisY2 = ToJolt(onSelf.Side);
			return settings.Create(other, self);
		}
		}
	}

	void SetMotor(JPH::TwoBodyConstraint& constraint, const JointComponent& joint, const glm::quat& startRotation)
	{
		const JPH::EMotorState state = StateOf(joint.Motor);
		// Stiff joints in a row, such as hip and knee, only agree after many passes. With the usual 10, a leg
		// swings around where it should be. 0 leaves the number to the physics.
		constraint.SetNumVelocityStepsOverride(joint.Motor == JointMotor::Holds && Positive(joint.Stiffness) > 0.0f ? 50 : 0);
		switch (joint.Type)
		{
		case JointType::Hinge:
		{
			auto& hinge = static_cast<JPH::HingeConstraint&>(constraint);
			hinge.GetMotorSettings() = MotorOf(joint);
			hinge.SetMotorState(state);
			hinge.SetTargetAngle(Finite(joint.Target));
			hinge.SetTargetAngularVelocity(Finite(joint.Target));
			hinge.SetMaxFrictionTorque(Positive(joint.Friction));
			break;
		}
		case JointType::Slider:
		{
			auto& slider = static_cast<JPH::SliderConstraint&>(constraint);
			slider.GetMotorSettings() = MotorOf(joint);
			slider.SetMotorState(state);
			slider.SetTargetPosition(Finite(joint.Target));
			slider.SetTargetVelocity(Finite(joint.Target));
			slider.SetMaxFrictionForce(Positive(joint.Friction));
			break;
		}
		case JointType::Ball:
		{
			auto& ball = static_cast<JPH::SwingTwistConstraint&>(constraint);
			ball.GetSwingMotorSettings() = ball.GetTwistMotorSettings() = MotorOf(joint);
			const JPH::EMotorState holds = joint.Motor == JointMotor::Holds ? JPH::EMotorState::Position : JPH::EMotorState::Off;
			ball.SetSwingMotorState(holds);
			ball.SetTwistMotorState(holds);
			ball.SetMaxFrictionTorque(Positive(joint.Friction));
			const float length = glm::length(joint.TargetRotation);
			if (std::isfinite(length) && length > 1e-6f)
				ball.SetTargetOrientationBS(ToJolt(glm::normalize(startRotation * (joint.TargetRotation / length))));
			break;
		}
		default:
			break;
		}
	}

} // namespace Pillar::JoltJoints
