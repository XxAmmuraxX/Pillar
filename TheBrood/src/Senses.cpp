#include "Senses.h"

#include <algorithm>
#include <cmath>

void Senses::Look(float dt, const glm::vec3& eyes, const glm::vec3& gaze, const Sight& you, const IsFree& isFree, const glm::vec3& apart)
{
	m_Since += dt;
	m_Seen = 0.0f;
	const glm::vec3 way = you.Head - eyes;
	const float distance = glm::length(way);
	const float inView = glm::dot(way, gaze) / std::max(distance * glm::length(gaze), 1e-4f);
	const float reach = Ability.Sight * (you.HasLight ? 1.6f : 1.0f);
	const bool isClose = distance < Ability.Feels, isBefore = distance < reach && inView > std::cos(Ability.Angle);
	if (isClose || isBefore)
	{
		// A head behind a car is enough, but it takes longer than a whole person.
		float shown = 0.0f;
		for (const auto& [part, share] : { std::pair{ you.Head, 0.5f }, std::pair{ you.Chest, 0.3f }, std::pair{ you.Feet, 0.2f } })
			if (isFree(eyes + apart, part) || (apart != glm::vec3(0.0f) && isFree(eyes - apart, part)))
				shown += share;
		if (shown > 0.0f)
		{
			// At the edge of its view, it only notices what moves.
			const float centre = std::clamp((inView - std::cos(Ability.Angle)) / (1.0f - std::cos(Ability.Angle)), 0.0f, 1.0f);
			const float moves = std::min(you.Speed / 4.0f, 1.0f);
			const float near = std::clamp(1.0f - distance / reach, 0.0f, 1.0f);
			const float dark = you.HasLight ? 0.0f : you.Darkness;
			m_Seen = shown * near * (0.35f + 0.65f * std::max(std::sqrt(centre), moves)) * (0.7f + 0.3f * moves) * (1.0f - 0.75f * dark) * (1.0f - 0.92f * you.Cover);
			if (isClose)
				m_Seen = std::max(m_Seen, 0.5f * shown * (1.0f - 0.7f * you.Cover));
			m_Seen = std::clamp(m_Seen, 0.0f, 1.0f);
		}
	}
	if (m_Seen > 0.015f)
	{
		m_Certainty = std::min(m_Certainty + dt * m_Seen / (0.7f * Ability.Certain), 1.0f);
		m_LastPlace = you.Head;
		m_Since = 0.0f;
	}
	else
		m_Certainty = std::max(m_Certainty - dt / Ability.Forgets, 0.0f);
	m_IsSure = m_Certainty >= 1.0f || (m_IsSure && m_Certainty > 0.12f);
}

void Senses::Listen(const glm::vec3& ears, const std::vector<Noise>& noises, const Between& between)
{
	for (const Noise& noise : noises)
	{
		if (noise.Who != Noise::By::You && noise.Who != Noise::By::Nobody)
			continue; // It knows its own family.
		const float reach = noise.Reach * Ability.Hearing * (between ? 1.0f - 0.5f * std::clamp(between(noise.Place), 0.0f, 1.0f) : 1.0f);
		const float loudness = 1.0f - glm::distance(ears, noise.Place) / std::max(reach, 1e-3f);
		if (loudness > 0.0f && (!m_Noise || loudness > m_Noise->Loudness))
			m_Noise = Heard{ noise.Place, loudness, noise.What };
	}
}

std::optional<Senses::Heard> Senses::TakeNoise()
{
	const auto noise = m_Noise;
	m_Noise.reset();
	return noise;
}

void Senses::Forget()
{
	const Settings ability = Ability;
	*this = {};
	Ability = ability;
}
