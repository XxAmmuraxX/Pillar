#include "ChildMind.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

const char* GetName(ChildMode mode)
{
	static const char* names[] = { "plays", "stares", "creeps", "flees" };
	return names[static_cast<size_t>(mode)];
}

void ChildMind::Wake(Stage& stage, ChildBody& body, uint32_t seed)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Luck.seed(seed);
	m_Home = m_Goal = body.GetPlace();
	m_LooksAt = m_Home + body.GetForward() * 4.0f;
}

void ChildMind::SetMode(ChildMode mode)
{
	if (mode == m_Mode)
		return;
	m_Mode = mode;
	m_Runs = m_Waits = m_NextLook = 0.0f;
}

void ChildMind::Update(float dt)
{
	if (!m_Body || !m_Body->Walker)
		return;
	auto& walk = m_Body->Walk();
	const glm::vec3 place = m_Body->GetPlace();
	switch (m_Mode)
	{
	case ChildMode::Plays:
		Play(dt);
		break;
	case ChildMode::Stares:
		walk.Height += (0.92f - walk.Height) * (1.0f - std::exp(-dt * 3.0f));
		if (m_Watched)
			m_Body->TurnTo(*m_Watched - place, 0.8f);
		else
			m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
		break;
	case ChildMode::Creeps:
		walk.Height += (0.62f - walk.Height) * (1.0f - std::exp(-dt * 2.0f));
		walk.StepTime = 0.42f;
		if (m_Watched && glm::distance(glm::vec2(m_Watched->x, m_Watched->z), glm::vec2(place.x, place.z)) > 2.2f)
			m_Body->Steer(*m_Watched - place, 0.7f * Energy, 1.4f);
		else
			m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
		break;
	case ChildMode::Flees:
		walk.Height += (0.85f - walk.Height) * (1.0f - std::exp(-dt * 5.0f));
		walk.StepTime = 0.13f;
		m_Body->Steer(place - m_Watched.value_or(m_Home), 4.6f * Energy, 5.0f);
		break;
	}
	UpdateHead(dt);
}

void ChildMind::Play(float dt)
{
	auto& walk = m_Body->Walk();
	const glm::vec3 place = m_Body->GetPlace();
	glm::vec3 way = m_Goal - place;
	way.y = 0.0f;
	if (m_Runs > 0.0f)
	{
		m_Runs -= dt;
		m_Body->Steer(way, std::min(m_Speed, glm::length(way) * 3.0f), 4.5f * Energy);
		if (m_Runs <= 0.0f || glm::length(way) < 0.4f)
		{
			m_Runs = 0.0f;
			m_Waits = Pick(0.0f, 1.0f) < 0.6f ? Pick(0.15f, 0.7f) : Pick(1.0f, 3.2f); // Mostly only for a moment
			m_NextLook = 0.0f;
		}
		return;
	}
	m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
	m_Waits -= dt * Energy;
	if (m_Waits > 0.0f)
		return;
	// On to the next thing. Now and then it goes on tiptoe instead of running.
	for (int tries = 0; tries < 8; ++tries)
	{
		const float angle = Pick(0.0f, glm::two_pi<float>()), far = Pick(1.5f, 5.5f);
		m_Goal = place + glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * far;
		const glm::vec3 from = m_Goal - m_Home;
		if (glm::length(glm::vec2(from.x, from.z)) < m_Radius)
			break;
		m_Goal = m_Home;
	}
	const bool runs = Pick(0.0f, 1.0f) < 0.75f;
	m_Speed = (runs ? Pick(2.4f, 4.0f) : Pick(0.5f, 1.0f)) * Energy;
	m_Runs = runs ? Pick(0.5f, 1.8f) : Pick(1.5f, 3.0f);
	walk.StepTime = runs ? Pick(0.13f, 0.18f) : Pick(0.30f, 0.45f);
	walk.StepHeight = runs ? Pick(0.12f, 0.22f) : 0.30f;
	walk.Height = Pick(0.78f, 1.06f);
}

void ChildMind::UpdateHead(float dt)
{
	auto& neck = m_Body->Neck();
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	const glm::vec3 move = m_Body->Walk().Move;
	const bool runs = glm::length(move) > 1.2f;
	const float follow = 1.0f - std::exp(-dt * (runs ? 6.0f : 9.0f));
	m_Loose += ((runs ? 1.0f : 0.0f) - m_Loose) * follow;

	// The head hangs on its neck like a ball on a rope, and swings whenever the body changes its mind.
	const glm::vec3 jolt = (move - m_LastMove) * 0.9f;
	m_LastMove = move;
	m_SwingSpeed -= glm::vec2(glm::dot(jolt, right), glm::dot(jolt, ahead));
	constexpr float swings = 1.35f * glm::two_pi<float>();
	m_SwingSpeed -= (m_Swing * swings * swings + m_SwingSpeed * 1.6f) * dt;
	m_Swing = glm::clamp(m_Swing + m_SwingSpeed * dt, -0.9f, 0.9f);

	m_NextLook -= dt * Energy;
	const bool watches = m_Watched && m_Mode != ChildMode::Plays && m_Mode != ChildMode::Flees;
	if (watches)
		m_LooksAt = *m_Watched;
	if (m_NextLook < 0.0f)
	{
		if (!watches) // Something on the floor, on a wall, or behind it
			m_LooksAt = place + ahead * Pick(1.0f, 5.0f) + right * Pick(-4.0f, 4.0f) + glm::vec3(0.0f, Pick(-1.5f, 1.2f), 0.0f);
		m_Tilt = Pick(0.0f, 1.0f) < 0.4f ? 0.0f : Pick(-1.15f, 1.15f);
		m_NextLook = Pick(0.8f, 3.5f);
	}
	neck.Looks = true;
	neck.LookAt = glm::mix(m_LooksAt, place + ahead * 1.6f + right * m_Swing.x * 1.6f + glm::vec3(0.0f, -1.3f + m_Swing.y * 0.6f, 0.0f), m_Loose);
	neck.Roll += (glm::mix(m_Tilt, -m_Swing.x * 1.5f, m_Loose) - neck.Roll) * follow;
	neck.Stillness = 1.0f - 0.85f * m_Loose;
	neck.GlideTime = runs ? 0.0f : 0.16f / Energy;
	neck.Reach += ((m_Mode == ChildMode::Creeps ? 0.35f : 0.0f) - neck.Reach) * (1.0f - std::exp(-dt * 2.0f));
}
