#include "MotherMind.h"

#include "Pillar/Logger.h"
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
		// Height spread speed step  lift  firm  turn  breaths depth still heft
		{ 0.40f, 0.55f, 0.0f, 1.20f, 0.06f, 0.7f, 0.20f, 4.5f, 1.60f, 1.0f, 0.0f },
		{ 0.88f, 1.00f, 1.8f, 1.05f, 0.13f, 0.9f, 0.30f, 8.0f, 1.00f, 1.0f, 1.0f },
		{ 0.50f, 1.12f, 1.3f, 1.10f, 0.08f, 0.9f, 0.25f, 7.0f, 0.80f, 1.0f, 1.0f },
		{ 0.80f, 1.08f, 1.2f, 1.05f, 0.12f, 0.8f, 0.30f, 5.0f, 0.60f, 1.0f, 0.6f },
		{ 0.85f, 1.00f, 1.3f, 1.25f, 0.16f, 0.8f, 0.25f, 12.0f, 1.40f, 1.0f, 0.5f },
		{ 0.62f, 1.10f, 7.0f, 0.46f, 0.11f, 1.7f, 0.95f, 26.0f, 2.00f, 0.55f, 1.0f },
		{ 0.90f, 1.12f, 0.0f, 1.20f, 0.12f, 0.7f, 0.20f, 9.0f, 1.90f, 1.0f, 0.0f },
	} };
	return gaits[static_cast<size_t>(mode)];
}

void MotherMind::Wake(Stage& stage, MotherBody& body)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Anchors.Wake(stage, body);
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
	m_Reaching.reset();
	m_Eyes = Eyes::Ahead;
	m_Close.reset();
	m_CloseTime = 0.0f;
}

void MotherMind::LookAt(const glm::vec3& place, float reach, float distance, float roll)
{
	m_Reaching.reset();
	m_Eyes = Eyes::Place;
	m_Close.reset();
	m_CloseTime = 0.0f;
	m_Place = place;
	m_Reach = reach;
	m_Distance = distance;
	m_Roll = roll;
}

void MotherMind::PoseEyes(const glm::vec3& eyes, const glm::vec3& target, float roll)
{
	LookAt(target, 1.0f, 0.0f, roll);
	m_Eyes = Eyes::Posed;
	m_PosedEyes = eyes;
}

void MotherMind::LookInto(const Window& window)
{
	m_Reaching.reset();
	m_Through.reset();
	m_Eyes = Eyes::Close;
	m_Close = Closeup{ window, 2.6f, false };
	m_CloseTime = m_TapTime = 0.0f;
	ComeClose();
}

void MotherMind::ReachInto(const Window& window, const glm::vec2& size, const glm::vec3& place)
{
	const glm::vec3 out = glm::normalize(glm::vec3(window.Normal.x, 0.0f, window.Normal.z)), side = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out);
	// Her head is above the window meanwhile, tilted, and listens.
	const float sways = 0.35f * std::sin(m_ModeTime * 0.7f);
	PoseEyes(window.Place + out * 2.8f + side * (2.2f + sways) + glm::vec3(0.0f, 2.7f, 0.0f), window.Place - out * 0.5f, 0.5f);
	m_Reaching = ReachingIn{ window, size, place };
	// She comes closer the further her hand goes in, so that her arm is nearly straight and fits through.
	const float shoulder = m_Body->Root.GetScene()->GetWorldPosition(m_Body->Bone("Feeler.Upper")).y, high = shoulder - place.y;
	const float deep = std::max(glm::dot(window.Place - place, out), 0.0f);
	const float away = std::max(std::sqrt(std::max(6.7f * 6.7f - high * high, 1.0f)) - deep, 1.6f);
	GoTo(window.Place + out * (5.9f + away) + side * 0.6f, -out);
}

glm::vec3 MotherMind::GetReachingHand() const
{
	return m_Body->Root.GetScene()->GetWorldPosition(m_Body->Bone("Feeler.Hand.Middle.2"));
}

