#include "LegSolver.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace Pillar {

	namespace {

		constexpr int MostRounds = 40;
		constexpr float CloseEnough = 0.0005f; // Of the length of the leg

		glm::vec3 AnySideOf(const glm::vec3& way)
		{
			return glm::normalize(glm::cross(way, std::abs(way.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
		}

		// The smallest turn from one direction to another
		glm::quat Between(const glm::vec3& from, const glm::vec3& to, const glm::vec3& sideIfOpposite)
		{
			const float cosine = glm::dot(from, to);
			if (cosine < -0.99999f)
				return glm::angleAxis(glm::pi<float>(), sideIfOpposite);
			const glm::vec3 axis = glm::cross(from, to);
			return glm::normalize(glm::quat(1.0f + cosine, axis.x, axis.y, axis.z));
		}

		glm::quat FrameOf(const glm::vec3& way, const glm::vec3& side) { return glm::normalize(glm::quat_cast(glm::mat3(way, side, glm::cross(way, side)))); }

	}

	LegSolver::LegSolver(const glm::vec3* points, uint32_t count, const glm::vec3& up, bool isFlat)
	{
		if (count < 2)
			return;
		m_Count = std::min(count - 1, MostParts);
		m_IsFlat = isFlat;
		std::copy(points, points + m_Count + 1, m_Points.begin());
		for (uint32_t i = 0; i < m_Count; ++i)
		{
			if (isFlat)
				m_Points[i + 1].z = m_Points[0].z;
			m_Lengths[i] = std::max(glm::distance(m_Points[i], m_Points[i + 1]), 1e-4f);
			m_Length += m_Lengths[i];
		}

		const glm::vec3 across = m_Points[m_Count] - m_Points[0];
		const float distance = glm::length(across);
		m_Way = distance > 1e-4f * m_Length ? across / distance : -up;

		// Where the knees are, seen from the straight line between hip and foot
		glm::vec3 knees(0.0f);
		for (uint32_t i = 1; i < m_Count; ++i)
			knees += (m_Points[i] - m_Points[0]) - m_Way * glm::dot(m_Points[i] - m_Points[0], m_Way);
		if (isFlat)
		{
			m_Side = { 0.0f, 0.0f, glm::cross(m_Way, knees).z < 0.0f ? -1.0f : 1.0f };
			m_Pole = glm::cross(m_Side, m_Way);
			return;
		}
		// The knees of a leg that reaches to the side go up or down with it. Those of one that stands
		// below its hip point forward or back, whichever way it swings.
		const bool isStraight = glm::length(knees) < 0.01f * m_Length;
		if (isStraight)
			knees = std::abs(glm::dot(m_Way, up)) < 0.95f ? up : glm::vec3(0.0f, 0.0f, -1.0f);
		const glm::vec3 levelPart = m_Way - up * glm::dot(m_Way, up);
		const bool bendsUpright = glm::length(levelPart) > 0.35f && std::abs(glm::dot(glm::normalize(glm::cross(m_Way, knees)), up)) < 0.4f;
		m_Pole = bendsUpright ? up * (glm::dot(knees, up) < 0.0f ? -1.0f : 1.0f) : glm::normalize(knees);
		const glm::vec3 side = glm::cross(m_Way, m_Pole);
		m_Side = glm::length(side) > 1e-3f ? glm::normalize(side) : AnySideOf(m_Way);
	}

	// The axis that the knees bend around when the leg points this way
	glm::vec3 LegSolver::SideOf(const glm::vec3& way, const glm::quat& shortest) const
	{
		if (m_IsFlat)
			return m_Side;
		const glm::vec3 simple = shortest * m_Side;
		const glm::vec3 side = glm::cross(way, m_Pole);
		const float length = glm::length(side);
		if (length < 1e-4f)
			return simple;
		// Where the leg points along the pole itself, that says nothing. So go over to the simple turn before.
		const float share = glm::smoothstep(0.0f, 0.3f, length);
		glm::vec3 mixed = glm::mix(simple, side / length, share);
		mixed -= way * glm::dot(mixed, way);
		return glm::length(mixed) > 1e-3f ? glm::normalize(mixed) : simple;
	}

	void LegSolver::Solve(const glm::vec3& target, Pose& pose) const
	{
		if (m_Count == 0)
			return;
		const glm::vec3 across = target - m_Points[0];
		const float distance = glm::length(across);
		if (!std::isfinite(distance))
			return;
		const glm::vec3 way = distance > 1e-5f * m_Length ? across / distance : m_Way;

		// First turn the whole leg towards the target, then bend it.
		const glm::vec3 side = SideOf(way, Between(m_Way, way, m_Side));
		const glm::quat turn = glm::normalize(FrameOf(way, side) * glm::conjugate(FrameOf(m_Way, m_Side)));
		auto& points = pose.Points;
		points[0] = m_Points[0];
		for (uint32_t i = 1; i <= m_Count; ++i)
			points[i] = m_Points[0] + turn * (m_Points[i] - m_Points[0]);

		// Not quite straight: the last bit would need a big move of the knee.
		if (distance >= m_Length * 0.9995f || m_Count == 1)
		{
			for (uint32_t i = 0; i < m_Count; ++i)
				points[i + 1] = points[i] + way * m_Lengths[i];
		}
		else if (m_Count == 2)
			BendTwoParts(distance, points, way, side);
		else
			BendMany(target, points);

		for (uint32_t i = 0; i < m_Count; ++i)
		{
			const glm::vec3 before = turn * (m_Points[i + 1] - m_Points[i]) / m_Lengths[i];
			const glm::vec3 after = (points[i + 1] - points[i]) / std::max(glm::distance(points[i + 1], points[i]), 1e-6f);
			pose.Turns[i] = Between(before, after, side) * turn;
		}
	}

	// The three sides of a triangle give its corners exactly.
	void LegSolver::BendTwoParts(float distance, std::array<glm::vec3, MostParts + 1>& points, const glm::vec3& way, const glm::vec3& side) const
	{
		const float first = m_Lengths[0], second = m_Lengths[1];
		distance = std::max(distance, std::abs(first - second) + 1e-4f * m_Length); // It can't fold up any further.
		const float along = (first * first - second * second + distance * distance) / (2.0f * distance);
		const float away = std::sqrt(std::max(first * first - along * along, 0.0f));
		points[1] = points[0] + way * along + glm::cross(side, way) * away;
		points[2] = points[0] + way * distance;
	}

	// FABRIK: put the foot where it belongs and pull the other points along, then put the hip back and do
	// the same from there. A few rounds of this are enough.
	void LegSolver::BendMany(const glm::vec3& target, std::array<glm::vec3, MostParts + 1>& points) const
	{
		const auto pull = [&](glm::vec3& point, const glm::vec3& to, float length)
		{
			const glm::vec3 across = point - to;
			const float distance = glm::length(across);
			point = distance > 1e-6f ? to + across * (length / distance) : to + m_Pole * length;
		};
		for (int round = 0; round < MostRounds; ++round)
		{
			points[m_Count] = target;
			for (uint32_t i = m_Count - 1; i > 0; --i)
				pull(points[i], points[i + 1], m_Lengths[i]);
			for (uint32_t i = 1; i <= m_Count; ++i)
				pull(points[i], points[i - 1], m_Lengths[i - 1]);
			if (glm::distance(points[m_Count], target) < CloseEnough * m_Length)
				break;
		}
		Finish(target, points);
	}

	// The last millimetres. The joint that sticks out most divides the leg into two halves that keep their
	// shape, and a triangle says exactly how these have to turn.
	void LegSolver::Finish(const glm::vec3& target, std::array<glm::vec3, MostParts + 1>& points) const
	{
		const glm::vec3 across = target - points[0];
		const float distance = glm::length(across);
		if (distance < 1e-3f * m_Length)
			return;
		const glm::vec3 way = across / distance;
		if (distance > 0.97f * m_Length)
		{
			// Nearly at full stretch, pulling gets nowhere. Here all parts turn towards the target by the same share.
			const std::array<glm::vec3, MostParts + 1> bent = points;
			float low = 0.0f, high = 1.0f;
			for (int round = 0; round < 14; ++round)
			{
				const float share = round < 13 ? 0.5f * (low + high) : high;
				for (uint32_t i = 0; i < m_Count; ++i)
					points[i + 1] = points[i] + glm::normalize(glm::mix((bent[i + 1] - bent[i]) / m_Lengths[i], way, share)) * m_Lengths[i];
				(glm::distance(points[m_Count], points[0]) < distance ? low : high) = share;
			}
		}
		const auto away = [&](const glm::vec3& point) { const glm::vec3 from = point - points[0]; return from - way * glm::dot(from, way); };
		uint32_t knee = 1;
		for (uint32_t i = 2; i < m_Count; ++i)
			if (glm::length(away(points[i])) > glm::length(away(points[knee])))
				knee = i;
		const glm::vec3 first = points[knee] - points[0], second = points[m_Count] - points[knee], out = away(points[knee]);
		const float a = glm::length(first), b = glm::length(second), height = glm::length(out);
		if (height < 1e-3f * m_Length || a < 1e-4f * m_Length || b < 1e-4f * m_Length)
			return;
		const float along = (a * a - b * b + distance * distance) / (2.0f * distance);
		if (along * along >= a * a) // Such a triangle doesn't exist.
			return;
		const glm::vec3 place = way * along + out * (std::sqrt(a * a - along * along) / height);
		const glm::quat turns[2] = { Between(first / a, place / a, m_Side), Between(second / b, glm::normalize(target - points[0] - place), m_Side) };
		for (uint32_t i = m_Count; i > knee; --i)
			points[i] = points[0] + place + turns[1] * (points[i] - points[knee]);
		for (uint32_t i = 1; i < knee; ++i)
			points[i] = points[0] + turns[0] * (points[i] - points[0]);
		points[knee] = points[0] + place;
	}

} // namespace Pillar
