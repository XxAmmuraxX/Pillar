#pragma once

#include "DemoCamera.h"
#include "Fences.h"
#include "HouseBody.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"
#include "Senses.h"
#include "Voices.h"

#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <functional>
#include <vector>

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
	static constexpr uint16_t WireBit = 0x0020;   // Poles and power lines. Hands feel them, but no foot stands on a wire.

	Stage();
	~Stage();
	Stage(const Stage&) = delete;
	Stage& operator=(const Stage&) = delete;

	// The street with its houses, all solid, and a car that can be pushed. False if the models are missing.
	// The houses on the right (along X) and on the left can stand further away, in metres, so that two of her fit next to each other.
	bool LoadStreet(float right = 0.0f, float left = 0.0f);
	// Physics first, then whoever walks, then what hangs on them. Bones have to be moved before this.
	void Update(float dt);
	void Render(const Pillar::SceneView& view);

	// Ink lines, dots in a few colours, and the light of a sundown: like the drawings that this began with. The low sun
	// shines this way, or as usual if it is 0.
	void ShowAsDrawing(bool on, const glm::vec3& sunlight = glm::vec3(0.0f));

	// Fades the whole picture to the darkest ink: 0 not at all, 1 completely
	void SetDarkness(float share) { m_Dark = share; }
	// Where somebody looks from. Inside of the house there is less light, and eyes get used to it. Call it in every picture.
	void SetEye(const glm::vec3& eye, float dt);
	float GetInside() const { return m_Inside; } // 0 to 1

	// The windows of all houses that look at the road, from the near end of the street to the far one
	struct Pane
	{
		glm::vec3 Place{ 0.0f }, Normal{ 1.0f, 0.0f, 0.0f }; // Its middle, and the way out of the house
		glm::vec2 Size{ 1.0f };                              // Width and height
	};
	std::vector<Pane> Panes;
	const Pane* FindPane(const glm::vec3& place) const; // The nearest one. Null: there are none.
	// Somebody is at home: this window shines, and its light falls on whatever is in front of it.
	void LightWindow(const Pane& window);
	// Of the house that one can enter. Everybody hears it, and the glass flies into the room.
	void BreakWindow(size_t window);
	// Something large is before the window of the room where you are: 0 nothing, 1 no light comes in any more
	void SetShade(float share) { m_Shade = share; }
	// A little light falls out of a room on a face that looks in. Call it in every picture in which there is one.
	void LightFace(const glm::vec3& from, const glm::vec3& face);

	// Somebody has shaken the car. It cries for a while, and she wants to know why.
	void SetOffAlarm() { m_Alarm = 14.0f; }
	bool HasAlarm() const { return m_Alarm > 0.0f; }

	// As if something heavy had hit somebody: changes how fast their body goes, in metres per second.
	void Push(Pillar::Entity walker, const glm::vec3& change);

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
	void MakeNoise(const glm::vec3& place, float reach, Noise::Kind what, Noise::By who = Noise::By::You) { m_NewNoises.push_back({ place, reach, what, who }); }
	const std::vector<Noise>& GetNoises() const { return m_Noises; }

	// Whether a place is inside the house that one can enter
	bool IsInside(const glm::vec3& place) const { return House && House.IsInside(place); }

	Pillar::Scene Level{ "The Brood" };
	Pillar::PhysicsSystem Physics;
	Pillar::CreatureSystem Creatures{ &Physics };
	Pillar::BodySystem Bodies{ &Physics };
	MatriarchStreet Street;
	ScreenEffects Effects;
	Voices Sounds;
	Pillar::Entity Car;
	Fences Garden;
	HouseBody House; // The first one on the left. Its door is open to everybody.
	bool HasStreet = false;

private:
	void BuildFences(float right, float left);
	void FindPanes();
	void BuildHouse(float left);
	void ShadeWindows(float dt);
	float m_Seconds = 0.0f; // For the clouds
	float m_Dark = 0.0f, m_Inside = 0.0f, m_SkyLight = -1.0f, m_RimLight = 0.0f;
	std::vector<std::pair<Pillar::Entity, float>> m_LampsOutside; // They don't know that walls are in their way.
	size_t m_NextWindow = 0;
	float m_Shade = 0.0f, m_Alarm = 0.0f, m_NextCry = 0.0f;
	Pillar::Entity m_FaceLight;
	float m_FaceShare = 0.0f; // How bright it is
	bool m_HasFace = false;
	std::vector<Pillar::Entity> m_Blinkers; // Of the car
	std::vector<std::pair<Pillar::Entity, float>> m_Shards; // How long they still lie there, in seconds
	std::vector<std::pair<Pillar::Entity, glm::vec3>> m_NewShards; // And how fast they will fly in a moment
	int m_FlyIn = 1;
	void UpdateCar(float dt);
	std::vector<float> m_Shaded; // How much of the sun each window of the house gets
	std::vector<Noise> m_Noises, m_NewNoises;

	Pillar::AssetID m_WarmGlass, m_Splinter;
};