void MotherMind::LookClosely(const glm::vec3& eyes, float distance)
{
	m_Reaching.reset();
	if (!m_Close || !m_Close->IsSomebody)
	{
		m_Through.reset();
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
	m_ModeTime += dt;
	if (!std::exchange(m_HangsUp, false)) // She wants something else by now.
	{
		m_Tries.clear();
		m_Best.reset();
		m_HasLooked = false;
	}
	HoldOn();
	UpdateGait(dt);
	ShowWeight(dt);
	UpdateWay(dt);
	UpdateEyes(dt);
	UpdateHands(dt);
	Sleep(dt);
}

void MotherMind::HangUp()
{
	m_HangsUp = true;
	if (m_Mode == MotherMode::Birth)
		return;
	const glm::vec3 place = m_Body->GetPlace();
	SetMode(std::abs(place.x) > 9.0f ? MotherMode::Climb : MotherMode::Walk);
	LookForRoofs();
	if (!m_HasLooked)
		return;
	if (m_Best)
		GoTo(m_Best->At.Middle, m_Best->At.Ahead);
	if (!m_Best || (m_IsThere && glm::dot(m_Body->GetForward(), m_Best->At.Ahead) > 0.98f))
	{
		SetMode(MotherMode::Birth);
		Stand();
	}
}

// One place in every picture, from the nearest to the farthest one. The street runs along Z, and its middle is at 0.
void MotherMind::LookForRoofs()
{
	if (m_HasLooked)
		return;
	const glm::vec3 place = m_Body->GetPlace();
	const float ahead = m_Body->GetForward().z > 0.0f ? 1.0f : -1.0f;
	if (m_Tries.empty() && !m_Best)
	{
		for (float z = -112.0f; z <= 12.0f; z += 2.0f)
		{
			// A few steps back are fine. For more than that she turns around, which takes her a while.
			const float away = (z - place.z) * ahead;
			const bool turns = away < -6.0f;
			m_Tries.push_back({ { { 0.0f, place.y, z }, { 0.0f, 0.0f, turns ? -ahead : ahead } }, std::abs(away) + (turns ? 15.0f : 0.0f) });
		}
		std::sort(m_Tries.begin(), m_Tries.end(), [](const Try& a, const Try& b) { return a.Effort > b.Effort; });
	}
	if (m_Tries.empty() || (m_Best && m_Best->Effort <= m_Tries.back().Effort))
	{
		m_HasLooked = true;
		return;
	}
	Try next = m_Tries.back();
	m_Tries.pop_back();
	const auto hit = m_Stage->Physics.Raycast(next.At.Middle + glm::vec3(0.0f, 20.0f, 0.0f), next.At.Middle - glm::vec3(0.0f, 60.0f, 0.0f), Stage::GroundBit);
	next.At.Middle.y = (hit ? hit.Point.y : 0.0f) + MotherBody::BuiltHeight * m_Body->Walk().Height;
	const size_t limbs = m_Body->Soles.size(), most = limbs - 5; // With fewer than five, she would only kneel down.
	const size_t without = limbs - m_Anchors.CountRoofs(next.At, most);
	next.Effort += 15.0f * static_cast<float>(without);
	if (without <= most && (!m_Best || next.Effort < m_Best->Effort))
		m_Best = next;
}

// Her limbs take hold of the roofs on both sides when she wants to hang, and of the wall before which she stands when she
// looks into a window.
void MotherMind::HoldOn()
{
	const bool looksIn = m_Mode == MotherMode::Investigate && ((m_Close && !m_Close->IsSomebody && m_CloseTime > 0.0f) || m_Reaching);
	if (PullsUp() && (m_Body->Walk().Height > 0.8f || m_ModeTime > 5.0f))
		m_Hangs = false;
	if ((m_Mode == MotherMode::Birth && m_IsThere && m_ModeTime > 0.4f) || m_Hangs)
		m_Anchors.HangBetweenRoofs();
	else if (looksIn)
	{
		const Window& at = m_Reaching ? m_Reaching->At : m_Close->At;
		m_Anchors.LeanOn(at.Place, at.Normal);
	}
	else
		m_Anchors.LetGo();
	m_Anchors.Update();
	if (m_Mode == MotherMode::Birth && m_ModeTime > 1.5f && !m_Anchors.IsLooking() && (m_Anchors.GetWanted() < 5 || m_Anchors.GetHeld() + 1 >= m_Anchors.GetWanted()))
		m_Hangs = true; // If there is nothing to hold on to, she kneels down.
}

// Her head lies on the ground beside her, with a hand on its cheek and shut eyes. From far away nobody would think that
// this is somebody.
void MotherMind::Sleep(float dt)
{
	const float before = m_Sleep;
	const bool sleeps = m_Mode == MotherMode::Rest && m_Eyes == Eyes::Ahead;
	m_Sleep = std::clamp(m_Sleep + (sleeps ? dt / 9.0f : -dt / 2.5f), 0.0f, 1.0f);
	if (before <= 0.0f && m_Sleep <= 0.0f)
		return;
	const float share = Smooth(m_Sleep);
	m_Body->EyesOpen = 1.0f - 0.97f * Smooth(m_Sleep * 1.6f - 0.4f);
	if (!sleeps)
		return;
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x), up(0.0f, 1.0f, 0.0f);
	const float ground = place.y - MotherBody::BuiltHeight * m_Body->Walk().Height;
	auto& neck = m_Body->Neck();
	glm::vec3 eyes = place + ahead * 7.4f + right * 4.0f;
	eyes.y = ground + glm::mix(5.0f, 1.7f, share);
	m_Body->PlaceEyes(eyes, place + right * 9.0f + ahead * 1.0f - up * (place.y - ground - 1.0f), 0.5f * share);
	neck.Reach = share;
	// Both long arms are folded as well.
	auto& feeler = m_Body->Arm("Feeler");
	feeler.Mode = ArmMode::Reaches;
	feeler.TargetNormal = glm::vec3(0.0f);
	feeler.Target = eyes + right * 1.2f - up * 0.4f + ahead * 0.6f;
	auto& eave = m_Body->Arm("Eave");
	eave.Mode = ArmMode::Reaches;
	eave.TargetNormal = glm::vec3(0.0f);
	eave.Target = place + up * 2.6f + ahead * 1.5f - right * 1.2f;
}

