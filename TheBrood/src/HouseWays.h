#pragma once

#include "HouseBody.h"

#include "Pillar/Ways/WayMap.h"

#include <cstdint>
#include <vector>

namespace Pillar { class PhysicsSystem; }

// Where children can walk in the house, and in the street around it. There are two maps: one as the doors are right now,
// for those who don't know how a door works, and one as if there were no doors, for those who do.
class HouseWays
{
public:
	// Not before the second picture: the physics has to know the scene first. ground: what one stands on or walks around
	bool Build(const Pillar::PhysicsSystem& physics, const HouseBody& house, uint16_t ground, const glm::vec3& low, const glm::vec3& high);
	void Update(const HouseBody& house); // When a door has been opened or shut

	bool IsEmpty() const { return m_Ways.IsEmpty(); }
	const Pillar::WayMap& Get() const { return m_Ways; }
	const Pillar::WayMap& GetThroughDoors() const { return m_ThroughDoors; }

private:
	Pillar::WayMap m_Ways, m_ThroughDoors;
	std::vector<bool> m_IsShut; // Every door, as the first map knows it
};
