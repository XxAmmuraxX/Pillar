#include "Anchors.h"

#include <algorithm>
#include <cmath>

using namespace Pillar;

void Anchors::HangBetweenRoofs()
{
	if (m_What == What::Roofs)
		return;
	LetGo();
	m_What = What::Roofs;
}

void Anchors::LeanOn(const glm::vec3& place, const glm::vec3& normal)
{
	if (m_What == What::Wall && glm::distance(m_Wall.At, place) < 0.5f)
		return;
	LetGo();
	m_What = What::Wall;
	m_Wall = { place, glm::normalize(glm::vec3(normal.x, 0.0f, normal.z)) };
}

void Anchors::LetGo()
{
	if (m_What == What::Nothing)
		return;
	for (Entity sole : m_Body->Soles)
		sole.GetComponent<LegComponent>().Holds = false;
	m_Places.clear();
	m_Next = 0;
	m_What = What::Nothing;
}

size_t Anchors::GetHeld() const
{
	return std::count_if(m_Body->Soles.begin(), m_Body->Soles.end(), [this](const Entity& sole) { return m_Stage->Creatures.IsHolding(sole); });
}

void Anchors::Update()
{
	if (!IsLooking())
		return;
	Entity sole = m_Body->Soles[m_Next];
	if (const auto found = m_What == What::Roofs ? FindRoof(sole) : FindWall(m_Next))
	{
		auto& leg = sole.GetComponent<LegComponent>();
		leg.Holds = true;
		leg.HoldPlace = found->At;
		leg.HoldNormal = found->Normal;
		m_Places.push_back(found->At);
	}
	++m_Next;
}

// The nearest one beside the foot, a little further in than its edge
std::optional<Anchors::Place> Anchors::FindRoof(Entity sole) const
{
	const glm::vec3 middle = m_Body->GetPlace(), ahead = m_Body->GetForward(), right(-ahead.z, 0.0f, ahead.x);
	const float ground = middle.y - MotherBody::BuiltHeight * m_Body->Walk().Height;
	const glm::vec3 foot = m_Stage->Level.GetWorldPosition(sole) - middle;
	const float side = glm::dot(foot, right) > 0.0f ? 1.0f : -1.0f, along = glm::dot(foot, ahead);
	const auto below = [&](float away, float forward) -> std::optional<Place> {
		glm::vec3 from = middle + right * (side * away) + ahead * forward;
		from.y = ground + 24.0f;
		const RaycastHit hit = m_Stage->Physics.Raycast(from, glm::vec3(from.x, ground + 2.4f, from.z), Stage::GroundBit);
		return hit && hit.Normal.y > 0.6f ? std::optional(Place{ hit.Point, hit.Normal }) : std::nullopt;
	};
	for (const float shift : { 0.0f, 1.0f, -1.0f, 2.0f, -2.0f, 3.0f, -3.0f, 4.0f, -4.0f })
		for (float away = 6.0f; away < 16.0f; away += 0.25f)
		{
			if (!below(away, along + shift))
				continue;
			const auto place = below(away + 0.7f, along + shift);
			if (!place || place->At.y > middle.y + 1.0f)
				continue;
			if (std::any_of(m_Places.begin(), m_Places.end(), [&](const glm::vec3& other) { return glm::distance(other, place->At) < 1.8f; }))
				break;
			return place;
		}
	return {};
}

std::optional<Anchors::Place> Anchors::FindWall(size_t limb) const
{
	if (limb != 0 && limb != 2) // Her huge hand, and the first of the thin ones
		return {};
	const glm::vec3 middle = m_Body->GetPlace(), out = m_Wall.Normal, side = glm::cross(out, glm::vec3(0.0f, 1.0f, 0.0f));
	const float ground = middle.y - MotherBody::BuiltHeight * m_Body->Walk().Height;
	// Beside whatever she looks at, on the side where this limb is anyway
	const float beside = glm::dot(m_Stage->Level.GetWorldPosition(m_Body->Soles[limb]) - m_Wall.At, side), least = limb == 0 ? 2.9f : 1.9f;
	const float own = (beside < 0.0f ? -1.0f : 1.0f) * std::clamp(std::abs(beside), least, 6.0f);
	for (const float height : { 3.4f, 4.2f, 2.6f })
		for (const float shift : { 0.0f, 0.8f, 1.6f, 2.4f })
		{
			glm::vec3 from = m_Wall.At + out * 4.0f + side * (own + (own < 0.0f ? -shift : shift));
			from.y = ground + height + (limb == 0 ? 0.0f : 1.0f);
			const RaycastHit hit = m_Stage->Physics.Raycast(from, from - out * 5.0f, Stage::GroundBit);
			if (hit && glm::dot(hit.Normal, out) > 0.95f && std::abs(glm::dot(hit.Point - m_Wall.At, out)) < 0.6f)
				return Place{ hit.Point, hit.Normal };
		}
	return {};
}
