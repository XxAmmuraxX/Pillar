#include "MotherMind.h"

#include "Pillar/Utils/Random.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

const char* GetName(MotherMode mode)
{
	static const char* names[] = { "rests", "walks", "crawls", "investigates", "climbs", "hunts", "gives birth" };
	return names[static_cast<size_t>(mode)];
}

const MotherMind::Gait& MotherMind::GetGait(MotherMode mode)
{
	static const std::array<Gait, 7> gaits{ {
		// Height speed step  lift  firm  turn  breaths depth still
		{ 0.46f, 0.0f, 1.20f, 0.05f, 0.7f, 0.20f, 5.0f, 1.25f, 1.0f },
		{ 0.88f, 1.8f, 1.05f, 0.13f, 0.9f, 0.30f, 8.0f, 1.00f, 1.0f },
		{ 0.50f, 1.3f, 1.10f, 0.08f, 0.9f, 0.25f, 7.0f, 0.80f, 1.0f },
		{ 0.80f, 1.2f, 1.05f, 0.12f, 0.8f, 0.30f, 5.0f, 0.60f, 1.0f },
		{ 0.85f, 1.3f, 1.25f, 0.16f, 0.8f, 0.25f, 12.0f, 1.40f, 1.0f },
		{ 0.62f, 7.0f, 0.46f, 0.11f, 1.7f, 0.95f, 26.0f, 2.00f, 0.55f },
		{ 0.90f, 0.0f, 1.20f, 0.12f, 0.7f, 0.20f, 9.0f, 1.90f, 1.0f },
	} };
	return gaits[static_cast<size_t>(mode)];
}

void MotherMind::Wake(Stage& stage, MotherBody& body)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Now = GetGait(m_Mode);
	LookAhead();
}

void MotherMind::Stand()
{
	m_Goal.reset();
	m_IsThere = true;
}

void MotherMind::GoTo(const glm::vec3& place, const glm::vec3& facing)
{
	if (!m_Goal || glm::distance(*m_Goal, place) > 0.5f)
		m_IsThere = false;
	m_Goal = place;
	m_Facing = facing;
}

void MotherMind::LookAhead()
{
	m_Eyes = Eyes::Ahead;
	m_Close.reset();
	m_CloseTime = 0.0f;
}

void MotherMind::LookAt(const glm::vec3& place, float reach, float distance, float roll)
{
	m_Eyes = Eyes::Place;
	m_Close.reset();
	m_CloseTime = 0.0f;
	m_Place = place;
	m_Reach = reach;
	m_Distance = distance;
	m_Roll = roll;
}

void MotherMind::PoseHead(const glm::vec3& head, const glm::vec3& target, float roll)
{
	LookAt(target, 1.0f, 0.0f, roll);
	m_Eyes = Eyes::Posed;
	m_HeadPlace = head;
}

void MotherMind::LookInto(const Window& window)
{
	m_Eyes = Eyes::Close;
	m_Close = Closeup{ window, 2.6f, false };
	m_CloseTime = m_TapTime = 0.0f;
	ComeClose();
}

void MotherMind::LookClosely(const glm::vec3& eyes, float distance)
{
	if (!m_Close || !m_Close->IsSomebody)
	{
		glm::vec3 way = m_Body->GetPlace() - eyes;
		way.y = 0.0f;
		m_Eyes = Eyes::Close;
		m_Close = Closeup{ { eyes, glm::normalize(way) }, distance, true };
		m_CloseTime = m_TapTime = 0.0f;
		ComeClose();
	}
	// She only follows with her head, until they get too far away for that.
	else if (glm::distance(eyes, m_Goal.value_or(eyes)) > distance + 14.0f || glm::distance(eyes, m_Goal.value_or(eyes)) < distance + 5.0f)
	{
		m_Close.reset();
		return;
	}
	m_Close->At.Place = eyes;
	m_Close->Distance = distance;
}

// Where she has to stand: the root of her neck is 5 metres ahead of the middle of her body, and her neck is bent then.
void MotherMind::ComeClose()
{
	const Window& at = m_Close->At;
	const glm::vec3 out = glm::normalize(glm::vec3(at.Normal.x, 0.0f, at.Normal.z));
	const glm::vec3 right = glm::cross(-out, glm::vec3(0.0f, 1.0f, 0.0f));
	GoTo(at.Place + out * (9.2f + m_Close->Distance - 0.2f * std::abs(at.Aside)) + right * at.Aside, -out);
}

void MotherMind::Update(float dt)
{
	if (!m_Body || !m_Body->Walker)
		return;
	UpdateGait(dt);
	UpdateWay(dt);
	UpdateEyes(dt);
	UpdateHands(dt);
}

