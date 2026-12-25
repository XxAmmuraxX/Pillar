#pragma once

#include "Pillar/Core.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cstdint>

namespace Pillar {

	// Bends a long row of bones between two ends that are given, like a springy rod: a neck or a tail.
	// The bend is spread over all bones, so there are no kinks, and so is a twist. Bones keep their length.
	// Between two ends as they were built, it is exactly as it was built.
	class PIL_API NeckSolver
	{
	public:
		static constexpr uint32_t MostParts = 16;
		static constexpr uint32_t MostWalls = 4;

		// Something that a joint can't get through. Everything is seen from the first joint.
		struct Wall
		{
			uint32_t Joint = 0;   // Which one: 1 is the end of the first bone.
			glm::vec3 Normal{ 0.0f, 1.0f, 0.0f };
			float Height = 0.0f;  // Along the normal. The joint stays above that.
		};

		struct Pose
		{
			std::array<glm::quat, MostParts> Turns{};      // How each bone is turned in the world, compared to how it was built
			std::array<glm::vec3, MostParts + 1> Points{}; // All joints, seen from the first one
			float Strain = 0.0f;                           // The sharpest bend between two bones, in radians
			glm::vec3 Winding{ 0.0f };                     // How far the head is turned compared to the trunk. Can be more than half a turn
			std::array<float, MostParts> Tension{};        // How hard each bone is pulled, for the next picture
		};

		NeckSolver() = default;
		// The joints from the trunk to the head in the pose in which the neck was built. The last one is the head.
		NeckSolver(const glm::vec3* points, uint32_t count);

		// A new pose that goes the short way from the trunk to the head
		void Start(const glm::quat& trunk, const glm::quat& head, Pose& pose) const;
		// Carries on from the pose of the last picture, so a few rounds are enough. The two turns say how the trunk
		// and the head are turned compared to how they were built, and the end is where the head is, seen from the first
		// joint. The size is how much bigger it is than it was built. Returns how far the end is off.
		float Solve(const glm::quat& trunk, const glm::quat& head, const glm::vec3& end, float size, Pose& pose, const Wall* walls = nullptr, uint32_t wallCount = 0, int mostRounds = 4) const;

		uint32_t GetPartCount() const { return m_Count; }
		float GetLength() const { return m_Length; }
		// Straight from the first joint to the head, as it was built
		const glm::vec3& GetEnd() const { return m_End; }

		// A turn as an axis times an angle, and back
		static glm::vec3 ToVector(const glm::quat& turn);
		static glm::quat FromVector(const glm::vec3& vector);

	private:
		void Place(float size, Pose& pose) const;
		using Bones = std::array<glm::vec3, MostParts>;
		void Relax(const std::array<float, MostParts>& pivots, Bones& values) const;

		std::array<glm::vec3, MostParts> m_Ways{};
		std::array<float, MostParts> m_Lengths{};
		std::array<float, MostParts + 1> m_Stiffness{}; // Of the joint before each bone, and the one at the head
		uint32_t m_Count = 0;
		float m_Length = 0.0f;
		glm::vec3 m_End{ 0.0f };
	};

} // namespace Pillar
