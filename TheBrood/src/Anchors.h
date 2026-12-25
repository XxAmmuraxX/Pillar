#pragma once

#include "MotherBody.h"
#include "Stage.h"

#include <optional>
#include <vector>

// Her limbs hold on to houses: to the roofs on both sides of her, so that her body can hang between them, or to the
// wall that she leans on while she looks in through a window. They look for their places themselves.
class Anchors
{
public:
	void Wake(Stage& stage, MotherBody& body) { m_Stage = &stage, m_Body = &body; }

	void HangBetweenRoofs();                                          // All of her limbs that find one
	void LeanOn(const glm::vec3& place, const glm::vec3& normal);     // Her huge hand and her first thin limb, beside this place on a wall
	void LetGo();
	void Update(); // In every picture. One limb after the other looks for a place.

	bool IsLooking() const { return m_What != What::Nothing && m_Next < m_Body->Soles.size(); }
	size_t GetWanted() const { return m_Places.size(); } // How many have found one
	size_t GetHeld() const;                              // How many have got there

private:
	enum class What { Nothing, Roofs, Wall } m_What = What::Nothing;
	struct Place
	{
		glm::vec3 At{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f };
	};
	std::optional<Place> FindRoof(Pillar::Entity sole) const;
	std::optional<Place> FindWall(size_t limb) const;

	Stage* m_Stage = nullptr;
	MotherBody* m_Body = nullptr;
	size_t m_Next = 0;
	std::vector<glm::vec3> m_Places;
	Place m_Wall;
};