void MotherMind::UpdateGait(float dt)
{
	const Gait& want = GetGait(m_Mode);
	// She gets faster at once, and calms down slowly.
	const bool hurries = want.Speed > m_Now.Speed + 0.5f;
	const float share = 1.0f - std::exp(-dt * (hurries ? 3.5f : 0.9f));
	const auto blend = [&](float Gait::* value) { m_Now.*value += (want.*value - m_Now.*value) * share; };
	for (float Gait::* value : { &Gait::Height, &Gait::Spread, &Gait::Speed, &Gait::StepTime, &Gait::StepHeight, &Gait::Firmness, &Gait::Turn, &Gait::Breaths, &Gait::Depth, &Gait::Stillness, &Gait::Heft })
		blend(value);

	auto& walk = m_Body->Walk();
	if (m_Body->HasMuscles())
	{
		// Her brain has learned one way to walk, so nothing about it changes.
		m_Body->BreathsPerMinute = m_Now.Breaths;
		m_Body->BreathDepth = m_Now.Depth;
		m_Body->Neck().Stillness = HoldsHeadStill ? m_Now.Stillness : 0.0f;
		return;
	}
	float height = m_Now.Height;
	if (m_Mode == MotherMode::Birth)
		height = m_Hangs ? glm::mix(0.66f, 0.47f, Lowers) - 0.05f * Strains : 0.88f;
	if (m_Close) // Low enough for her neck to get there. Its root is 14 metres up when she stands.
	{
		// Upside down, her neck has to come up from below.
		const float bends = m_Close->IsSomebody ? 0.0f : 1.8f * Smooth((m_CloseTime - TurnsAfter) / TurnTime);
		height = std::clamp((m_Close->At.Place.y + 5.6f - bends) / 14.0f, 0.5f, height);
	}
	else if (m_Reaching)
		height = std::clamp((m_Reaching->At.Place.y + 3.4f) / 14.0f, 0.48f, height);
	if (PullsUp())
		height = 0.88f;
	// She keeps her belly out of roofs by herself. Only when she rests does she lay it down on one.
	walk.Clearance = MotherBody::BellyDepth - (m_Mode == MotherMode::Rest ? 0.6f : 0.0f);
	// Twenty tons don't get up in a second, unless there is something to hunt.
	const float rises = (height - walk.Height) * (1.0f - std::exp(-dt * (height > walk.Height ? 1.6f : 0.9f))), most = dt * (m_Mode == MotherMode::Hunt ? 0.40f : 0.12f);
	walk.Height += std::clamp(rises, -most, most);
	walk.Spread = m_Now.Spread;
	// Up on the roofs, or with her hand in somebody's window, she is careful.
	const float heft = m_Hangs || m_Reaching || (m_Close && m_IsThere) ? 0.0f : Heft * m_Now.Heft;
	walk.Heft += (heft - walk.Heft) * (1.0f - std::exp(-dt * 2.0f));
	if (heft == 0.0f && walk.Heft < 0.01f)
		walk.Heft = 0.0f;
	walk.StepTime = m_Now.StepTime;
	walk.StepHeight = m_Now.StepHeight;
	walk.Firmness = m_Now.Firmness;
	// Heavy as she is, one huge limb waits until the other one carries. So that she is as quick as before, both step a little faster.
	m_Body->SetGiantSteps(m_Now.StepTime * (1.55f - 0.2f * std::min(walk.Heft, 1.0f)), m_Now.StepHeight * 0.75f);
	m_Body->BreathsPerMinute = m_Now.Breaths;
	m_Body->BreathDepth = m_Now.Depth;
	m_Body->Neck().Stillness = HoldsHeadStill ? m_Now.Stillness : 0.0f;
}

