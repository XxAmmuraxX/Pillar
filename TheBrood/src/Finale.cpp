#include "Finale.h"

#include "Pillar/Logger.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

const char* Finale::GetName() const
{
	static const char* names[] = { "She looks for a place.", "Her limbs find a hold. She is very quiet.", "She begins to hum.", "Something comes out of her.", "It moves.", "It is there.",
		                           "Her small arms wake it.", "She holds its hand.", "Its first steps", "It has seen you.", "She turns her head.", "" };
	return names[static_cast<size_t>(m_Part)];
}

void Finale::Next(Part part)
{
	m_Part = part;
	m_Time = 0.0f;
	PIL_INFO("The birth: {}", GetName());
}

bool Finale::Load(Stage& stage, MotherBody& mother, MotherMind& mind, MotherVoice& voice, const glm::vec3& place, const glm::vec3& facing)
{
	m_Stage = &stage;
	m_Mother = &mother;
	m_Mind = &mind;
	m_Voice = &voice;
	m_Place = place;
	m_Facing = facing;
	return m_Birth.Load(stage, mother);
}

void Finale::Begin()
{
	if (m_IsRunning)
		return;
	m_IsRunning = true;
	Next(Part::Comes);
}

void Finale::Disturb()
{
	if (m_IsRunning && m_Part >= Part::Helps && m_Part < Part::Notices)
		Next(Part::Notices);
}

// The others come as well. They don't run, and they don't make a sound. They stand next to you, because you know how
// one watches something like this.
void Finale::Gather(const glm::vec3& you)
{
	const glm::vec3 child = m_Birth.IsBorn() ? m_Birth.Child.GetPlace() : m_Birth.HasBegun() ? m_Birth.GetPlace() : m_Mother->GetPlace();
	const glm::vec3 way = glm::normalize(glm::vec3(child.x - you.x, 0.0f, child.z - you.z) + glm::vec3(0.0f, 0.0f, -1e-3f)), side(-way.z, 0.0f, way.x);
	for (size_t i = 0; i < m_Guests.size(); ++i)
	{
		ChildMind& mind = *m_Guests[i].Mind;
		const glm::vec3 place = m_Guests[i].Body->GetPlace();
		mind.Hold({});
		if (HasNoticed())
		{
			// All at once, and nothing but their heads
			mind.OnlyHead = true;
			mind.Watch(you);
			mind.SetMode(ChildMode::Stares);
			continue;
		}
		const float where = (i % 2 == 0 ? 1.0f : -1.0f) * (2.7f + 1.3f * static_cast<float>(i / 2));
		glm::vec3 seat = you + side * where + way * 0.9f;
		seat.y = 0.0f;
		mind.Watch(child);
		const float away = glm::distance(glm::vec2(place.x, place.z), glm::vec2(seat.x, seat.z));
		if (m_Part >= Part::Presses && (away > 3.5f || (mind.GetMode() == ChildMode::Goes && !mind.IsThere())))
			mind.GoTo(seat, away > 12.0f ? 2.2f : 0.8f);
		else
			mind.SetMode(ChildMode::Stares);
	}
}

glm::vec3 Finale::GetFocus() const
{
	const glm::vec3 body = m_Mother->GetPlace();
	if (m_Part < Part::Presses)
		return glm::mix(body, m_Mother->GetFace(), 0.3f);
	const glm::vec3 child = m_Birth.IsBorn() ? m_Birth.Child.GetPlace() : m_Birth.GetPlace();
	if (m_Part == Part::Turns)
		return m_Mother->GetFace();
	return glm::mix(child, body, m_Part < Part::Born ? 0.45f : 0.12f);
}

