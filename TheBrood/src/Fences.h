#pragma once

#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <glm/glm.hpp>

#include <vector>

// Picket fences, made of single boards. They stand until something heavy steps on them, and then break into what they
// are made of.
class Fences
{
public:
	// A row of boards from one place on the ground to another
	void Add(Pillar::Scene& scene, const glm::vec3& from, const glm::vec3& to);
	// Breaks everything within this distance of a place. The boards fly off as whoever breaks it moves. Returns how
	// many panels broke.
	int Break(Pillar::PhysicsSystem& physics, const glm::vec3& place, float radius, const glm::vec3& push);
	size_t GetPanelCount() const { return m_Panels.size(); }

private:
	struct Panel
	{
		Pillar::Entity Object; // Solid as a whole
		glm::vec3 From, To;
		std::vector<Pillar::Entity> Boards;
		bool IsBroken = false;
	};
	std::vector<Panel> m_Panels;
	Pillar::AssetID m_Picket, m_Paint;
};
