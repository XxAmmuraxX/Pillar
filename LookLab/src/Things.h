#pragma once

#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PersonSystem.h"

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <memory>
#include <string>
#include <vector>

class Place;
class Stage;
class Visitor;

// What can be put into a place to see how the light falls on it
class Things
{
public:
	struct Kind
	{
		const char* Name; // In files
		const char* Label;
		const char* Hint;
	};
	static const std::vector<Kind>& GetKinds();

	Things(Stage& stage, Place& place);
	~Things();

	// Stands on this place and looks along -Z, turned to the left by yaw. False if there is no such kind or no model.
	bool Put(const std::string& kind, const glm::vec3& place, float yaw = 0.0f);
	// Where somebody looks, on the ground or on a table
	bool PutAhead(const std::string& kind, const Visitor& visitor);
	// Takes the one away that somebody looks at, or else the last one. Creatures only leave when everything is loaded
	// again, so this is true if that has to happen now.
	bool Remove(const Visitor& visitor);
	void Clear() { m_All.clear(); } // Before everything is loaded again
	bool IsEmpty() const { return m_All.empty(); }

	void Update(float dt); // Before the stage
	void Follow(float dt); // After it
	void ComeHere(const glm::vec3& place); // Those that walk
	// The nearest thing before somebody's eyes goes along with them until this is called again.
	void Grab(const Visitor& visitor);
	bool IsHolding() const { return m_Held >= 0; }
	void Carry(const Visitor& visitor);

	nlohmann::json ToJson() const;
	void FromJson(const nlohmann::json& list);

private:
	struct Creature;
	struct Thing
	{
		std::string Kind;
		Pillar::Entity Root;
		glm::vec3 Place{ 0.0f };
		float Yaw = 0.0f;
		std::shared_ptr<Creature> Alive;
	};
	int Find(const Visitor& visitor) const;
	Pillar::Entity Shape(const char* name, Pillar::AssetID mesh, Pillar::AssetID material, const glm::vec3& place, const glm::vec3& size, Pillar::Entity parent = {});
	Pillar::AssetID Paint(const glm::vec3& color, float roughness, float metallic = 0.0f);

	Stage& m_Stage;
	Place& m_Place;
	Pillar::MotionSystem m_Motions;
	Pillar::PersonSystem m_People;
	std::vector<Thing> m_All;
	int m_Held = -1;
	float m_HeldAt = 2.0f; // How far away
};
