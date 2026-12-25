#include "ChildMind.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

const char* GetName(ChildMode mode)
{
	static const char* names[] = { "plays", "stares", "creeps", "flees", "goes somewhere", "tries to stand" };
	return names[static_cast<size_t>(mode)];
}

void ChildMind::Wake(Stage& stage, ChildBody& body, uint32_t seed)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Luck.seed(seed);
	m_Home = m_Goal = body.GetPlace();
	m_LooksAt = m_Home + body.GetForward() * 4.0f;
	m_School = std::make_unique<StandingSchool>(seed);
}

void ChildMind::SetMode(ChildMode mode)
{
	if (mode == m_Mode)
		return;
	m_Mode = mode;
	m_Runs = m_Waits = m_NextLook = 0.0f;
	m_Way.clear();
}

void ChildMind::GoTo(const glm::vec3& place, float speed)
{
	SetMode(ChildMode::Goes);
	if (glm::distance(place, m_GoesTo) > 0.3f)
		m_IsThere = false;
	m_GoesTo = place;
	m_GoesAt = speed;
}

void ChildMind::Push(const glm::vec3& change)
{
	m_Stage->Push(m_Body->Walker, change);
	const glm::vec3 ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	m_Pushed += glm::vec2(glm::dot(change, right), glm::dot(change, ahead)) * 0.09f;
}

bool ChildMind::Follow(const glm::vec3& target, float speed, float turnSpeed, float dt)
{
	const glm::vec3 place = m_Body->GetPlace(), ground = place - glm::vec3(0.0f, 1.3f * m_Body->GetSize(), 0.0f);
	const auto flat = [](const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); };
	glm::vec3 next = target;
	if (m_Ways)
	{
		m_WayAge += dt;
		if (m_Way.empty() || glm::distance(target, m_WayTo) > 0.7f || m_WayAge > 2.5f)
		{
			m_Way = m_Ways->Find(ground, target, 2.5f);
			m_WayTo = target;
			m_WayAge = 0.0f;
			m_Corner = 0;
			if (m_Way.empty()) // There is no way. It goes as close as it gets, such as up to a door that is shut.
			{
				float least = glm::distance(ground, target) - 0.3f;
				std::optional<glm::vec3> closest;
				for (const glm::vec3& there : m_Ways->FindAround(ground, 16.0f))
					if (const float left = glm::distance(there, target); left < least)
						least = left, closest = there;
				m_Way = closest ? m_Ways->Find(ground, *closest, 2.5f) : std::vector<glm::vec3>{ ground };
			}
		}
		while (m_Corner + 1 < m_Way.size() && flat(m_Way[m_Corner], place) < 0.45f)
			++m_Corner;
		if (m_Corner < m_Way.size())
			next = m_Way[m_Corner];
	}
	const bool isLast = !m_Ways || m_Corner + 1 >= m_Way.size();
	const float left = flat(next, place);
	if (isLast && left < 0.4f)
	{
		m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
		return true;
	}
	// When it is stuck, it takes a step aside and thinks again.
	m_StuckFor = glm::distance(place, m_StuckAt) > 0.25f ? 0.0f : m_StuckFor + dt;
	if (m_StuckFor == 0.0f)
		m_StuckAt = place;
	glm::vec3 way = next - place;
	if (m_StuckFor > 0.9f)
	{
		way = glm::vec3(way.z, 0.0f, -way.x) * (std::fmod(m_StuckFor, 2.4f) < 1.2f ? 1.0f : -1.0f) - way * 0.3f;
		m_WayAge = 10.0f;
		if (m_StuckFor > 3.5f)
			m_StuckFor = 0.0f, m_StuckAt = place;
	}
	m_Body->Steer(way, isLast ? std::min(speed, 0.3f + left * 3.0f) : speed, turnSpeed);
	return false;
}