float MotherMind::FindClearHeight() const
{
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	float highest = -100.0f, feet = 0.0f;
	// Her belly is widest a little behind her middle.
	for (const float along : { -2.5f, 0.0f, 2.5f })
		for (const float aside : { -2.2f, 0.0f, 2.2f })
			for (const float soon : { 0.0f, 1.6f, 3.2f }) // Seconds
			{
				const glm::vec3 at = place + ahead * along + right * aside + m_Course * soon;
				if (const auto hit = m_Stage->Physics.Raycast(glm::vec3(at.x, place.y + 8.0f, at.z), glm::vec3(at.x, -1.0f, at.z), Stage::GroundBit))
					highest = std::max(highest, hit.Point.y);
			}
	for (const Entity& sole : m_Body->Soles)
		feet += m_Stage->Creatures.GetFootPosition(sole).y;
	return highest - feet / static_cast<float>(m_Body->Soles.size());
}

void MotherMind::UpdateGait(float dt)
{
	const Gait& want = GetGait(m_Mode);
	// She gets faster at once, and calms down slowly.
	const bool hurries = want.Speed > m_Now.Speed + 0.5f;
	const float share = 1.0f - std::exp(-dt * (hurries ? 3.5f : 0.9f));
	const auto blend = [&](float Gait::* value) { m_Now.*value += (want.*value - m_Now.*value) * share; };
	for (float Gait::* value : { &Gait::Height, &Gait::Speed, &Gait::StepTime, &Gait::StepHeight, &Gait::Firmness, &Gait::Turn, &Gait::Breaths, &Gait::Depth, &Gait::Stillness })
		blend(value);

	auto& walk = m_Body->Walk();
	float height = m_Now.Height;
	if (m_Close) // Low enough for her neck to get there. Its root is 14 metres up when she stands.
		height = std::clamp((m_Close->At.Place.y + 5.6f) / 14.0f, 0.5f, height);
	// Up in good time, and never with her belly in a roof
	const float clear = (FindClearHeight() + MotherBody::BellyDepth + (m_Mode == MotherMode::Rest ? -0.25f : 0.35f)) / MotherBody::BuiltHeight;
	height = std::clamp(std::max(height, clear), 0.4f, 1.22f);
	walk.Height += (height - walk.Height) * (1.0f - std::exp(-dt * (height > walk.Height ? 1.6f : 0.9f)));
	walk.StepTime = m_Now.StepTime;
	walk.StepHeight = m_Now.StepHeight;
	walk.Firmness = m_Now.Firmness;
	m_Body->SetGiantSteps(m_Now.StepTime * 1.55f, m_Now.StepHeight * 0.75f);
	m_Body->BreathsPerMinute = m_Now.Breaths;
	m_Body->BreathDepth = m_Now.Depth;
	m_Body->Neck().Stillness = m_Now.Stillness;
}

void MotherMind::UpdateWay(float dt)
{
	const glm::vec3 place = m_Body->GetPlace();
	float speed = 0.0f;
	m_Course = m_Body->Walk().Move;
	if (m_Goal)
	{
		glm::vec3 way = *m_Goal - place;
		way.y = 0.0f;
		const float distance = glm::length(way);
		const float close = m_IsThere ? 1.6f : 0.5f;
		if (distance > close)
		{
			m_IsThere = false;
			// Slower towards the end, and sideways or backwards if it is only a few steps
			speed = std::min(m_Now.Speed * SpeedShare, 0.35f + distance * 0.45f);
			m_Speed += (speed - m_Speed) * (1.0f - std::exp(-dt * 2.0f));
			if (distance < 7.0f && glm::length(m_Facing) > 0.5f)
			{
				m_Body->TurnTo(m_Facing, m_Now.Turn);
				m_Body->Walk().Move = way / distance * m_Speed;
			}
			else
				m_Body->Steer(way, m_Speed, m_Now.Turn);
			return;
		}
		m_IsThere = true;
	}
	m_Speed *= std::exp(-dt * 2.0f);
	if (glm::length(m_Facing) > 0.5f)
		m_Body->TurnTo(m_Facing, m_Now.Turn);
	else
		m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
}