void Finale::Update(float dt, const glm::vec3& you)
{
	if (!m_IsRunning)
		return;
	m_Time += dt;
	ChildBody& child = m_Birth.Child;
	const glm::vec3 ahead = m_Mother->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	Gather(you);
	// Her song stops in the moment when they see you.
	if (m_Part >= Part::Sings && m_Part < Part::Notices)
		m_Song = std::min(m_Song + dt / 14.0f, 1.0f);
	else
		m_Song = 0.0f;
	if (m_Song > 0.0f)
		m_Stage->Sounds.KeepInside("birth_theme", 0.75f * m_Song);
	m_Mother->EyesOpen += ((m_Part >= Part::Sings && m_Part < Part::Born ? 0.35f : 1.0f) - m_Mother->EyesOpen) * (1.0f - std::exp(-dt * 0.8f));

	switch (m_Part)
	{
	case Part::Comes:
		m_Mind->LookAhead();
		m_Mind->SetMode(MotherMode::Walk);
		m_Mind->SpeedShare = 1.4f;
		m_Mind->GoTo(m_Place, m_Facing);
		if (m_Time > 0.5f && m_Mind->IsThere())
			Next(Part::Anchors);
		break;
	case Part::Anchors:
		m_Mind->SetMode(MotherMode::Birth);
		m_Mind->GoTo(m_Place, m_Facing);
		m_Voice->Hush(1.0f); // As long as this lasts
		m_Mother->YoungRestless = 3.0f;
		if (m_Time > 7.0f)
			Next(Part::Sings);
		break;
	case Part::Sings:
		m_Voice->GivesBirth = true;
		m_Voice->Hum = 0.9f * Smooth(m_Time / 4.0f);
		if (m_Time > 9.0f)
		{
			m_Birth.Begin();
			Next(Part::Presses);
		}
		break;
	case Part::Presses:
		m_Mother->MouthOpen += (0.55f * m_Birth.GetEffort() - m_Mother->MouthOpen) * (1.0f - std::exp(-dt * 3.0f));
		m_Mind->Strains = m_Birth.GetEffort();
		if (m_Birth.IsDown())
			Next(Part::Waits);
		break;
	case Part::Waits:
		m_Mother->MouthOpen *= std::exp(-dt * 1.5f);
		m_Mind->Strains = 0.0f;
		if (m_Time > 6.5f)
		{
			m_Birth.Tear();
			m_ChildMind.Wake(*m_Stage, child, 77);
			m_ChildVoice.Wake(*m_Stage, child, 9);
			Next(Part::Born);
		}
		break;
	case Part::Born:
		// She steps aside, away from you, so that it lies in the light of her belly. Then she lowers herself until her small
		// arms get there.
		m_Mind->GoTo(m_Place + right * s_Aside, m_Facing);
		m_Mind->Lowers = Smooth((m_Time - 2.5f) / 6.0f);
		m_Voice->Hum = 0.9f - 0.5f * Smooth(m_Time / 5.0f);
		child.EyesOpen = Smooth((m_Time - 5.0f) / 2.0f);
		if (m_Time > 10.0f)
			Next(Part::Helps);
		break;
	case Part::Helps:
		m_Mind->Lowers = 1.0f;
		if (m_Time > 5.0f)
		{
			child.Walk().IsLimp = false; // Its legs are there now. It has to find out what they are for.
			m_ChildMind.SetMode(ChildMode::Stares);
			m_ChildMind.Watch(m_Mother->GetFace());
			if (m_Time - dt <= 5.0f)
				m_ChildVoice.Say("child_whimper", 0.6f);
		}
		if (m_Time > 13.0f)
			Next(Part::Teaches);
		break;
	case Part::Teaches:
		m_ChildMind.Watch(m_Mother->GetFace());
		m_ChildMind.SetMode(ChildMode::Stands);
		m_ChildMind.IsHeld = true;
		if (m_Time > 14.0f)
			Next(Part::Walks);
		break;
	case Part::Walks:
	{
		// Along her side, towards you. She goes with it as far as her arm reaches.
		m_ChildMind.IsHeld = true;
		const glm::vec3 goal = m_Birth.GetPlace() - right * 2.4f;
		m_ChildMind.GoTo({ goal.x, child.GetPlace().y, goal.z }, 0.45f);
		if (m_Time > 9.0f)
			Next(Part::Notices);
		break;
	}
	case Part::Notices:
		m_ChildMind.IsHeld = false;
		m_ChildMind.Watch(you);
		m_ChildMind.SetMode(ChildMode::Stares);
		m_Voice->Hush(2.0f);
		if (m_Time - dt <= 0.0f)
			m_ChildVoice.Say("child_surprise", 0.8f, 60.0f);
		if (m_Time > 5.0f)
			Next(Part::Turns);
		break;
	case Part::Turns:
		m_Voice->Hush(2.0f);
		m_ChildMind.Watch(you);
		if (m_Time > 9.0f)
			Next(Part::Over);
		break;
	case Part::Over:
		m_Voice->Hush(2.0f);
		break;
	}

	// Her eyes: ahead, then on what has come out of her, and at the very end on you
	if (m_Part == Part::Turns || m_Part == Part::Over)
	{
		// Her head comes out from behind her arm, next to the child's, as if the two compared what they see.
		const glm::vec3 place = child.GetPlace(), way = glm::normalize(glm::vec3(you.x - place.x, 0.0f, you.z - place.z)), side(way.z, 0.0f, -way.x);
		const float over = m_Part == Part::Over ? 1.0f : Smooth((m_Time - 3.0f) / 6.0f);
		if (m_Time > 0.8f || m_Part == Part::Over)
			m_Mind->PoseHead(place - side * 2.9f + way * 0.8f + glm::vec3(0.0f, 3.2f - place.y, 0.0f), you, 0.42f * over);
	}
	else if (m_Part >= Part::Born)
	{
		const glm::vec3 place = child.GetPlace();
		// From in front of it, with her head turned as if she listened to it. Her chin hangs 2.6 metres below the top of it.
		const glm::vec3 head = place + ahead * 2.6f + glm::vec3(0.0f, 2.95f - place.y, 0.0f);
		m_Mind->PoseHead(head, place + glm::vec3(0.0f, 1.5f - place.y, 0.0f), 0.16f * std::sin(m_Time * 0.35f));
	}
	else if (m_Part >= Part::Presses)
		m_Mind->LookAt(m_Birth.GetPlace());
	LayHands(dt);
	if (m_Part >= Part::Born)
	{
		if (m_Part >= Part::Teaches || (m_Part == Part::Helps && m_Time > 5.0f))
			m_ChildMind.Update(dt);
		child.Update(dt);
	}
}

