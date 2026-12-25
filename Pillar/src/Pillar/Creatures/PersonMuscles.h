#pragma once

#include "PersonBody.h"
#include "Pillar/Brains/BrainTrainer.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include <string>
#include <vector>

// Only used inside the engine: by PersonSystem in the game, and by PersonSchool while practising. Both see
// and move a person in exactly the same way, or what was learned would be useless.
namespace Pillar {

	// Moves a person with motors in the joints. Nothing holds them up but their legs.
	//
	// The motion says how every part should be turned, and the motors pull it there. That alone falls over
	// within a second. So a brain adds to every joint what is missing to keep the balance. It learned to do that
	// for whatever the motion wants, also after somebody has pushed the person.
	class PersonMuscles
	{
	public:
		static constexpr float TurnSeconds = 2.0f / 60.0f; // The brain is asked every second step.
		static constexpr uint32_t JointNumbers = 31; // Nine balls with three each, and four hinges with one each
		static constexpr uint32_t InputCount = 26 + JointNumbers * 5 + 18, OutputCount = JointNumbers;
		static const char* GetPurpose() { return "person 1"; }
		static BrainMirror GetMirror();

		struct Settings
		{
			uint16_t GroundMask = 0xFFFF;
			float Strength = 1.0f; // 1 is a fit person.
		};
		void Start(Scene& scene, const PersonBody& body, const PersonBody::Objects& objects, const Settings& settings);
		void SetSettings(const Settings& settings) { m_Settings = settings; }
		void Relax(Scene& scene, float firmness); // The motors only hold this share of the pose. 0: limp
		// As if they had just been put there: they look the way their hips do, and go this fast already.
		void Forget(const PhysicsSystem& physics, const glm::vec3& speed = glm::vec3(0.0f));
		// Gives every part the speed that it has in the motion, for somebody who goes this fast and looks along this base.
		// With a place on the ground, it is put there too, in the pose of the motion.
		void Launch(PhysicsSystem& physics, const glm::quat& base, const glm::vec3& speed, const glm::vec3* place = nullptr) const;

		// A hit against one part. A light one can't take all of it, so the rest goes on to those that it hangs from.
		void Hit(PhysicsSystem& physics, uint32_t part, glm::vec3 impulse, const glm::vec3& point) const;

		// Tells the next pose of the motion, which comes this many seconds after the last one. While they walk, the
		// feet swing the way they go, because motions only show steps to the front and the back. When the motion changes
		// faster than a body can, for example to a crouch in no time, it is followed as fast as possible. And when the
		// weight isn't above the feet, the hips go where it is. Drawn people don't tip over, but real bodies do.
		void Want(const PersonPose& pose, float seconds, bool walks = true);
		// How it should move, in the world, and how fast it should turn round
		void See(const PhysicsSystem& physics, const glm::vec3& move, float turn, float* inputs);
		void Decide(const float* outputs);
		// Tells the motors where to go. How long ago it was asked what to do.
		void Pull(Scene& scene, float later);

		// How well it goes, for the training and for whoever has to know whether somebody has fallen
		struct Judgement
		{
			float PoseOff = 0.0f;    // Mean square of how far the joints are off, in radians
			float MotionOff = 0.0f;  // The same for how fast they turn
			float FeetOff = 0.0f;    // And for the places of the feet. 1 is the length of a leg.
			float HipsOff = 0.0f;    // How far the hips are turned away from how they should be, in radians
			float HeightOff = 0.0f;
			float SpeedOff = 0.0f;
			float TurnOff = 0.0f;    // How far they look the wrong way, in radians
			float Slip = 0.0f, Effort = 0.0f, Haste = 0.0f;
			bool IsDown = false;
		};
		const Judgement& Judge() const { return m_Judgement; }

