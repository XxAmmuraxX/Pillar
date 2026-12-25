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

		// The part of it that is square to a direction
		glm::vec3 Across(const glm::vec3& v, const glm::vec3& way) { return v - way * glm::dot(v, way); }

		// The knee between two stiff parts of these lengths that go from the origin to a point. Out: which side it is on
		glm::vec3 KneeOf(float first, float second, const glm::vec3& to, const glm::vec3& out)
		{
			const float distance = std::max(glm::length(to), 1e-6f);
			const glm::vec3 way = to / distance, away = Across(out, way);
			const float d = glm::clamp(distance, std::abs(first - second) + 1e-6f, first + second);
			const float along = (first * first - second * second + d * d) / (2.0f * d);
			return way * along + away * (std::sqrt(std::max(first * first - along * along, 0.0f)) / std::max(glm::length(away), 1e-6f));
		}

		// The smaller one of two, and the larger one, without a corner where they are equal
		float SoftMin(float a, float b, float soft)
		{
			const float close = std::max(soft - std::abs(a - b), 0.0f);
			return std::min(a, b) - close * close / (4.0f * soft);
		}
		float SoftMax(float a, float b, float soft) { return -SoftMin(-a, -b, soft); }

		// A plane that a leg bends in: which way is up in it, and which way is level, to the side of the knee
		struct Upright
		{
			glm::vec3 Up, Level, Axis;
			float Share; // Of up that is in the plane at all

			Upright(const glm::vec3& way, const glm::vec3& out, const glm::vec3& up)
			{
				Axis = glm::cross(way, out);
				Axis /= std::max(glm::length(Axis), 1e-6f);
				Up = Across(up, Axis);
				Share = glm::length(Up);
				Up /= std::max(Share, 1e-6f);
				Level = glm::cross(Up, Axis);
			}
			float RiseOf(const glm::vec3& v) const { return std::atan2(glm::dot(v, Up), glm::dot(v, Level)); }
			glm::vec3 At(float rise) const { return Level * std::cos(rise) + Up * std::sin(rise); }
		};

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
		m_Distance = distance;
		m_Up = up;

		// Where it folds: in the middle, and again in the middle of what is above. If two joints are about as good, that is the lower one.
		const auto middleOf = [&](uint32_t last, float least)
		{
			uint32_t middle = 0;
			float best = 1e9f;
			for (uint32_t i = 1; i < last; ++i)
			{
				const float above = glm::distance(m_Points[0], m_Points[i]), below = glm::distance(m_Points[i], m_Points[last]);
				if (std::min(above, below) >= least && std::abs(above - below) <= best + 0.1f * m_Length)
				{
					best = std::min(best, std::abs(above - below));
					middle = i;
				}
			}
			return middle;
		};
		m_Knee = middleOf(m_Count, 0.0f);
		m_UpperKnee = middleOf(m_Knee, 0.25f * glm::distance(m_Points[0], m_Points[m_Knee]));

		// Where the knees are, seen from the straight line between hip and foot
		glm::vec3 knees(0.0f);
		for (uint32_t i = 1; i < m_Count; ++i)
			knees += (m_Points[i] - m_Points[0]) - m_Way * glm::dot(m_Points[i] - m_Points[0], m_Way);
		if (isFlat)
		{
			m_Side = { 0.0f, 0.0f, glm::cross(m_Way, knees).z < 0.0f ? -1.0f : 1.0f };
			m_Pole = glm::cross(m_Side, m_Way);
			MeasureFold();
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
		if (bendsUpright)
			m_Out = glm::normalize(levelPart);
		MeasureFold();
	}

	// Which way the joint in its middle points in this pose, seen from the straight line between hip and foot
	glm::vec3 LegSolver::KneeSideOf(const std::array<glm::vec3, MostParts + 1>& points, const glm::vec3& way, const glm::vec3& side) const
	{
		const glm::vec3 out = Across(points[m_Knee] - points[0], way);
		const float length = glm::length(out);
		return length > 0.01f * m_Length ? out / length : glm::cross(side, way);
	}

	void LegSolver::MeasureFold()
	{
		if (m_UpperKnee == 0)
			return;
		const glm::vec3 out = KneeSideOf(m_Points, m_Way, m_Side);
		const Upright plane(m_Way, out, m_Up);
		m_Hangs = glm::dot(out, plane.Up) < -0.5f;
		m_KneeRise = plane.RiseOf(m_Points[m_Knee] - m_Points[m_Count]);
		m_ThighRise = plane.RiseOf(m_Points[m_UpperKnee] - m_Points[0]);
	}

	// The axis that the knees bend around when the leg points this way
	glm::vec3 LegSolver::SideOf(const glm::vec3& way, const glm::quat& shortest, float folds) const
	{
		if (m_IsFlat)
			return m_Side;
		const glm::vec3 simple = shortest * m_Side;
		const glm::vec3 side = glm::cross(way, m_Pole);
		const float length = glm::length(side);
		if (length < 1e-4f)
			return simple;
		// Where the leg points along the pole itself, that says nothing. So go over to the simple turn before.
		float share = glm::smoothstep(0.0f, 0.3f, length);
		if (folds > 0.0f && m_Out == glm::vec3(0.0f)) // Beyond that, the pole would turn the knees to the other side.
			share *= glm::mix(1.0f, glm::smoothstep(-0.3f, 0.3f, glm::dot(simple, side) / length), folds);
		glm::vec3 mixed = glm::mix(simple, side / length, share);
		mixed -= way * glm::dot(mixed, way);
		return glm::length(mixed) > 1e-3f ? glm::normalize(mixed) : simple;
	}

	// The same for a leg that folds: it keeps its knee on the outside, also when its foot is right below the body or on the
	// other side of it.
	glm::vec3 LegSolver::SideOfFolded(const glm::vec3& way, const glm::vec3& usual, float share) const
	{
		if (m_IsFlat || m_Out == glm::vec3(0.0f))
			return usual;
		const glm::vec3 side = Across(glm::cross(Across(way, m_Up) + 0.7f * m_Out, m_Pole), way);
		const float length = glm::length(side);
		if (length < 1e-3f)
			return usual;
		const glm::vec3 mixed = Across(glm::mix(usual, side / length, share), way);
		return glm::length(mixed) > 1e-3f ? glm::normalize(mixed) : usual;
	}

	void LegSolver::Solve(const glm::vec3& target, Pose& pose, float folds) const
	{
		if (m_Count == 0)
			return;
		const glm::vec3 across = target - m_Points[0];
		const float distance = glm::length(across);
		if (!std::isfinite(distance))
			return;
		const glm::vec3 way = distance > 1e-5f * m_Length ? across / distance : m_Way;

		// First turn the whole leg towards the target, then bend it.
		glm::vec3 side = SideOf(way, Between(m_Way, way, m_Side), folds);
		const float pressed = folds > 0.0f ? glm::smoothstep(0.0f, 0.25f, 1.0f - distance / std::max(m_Distance, 1e-4f)) : 0.0f; // How much of what is new about folding counts. It begins where it was built.
		if (pressed > 0.0f)
			side = SideOfFolded(way, side, pressed * folds);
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
		{
			if (pressed > 0.0f)
				Fold(distance, pressed, folds, points, way, side);
			if (pressed <= 0.0f || folds < 1.0f || glm::distance(points[m_Count], target) > CloseEnough * m_Length)
				BendMany(target, points);
		}

		for (uint32_t i = 0; i < m_Count; ++i)
		{
			const glm::vec3 before = turn * (m_Points[i + 1] - m_Points[i]) / m_Lengths[i];
			const glm::vec3 after = (points[i + 1] - points[i]) / std::max(glm::distance(points[i + 1], points[i]), 1e-6f);
			pose.Turns[i] = Between(before, after, side) * turn;
		}
	}

	// The leg folds at the joint in its middle, and what is above and below that keeps its shape. But its last part shouldn't lie
	// flat on the ground, and its thigh shouldn't lean over the body. For that, the upper half gets shorter or longer. All of it
	// follows from how far the knee is from the hip, so nothing ever jumps.
	void LegSolver::Fold(float distance, float pressed, float folds, std::array<glm::vec3, MostParts + 1>& points, const glm::vec3& way, const glm::vec3& side) const
	{
		constexpr float Steepest = 1.31f, Flattest = 0.56f; // 75 and 32 degrees
		const std::array<glm::vec3, MostParts + 1> built = points;
		const glm::vec3 hip = built[0], foot = way * distance, out = KneeSideOf(built, way, side);
		const float upper = glm::distance(built[0], built[m_Knee]), lower = glm::distance(built[m_Knee], built[m_Count]);
		if (std::min(upper, lower) < 1e-3f * m_Length) // It was built folded up.
			return;
		float reach = upper; // From the hip to the knee
		const glm::vec3 first = built[m_UpperKnee] - hip, second = built[m_Knee] - built[m_UpperKnee];
		const float a = glm::length(first), b = glm::length(second);
		if (m_UpperKnee > 0)
		{
			const Upright plane(way, out, m_Up);
			// Not for a leg that reaches up or lies on its side
			const float stands = m_Hangs ? 0.0f : glm::smoothstep(0.35f, 0.65f, plane.Share) * (1.0f - glm::smoothstep(0.4f, 0.8f, glm::dot(way, plane.Up)));
			if (stands > 0.0f)
			{
				// How far the knee can be if the last part rises at least this much
				const auto furthest = [&](float rise) { return glm::length(foot + plane.At(std::min(rise, m_KneeRise)) * lower); };
				const float soft = 0.03f * m_Length;
				float wanted = SoftMin(upper, furthest(Flattest), soft);
				// And how close if the thigh rises this much at most. If there is no room for both, the thigh leans over a little.
				const glm::vec3 thigh = plane.At(std::max(Steepest, m_ThighRise)) * a, rest = foot - thigh;
				if (glm::length(rest) < b + lower)
					wanted = SoftMax(wanted, SoftMin(glm::length(thigh + KneeOf(b, lower, rest, glm::cross(plane.Axis, rest))), furthest(0.4f * Flattest), soft), soft);
				reach = glm::mix(reach, wanted, pressed * stands);
			}
			// Three stiff pieces can only get this close.
			reach = glm::clamp(reach, std::max(lower - 0.98f * distance, std::abs(a - b) * 1.001f), std::max(std::min(lower + 0.98f * distance, (a + b) * 0.9995f), std::abs(a - b) * 1.001f));
		}

		// Puts a stiff piece of the leg between two places.
		const auto carry = [&](uint32_t from, uint32_t to, const glm::vec3& start, const glm::vec3& end)
		{
			const glm::quat turn = Between(glm::normalize(built[to] - built[from]), glm::normalize(end - start), side);
			for (uint32_t i = from; i <= to; ++i)
				points[i] = hip + start + turn * (built[i] - built[from]);
		};
		const glm::vec3 knee = KneeOf(reach, lower, foot, out);
		if (m_UpperKnee > 0)
		{
			const glm::vec3 before = glm::normalize(built[m_Knee] - hip);
			glm::vec3 bend = Across(first, before);
			bend = glm::length(bend) > 0.01f * m_Length ? Between(before, glm::normalize(knee), side) * bend : m_Up + out * 0.5f;
			const glm::vec3 middle = KneeOf(a, b, knee, bend);
			carry(0, m_UpperKnee, glm::vec3(0.0f), middle);
			carry(m_UpperKnee, m_Knee, middle, knee);
		}
		else
			carry(0, m_Knee, glm::vec3(0.0f), knee);
		carry(m_Knee, m_Count, knee, foot);
		if (folds < 1.0f)
			for (uint32_t i = 1; i <= m_Count; ++i)
				points[i] = glm::mix(built[i], points[i], folds);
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