void ChildMind::Update(float dt)
{
	if (!m_Body || !m_Body->Walker)
		return;
	auto& walk = m_Body->Walk();
	const glm::vec3 place = m_Body->GetPlace();
	m_School->Update();
	if (m_Mode != ChildMode::Stands && (m_Part == Part::Rises || m_Part == Part::Balances))
		Next(Part::Falls); // Something else has come up.
	if (m_Part != Part::OnAllFours || m_Mode == ChildMode::Stands)
	{
		TryToStand(dt);
		return;
	}
	switch (m_Mode)
	{
	case ChildMode::Stands:
		break;
	case ChildMode::Plays:
		Play(dt);
		break;
	case ChildMode::Goes:
	{
		const float hurry = std::clamp((m_GoesAt - 0.8f) / 2.6f, 0.0f, 1.0f);
		walk.Height += (0.84f + 0.1f * hurry - walk.Height) * (1.0f - std::exp(-dt * 3.0f));
		walk.StepTime = 0.34f - 0.18f * hurry;
		m_IsThere = Follow(m_GoesTo, m_GoesAt * Energy, 3.5f, dt);
		break;
	}
	case ChildMode::Stares:
		// Its body goes along with its head, but its legs only fold so far.
		walk.Height += ((m_Posture ? std::clamp(0.92f + 0.55f * (m_Posture->EyeHeight / m_Body->GetSize() - 1.38f), 0.55f, 1.12f) : 0.92f) - walk.Height) * (1.0f - std::exp(-dt * 3.0f));
		if (m_Watched && !OnlyHead)
			m_Body->TurnTo(*m_Watched - place, 0.8f);
		else
			m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
		break;
	case ChildMode::Creeps:
		walk.Height += (0.62f - walk.Height) * (1.0f - std::exp(-dt * 2.0f));
		walk.StepTime = 0.42f;
		if (m_Watched && glm::distance(glm::vec2(m_Watched->x, m_Watched->z), glm::vec2(place.x, place.z)) > 2.2f)
			Follow(*m_Watched - glm::vec3(0.0f, 1.2f, 0.0f), 0.7f * Energy, 1.4f, dt);
		else
			m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
		break;
	case ChildMode::Flees:
		walk.Height += (0.85f - walk.Height) * (1.0f - std::exp(-dt * 5.0f));
		walk.StepTime = 0.13f;
		if (m_Ways && (m_Way.empty() || m_IsThere))
		{
			// The place that is farthest away from whoever it was
			const glm::vec3 from = m_Watched.value_or(m_Home);
			float farthest = -1.0f;
			for (const glm::vec3& there : m_Ways->FindAround(place - glm::vec3(0.0f, 1.3f * m_Body->GetSize(), 0.0f), 14.0f))
				if (const float away = glm::distance(there, from) * Pick(0.8f, 1.2f); away > farthest)
					farthest = away, m_GoesTo = there;
			m_IsThere = farthest < 0.0f;
		}
		if (m_Ways)
			m_IsThere = Follow(m_GoesTo, 4.6f * Energy, 5.0f, dt);
		else
		{
			glm::vec3 away = place - m_Watched.value_or(m_Home), back = m_Home - place;
			away.y = back.y = 0.0f;
			away /= std::max(glm::length(away), 0.01f);
			if (const float far = glm::length(back); far > 1.5f * m_Radius) // It doesn't leave the street, but turns back in a wide bow.
				away += back / far * (2.5f * (far / m_Radius - 1.5f));
			m_Body->Steer(away, 4.6f * Energy, 5.0f);
		}
		break;
	}
	MakeRoom();
	if (m_Jerk > 0.0f) // Everything goes up at once, and comes down again.
	{
		walk.Height += m_Jerk * 0.22f;
		m_Jerk = std::max(m_Jerk - dt * 6.0f, 0.0f);
	}
	UpdateHead(dt);
	if (IsHolding())
		HoldHead(dt);
	else
	{
		auto& neck = m_Body->Neck();
		neck.LookFrom = glm::vec3(0.0f);
		neck.Distance = 0.0f;
		m_HeldAt.reset();
	}
}

// Nobody likes somebody else's head in their own.
void ChildMind::MakeRoom()
{
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	for (const ChildBody* other : Others)
	{
		if (!other->Walker)
			continue;
		glm::vec3 away = place - other->GetPlace();
		if (std::abs(away.y) > 2.0f)
			continue;
		away.y = 0.0f;
		const float room = 0.75f * (m_Body->GetSize() + other->GetSize()), distance = glm::length(away);
		if (distance >= room)
			continue;
		// Rather to a side than back
		const float side = glm::dot(away, right) >= 0.0f ? 1.0f : -1.0f;
		away = glm::normalize(away / std::max(distance, 0.01f) + right * (side * 0.8f));
		m_Body->Walk().Move += away * std::min((room - distance) * 2.5f, 0.9f);
	}
}