		const PersonPose& GetWanted() const { return m_Wanted; } // The motion, as far as a body can do it, with steps to keep the balance
		glm::quat GetHeading() const { return m_Base; } // The way they should look
		glm::vec2 GetAsked() const { return m_Asked; } // How fast it should go by now, to the right and back
		bool Yields() const { return m_Yields > 0.0f || m_Rescue.Share > 0.0f; } // To a shove, right now
		bool SeesMirrored() const { return m_IsMirrored; }
		float GetMotionSpeed() const; // The same for an animator: with a step to the side, the legs walk as well.
		glm::vec3 GetPlace() const { return m_Place; } // On the ground below the hips
		glm::vec3 GetSpeed() const { return m_Speed; } // Of all of it, in the world
		float GetLevel() const { return m_Level; }
		bool Touches(int foot) const { return m_Feet[foot].Touches; }

	private:
		struct Foot
		{
			bool Touches = false;
			float Level = 0.0f; // Of the ground below it
			glm::vec3 Place{ 0.0f };
			glm::vec2 Aside{ 0.0f }; // From the hips, to the right and back
		};
		struct Joint
		{
			glm::vec3 Wanted{ 0.0f }, WantedSpeed{ 0.0f }; // In the space of the person. A hinge only uses the first number.
			glm::vec3 Adds{ 0.0f };                        // What the brain added last
		};
		// Steps that catch somebody who stood and got shoved. The motion for standing doesn't have any, and one for
		// walking may begin with the wrong foot, or too late.
		struct Rescue
		{
			float Share = 0.0f; // How much it counts. Fades out once they stand again
			bool Ends = false;  // Calm enough to stand on both feet
			int Foot = 0;       // The one in the air
			float Time = 0.0f;  // Since it left the ground, in seconds
			glm::vec2 From{ 0.0f };
			std::array<glm::vec2, 2> Aside{}; // How far each foot is from where the motion has it, to the right and back
		};
		float GetTall() const; // How upright the motion is, down from 1
		void Ease(PersonPose& pose, float seconds);
		void PutWeight(PersonPose& pose, float seconds);
		void BeginRescue(const glm::vec2& way); // Which way they tip over, to the right and back
		void BeginStep(const std::array<glm::vec2, 2>& aside); // To where the motion has the feet, for somebody who stands
		void TakeRescueSteps(PersonPose& pose, float seconds);
		glm::vec3 ToNumbers(uint32_t part, const glm::quat& turn) const; // How far a joint is from its zero
		void TurnSteps(PersonPose& pose) const;

		PersonBody m_Body;
		PersonBody::Objects m_Objects;
		std::vector<entt::entity> m_Own;
		Settings m_Settings;
		std::array<Joint, PersonBody::PartCount> m_Joints;
		std::array<Foot, 2> m_Feet;
		Rescue m_Rescue;
		bool m_Tips = false; // Where they would come to rest is no longer above their feet.
		PersonPose m_Wanted, m_Motion; // The motion before the feet are put elsewhere
		bool m_HasMotion = false;
		glm::vec2 m_Weight{ 0.0f }; // How far the weight is from the middle of the feet in the motion, to the right and back
		glm::quat m_Base{ 1.0f, 0.0f, 0.0f, 0.0f }; // From the space of the person to the world
		glm::vec3 m_Place{ 0.0f }, m_Speed{ 0.0f }, m_SpeedBefore{ 0.0f }, m_GroundSpeed{ 0.0f }; // Of a lift or a ship, zero elsewhere
		glm::vec2 m_Goes{ 0.0f }; // How fast it really goes over the ground, to the right and back
		glm::vec2 m_Asked{ 0.0f }; // How fast it should go, but not all at once. To the right and back
		float m_Turning = 0.0f, m_Level = 0.0f;
		// How freely the brain may use the arms and the upper body to keep the balance. 1 after a shove and for whoever
		// tips over. Otherwise it would spread the arms all the time, like somebody on a tightrope.
		float m_Freedom = 0.0f;
		float GetReach(uint32_t part) const; // How far it can turn a joint away from the motion, in radians
		float m_Yields = 0.0f; // Seconds for which it still goes along with a shove
		// After a shove to the right, the brain sees everything in a mirror, and what it wants is mirrored back. So it only
		// has to know shoves to one side, and is equally good at both.
		bool m_IsMirrored = false;
		bool m_IsFresh = true, m_HasPose = false;
		Judgement m_Judgement;
	};

} // namespace Pillar