void MotherMind::ShowWeight(float dt)
{
	if (m_Body->HasMuscles()) // Her legs hang from it.
		return;
	const glm::vec3 place = m_Body->GetPlace() - m_Stage->Creatures.GetState(m_Body->Walker).Shift, forward = m_Body->GetForward();
	glm::vec2 loads(0.0f), ahead(0.0f);
	for (int i = 0; i < 2 && i < static_cast<int>(m_Body->Soles.size()); ++i)
	{
		loads[i] = m_Stage->Creatures.GetLoad(m_Body->Soles[i]);
		ahead[i] = glm::dot(m_Stage->Creatures.GetFootPosition(m_Body->Soles[i]) - place, forward) - (i == 0 ? 10.3f : -5.3f);
	}
	m_Body->BendBack(loads, ahead, m_Body->Walk().Heft, dt);
}

void MotherMind::UpdateWay(float dt)
{
	const glm::vec3 place = m_Body->GetPlace();
	float speed = 0.0f;
	if (m_Goal && !m_Hangs)
	{
		glm::vec3 way = *m_Goal - place;
		way.y = 0.0f;
		const float distance = glm::length(way);
		const float close = m_Reaching ? 0.3f : m_IsThere ? 1.6f : 0.5f;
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
	// First her head comes forward, and then it keeps up with whoever runs away.
	neck.GlideTime = m_Mode == MotherMode::Hunt ? 1.5f - 1.05f * Smooth(m_ModeTime / 3.0f) : 0.0f;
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
		const float roll = neck.Roll * (1.0f - follow);
		if (m_Glance)
			m_Body->AimEyes(*m_Glance, roll);
		neck.Looks = m_Glance.has_value();
		neck.Reach += (0.0f - neck.Reach) * follow;
		neck.Roll = roll;
		neck.Distance = 0.0f;
		return;
	}

	if (m_Eyes == Eyes::Place)
	{
		m_Body->AimEyes(m_Place, neck.Roll + (m_Roll - neck.Roll) * follow);
		neck.Reach = m_Reach;
		neck.Distance = m_Distance;
		return;
	}

	if (m_Eyes == Eyes::Posed)
	{
		m_Body->PlaceEyes(m_PosedEyes, m_Place, neck.Roll + (m_Roll - neck.Roll) * follow);
		neck.Reach = 1.0f;
		return;
	}

	// Something close. From far away she only looks. When she stands in front of it, her head comes down to it.
	const Window& at = m_Close->At;
	const float turned = Smooth((m_CloseTime - TurnsAfter) / TurnTime); // A long look, and then slowly upside down
	if (!m_Close->IsSomebody)
	{
		LookThrough(dt, turned);
		return;
	}
	// She keeps her chin above the ground, and has to have room for her neck below it when she hangs upside down.
	const float away = m_Close->Distance, ground = m_Body->GetPlace().y - MotherBody::BuiltHeight * m_Body->Walk().Height;
	const float above = std::clamp(ground + glm::mix(1.7f, 2.9f, turned) - at.Place.y, -0.1f * away, 0.8f * away);
	const glm::vec3 eyes = at.Place + glm::normalize(at.Normal) * std::sqrt(away * away - above * above) + glm::vec3(0.0f, above, 0.0f);
	m_Body->PlaceEyes(eyes, at.Place, glm::pi<float>() * 0.96f * turned);
	neck.Reach = m_IsThere ? 1.0f : 0.0f;
	if (m_IsThere && (m_CloseTime > 0.0f || m_Stage->Bodies.GetNeck(m_Body->Head).HasArrived))
		m_CloseTime += dt;
}