// Its eyes are exactly as high as yours. That is what makes it so unpleasant.
void ChildMind::HoldHead(float dt)
{
	auto& neck = m_Body->Neck();
	const float size = m_Body->GetSize();
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward();
	glm::vec3 eyes = place + ahead * (1.7f * size);
	const auto ground = m_Stage->Physics.Raycast(eyes, eyes - glm::vec3(0.0f, 4.0f, 0.0f), Stage::GroundBit);
	eyes.y = (ground ? ground.Point.y : place.y - 1.6f * size) + std::max(m_Posture->EyeHeight, 0.42f * size);
	// The neck is asked for the top of the head. The eyes are below that, and a little in front of it.
	const glm::vec3 top = eyes + glm::vec3(0.0f, 0.39f * size, 0.0f) - ahead * (0.13f * size);
	if (!m_HeldAt)
		m_HeldAt = m_Body->Root.GetScene()->GetWorldPosition(m_Body->Head);
	// Up and down with you, slowly and thoroughly. To the sides it stays where it is, until its body has gone on.
	const glm::vec3 off = top - *m_HeldAt;
	const float aside = glm::length(glm::vec2(off.x, off.z));
	m_Shifts = aside > (m_Shifts ? 0.05f : 0.28f) * size;
	const float follow = 1.0f - std::exp(-dt * 4.0f);
	*m_HeldAt += glm::vec3(m_Shifts ? off.x : 0.0f, off.y, m_Shifts ? off.z : 0.0f) * follow;
	neck.LookFrom = *m_HeldAt - *m_Watched;
	neck.Distance = glm::length(neck.LookFrom);
	neck.Reach += (1.0f - neck.Reach) * (1.0f - std::exp(-dt * 5.0f));
	neck.Roll += (m_Posture->Tilt + 0.3f * m_Tilt - neck.Roll) * follow;
	neck.Stillness = 0.0f; // It is exactly there in every picture.
	neck.GlideTime = 0.0f;
}

void ChildMind::TryToStand(float dt)
{
	auto& walk = m_Body->Walk();
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	m_PartTime += dt;
	if (m_Watched)
		m_Body->TurnTo(*m_Watched - place, 0.5f);
	else
		m_Body->Steer(glm::vec3(0.0f), 0.0f, 0.0f);
	walk.StepTime = 0.22f;
	const auto lower = [&](float height, float quickly) { walk.Height += (height - walk.Height) * (1.0f - std::exp(-dt * quickly)); };
	switch (m_Part)
	{
	case Part::OnAllFours: // Down first, and then up with a swing
		lower(0.78f, 3.0f);
		if (m_PartTime > 1.1f)
		{
			m_Standing = Standing();
			m_Standing.LeanSpeed = glm::vec2(Pick(-0.10f, 0.10f), Pick(-0.05f, 0.15f));
			m_Balance.Reset();
			m_Balance.Use(m_School->GetReport().Brain);
			++m_Tries.Count;
			m_Tries.Now = 0.0f;
			Next(Part::Rises);
		}
		break;
	case Part::Rises:
	case Part::Balances:
		lower(1.06f, 4.0f);
		m_Upright = std::min(m_Upright + dt / 0.9f, 1.0f);
		// Its own breath and its heart are enough to push it a little.
		glm::vec2 push = glm::vec2(Pick(-1.0f, 1.0f), Pick(-1.0f, 1.0f)) * 0.012f;
		push += m_Pushed;
		if (IsHeld) // The hand pulls it back, the more it leans.
			push -= (m_Standing.Lean * 14.0f + m_Standing.LeanSpeed * 2.5f) * dt;
		m_Balance.Update(m_Standing, push, dt);
		m_Tries.Now += dt;
		m_Tries.Longest = std::max(m_Tries.Longest, m_Tries.Now);
		if (m_Part == Part::Rises && m_Upright >= 1.0f)
			Next(Part::Balances);
		if (m_Standing.HasFallen())
		{
			Next(Part::Falls);
			m_School->Practise(10); // It thinks about what went wrong.
		}
		break;
	case Part::Falls:
		lower(0.66f, 9.0f);
		m_Upright = std::max(m_Upright - dt / 0.38f, 0.0f);
		m_Standing.Lean *= 1.0f + dt * 0.8f;
		if (m_Upright <= 0.0f)
			Next(Part::Sits);
		break;
	case Part::Sits: // It has to get over that first.
		lower(0.70f, 2.0f);
		if (m_PartTime > 1.6f)
			Next(Part::OnAllFours);
		break;
	}
	m_Pushed = glm::vec2(0.0f);
	const float share = Smooth(m_Upright);
	m_Body->Straighten(share, m_Standing.Lean, m_Standing.Hips);
	Row(share);

	// Upright, it unrolls its neck. It stops below the ceiling.
	auto& neck = m_Body->Neck();
	const float size = m_Body->GetSize();
	const glm::vec3 root = m_Body->Root.GetScene()->GetWorldPosition(m_Body->Bone("Neck.01"));
	float top = 1.55f * size;
	if (const auto ceiling = m_Stage->Physics.Raycast(root, root + glm::vec3(0.0f, top + 0.6f * size, 0.0f), Stage::GroundBit))
		top = std::max(ceiling.Distance - 0.6f * size, 0.2f);
	const glm::vec3 eyes = root + glm::vec3(0.0f, top, 0.0f) + ahead * (0.55f * size) + right * (m_Standing.Head.x * 0.35f * size) + ahead * (m_Standing.Head.y * 0.25f * size);
	const glm::vec3 looks = m_Watched.value_or(place + ahead * 5.0f + glm::vec3(0.0f, 1.0f, 0.0f));
	neck.Looks = true;
	neck.LookAt = looks;
	neck.LookFrom = eyes - looks;
	neck.Distance = glm::length(eyes - looks);
	neck.Reach = share;
	neck.Stillness = 1.0f - 0.7f * share;
	neck.GlideTime = 0.0f;
	neck.Roll += (m_Standing.Head.x * 0.9f * share - neck.Roll) * (1.0f - std::exp(-dt * 8.0f));
	if (m_Part == Part::Sits || m_Part == Part::OnAllFours)
	{
		neck.LookFrom = glm::vec3(0.0f);
		neck.Distance = 0.0f;
	}
}

