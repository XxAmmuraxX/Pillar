#include "NeckSolver.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace Pillar {

	static constexpr float Eagerness = 0.8f; // How much of the way to even bends it goes in one round

	glm::vec3 NeckSolver::ToVector(const glm::quat& turn)
	{
		const float sign = turn.w < 0.0f ? -1.0f : 1.0f; // The short way round
		const glm::vec3 part(turn.x * sign, turn.y * sign, turn.z * sign);
		const float sine = glm::length(part);
		return part * (sine > 1e-5f ? 2.0f * std::atan2(sine, turn.w * sign) / sine : 2.0f);
	}

	glm::quat NeckSolver::FromVector(const glm::vec3& vector)
	{
		const float angle = glm::length(vector);
		if (angle < 1e-5f)
			return glm::normalize(glm::quat(1.0f, vector.x * 0.5f, vector.y * 0.5f, vector.z * 0.5f));
		const glm::vec3 part = vector * (std::sin(angle * 0.5f) / angle);
		return { std::cos(angle * 0.5f), part.x, part.y, part.z };
	}

	NeckSolver::NeckSolver(const glm::vec3* points, uint32_t count)
	{
		if (count < 2)
			return;
		m_Count = std::min(count - 1, MostParts);
		for (uint32_t i = 0; i < m_Count; ++i)
		{
			const glm::vec3 bone = points[i + 1] - points[i];
			m_Lengths[i] = std::max(glm::length(bone), 1e-4f);
			m_Ways[i] = glm::length(bone) > 1e-4f ? bone / glm::length(bone) : i > 0 ? m_Ways[i - 1] : glm::vec3(0.0f, 1.0f, 0.0f);
			m_Length += m_Lengths[i];
		}
		m_End = points[m_Count] - points[0];

		// Short bones bend less than long ones. The neck leaves the trunk rather straight, and the head nods easily.
		const float usual = m_Length / m_Count;
		for (uint32_t i = 0; i <= m_Count; ++i)
		{
			const float around = i == 0 ? m_Lengths[0] : i == m_Count ? m_Lengths[m_Count - 1] : 0.5f * (m_Lengths[i - 1] + m_Lengths[i]);
			m_Stiffness[i] = usual / around * (i == 0 ? 2.0f : i == m_Count ? 0.6f : 1.0f);
		}
	}

	// Finds how far each bone turns when these torques act on them. All joints pull at their neighbours only, so
	// that takes one way down and one way up.
	void NeckSolver::Relax(const std::array<float, MostParts>& pivots, Bones& values) const
	{
		for (uint32_t i = 1; i < m_Count; ++i)
			values[i] += values[i - 1] * (m_Stiffness[i] * pivots[i - 1]);
		values[m_Count - 1] *= pivots[m_Count - 1];
		for (uint32_t i = m_Count - 1; i-- > 0;)
			values[i] = (values[i] + values[i + 1] * m_Stiffness[i + 1]) * pivots[i];
	}

	void NeckSolver::Place(float size, Pose& pose) const
	{
		pose.Points[0] = glm::vec3(0.0f);
		for (uint32_t i = 0; i < m_Count; ++i)
			pose.Points[i + 1] = pose.Points[i] + pose.Turns[i] * m_Ways[i] * (m_Lengths[i] * size);
	}

	void NeckSolver::Start(const glm::quat& trunk, const glm::quat& head, Pose& pose) const
	{
		const glm::vec3 way = ToVector(head * glm::conjugate(trunk));
		for (uint32_t i = 0; i < m_Count; ++i)
			pose.Turns[i] = glm::normalize(FromVector(way * ((i + 1.0f) / (m_Count + 1.0f))) * trunk);
		pose.Tension.fill(0.0f);
		Place(1.0f, pose);
	}

	// Each round pretends that everything is linear: it looks for the smallest turns that make the bends even
	// and bring the end to its place. The ends and the walls are the only things that all bones have in
	// common, so only a few equations have to be solved together.
	float NeckSolver::Solve(const glm::quat& trunk, const glm::quat& head, const glm::vec3& end, float size, Pose& pose, const Wall* walls, uint32_t wallCount, int mostRounds) const
	{
		if (m_Count == 0)
			return 0.0f;
		constexpr uint32_t MostRows = 3 + MostWalls;
		wallCount = walls ? std::min(wallCount, MostWalls) : 0;
		const float length = m_Length * size;
		float off = 0.0f;
		for (int round = 0;; ++round)
		{
			Place(size, pose);
			std::array<glm::vec3, MostParts + 1> bends;
			for (uint32_t i = 0; i <= m_Count; ++i)
				bends[i] = ToVector((i < m_Count ? pose.Turns[i] : head) * glm::conjugate(i > 0 ? pose.Turns[i - 1] : trunk));
			const glm::vec3 missing = end - pose.Points[m_Count];
			off = glm::length(missing);
			if (round >= mostRounds || !std::isfinite(off))
			{
				pose.Strain = 0.0f;
				pose.Winding = glm::vec3(0.0f);
				for (uint32_t i = 0; i <= m_Count; ++i)
				{
					pose.Strain = std::max(pose.Strain, glm::length(bends[i]));
					pose.Winding += bends[i];
				}
				return off;
			}

			// A neck that is quite straight doesn't know to which side it should give way. Up is a good choice.
			const float straight = glm::length(pose.Points[m_Count]);
			if (straight > 0.9995f * length && glm::length(end) < 0.998f * length)
			{
				const glm::vec3 way = pose.Points[m_Count] / straight;
				glm::vec3 side = trunk * glm::vec3(1.0f, 0.0f, 0.0f);
				side -= way * glm::dot(side, way);
				side = glm::length(side) > 0.1f ? glm::normalize(side) : glm::normalize(glm::cross(way, std::abs(way.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f)));
				const float most = 2.0f * std::sqrt(std::max(1.0f - glm::length(end) / length, 0.0f));
				float along = 0.0f;
				for (uint32_t i = 0; i < m_Count; ++i)
				{
					const float middle = (along + 0.5f * m_Lengths[i]) / m_Length;
					along += m_Lengths[i];
					pose.Turns[i] = glm::normalize(glm::angleAxis(most * std::cos(glm::pi<float>() * middle), side) * pose.Turns[i]);
				}
				continue;
			}

			// All springs together. What is under tension is also held by the pull, or it would swing around its place.
			std::array<float, MostParts> pivots;
			for (uint32_t i = 0; i < m_Count; ++i)
				pivots[i] = 1.0f / (m_Stiffness[i] + m_Stiffness[i + 1] + pose.Tension[i] - (i > 0 ? m_Stiffness[i] * m_Stiffness[i] * pivots[i - 1] : 0.0f));

			Bones even; // The turns that would make all bends even, if nothing held the end
			for (uint32_t i = 0; i < m_Count; ++i)
				even[i] = (bends[i + 1] * m_Stiffness[i + 1] - bends[i] * m_Stiffness[i]) * Eagerness;
			Relax(pivots, even);

			// How the end and the joints at walls move when a bone turns, and which turns move them with the least effort
			uint32_t rows = 3 + wallCount;
			std::array<Bones, MostRows> moves, efforts;
			std::array<float, MostRows> wanted;
			std::array<uint32_t, MostRows> kinds;
			for (uint32_t row = 0; row < rows; ++row)
			{
				kinds[row] = row;
				const bool isWall = row >= 3;
				glm::vec3 way(0.0f);
				if (isWall)
					way = walls[row - 3].Normal;
				else
					way[row] = 1.0f;
				const uint32_t last = isWall ? std::min(walls[row - 3].Joint, m_Count) : m_Count;
				for (uint32_t i = 0; i < m_Count; ++i)
					moves[row][i] = i < last ? glm::cross(pose.Turns[i] * m_Ways[i], way) * (m_Lengths[i] * size) : glm::vec3(0.0f);
				efforts[row] = moves[row];
				Relax(pivots, efforts[row]);
				wanted[row] = isWall ? walls[row - 3].Height - glm::dot(walls[row - 3].Normal, pose.Points[last]) : missing[row];
				for (uint32_t i = 0; i < m_Count; ++i)
					wanted[row] -= glm::dot(moves[row][i], even[i]);
			}

			// A wall only pushes. Those that would have to pull are left out, one after the other.
			std::array<float, MostRows> pull{};
			for (;;)
			{
				float table[MostRows][MostRows + 1];
				float most = 0.0f;
				for (uint32_t a = 0; a < rows; ++a)
				{
					for (uint32_t b = 0; b < rows; ++b)
					{
						table[a][b] = 0.0f;
						for (uint32_t i = 0; i < m_Count; ++i)
							table[a][b] += glm::dot(moves[kinds[a]][i], efforts[kinds[b]][i]);
					}
					table[a][rows] = wanted[kinds[a]];
					most = std::max(most, table[a][a]);
				}
				for (uint32_t a = 0; a < rows; ++a)
					table[a][a] += most * (kinds[a] >= 3 ? 2e-5f : 1e-6f) + 1e-12f;
				for (uint32_t a = 0; a < rows; ++a)
					for (uint32_t b = a + 1; b < rows; ++b)
					{
						const float share = table[b][a] / table[a][a];
						for (uint32_t c = a; c <= rows; ++c)
							table[b][c] -= share * table[a][c];
					}
				uint32_t worst = rows;
				float least = 0.0f;
				for (uint32_t a = rows; a-- > 0;)
				{
					pull[a] = table[a][rows];
					for (uint32_t b = a + 1; b < rows; ++b)
						pull[a] -= table[a][b] * pull[b];
					pull[a] /= table[a][a];
					if (kinds[a] >= 3 && pull[a] < least)
					{
						least = pull[a];
						worst = a;
					}
				}
				if (worst == rows)
					break;
				for (uint32_t a = worst; a + 1 < rows; ++a)
					kinds[a] = kinds[a + 1];
				--rows;
			}

			for (uint32_t i = 0; i < m_Count; ++i)
			{
				glm::vec3 force(pull[0], pull[1], pull[2]);
				for (uint32_t row = 3; row < rows; ++row)
					if (i < walls[kinds[row] - 3].Joint)
						force += walls[kinds[row] - 3].Normal * pull[row];
				pose.Tension[i] = std::max(glm::dot(force, pose.Turns[i] * m_Ways[i]) * m_Lengths[i] * size, 0.0f);
			}

			float furthest = 0.0f;
			for (uint32_t i = 0; i < m_Count; ++i)
			{
				for (uint32_t row = 0; row < rows; ++row)
					even[i] += efforts[kinds[row]][i] * pull[row];
				furthest = std::max(furthest, glm::length(even[i]));
			}
			if (!std::isfinite(furthest))
				return off;
			const float share = furthest > 0.6f ? 0.6f / furthest : 1.0f; // Bigger steps would leave the place where the pretending is true.
			for (uint32_t i = 0; i < m_Count; ++i)
				pose.Turns[i] = glm::normalize(FromVector(even[i] * share) * pose.Turns[i]);
			if (furthest < 1e-5f && round + 1 < mostRounds) // It doesn't get any better.
				mostRounds = round + 1;
		}
	}

} // namespace Pillar