void MotherMind::UpdateEyes(float dt)
{
	auto& neck = m_Body->Neck();
	neck.LookAtUUID = 0;
	neck.LookFrom = glm::vec3(0.0f);
	neck.GlideTime = m_Mode == MotherMode::Hunt ? 0.45f : 0.0f;
	const float follow = 1.0f - std::exp(-dt * 0.9f);

	if (m_Eyes == Eyes::Ahead)
	{
		// Now and then she looks at something beside the road, for a few seconds.
		m_GlanceTime -= dt;
		if (m_GlanceTime < 0.0f)
		{
			if (m_Glance)
				m_Glance.reset();
			else
			{
				const glm::vec3 ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
				m_Glance = m_Body->GetPlace() + ahead * Random::Float(12.0f, 26.0f) + right * (Random::Float(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f) * Random::Float(8.0f, 16.0f);
				m_Glance->y = Random::Float(1.0f, 7.0f);
			}
			m_GlanceTime = m_Glance ? Random::Float(3.0f, 6.0f) : Random::Float(4.0f, 9.0f);
		}
		neck.Looks = m_Glance.has_value();
		if (m_Glance)
			neck.LookAt = *m_Glance;
		neck.Reach += (0.0f - neck.Reach) * follow;
		neck.Roll += (0.0f - neck.Roll) * follow;
		neck.Distance = 0.0f;
		return;
	}

	neck.Looks = true;
	if (m_Eyes == Eyes::Place)
	{
		neck.LookAt = m_Place;
		neck.Reach = m_Reach;
		neck.Distance = m_Distance;
		neck.Roll += (m_Roll - neck.Roll) * follow;
		return;
	}

	if (m_Eyes == Eyes::Posed)
	{
		neck.LookAt = m_Place;
		neck.LookFrom = m_HeadPlace - m_Place;
		neck.Distance = glm::length(neck.LookFrom);
		neck.Reach = 1.0f;
		neck.Roll += (m_Roll - neck.Roll) * follow;
		return;
	}

	// Something close. From far away she only looks. When she stands in front of it, her head comes down to it.
	const Window& at = m_Close->At;
	const float turned = Smooth((m_CloseTime - TurnsAfter) / 5.0f); // A long look, and then slowly upside down
	neck.LookAt = at.Place;
	// She keeps her chin above the ground, and has to have room for her neck below it when she hangs upside down.
	const float above = std::clamp(glm::mix(1.6f, 3.0f, turned) - at.Place.y, m_Close->IsSomebody ? 0.24f * m_Close->Distance : 0.0f, 0.8f * m_Close->Distance);
	neck.LookFrom = glm::normalize(at.Normal) * std::sqrt(m_Close->Distance * m_Close->Distance - above * above) + glm::vec3(0.0f, above, 0.0f);
	neck.Distance = m_Close->Distance;
	neck.Reach = m_IsThere ? 1.0f : 0.0f;
	if (m_IsThere && (m_CloseTime > 0.0f || m_Stage->Bodies.GetNeck(m_Body->Head).HasArrived))
		m_CloseTime += dt;
	neck.Roll = glm::pi<float>() * 0.96f * turned;
}

void MotherMind::UpdateHands(float dt)
{
	m_Tapped.reset();
	m_Body->HoldBelly(HoldsBelly && m_Mode != MotherMode::Hunt);
	auto& feeler = m_Body->Arm("Feeler");
	auto& eave = m_Body->Arm("Eave");
	const float restless = m_Mode == MotherMode::Hunt ? 2.2f : m_Mode == MotherMode::Rest ? 0.25f : 1.0f;
	for (const std::string& name : MotherBody::GetArmNames())
		if (name.rfind("Cradle", 0) != 0)
			m_Body->Arm(name).Restless = restless;

	if (!m_Close || !m_IsThere)
	{
		feeler.Mode = eave.Mode = ArmMode::Feels;
		return;
	}
	const Window& at = m_Close->At;
	const glm::vec3 out = glm::normalize(at.Normal), side = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out));
	eave.Mode = glm::length(at.Roof) > 0.0f ? ArmMode::Holds : ArmMode::Feels;
	eave.Target = at.Roof;
	eave.TargetNormal = glm::vec3(0.0f);
	feeler.Mode = ArmMode::Reaches;
	feeler.TargetNormal = glm::vec3(0.0f);
	if (m_Close->IsSomebody)
	{
		// Her fingers come close to a cheek, and stop just before they touch it.
		const float shy = 0.55f + 1.1f * (1.0f - Smooth(m_CloseTime / 6.0f)) + 0.08f * std::sin(m_CloseTime * 0.9f);
		feeler.Target = at.Place + side * shy + out * (0.35f + 0.6f * shy) - glm::vec3(0.0f, 0.18f, 0.0f);
		return;
	}
	// Her finger taps on the pane, here and there.
	if (m_CloseTime > 0.0f && m_TapTime >= 0.12f && m_TapTime - dt < 0.12f) // Now it gets there.
		m_Tapped = at.Place + m_Tap;
	m_TapTime -= dt;
	if (m_TapTime < 0.0f)
	{
		m_TapTime = Random::Float(0.9f, 3.2f);
		m_Tap = side * Random::Float(-0.55f, 0.55f) + glm::vec3(0.0f, Random::Float(-0.6f, 0.6f), 0.0f);
	}
	const float tap = m_TapTime < 0.35f ? 0.0f : 0.22f;
	feeler.Target = at.Place + m_Tap + out * tap;
}
