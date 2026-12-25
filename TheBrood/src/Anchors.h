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

	// Where the middle of her body would be, and which way it would look
	struct Spot
	{
		glm::vec3 Middle{ 0.0f }, Ahead{ 0.0f, 0.0f, -1.0f };
	};
	// How many of her limbs would find a roof there. It gives up as soon as more than this many have found none.
	size_t CountRoofs(const Spot& spot, size_t mostWithout) const;

	bool IsLooking() const { return m_What != What::Nothing && m_Next < m_Body->Soles.size(); }
	size_t GetWanted() const { return m_Places.size(); } // How many have found one
	size_t GetHeld() const;                              // How many have got there

private:
	enum class What { Nothing, Roofs, Wall } m_What = What::Nothing;
	struct Place
	{
		glm::vec3 At{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f };
	};
	Spot GetSpot() const; // Where she is now
	glm::vec2 GetFoot(Pillar::Entity sole) const; // To her right, and ahead of her middle
	std::optional<Place> FindRoof(const Spot& spot, const glm::vec2& foot, const std::vector<glm::vec3>& taken) const;
	std::optional<Place> FindWall(size_t limb) const;

	Stage* m_Stage = nullptr;
	MotherBody* m_Body = nullptr;
	size_t m_Next = 0;
	std::vector<glm::vec3> m_Places;
	Place m_Wall;
};
