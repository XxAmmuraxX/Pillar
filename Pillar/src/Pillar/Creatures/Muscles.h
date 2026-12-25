#pragma once

#include "CreatureLegs.h"
#include "Pillar/Brains/BrainTrainer.h"
#include <string>
#include <vector>

// Only used inside the engine: by CreatureSystem in the game, and by WalkingSchool while practising. Both
// see and move a creature in exactly the same way, or what was learned would be useless.
namespace Pillar {

	class PhysicsSystem;
	class Scene;

	// Walks with motors in the joints. Nothing holds the body up but its legs.
	//
	// There is always an example: the walk that a WalkPlan has worked out. The motors pull each foot to where
	// it would be in the example, and a brain adds what is missing: how much further to the front, to the
	// side or down, so that it doesn't fall.
	//
	// All numbers for the brain are measured by the length of the legs, so size doesn't matter.
	class Muscles
	{
	public:
		static constexpr float TurnSeconds = 2.0f / 60.0f; // The brain is asked every second step.

		struct Settings
		{
			uint16_t GroundMask = 0xFFFF;
			float StepHeight = 0.2f;
			float Strength = 1.0f; // 1 is enough for everything that legs of this length can do.
			float Heft = 0.0f;     // Of the example: how much it leans over the feet that carry it. See WeightShift.
		};

		// Turns the legs into bodies, unless they are already, and switches the motors on. The plan has to stay
		// the same as long as the creature uses the same brain. A leg that is gone is null.
		void Start(Scene& scene, PhysicsSystem& physics, entt::entity body, const WalkPlan& plan, const std::vector<LegChain*>& chains, const Settings& settings);
		void Relax(Scene& scene); // Switches the motors off.
		void Forget(); // As if it had just been put there

		// What the brain was made for. Only one with the same can be used.
		static std::string GetPurpose(const WalkPlan& plan);
		static uint32_t GetInputCount(const WalkPlan& plan) { return 14 + 16 * static_cast<uint32_t>(plan.Legs.size()); }
		static uint32_t GetOutputCount(const WalkPlan& plan) { return 1 + 3 * static_cast<uint32_t>(plan.Legs.size()); }

		// For creatures whose left side is like the right one. Otherwise it is empty.
		static BrainMirror GetMirror(const WalkPlan& plan);

		// One turn is See, Brain::Think, Decide, and then Pull before each step of the physics. They may run on
		// any thread, for several creatures at once.
		void See(const PhysicsSystem& physics, const glm::vec3& move, float turn, float* inputs);
		void Decide(const float* outputs);
		void Pull(Scene& scene, float later); // This long after the turn began

		struct Judgement
		{
			float SpeedOff = 0.0f, TurnOff = 0.0f; // From what was asked for
			float TopSpeed = 1.0f;                 // The most that could be asked for, measured like SpeedOff
			float FeetOff = 0.0f;                  // From the example, squared
			float Tilt = 0.0f, HeightOff = 0.0f, Wobble = 0.0f, Slip = 0.0f;
			float Effort = 0.0f, Haste = 0.0f;     // How much the brain adds, and how much that changes
			bool IsDown = false;
		};
		const Judgement& Judge() const { return m_Judgement; } // Of what it saw last

		bool IsPlanted(size_t leg) const { return m_Legs[leg].Touches; }
		const glm::vec3& GetFoot(size_t leg) const { return m_Legs[leg].Foot; } // In the world
		entt::entity GetGround(size_t leg) const { return m_Legs[leg].Ground; }
		const glm::vec3& GetNormal(size_t leg) const { return m_Legs[leg].Normal; }
		const glm::vec3& GetForce(size_t leg) const { return m_Legs[leg].Force; }
		void SetClock(float clock) { m_Clock = clock; }
		// Tries for a little more until it is as fast as it should be. Not in school, where it has to learn that.
		void SetKeepsUp(bool keepsUp) { m_KeepsUp = keepsUp; }
		void LoseLeg(size_t leg) { m_Legs[leg].IsThere = false; }
		bool HasLeg(size_t leg) const { return m_Legs[leg].IsThere; }

	private:
		void ShiftWeight(float pace, bool isGoing);
		void ShareTheLoad(const WalkFrame& frame, const glm::vec3& speed, const glm::vec3& spin, const glm::vec3& up, float height, float lift);

		struct Leg
		{
			bool IsThere = false;
			LegChain Chain;
			glm::vec3 Bone{ 0.0f }; // From the last joint to the foot, in the world's size
			float Thickness = 0.05f;
			glm::vec3 Foot{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f };
			glm::vec3 Place{ 0.0f }; // As a plan place
			entt::entity Ground = entt::null;
			bool Touches = false;
			WalkPlan::FootPlace Example; // Where the foot should be
			float Level = 0.0f;      // How high the ground is there
			glm::vec3 Moves{ 0.0f }; // What the brain added last
			glm::vec3 Force{ 0.0f }; // How the ground should push this foot, in the world
			float Stiffness = 1.0f;
			float Share = 1.0f, Lift = 1.0f; // How much it carries and how high it steps, compared to the others
			float Load = 0.0f;       // How much of the weight should be on it now, from 0 to 1
		};

		WalkPlan m_Plan;
		Settings m_Settings;
		std::vector<Leg> m_Legs;
		std::vector<entt::entity> m_Own; // All its parts, so that it doesn't take its own legs for ground
		entt::entity m_Body = entt::null;
		glm::vec3 m_Scale{ 1.0f };
		glm::quat m_Turn{ 1.0f, 0.0f, 0.0f, 0.0f }; // Of the body
		glm::quat m_Upright{ 1.0f, 0.0f, 0.0f, 0.0f }; // From there to a body that stands upright
		float m_Mass = 1.0f;
		float m_Clock = 0.0f, m_Hurry = 0.0f;
		glm::vec2 m_Asked{ 0.0f }; // What the game wants, but not all at once
		glm::vec2 m_Going{ 0.0f }; // What it tries for
		glm::vec2 m_Goes{ 0.0f };  // What that is in this moment, while its weight moves to and fro
		// How far the example is from where it would be if it glided, where to, how fast, and how much faster it gets
		glm::vec2 m_Shift{ 0.0f }, m_ShiftGoal{ 0.0f }, m_ShiftSpeed{ 0.0f }, m_ShiftGains{ 0.0f };
		bool m_KeepsUp = false;
		glm::vec2 m_ExtraShare{ 0.0f }; // How much more that is: along it, and to the left of it. 1 is twice as much.
		float m_Turning = 0.0f, m_Level = 0.0f;
		bool m_IsFresh = true;
		Judgement m_Judgement;
	};

} // namespace Pillar
