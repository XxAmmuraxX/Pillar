#include "Standing.h"

#include <algorithm>
#include <chrono>
#include <cmath>

using namespace Pillar;

namespace
{
	TrainingSettings GetLessonPlan()
	{
		TrainingSettings plan;
		plan.HiddenLayers = { 32, 32 };
		plan.TurnsPerLesson = 24;
		plan.Rounds = 4;
		plan.Portions = 2;
		plan.Foresight = 0.97f;
		plan.FirstNoise = 0.45f;
		plan.LeastNoise = 0.10f;
		plan.Rate = 0.001f;
		return plan;
	}

	Standing::Moves ToMoves(const float* numbers)
	{
		const auto two = [&](int i) { return glm::clamp(glm::vec2(numbers[i], numbers[i + 1]), -1.0f, 1.0f); };
		return { two(0), two(2), two(4) };
	}
}

void Standing::Step(const Moves& moves, const glm::vec2& push, float seconds)
{
	LeanSpeed += push;
	constexpr int parts = 4;
	const float dt = seconds / parts;
	for (int i = 0; i < parts; ++i)
	{
		// Muscles are slow, and those of a child are weak.
		Toes += (moves.Toes * 0.11f - Toes) * (1.0f - std::exp(-dt / 0.09f));
		const glm::vec2 hips = ((moves.Hips * 0.45f - Hips) * 60.0f - HipsSpeed * 11.0f), arms = ((moves.Arms * 1.3f - Arms) * 90.0f - ArmsSpeed * 13.0f);
		HipsSpeed += hips * dt;
		Hips += HipsSpeed * dt;
		ArmsSpeed += arms * dt;
		Arms += ArmsSpeed * dt;
		// What it pushes one way, pushes back the other way. Leaning out of the hips also moves its weight there.
		constexpr float falls = 9.81f / 1.75f; // Its weight sits 1.75 metres above its foot.
		const glm::vec2 lean = falls * (glm::sin(Lean) + Hips * 0.30f + Head * 0.05f - Toes) - hips * 0.16f - arms * 0.022f - LeanSpeed * 0.15f;
		HeadSpeed += (-Head * 34.0f - HeadSpeed * 1.1f - lean * 0.8f) * dt;
		Head = glm::clamp(Head + HeadSpeed * dt, -1.2f, 1.2f);
		LeanSpeed += lean * dt;
		Lean += LeanSpeed * dt;
	}
}

void Standing::See(const Moves& last, float* out) const
{
	const glm::vec2 all[] = { Lean, LeanSpeed, Hips, Arms, ArmsSpeed * 0.2f, Head, last.Toes, last.Hips, last.Arms };
	static_assert(sizeof(all) == Sees * sizeof(float));
	std::copy_n(&all[0].x, Sees, out);
}

void StandingMind::Reset()
{
	m_Moves = m_Before = {};
	m_Felt = {};
	m_Wait = 0.0f;
}

void StandingMind::Update(Standing& body, const glm::vec2& push, float seconds)
{
	glm::vec2 pushed = push;
	while (seconds > 0.0f)
	{
		if (m_Wait <= 0.0f)
		{
			m_Wait += Standing::TurnTime;
			float seen[Standing::Sees], moves[Standing::Does]{};
			m_Felt.See(m_Moves, seen);
			if (m_Brain && !m_Brain->IsEmpty())
				m_Brain->Think(seen, moves);
			m_Moves = ToMoves(moves);
			m_Felt = body;
		}
		const float step = std::min(seconds, m_Wait);
		body.Step(m_Moves, pushed, step);
		pushed = glm::vec2(0.0f);
		m_Wait -= step;
		seconds -= step;
		if (step < 1e-6f)
			m_Wait = 0.0f;
	}
}

StandingSchool::StandingSchool(uint32_t seed)
	: m_Trainer(Standing::Sees, Standing::Does, s_Pupils, GetLessonPlan(), seed), m_Luck(seed * 7919u + 13u), m_Class(s_Pupils), m_Seen(s_Pupils * Standing::Sees), m_Moves(s_Pupils * Standing::Does),
	  m_Rewards(s_Pupils), m_Ended(s_Pupils), m_Stopped(s_Pupils)
{
	// Everybody is right and left the same way: what helps against falling to the right also helps to the left.
	BrainMirror mirror;
	for (uint32_t i = 0; i < Standing::Sees; ++i)
	{
		mirror.InputFrom.push_back(i);
		mirror.InputSign.push_back(i % 2 == 0 ? -1.0f : 1.0f);
	}
	for (uint32_t i = 0; i < Standing::Does; ++i)
	{
		mirror.OutputFrom.push_back(i);
		mirror.OutputSign.push_back(i % 2 == 0 ? -1.0f : 1.0f);
	}
	m_Trainer.UseMirror(mirror);
	for (Pupil& pupil : m_Class)
		Begin(pupil);
	m_Report.Brain = std::make_shared<Brain>(m_Trainer.GetBrain());
}

