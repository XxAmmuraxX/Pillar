#pragma once

#include "BroodBody.h"

// One of the Matriarch's children: 2.6 metres tall on all its limbs. It walks on the thick leg in the middle, two arms
// with large hands and two thin legs behind. A fourth arm holds on to walls and ceilings, a fifth one feels around, and
// two tiny ones hang in front of its belly.
class ChildBody : public BroodBody
{
public:
	// size: 1 is grown up, 0.6 has just been born.
	bool Load(Pillar::Scene& scene, const glm::vec3& place = glm::vec3(0.0f), float yaw = 0.0f, float size = 1.0f);
	void Wake(); // Like the Matriarch's
	void Update(float dt);

	float GetSize() const { return m_Size; }
	static const std::vector<std::string>& GetArmNames(); // Those that it doesn't walk on

private:
	Rest m_Belly;
	float m_Size = 1.0f;
};