// Through a window everything has to fit: she, the opening, and whoever is behind it are on one line.
void MotherMind::LookThrough(float dt, float turned)
{
	const Window& at = m_Close->At;
	const glm::vec3 up(0.0f, 1.0f, 0.0f), out = glm::normalize(glm::vec3(at.Normal.x, 0.0f, at.Normal.z));
	glm::vec3 along = out; // From the window to her eyes
	if (m_Through && glm::dot(at.Place - *m_Through, out) > 0.2f)
		along = glm::normalize(glm::mix(out, glm::normalize(at.Place - *m_Through), 0.85f));
	glm::vec3 eyes = at.Place + along * (glm::mix(1.9f, 1.5f, turned) / std::max(glm::dot(along, out), 0.5f));
	// Her chin stays above the ground, and so does her neck when it hangs down.
	const float ground = m_Body->GetPlace().y - MotherBody::BuiltHeight * m_Body->Walk().Height;
	eyes.y = std::max(eyes.y, ground + glm::mix(1.7f, 3.0f, turned));
	const glm::vec3 target = m_Through.value_or(at.Place - out * 2.0f);
	const float follow = m_CloseTime > 0.0f ? 1.0f - std::exp(-dt * 1.6f) : 1.0f;
	m_EyesAt += (eyes - m_EyesAt) * follow;
	m_LooksAt += (target - m_LooksAt) * follow;

	m_Body->PlaceEyes(m_EyesAt, m_LooksAt, glm::pi<float>() * 0.96f * turned);
	auto& neck = m_Body->Neck();
	neck.Reach = m_IsThere ? 1.0f : 0.0f;
	if (m_IsThere && (m_CloseTime > 0.0f || m_Stage->Bodies.GetNeck(m_Body->Head).HasArrived))
		m_CloseTime += dt;
	if (m_CloseTime > 0.0f)
	{
		neck.Stillness = 0.0f; // This place is as still as it gets, whatever her body does. There is nothing to catch up with.
		if (at.Number >= 0)
			m_Stage->LightFace(at.Place + out * 0.15f - up * 0.8f, m_EyesAt - up * (0.2f - 0.4f * turned));
	}
}

void MotherMind::UpdateHands(float dt)
{
	m_Tapped.reset();
	if (HoldsBelly)
		m_Body->HoldBelly(m_Mode != MotherMode::Hunt);
	auto& feeler = m_Body->Arm("Feeler");
	auto& eave = m_Body->Arm("Eave");
	const float restless = !FeelsAround ? 0.0f : m_Mode == MotherMode::Hunt ? 2.2f : m_Mode == MotherMode::Rest ? 0.25f : 1.0f;
	for (const std::string& name : MotherBody::GetArmNames())
		if (name.rfind("Cradle", 0) != 0)
		{
			auto& arm = m_Body->Arm(name);
			arm.Restless = restless;
			if (name != "Vestige")
				arm.Mode = FeelsAround ? ArmMode::Feels : ArmMode::Rests;
		}

	if (m_Reaching)
	{
		feeler.Mode = ArmMode::Reaches;
		feeler.TargetNormal = glm::vec3(0.0f);
		// Through the opening, and not through the wall beside it
		const glm::vec3 out = glm::normalize(m_Reaching->At.Normal), side = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out), middle = m_Reaching->At.Place;
		const glm::vec3 shoulder = m_Body->Root.GetScene()->GetWorldPosition(m_Body->Bone("Feeler.Upper"));
		const float outside = glm::dot(shoulder - middle, out), inside = glm::dot(m_Reaching->Place - middle, out);
		glm::vec3 target = m_Reaching->Place;
		if (outside > 0.1f && inside < -0.05f)
		{
			const float share = outside / (outside - inside);
			const glm::vec3 off = glm::mix(shoulder, target, share) - middle;
			const float across = std::clamp(glm::dot(off, side), -m_Reaching->Size.x * 0.5f + 0.35f, m_Reaching->Size.x * 0.5f - 0.35f);
			const float up = std::clamp(off.y, -m_Reaching->Size.y * 0.5f + 0.45f, m_Reaching->Size.y * 0.5f - 0.25f);
			target = shoulder + (middle + side * across + glm::vec3(0.0f, up, 0.0f) - shoulder) / share;
		}
		feeler.Target = target;
		return;
	}
	if (!m_Close || !m_IsThere)
		return;
	const Window& at = m_Close->At;
	const glm::vec3 out = glm::normalize(at.Normal), side = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out));
	eave.Mode = glm::length(at.Roof) > 0.0f ? ArmMode::Holds : ArmMode::Feels;
	eave.Target = at.Roof;
	eave.TargetNormal = glm::vec3(0.0f);
	feeler.Mode = ArmMode::Reaches;
	feeler.TargetNormal = glm::vec3(0.0f);
	if (m_Close->IsSomebody)
	{
		// Her palm comes close to a cheek from the side, and never gets in the way of her eyes.
		const float shy = 0.92f + 1.0f * (1.0f - Smooth(m_CloseTime / 6.0f)) + 0.06f * std::sin(m_CloseTime * 0.9f);
		feeler.Target = at.Place + side * shy + out * 0.65f - glm::vec3(0.0f, 0.35f, 0.0f);
		feeler.TargetNormal = side;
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
