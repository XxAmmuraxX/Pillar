#pragma once

#include "DemoCamera.h"
#include "Fences.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"
#include "Voices.h"

#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <functional>
#include <vector>

// Something that can be heard by those who live here
struct Noise
{
	enum class Kind { Step, Voice, Thing };
	glm::vec3 Place{ 0.0f };
	float Reach = 6.0f; // So many metres away it can just be heard.
	Kind What = Kind::Thing;
};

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

	// Somebody is at home: a window of a house shines, and its light falls on whatever is in front of it. The place is
	// the middle of the pane, more or less, the normal points out of the house, and the size is in metres.
	void LightWindow(const glm::vec3& place, const glm::vec3& normal, const glm::vec2& size = { 0.95f, 1.35f }) { m_Windows.push_back({ place, normal, size }); }

	// Something solid without a picture
	Pillar::Entity AddBlock(const glm::vec3& middle, const glm::vec3& halfSize);

	// Somebody heavy has put a foot down.
	struct Footfall
	{
		glm::vec3 Place{ 0.0f };
		float Weight = 1.0f; // 1 is one of the Matriarch's huge limbs.
	};
	std::vector<Footfall> Footfalls; // Of the last update

	// What could be heard since the last update, for those who listen. Sounds for you are in Sounds.
	void MakeNoise(const glm::vec3& place, float reach, Noise::Kind what) { m_NewNoises.push_back({ place, reach, what }); }
	const std::vector<Noise>& GetNoises() const { return m_Noises; }

	// Whether a place is inside a house that one can enter
	std::function<bool(const glm::vec3&)> IsInside = [](const glm::vec3&) { return false; };

	Pillar::Scene Level{ "The Brood" };
	Pillar::PhysicsSystem Physics;
	Pillar::CreatureSystem Creatures{ &Physics };
	Pillar::BodySystem Bodies{ &Physics };
	MatriarchStreet Street;
	ScreenEffects Effects;
	Voices Sounds;
	Pillar::Entity Car;
	Fences Garden;
	bool HasStreet = false;

private:
	void BuildFences();
	float m_Seconds = 0.0f; // For the clouds
	std::vector<Noise> m_Noises, m_NewNoises;

	struct WarmWindow
	{
		glm::vec3 Place, Normal;
		glm::vec2 Size;
	};
	void Light(const WarmWindow& window);
	std::vector<WarmWindow> m_Windows; // These wait until the physics knows the houses.
	Pillar::AssetID m_WarmGlass;
};
