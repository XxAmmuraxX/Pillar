#pragma once

#include "Pillar/Core.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cstdint>

namespace Pillar {

	// Bends a chain of stiff parts so that its end gets to a point: legs, arms, necks.
	//
	// It always starts from the pose in which the chain was built. So the same target gives the same
	// pose every time, knees keep bending the way they were built, and they don't snap over.
	class PIL_API LegSolver
	{
	public:
		static constexpr uint32_t MostParts = 8;

		struct Pose
		{
			std::array<glm::vec3, MostParts + 1> Points; // Hip, knees, foot
			// How each part is turned compared to how it was built. As many as there are parts
			std::array<glm::quat, MostParts> Turns;
		};

		LegSolver() = default;
		// The points from hip to foot in the pose in which the leg was built, and which way is up.
		// A flat leg only moves along X and Y.
		LegSolver(const glm::vec3* points, uint32_t count, const glm::vec3& up, bool isFlat);

		// Without parts it does nothing. A target out of reach stretches the leg towards it.
		void Solve(const glm::vec3& target, Pose& pose) const;

		uint32_t GetPartCount() const { return m_Count; }
		float GetLength() const { return m_Length; }
		const glm::vec3& GetHip() const { return m_Points[0]; }
		const glm::vec3& GetFoot() const { return m_Points[m_Count]; } // As it was built

	private:
		glm::vec3 SideOf(const glm::vec3& way, const glm::quat& shortest) const;
		void BendTwoParts(float distance, std::array<glm::vec3, MostParts + 1>& points, const glm::vec3& way, const glm::vec3& side) const;
		void BendMany(const glm::vec3& target, std::array<glm::vec3, MostParts + 1>& points) const;
		void Finish(const glm::vec3& target, std::array<glm::vec3, MostParts + 1>& points) const;

		std::array<glm::vec3, MostParts + 1> m_Points{};
		std::array<float, MostParts> m_Lengths{};
		uint32_t m_Count = 0;
		bool m_IsFlat = false;
		float m_Length = 0.0f;
		glm::vec3 m_Way{ 0.0f, -1.0f, 0.0f };  // From hip to foot
		glm::vec3 m_Pole{ 0.0f, 1.0f, 0.0f };  // Where knees point
		glm::vec3 m_Side{ 0.0f, 0.0f, 1.0f };  // The axis they bend around
	};

} // namespace Pillar
