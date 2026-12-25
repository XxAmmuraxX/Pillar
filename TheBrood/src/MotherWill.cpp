#include "MotherWill.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

const char* GetName(MotherWish wish)
{
	static const char* names[] = { "strolls", "looks into a window", "listens", "searches", "has noticed something", "hunts", "looks for you in the house", "takes you", "hums to you" };
	return names[static_cast<size_t>(wish)];
}

void MotherWill::Wake(Stage& stage, MotherBody& body, MotherMind& mind, MotherVoice& voice, uint32_t seed)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Mind = &mind;
	m_Voice = &voice;
	m_Luck.seed(seed);
	m_Senses.Ability = { 62.0f, 0.95f, 5.0f, 1.3f, 11.0f, 1.6f }; // Her ears are better than her eyes.
	m_Hold = body.GetPlace();
}

void MotherWill::Want(MotherWish wish)
{
	m_Wish = wish;
	m_Time = 0.0f;
}

void MotherWill::GoOn()
{
	if (!m_Round.empty())
		m_Stop = (m_Stop + 1) % m_Round.size();
	Want(MotherWish::Strolls);
}

void MotherWill::ComeTo(const glm::vec3& place)
{
	if (HasYou() || m_Wish == MotherWish::Hunts || m_Wish == MotherWish::Peers || m_Peace > 0.0f)
		return;
	Search(place);
}

void MotherWill::Search(const glm::vec3& place)
{
	m_Place = place;
	m_Stays = Pick(9.0f, 15.0f);
	Want(MotherWish::Searches);
}

void MotherWill::LetGo(float peace)
{
	m_Senses.Forget();
	m_Peace = peace;
	m_Mind->LookAhead();
	m_Mind->SetMode(MotherMode::Walk);
	GoOn();
}

bool MotherWill::Hears()
{
	const auto noise = m_Senses.TakeNoise();
	if (!noise || noise->Loudness < 0.06f || m_Peace > 0.0f)
		return false;
	m_Place = noise->Place;
	return true;
}

