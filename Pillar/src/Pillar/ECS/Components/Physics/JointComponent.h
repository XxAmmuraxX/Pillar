#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>

namespace Pillar {

	enum class JointType : uint8_t
	{
		Hinge,  // Turns around one axis: doors, knees, wheels
		Ball,   // Turns every way, as far as its limits allow: shoulders, hips
		Slider, // Moves along one axis: lifts, pistons
		Fixed,  // Doesn't move at all
		Rope    // Only stops the two from getting further apart than its length
	};

	enum class JointMotor : uint8_t
	{
		Off,
		Holds, // Goes to the target and stays there, like a muscle. Pushed away, it comes back.
		Runs   // Keeps going at the target speed, like the engine of a wheel
	};

	// Connects an object to another one. Both need a Rigidbody3DComponent, or both a RigidbodyComponent.
	//
	// The other one is the closest object above it in the hierarchy that has a body. So a leg below a
	// torso hangs from the torso, and a lower leg below it hangs from the leg. Without one above it,
	// the object hangs from the world. OtherUUID picks another partner.
	//
	// All angles and distances count from the pose in which the joint started, unless it has a Rest. In flat
	// games, hinges
	// turn around Z and nothing else is needed.
	struct JointComponent
	{
		JointType Type = JointType::Hinge;
		uint64_t OtherUUID = 0; // 0: the closest body above it, or the world
		glm::vec3 Anchor{ 0.0f };              // Where the joint is, in this object's own space
		glm::vec3 Axis{ 0.0f, 0.0f, 1.0f };    // Of a hinge or slider, or the length of the bone at a ball joint. In this object's own space

		// Where its angles count from: how this object is turned compared to the other one when the joint is at
		// zero. For joints that are made in any pose, but have the same limits every time, like those of a
		// person. The object is never moved there, so start somewhere within the limits. For hinges and balls
		bool HasRest = false;
		glm::quat Rest{ 1.0f, 0.0f, 0.0f, 0.0f };

		// How far it can move. Hinge: radians. Slider: metres.
		bool HasLimits = false;
		float LowerLimit = -glm::quarter_pi<float>(), UpperLimit = glm::quarter_pi<float>();
		// Ball: how far it can lean to any side, and turn around its own length, in radians.
		float SwingLimit = glm::quarter_pi<float>(), TwistLimit = glm::radians(20.0f);
		float Length = 1.0f; // Of a rope, in metres
		glm::vec3 OtherAnchor{ 0.0f }; // Where a rope is tied to the other object, in that one's own space, or in the world

		JointMotor Motor = JointMotor::Off;
		float Target = 0.0f; // Hinge: radians, or radians per second if it runs. Slider: metres, or metres per second
		glm::quat TargetRotation{ 1.0f, 0.0f, 0.0f, 0.0f }; // Ball: how it should be turned
		float Strength = 100.0f; // The most the motor can do: newton metres when turning, newtons when sliding
		float Firmness = 6.0f;   // How quickly a motor that holds gets to its target. In swings per second
		float Damping = 1.0f;    // 1 arrives without swinging past the target, 0 never stops swinging.
		// Firmness only looks at what hangs on the joint. A leg also carries what is above it, and would give
		// way. For such joints, set these instead: how hard the motor pushes for each radian (or metre) that
		// it is off, and how hard it brakes for each radian (or metre) per second.
		float Stiffness = 0.0f, Brake = 0.0f;
		float Friction = 0.0f;   // Slows the joint down while its motor is off. In the same units as Strength

		bool Collides = false;   // Whether the two touch each other. Usually they overlap at the joint.
		bool IsEnabled = true;   // Off: they come apart.

		static JointComponent Hinge(const glm::vec3& axis = { 0.0f, 0.0f, 1.0f }, const glm::vec3& anchor = glm::vec3(0.0f))
		{
			JointComponent joint;
			joint.Axis = axis;
			joint.Anchor = anchor;
			return joint;
		}
		static JointComponent Ball(const glm::vec3& axis, float swingLimit, float twistLimit, const glm::vec3& anchor = glm::vec3(0.0f))
		{
			JointComponent joint = Hinge(axis, anchor);
			joint.Type = JointType::Ball;
			joint.SwingLimit = swingLimit;
			joint.TwistLimit = twistLimit;
			return joint;
		}
		static JointComponent Slider(const glm::vec3& axis, const glm::vec3& anchor = glm::vec3(0.0f))
		{
			JointComponent joint = Hinge(axis, anchor);
			joint.Type = JointType::Slider;
			return joint;
		}
		static JointComponent Fixed()
		{
			JointComponent joint;
			joint.Type = JointType::Fixed;
			return joint;
		}
		static JointComponent Rope(float length, const glm::vec3& anchor = glm::vec3(0.0f))
		{
			JointComponent joint = Hinge({ 0.0f, 0.0f, 1.0f }, anchor);
			joint.Type = JointType::Rope;
			joint.Length = length;
			return joint;
		}

		JointComponent& Between(float lower, float upper)
		{
			HasLimits = true;
			LowerLimit = lower;
			UpperLimit = upper;
			return *this;
		}
		JointComponent& Hold(float strength, float firmness = 6.0f)
		{
			Motor = JointMotor::Holds;
			Strength = strength;
			Firmness = firmness;
			return *this;
		}

		// If only the rest changed, the joint can stay.
		bool AsksForSameJoint(const JointComponent& other) const
		{
			return Type == other.Type && OtherUUID == other.OtherUUID && Anchor == other.Anchor && Axis == other.Axis
				&& HasLimits == other.HasLimits && LowerLimit == other.LowerLimit && UpperLimit == other.UpperLimit
				&& HasRest == other.HasRest && Rest == other.Rest && SwingLimit == other.SwingLimit && TwistLimit == other.TwistLimit && Length == other.Length && OtherAnchor == other.OtherAnchor
				&& Collides == other.Collides && IsEnabled == other.IsEnabled;
		}
		bool HasSameMotor(const JointComponent& other) const
		{
			return Motor == other.Motor && Target == other.Target && TargetRotation == other.TargetRotation && Strength == other.Strength
				&& Firmness == other.Firmness && Damping == other.Damping && Stiffness == other.Stiffness && Brake == other.Brake && Friction == other.Friction;
		}
	};

} // namespace Pillar