StandingSchool::~StandingSchool()
{
	if (m_Work.valid())
		m_Work.wait();
}

void StandingSchool::Begin(Pupil& pupil)
{
	std::uniform_real_distribution<float> any(-1.0f, 1.0f);
	pupil = Pupil();
	pupil.Body.Lean = glm::vec2(any(m_Luck), any(m_Luck)) * 0.06f;
	pupil.Body.LeanSpeed = glm::vec2(any(m_Luck), any(m_Luck)) * 0.10f;
	pupil.Body.Head = glm::vec2(any(m_Luck), any(m_Luck)) * 0.4f;
	pupil.Felt = pupil.Body;
	pupil.NextPush = 1.0f + 2.0f * std::abs(any(m_Luck));
}

void StandingSchool::TeachLesson()
{
	if (m_Work.valid())
		m_Report = m_Work.get();
	m_Report = Teach(m_Report);
}

StandingSchool::Report StandingSchool::Teach(Report before)
{
	std::uniform_real_distribution<float> any(-1.0f, 1.0f);
	float seconds = 0.0f;
	uint32_t falls = 0;
	const auto look = [&] {
		for (uint32_t i = 0; i < s_Pupils; ++i)
			m_Class[i].Felt.See(m_Class[i].Last, &m_Seen[i * Standing::Sees]);
	};
	look();
	while (!m_Trainer.IsLessonFull())
	{
		m_Trainer.Choose(m_Seen.data(), m_Moves.data());
		for (uint32_t i = 0; i < s_Pupils; ++i)
		{
			Pupil& pupil = m_Class[i];
			const Standing::Moves moves = ToMoves(&m_Moves[i * Standing::Does]);
			pupil.Felt = pupil.Body; // What it decides on next is a moment old by then.
			glm::vec2 push(0.0f);
			if ((pupil.NextPush -= Standing::TurnTime) < 0.0f)
			{
				push = glm::vec2(any(m_Luck), any(m_Luck)) * 0.35f;
				pupil.NextPush = 1.2f + 2.0f * std::abs(any(m_Luck));
			}
			pupil.Body.Step(moves, push, Standing::TurnTime);
			pupil.Time += Standing::TurnTime;
			seconds += Standing::TurnTime;
			// Upright and calm is good. Rowing with the arms is allowed, but it is work.
			const auto square = [](const glm::vec2& v) { return glm::dot(v, v); };
			m_Rewards[i] = 0.1f * (1.0f - 5.0f * square(pupil.Body.Lean) - 0.10f * square(pupil.Body.LeanSpeed) - 0.03f * square(moves.Arms) - 0.05f * square(moves.Hips) - 0.05f * square(moves.Toes - pupil.Last.Toes) - 0.05f * square(moves.Hips - pupil.Last.Hips));
			pupil.Last = moves;
			m_Ended[i] = pupil.Body.HasFallen();
			m_Stopped[i] = !m_Ended[i] && pupil.Time > 12.0f;
			if (m_Ended[i])
				++falls;
			if (m_Ended[i] || m_Stopped[i])
				Begin(pupil);
		}
		m_Trainer.Reward(m_Rewards.data(), m_Ended.data(), m_Stopped.data());
		look();
	}
	m_Trainer.Learn(m_Seen.data());
	const float now = std::min(seconds / static_cast<float>(std::max(falls, 1u)), 99.0f);
	return { before.Lessons + 1, before.Lessons == 0 ? now : before.SecondsUp + (now - before.SecondsUp) * 0.3f, std::make_shared<Brain>(m_Trainer.GetBrain()) };
}

void StandingSchool::Practise(uint32_t lessons)
{
	m_Wanted += lessons;
	Update();
}

void StandingSchool::Update()
{
	if (m_Work.valid())
	{
		if (m_Work.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
			return;
		m_Report = m_Work.get();
	}
	if (m_Wanted == 0)
		return;
	--m_Wanted;
	m_Work = std::async(std::launch::async, [this, before = m_Report] { return Teach(before); });
}
