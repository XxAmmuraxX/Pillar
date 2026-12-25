#pragma once

#include "Pillar/Core.h"
#include "LegSolver.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Pillar {

	// The same rules for walking work in three kinds of worlds. They only differ in what is up, and in
	// which directions there are to go.
	enum class WalkKind : uint8_t
	{
		Solid, // 3D: up is Y, forward is -Z.
		Side,  // Flat, seen from the side: up is Y, forward is X.
		Above  // Flat, seen from above: forward is X, and nothing is up.
	};

	// How a body with these legs walks: when each foot steps, how far and how fast. Worked out from the
	// number, the length and the place of the legs.
	class PIL_API WalkPlan
	{
	public:
		struct Leg
		{
			LegSolver Solver; // As it was built, in the space of the body
			glm::vec3 Sole{ 0.0f };     // From where the solver's leg ends to the ground, for a foot that keeps its angle
			float WantedRhythm = -1.0f; // When it steps, from 0 to 1. Below 0, the plan decides.
			float WantedStepTime = 0.0f; // How long its foot is in the air. 0 leaves that to the plan.
			float LeastSpread = 0.0f;    // How close to the body its foot may come
			bool IsFree = false;         // It has something else to do, so the others share the rhythm.

			// Worked out. Places are "plan" ones: how far to the right (or forward, if flat), how far back
			// (or to the left, if seen from above), and how far up.
			float Rhythm = 0.0f, SlowRhythm = 0.0f; // Running, and at a stroll
			glm::vec3 Home{ 0.0f }, Hip{ 0.0f };    // Where the foot belongs, and where the leg begins
			glm::vec2 Built{ 0.0f }; // Where the foot belongs at a spread of 1, seen from above
			float Spread = 1.0f;     // How far out it belongs, as far as the leg allows what was asked for
			float Length = 1.0f;
			bool IsStretched = false; // It is so straight that its foot can't even get to its home while the body stands upright.

			glm::vec3 GetFoot() const { return Solver.GetFoot() + Sole; } // Where it touches the ground, as it was built
		};

		WalkKind Kind = WalkKind::Solid;
		std::vector<Leg> Legs;

		// Call this after changing the legs. The settings are those of a CreatureComponent. Legs with weight
		// can't swing as quickly as those that are only drawn. A heavy one (heft above 0) lifts a foot only when the one before
		// carries, so it can't walk quite as fast.
		void WorkOut(const glm::vec3& scale, float height = 1.0f, float maxSpeed = 0.0f, float stepTime = 0.0f, bool hasWeight = false, float spread = 1.0f, float heft = 0.0f);

		// The order the legs should have: from front to back, and from left to right. It only depends on how the
		// creature is built. A trained brain tells legs apart by their number, and the order in which a scene
		// lists its objects changes once some were deleted.
		std::vector<uint32_t> GetLegOrder() const;

		float GetLegLength() const { return m_Length; }     // On average, like the others
		float GetStandHeight() const { return m_Stand; }    // Of the middle of the body above the ground
		float GetBuiltHeight() const { return m_Built; }    // The same, if it stands as it was built
		float GetRadius() const { return m_Radius; }        // How far out the feet are
		float GetHalfStride() const { return m_HalfStride; } // The furthest that a foot gets from its home
		float GetStepTime() const { return m_StepTime; }    // How long a foot is in the air
		// How long a foot has to stand until the next one may lift, in seconds. 0: it needn't wait.
		float GetTransferTime(size_t leg) const { return m_Transfer * (Legs[leg].WantedStepTime > 0.0f ? Legs[leg].WantedStepTime : m_StepTime); }
		float GetTopSpeed() const { return m_TopSpeed; }
		// Its top speed compared to how fast something of its size falls: about 0.5 to 0.7 for animals, and far less for
		// something that creeps
		float GetQuickness() const { return m_TopSpeed / std::sqrt(m_Length * 9.81f); }
		// Whatever is larger falls and swings more slowly. How much more time it needs than an animal with legs of a metre
		// and a half. 1 for all smaller ones.
		float GetSlowness() const { return std::max(std::sqrt(m_Length / 9.81f) / 0.4f, 1.0f); }

		// How far a step goes at this pace, and how long a foot then stays on the ground
		float GetStride(float pace) const;
		float GetStanceTime(float pace) const;
		float GetCycleTime(float pace) const { return GetStanceTime(pace) + m_StepTime; }
		// The same for one leg, which may take its own time. Its foot is in the air for the first, and then on the ground.
		float GetStepTime(size_t leg, float pace) const;
		float GetStanceTime(size_t leg, float pace) const;
		// When in the cycle a leg lifts its foot
		float GetRhythm(size_t leg, float pace) const;

		// Where a foot would be in a perfect walk on level ground, as a plan place. The clock counts cycles,
		// the velocity is a plan direction, and the lift is how high a foot goes.
		struct FootPlace
		{
			glm::vec3 Place{ 0.0f };
			bool IsPlanted = true;
			float Load = 1.0f; // How much of its share it carries. Not all at once after it touched down
		};
		FootPlace GetPerfectFoot(size_t leg, float clock, const glm::vec2& velocity, float turn, float lift) const;

		glm::vec3 ToPlan(const glm::vec3& v) const;
		// Which way a plan direction points on the body itself
		glm::vec3 FromPlan(const glm::vec3& v) const;

	private:
		void PickRhythm(bool isHeavy);

		float m_Length = 1.0f, m_HalfStride = 0.3f, m_Stand = 1.0f, m_Built = 1.0f, m_Radius = 0.5f, m_StepTime = 0.2f, m_TopSpeed = 1.0f;
		float m_Transfer = 0.0f; // As a share of the time that a foot is in the air
		float m_LeastStance = 0.2f, m_MostStance = 1.5f; // How long feet stay on the ground when it runs, and when it hardly moves
	};

} // namespace Pillar
