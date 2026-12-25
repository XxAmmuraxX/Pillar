#include "WalkPlan.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace Pillar {

	static constexpr float ForwardShare = 0.8f;
	static float Fraction(float value) { return value - std::floor(value); }

	glm::vec3 WalkPlan::ToPlan(const glm::vec3& v) const
	{
		return Kind == WalkKind::Solid ? glm::vec3(v.x, v.z, v.y) : Kind == WalkKind::Side ? glm::vec3(v.x, 0.0f, v.y) : glm::vec3(v.x, v.y, 0.0f);
	}

	glm::vec3 WalkPlan::FromPlan(const glm::vec3& v) const
	{
		return Kind == WalkKind::Solid ? glm::vec3(v.x, v.z, v.y) : Kind == WalkKind::Side ? glm::vec3(v.x, v.z, 0.0f) : glm::vec3(v.x, v.y, 0.0f);
	}

	std::vector<uint32_t> WalkPlan::GetLegOrder() const
	{
		// Rounded, so that a tiny difference between left and right doesn't count.
		const auto rounded = [&](uint32_t i)
		{
			const Leg& leg = Legs[i];
			const float unit = 0.02f * std::max(leg.Solver.GetLength(), 1e-4f);
			const glm::vec3 foot = ToPlan(leg.GetFoot()), hip = ToPlan(leg.Solver.GetHip());
			const auto number = [&](float value) { return std::lround(value / unit); };
			// What is in front: up in the plan for 3D, to the right for flat creatures
			if (Kind == WalkKind::Solid)
				return std::array<long, 5>{ number(foot.y), number(foot.x), number(hip.y), number(hip.x), number(foot.z) };
			return std::array<long, 5>{ -number(foot.x), number(foot.y), -number(hip.x), number(hip.y), number(foot.z) };
		};
		std::vector<uint32_t> order(Legs.size());
		std::iota(order.begin(), order.end(), 0u);
		std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return rounded(a) < rounded(b); });
		return order;
	}

	// Neighbours take turns: left and right, and front and back. At a run, every second foot moves at the same
	// time. At a stroll, they go one after the other from back to front, as animals do it.
	void WalkPlan::PickRhythm(bool isHeavy)
	{
		std::vector<uint32_t> order;
		for (uint32_t i = 0; i < Legs.size(); ++i)
			if (!Legs[i].IsFree)
				order.push_back(i);
		const size_t count = order.size();
		// How far ahead a foot is, and on which side
		const auto ahead = [&](uint32_t i) { const glm::vec3 foot = Legs[i].GetFoot(); return Kind == WalkKind::Solid ? -foot.z : foot.x; };
		const auto side = [&](uint32_t i) { const glm::vec3 foot = Legs[i].GetFoot(); return Kind == WalkKind::Solid ? foot.x : Kind == WalkKind::Above ? foot.y : 0.0f; };
		std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return ahead(a) < ahead(b); });

		const bool hasSides = std::any_of(order.begin(), order.end(), [&](uint32_t i) { return std::abs(side(i)) > 0.02f * Legs[i].Solver.GetLength(); });
		uint32_t rows[2] = {}, all[2] = {};
		for (uint32_t place = 0; place < count; ++place)
			++all[hasSides ? (side(order[place]) > 0.0f ? 1u : 0u) : place % 2];
		for (uint32_t place = 0; place < count; ++place)
		{
			Leg& leg = Legs[order[place]];
			if (leg.WantedRhythm >= 0.0f)
			{
				leg.Rhythm = leg.SlowRhythm = Fraction(leg.WantedRhythm);
				continue;
			}
			if (count == 3)
			{
				leg.Rhythm = leg.SlowRhythm = place / 3.0f;
				continue;
			}
			const uint32_t onSide = hasSides ? (side(order[place]) > 0.0f ? 1u : 0u) : place % 2;
			const uint32_t row = rows[onSide]++;
			leg.Rhythm = Fraction(row * 0.5f + onSide * 0.5f);
			leg.SlowRhythm = Fraction(row * (1.0f / count) + onSide * 0.5f);
			// If there are more than two on a side, a heavy one never lifts two of them that stand next to each other. They would
			// leave a gap on that side, and it would fall into it.
			if (isHeavy && std::min(all[0], all[1]) > 2)
				leg.SlowRhythm = Fraction((row + onSide * 0.5f) / all[onSide]);
		}
	}

	void WalkPlan::WorkOut(const glm::vec3& scale, float height, float maxSpeed, float stepTime, bool hasWeight, float spread, float heft)
	{
		if (Legs.empty())
			return;
		PickRhythm(heft > 0.0f);
		m_Transfer = 0.16f * glm::clamp(heft, 0.0f, 1.0f);
		const float size = Kind == WalkKind::Solid ? (std::abs(scale.x) + std::abs(scale.y) + std::abs(scale.z)) / 3.0f : (std::abs(scale.x) + std::abs(scale.y)) * 0.5f;
		m_Length = m_Stand = m_Built = m_Radius = 0.0f;
		m_HalfStride = 1e9f;
		for (Leg& leg : Legs)
		{
			leg.Home = ToPlan(leg.GetFoot() * scale);
			leg.Hip = ToPlan(leg.Solver.GetHip() * scale);
			leg.Length = std::max(leg.Solver.GetLength() * size, 1e-3f);
			m_Built -= leg.Home.z;
			leg.Home.z = leg.Hip.z + (leg.Home.z - leg.Hip.z) * glm::clamp(height, 0.2f, 1.5f);
			const glm::vec3 end = leg.Home - ToPlan(leg.Sole * scale); // Of what bends. The rest of the foot stays stiff.
			const float drop = std::min(std::abs(leg.Hip.z - end.z), leg.Length * 0.9f);
			const float farthest = std::sqrt(std::max(0.95f * 0.95f * leg.Length * leg.Length - drop * drop, 0.0f));
			float reach = farthest - glm::distance(glm::vec2(end), glm::vec2(leg.Hip));
			leg.IsStretched = reach < 0.0f;
			leg.Built = glm::vec2(leg.Home);
			leg.Spread = 1.0f;
			if (spread > 1.0f && glm::length(leg.Built) > 1e-3f * leg.Length)
			{
				// Until its leg is nearly straight: where a line from its usual place outwards leaves a circle around the hip
				const float circle = farthest - 0.12f * leg.Length, room = circle * circle - glm::dot(glm::vec2(end - leg.Hip), glm::vec2(end - leg.Hip));
				const float along = glm::dot(glm::vec2(end - leg.Hip), leg.Built), square = glm::dot(leg.Built, leg.Built);
				if (circle > 0.0f && room > 0.0f)
					leg.Spread += std::min(spread - 1.0f, (std::sqrt(along * along + square * room) - along) / square);
				reach = farthest - glm::distance(glm::vec2(end) + leg.Built * (leg.Spread - 1.0f), glm::vec2(leg.Hip));
			}
			else if (spread < 1.0f) // Feet that are closer together take shorter steps, or they would get in each other's way.
			{
				leg.Spread = std::max(spread, glm::clamp(leg.LeastSpread, 0.0f, 1.0f));
				reach *= std::max(spread, 0.25f);
			}
			leg.Home = glm::vec3(leg.Built * leg.Spread, leg.Home.z);
			m_HalfStride = std::min(m_HalfStride, std::max(reach, (spread < 1.0f ? std::max(spread, 0.25f) : 1.0f) * 0.12f * leg.Length));
			m_Length += leg.Length;
			m_Stand -= leg.Home.z;
			m_Radius += glm::length(glm::vec2(leg.Home));
		}
		const float share = 1.0f / Legs.size();
		m_Length *= share;
		m_Stand *= share;
		m_Built *= share;
		m_Radius *= share;

		// A leg swings like a pendulum: the longer, the slower. That is why big animals look heavy.
		const float stride = m_HalfStride * 1.8f;
		m_StepTime = stepTime > 0.0f ? stepTime : (hasWeight ? 0.85f : 0.7f) * std::sqrt(m_Length / 9.81f);
		// The cycle has to be long enough for the slowest leg: that one also needs time on the ground.
		float slowest = m_StepTime;
		for (const Leg& leg : Legs)
			slowest = std::max(slowest, leg.WantedStepTime);
		m_LeastStance = 2.0f * slowest * (1.0f + m_Transfer) - m_StepTime;
		m_TopSpeed = stride / m_LeastStance;
		if (maxSpeed > 0.0f)
		{
			if (stepTime <= 0.0f)
				m_StepTime = std::min(m_StepTime, stride / maxSpeed);
			m_TopSpeed = maxSpeed;
		}
		m_StepTime = std::max(m_StepTime, 0.03f);
		// Asked to be faster than that, all legs hurry.
		m_LeastStance = std::max(maxSpeed > 0.0f ? std::min(m_LeastStance, stride / maxSpeed) : m_LeastStance, m_StepTime);
		m_MostStance = 1.5f * std::max(std::sqrt(m_Length / 2.5f), 1.0f); // Giants take their time.
	}

	float WalkPlan::GetStride(float pace) const { return m_HalfStride * 1.8f * (0.4f + 0.6f * glm::clamp(pace / m_TopSpeed, 0.0f, 1.0f)); }
	float WalkPlan::GetStanceTime(float pace) const { return glm::clamp(GetStride(pace) / std::max(pace, 1e-3f), m_LeastStance, std::max(m_MostStance, m_LeastStance)); }

	float WalkPlan::GetStepTime(size_t leg, float pace) const
	{
		const float own = Legs[leg].WantedStepTime;
		return own > 0.0f ? std::min(own, 0.62f * GetCycleTime(pace)) : m_StepTime;
	}

	float WalkPlan::GetStanceTime(size_t leg, float pace) const
	{
		const float stance = GetStanceTime(pace);
		return Legs[leg].WantedStepTime > 0.0f ? stance + m_StepTime - GetStepTime(leg, pace) : stance;
	}

	float WalkPlan::GetRhythm(size_t leg, float pace) const
	{
		// The rhythm goes round like a clock, so it takes the shorter way from one to the other. Otherwise left
		// and right would lose each other at medium speed.
		const float way = std::remainder(Legs[leg].Rhythm - Legs[leg].SlowRhythm, 1.0f);
		return Legs[leg].SlowRhythm + way * glm::smoothstep(0.35f, 0.85f, glm::clamp(pace / m_TopSpeed, 0.0f, 1.0f));
	}

	WalkPlan::FootPlace WalkPlan::GetPerfectFoot(size_t leg, float clock, const glm::vec2& velocity, float turn, float lift) const
	{
		const glm::vec3& home = Legs[leg].Home;
		// A body that turns moves its outer feet too. Seen from above, right and back are turned the other way than X and Y.
		const float around = Kind == WalkKind::Solid ? -turn : turn;
		const glm::vec2 speed = velocity + glm::vec2(-home.y, home.x) * around;
		const float pace = glm::length(velocity) + std::abs(turn) * m_Radius;
		const float step = GetStepTime(leg, pace), stance = GetStanceTime(leg, pace), cycle = GetCycleTime(pace);
		const float time = Fraction(clock + GetRhythm(leg, pace)) * cycle; // Since it was lifted

		FootPlace foot;
		const glm::vec2 reach = speed * stance * 0.5f;
		if (time < step)
		{
			// It gets to the front early and comes straight down. A foot that touches the ground while it still
			// moves forward would be a brake.
			const float t = time / step, forward = std::min(t / ForwardShare, 1.0f);
			foot.IsPlanted = false;
			foot.Load = 0.0f;
			foot.Place = home + glm::vec3(glm::mix(-reach, reach, forward * forward * (3.0f - 2.0f * forward)), lift * std::sin(glm::pi<float>() * std::pow(t, 0.8f)));
		}
		else
		{
			const float t = (time - step) / stance, soon = std::min(0.05f / stance, 0.3f);
			foot.Place = home + glm::vec3(glm::mix(reach, -reach, t), 0.0f);
			foot.Load = std::min({ t / soon, (1.0f - t) / soon, 1.0f });
		}
		return foot;
	}

} // namespace Pillar