// Her small arms: one strokes its back, and the other one takes its hand.
void Finale::LayHands(float dt)
{
	(void)dt;
	if (m_Part < Part::Presses)
		return;
	ChildBody& child = m_Birth.Child;
	auto& stroking = m_Mother->Arm("Cradle.A");
	auto& holding = m_Mother->Arm("Cradle.B");
	m_Mind->HoldsBelly = false;
	if (m_Part < Part::Born)
	{
		// They carry it down, one hand on each side.
		const glm::vec3 ahead = m_Mother->GetForward(), bag = m_Birth.GetPlace();
		stroking.TargetUUID = holding.TargetUUID = 0;
		stroking.Mode = holding.Mode = ArmMode::Holds;
		stroking.Target = bag + ahead * m_Birth.GetWidth() + glm::vec3(0.0f, 0.25f, 0.0f);
		stroking.TargetNormal = ahead;
		holding.Target = bag - ahead * m_Birth.GetWidth() - glm::vec3(0.0f, 0.15f, 0.0f);
		holding.TargetNormal = -ahead;
		return;
	}
	const glm::vec3 place = child.GetPlace(), ahead = child.GetForward();
	stroking.TargetUUID = 0;
	stroking.Mode = m_Part <= Part::Teaches ? ArmMode::Reaches : ArmMode::Rests;
	stroking.Target = place - ahead * (0.25f * std::sin(m_Time * 1.1f)) + glm::vec3(0.0f, 0.45f, 0.0f);
	stroking.TargetNormal = glm::vec3(0.0f, 1.0f, 0.0f);
	// It has one arm that it always holds up. As if it had known. It stretches it now, up to her and a little to her side.
	auto& raised = child.Arm("Hold");
	const glm::vec3 right(-ahead.z, 0.0f, ahead.x);
	raised.Mode = m_Part < Part::Helps ? ArmMode::Rests : m_Part < Part::Notices ? ArmMode::Reaches : ArmMode::Feels;
	raised.Target = place + glm::vec3(0.0f, 2.75f * child.GetSize(), 0.0f) + (right * 0.35f + ahead * 0.15f) * child.GetSize();
	raised.Restless = 0.35f;
	const bool holds = m_Part == Part::Teaches || m_Part == Part::Walks || (m_Part == Part::Helps && m_Time > 9.0f);
	holding.Mode = holds ? ArmMode::Holds : m_Part < Part::Notices ? ArmMode::Reaches : ArmMode::Rests;
	holding.TargetNormal = glm::vec3(0.0f);
	if (holds)
	{
		holding.TargetUUID = child.Bone("Hold.Hand").GetUUID();
		holding.Target = glm::vec3(0.0f);
		holding.Grip = 0.7f;
	}
	else
	{
		holding.TargetUUID = 0;
		holding.Target = place + glm::vec3(0.0f, 0.9f, 0.0f);
		holding.Grip = 0.0f;
	}
}

void Finale::Follow(float dt)
{
	if (!m_IsRunning)
		return;
	m_Birth.Update(dt);
	if (m_Part > Part::Born)
		m_ChildVoice.Update(dt, m_ChildMind);
}