void MotherWill::Update(float dt, const You& you)
{
	if (!m_Body || !m_Body->Walker)
		return;
	m_Time += dt;
	m_Peace = std::max(m_Peace - dt, 0.0f);
	const glm::vec3 eyes = m_Body->GetEyes(), face = m_Body->GetFace(), place = m_Body->GetPlace();
	const float distance = glm::distance(face, you.Sight.Head);
	if (m_Peace <= 0.0f && !HasYou())
	{
		m_Senses.Look(dt, eyes, m_Body->GetGaze(), you.Sight, [this](const glm::vec3& from, const glm::vec3& to) {
			// Not from inside her own face, and not into what you stand behind
			const glm::vec3 way = glm::normalize(to - from);
			return !m_Stage->Physics.Raycast(from + way * 0.4f, to - way * 0.05f, SightMask);
		});
		m_Senses.Listen(face, m_Stage->GetNoises(), m_Stage->Sounds.Between);
	}
	const bool isSure = m_Senses.IsSure(), sees = m_Senses.GetTimeSince() < 0.4f;
	m_Mind->SpeedShare = 1.0f;
	const float mouth = m_Wish == MotherWish::Hunts ? 0.75f : 0.0f;
	m_Body->MouthOpen += (mouth - m_Body->MouthOpen) * (1.0f - std::exp(-dt * (mouth > 0.0f ? 1.5f : 0.6f)));
	const float awake = m_Wish == MotherWish::Soothes ? 0.45f : 1.0f; // Nearly asleep herself
	m_Body->EyesOpen += (awake - m_Body->EyesOpen) * (1.0f - std::exp(-dt * 0.8f));

	// What can interrupt her in something that isn't about you
	if (m_Wish <= MotherWish::Searches)
	{
		if (m_Senses.GetCertainty() > (m_Wish == MotherWish::Searches ? 0.35f : 0.2f) && sees)
		{
			m_Place = *m_Senses.GetLastPlace();
			// From close by there is nothing to think about.
			if (m_Wish != MotherWish::Searches)
				m_Voice->Say("mother_notice");
			m_Voice->Hush(3.0f);
			Want(MotherWish::Notices);
		}
		else if (m_Wish != MotherWish::Listens && Hears())
		{
			if (m_Wish == MotherWish::Searches && glm::distance(m_Place, place) < 30.0f)
				Search(m_Place); // It goes on over there.
			else
			{
				m_Stays = Pick(2.2f, 3.8f);
				m_Voice->Hush(m_Stays);
				Want(MotherWish::Listens);
			}
		}
	}

	switch (m_Wish)
	{
	case MotherWish::Strolls:
	{
		m_Mind->SetMode(MotherMode::Walk);
		if (m_Round.empty())
		{
			m_Mind->Stand();
			break;
		}
		const Stop& stop = m_Round[m_Stop];
		if (stop.Window)
		{
			m_Mind->SetMode(MotherMode::Investigate);
			m_Mind->LookInto(*stop.Window);
			m_Stays = stop.Seconds;
			Want(MotherWish::LooksIn);
			break;
		}
		m_Mind->LookAhead();
		m_Mind->GoTo(stop.Place);
		if (m_Time > 0.5f && m_Mind->IsThere())
		{
			if (stop.Rests && m_Changed < stop.Seconds)
			{
				m_Mind->SetMode(MotherMode::Rest);
				m_Changed += dt;
				break;
			}
			m_Changed = 0.0f;
			GoOn();
		}
		break;
	}
	case MotherWish::LooksIn:
		if (m_Mind->GetCloseTime() > m_Stays || m_Time > 60.0f)
			GoOn();
		break;
	case MotherWish::Listens:
		m_Mind->Stand();
		m_Mind->LookAt(m_Place + glm::vec3(0.0f, 1.0f, 0.0f));
		Hears(); // If there is more, she follows that.
		if (m_Time > m_Stays)
		{
			m_Voice->Say("mother_curious");
			Search(m_Place);
		}
		break;
	case MotherWish::Searches:
		m_Mind->SetMode(MotherMode::Investigate);
		m_Mind->SpeedShare = 1.6f;
		m_Mind->LookClosely(m_Place + glm::vec3(0.0f, 0.6f, 0.0f), 3.4f);
		if (m_Mind->GetCloseTime() > m_Stays || m_Time > 45.0f)
			GoOn();
		break;
	case MotherWish::Notices:
		m_Mind->Stand();
		if (m_Senses.GetLastPlace())
			m_Place = *m_Senses.GetLastPlace();
		m_Mind->LookAt(m_Place);
		if (isSure && m_Time > (distance < 9.0f ? 0.3f : 1.6f))
		{
			m_Stage->Sounds.PlayInside("sting_seen", 0.55f);
			Want(MotherWish::Hunts);
		}
		else if (!sees && (m_Senses.GetCertainty() < 0.05f || m_Time > 7.0f))
			Search(m_Place);
		break;
	case MotherWish::Hunts:
	{
		m_Mind->SetMode(MotherMode::Hunt);
		m_Mind->SpeedShare = 0.86f;
		if (m_Senses.GetLastPlace())
			m_Place = *m_Senses.GetLastPlace() + (sees ? you.Velocity * 0.5f : glm::vec3(0.0f));
		glm::vec3 behind = place - m_Place;
		behind.y = 0.0f;
		behind /= std::max(glm::length(behind), 1e-3f);
		m_Mind->GoTo(m_Place + behind * 6.5f);
		m_Mind->LookAt(m_Place, 0.55f, 2.4f);
		if (you.IsInside && m_Senses.GetTimeSince() < 3.0f) // She has seen you go in.
		{
			m_Window.reset();
			Want(MotherWish::Peers);
		}
		else if (distance < 4.4f && sees)
		{
			m_Hold = m_HoldFrom = you.Sight.Head;
			Want(MotherWish::Takes);
		}
		else if (m_Senses.GetTimeSince() > 4.5f)
			Search(m_Place);
		break;
	}
	case MotherWish::Peers:
	{
		m_Mind->SetMode(MotherMode::Investigate);
		m_Mind->SpeedShare = 2.2f;
		if (sees)
			m_Place = *m_Senses.GetLastPlace();
		else if (Hears()) // A step on old boards is enough.
			m_Changed = std::min(m_Changed, 3.0f);
		m_Changed -= dt;
		if ((!m_Window || (m_Changed < 0.0f && !sees)) && FindWindow)
		{
			const auto window = FindWindow(m_Place);
			m_Changed = Pick(9.0f, 14.0f);
			if (window && (!m_Window || glm::distance(window->Place, m_Window->Place) > 0.5f))
			{
				m_Window = window;
				m_Mind->LookInto(*window);
			}
		}
		if (!m_Window)
			m_Mind->LookClosely(m_Place, 5.0f);
		if (!you.IsInside && sees && isSure)
			Want(MotherWish::Hunts);
		// She doesn't give up as long as she sees you. But she doesn't fit through a door.
		else if (m_Senses.GetTimeSince() > 16.0f || m_Time > 70.0f)
		{
			m_Changed = 0.0f;
			m_Voice->Say("mother_call", 0.9f, 220.0f);
			GoOn();
		}
		break;
	}
	case MotherWish::Takes:
	{
		// Up to her face, slowly, as one lifts a baby
		m_Mind->SetMode(MotherMode::Investigate);
		m_Mind->Stand();
		glm::vec3 out = m_HoldFrom - place;
		out.y = 0.0f;
		out = glm::length(out) > 0.1f ? glm::normalize(out) : m_Body->GetForward();
		const glm::vec3 high = place + out * 12.6f + glm::vec3(0.0f, -place.y + 8.2f, 0.0f);
		m_Hold = glm::mix(m_HoldFrom, high, Smooth((m_Time - 0.7f) / 4.5f)) + glm::vec3(0.0f, 0.10f * std::sin(m_Time * 0.9f), 0.0f);
		m_Mind->PoseHead(m_Hold - out * 2.5f + glm::vec3(0.0f, 0.35f, 0.0f), m_Hold, 0.12f * std::sin(m_Time * 0.45f));
		if (m_Time > 7.0f)
			Want(MotherWish::Soothes);
		break;
	}
	case MotherWish::Soothes:
	{
		// She rocks you.
		const glm::vec3 ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
		const float rock = std::sin(m_Time * 1.1f) * Smooth(m_Time / 3.0f);
		const glm::vec3 held = m_Hold + right * (0.45f * rock);
		m_Mind->PoseHead(held - ahead * 2.5f + glm::vec3(0.0f, 0.35f, 0.0f), held, 0.10f * rock);
		m_Voice->Hum = 1.0f;
		break;
	}
	}
	if (m_Wish != MotherWish::Soothes)
		m_Voice->Hum = 0.6f;

	// For the sounds in your head
	const float near = std::clamp(1.0f - (glm::distance(place, you.Sight.Head) - 12.0f) / 45.0f, 0.0f, 1.0f);
	float fear = 0.30f * near + 0.35f * m_Senses.GetCertainty();
	switch (m_Wish)
	{
	case MotherWish::Hunts: fear = 1.0f; break;
	case MotherWish::Notices: fear = std::max(fear, 0.75f); break;
	case MotherWish::Peers: fear = std::max(fear, 0.70f); break;
	case MotherWish::Searches: fear = std::max(fear, 0.35f + 0.35f * near); break;
	case MotherWish::Listens: fear = std::max(fear, 0.45f); break;
	case MotherWish::Takes: fear = 1.0f; break;
	case MotherWish::Soothes: fear = std::max(1.0f - m_Time / 6.0f, 0.1f); break; // That is the worst about it.
	default: break;
	}
	m_Fear += (std::clamp(fear, 0.0f, 1.0f) - m_Fear) * (1.0f - std::exp(-dt * 1.8f));
}
