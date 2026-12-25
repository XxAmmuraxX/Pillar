#include "HouseWays.h"

using namespace Pillar;

bool HouseWays::Build(const PhysicsSystem& physics, const HouseBody& house, uint16_t ground, const glm::vec3& low, const glm::vec3& high)
{
	WayMapSettings ways;
	ways.Low = low;
	ways.High = high;
	// The doorways are 1.15 metres wide. What is left of that, without the room to both sides, has to be wider than a
	// cell. Otherwise it is luck whether the map sees a doorway at all.
	ways.CellSize = 0.40f;
	ways.Radius = 0.34f;
	ways.Height = 1.4f;
	ways.StepUp = 0.6f;
	ways.StepDown = 0.8f;
	ways.Mask = ground;
	if (!m_ThroughDoors.Build(physics, ways))
		return false;
	m_Ways = m_ThroughDoors;
	m_IsShut.assign(house.GetDoors().size(), false);
	Update(house);
	return true;
}

void HouseWays::Update(const HouseBody& house)
{
	const auto& doors = house.GetDoors();
	for (size_t i = 0; i < doors.size() && i < m_IsShut.size(); ++i)
	{
		const bool isShut = doors[i].Share < 0.6f;
		if (m_IsShut[i] == isShut)
			continue;
		m_IsShut[i] = isShut;
		const glm::vec3 across = glm::abs(glm::cross(doors[i].Normal, glm::vec3(0.0f, 1.0f, 0.0f))) * (doors[i].Size.x * 0.5f) + glm::abs(doors[i].Normal) * 0.32f;
		m_Ways.Mark(doors[i].Middle - across - glm::vec3(0.0f, 0.4f, 0.0f), doors[i].Middle + across + glm::vec3(0.0f, 1.0f, 0.0f), isShut ? -1.0f : 1.0f);
	}
}