// Like somebody on a rope: both arms out, and up or down with whatever it does about falling. If it can lean on a wall,
// it does. As soon as it falls, both hands are legs again and catch it.
void ChildMind::Row(float share)
{
	const bool isUp = share > 0.25f && (m_Part == Part::Rises || m_Part == Part::Balances);
	const float size = m_Body->GetSize();
	const glm::vec3 up(0.0f, 1.0f, 0.0f), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	for (const float side : { -1.0f, 1.0f })
	{
		if (!isUp)
		{
			m_Body->Lift(side < 0.0f, {});
			continue;
		}
		const glm::vec3 shoulder = m_Body->Root.GetScene()->GetWorldPosition(m_Body->Bone(side < 0.0f ? "Arm.L.Upper" : "Arm.R.Upper"));
		// Both arms are one rod that it turns to one side or the other.
		const float turned = m_Standing.Arms.x * 0.9f, swings = m_Standing.Arms.y * 0.8f;
		glm::vec3 way = right * (side * std::cos(turned)) - up * (side * std::sin(turned)) + ahead * (0.30f + swings) + up * 0.18f;
		way = glm::normalize(way) * (1.75f * size * Smooth(share));
		if (const auto wall = m_Stage->Physics.Raycast(shoulder, shoulder + way * 1.05f, Stage::GroundBit | HouseBody::DoorBit))
			way = wall.Point - shoulder;
		m_Body->Lift(side < 0.0f, shoulder + way);
	}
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
		if (m_Ways)
			m_IsThere = Follow(m_Goal, m_Speed, 4.5f * Energy, dt);
		else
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
	std::vector<glm::vec3> around;
	if (m_Ways)
		around = m_Ways->FindAround(place - glm::vec3(0.0f, 1.3f * m_Body->GetSize(), 0.0f), 7.0f);
	for (int tries = 0; tries < 8; ++tries)
	{
		if (!around.empty())
		{
			m_Goal = around[std::min(static_cast<size_t>(Pick(0.0f, static_cast<float>(around.size()))), around.size() - 1)];
			if (glm::distance(m_Goal, m_Home) < m_Radius && glm::distance(m_Goal, place) > 1.2f)
				break;
			continue;
		}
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
	if (IsHolding()) // Then the rest is up to HoldHead.
		return;
	neck.Roll += (glm::mix(m_Tilt, -m_Swing.x * 1.5f, m_Loose) - neck.Roll) * follow;
	neck.Stillness = 1.0f - 0.85f * m_Loose;
	neck.GlideTime = runs ? 0.0f : 0.16f / Energy;
	neck.Reach += ((m_Mode == ChildMode::Creeps ? 0.35f : 0.0f) - neck.Reach) * (1.0f - std::exp(-dt * 2.0f));
}
