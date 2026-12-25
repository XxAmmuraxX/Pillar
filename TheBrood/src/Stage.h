#pragma once

#include "DemoCamera.h"
#include "Fences.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"

#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

// Where everything plays: a scene with its physics, and the systems that make bodies walk, look around and feel
class Stage
{
public:
	// The categories of things that can touch each other
	static constexpr uint16_t GroundBit = 0x0001; // The street and its houses
	static constexpr uint16_t MotherBit = 0x0002;
	static constexpr uint16_t PlayerBit = 0x0004;
	static constexpr uint16_t LooseBit = 0x0008;  // What can be pushed around
	static constexpr uint16_t ChildBit = 0x0010;

	Stage();
	~Stage();
	Stage(const Stage&) = delete;
	Stage& operator=(const Stage&) = delete;

	// The street with its houses, all solid, and a car that can be pushed. False if the models are missing.
	bool LoadStreet();
	// Physics first, then whoever walks, then what hangs on them. Bones have to be moved before this.
	void Update(float dt);
	void Render(const Pillar::SceneView& view);

	// Ink lines, dots in a few colours, and the light of a sundown: like the drawings that this began with. The low sun
	// shines this way, or as usual if it is 0.
	void ShowAsDrawing(bool on, const glm::vec3& sunlight = glm::vec3(0.0f));

	// Something solid without a picture
	Pillar::Entity AddBlock(const glm::vec3& middle, const glm::vec3& halfSize);

	// Somebody heavy has put a foot down.
	struct Footfall
	{
		glm::vec3 Place{ 0.0f };
		float Weight = 1.0f; // 1 is one of the Matriarch's huge limbs.
	};
	std::vector<Footfall> Footfalls; // Of the last update

	Pillar::Scene Level{ "The Brood" };
	Pillar::PhysicsSystem Physics;
	Pillar::CreatureSystem Creatures{ &Physics };
	Pillar::BodySystem Bodies{ &Physics };
	MatriarchStreet Street;
	ScreenEffects Effects;
	Pillar::Entity Car;
	Fences Garden;
	bool HasStreet = false;

private:
	void BuildFences();
	float m_Seconds = 0.0f; // For the clouds
};
