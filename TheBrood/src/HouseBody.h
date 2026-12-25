#pragma once

#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pillar { class Material; }

// The house that the children live in, as part of a scene: its model, solid shapes for all of it, doors that open,
// lamps, and lists of what a hunter and their prey want to know. Everything in the lists is in the world's coordinates.
//
// All of it comes from the model, which marks where things are: see Art/Brood/House.py. A new door or hiding place there
// needs no change here.
class HouseBody
{
public:
	// The categories of what may be looked through or be opened. Everything else is 1, like all scenery.
	static constexpr uint16_t DoorBit = 0x0100;  // Doors move, so leave them out of a WayMap, and Mark those that are shut.
	static constexpr uint16_t GlassBit = 0x0200; // Glass is solid, but nobody's view should end there.

	// Where it stands in the street instead of "West | House 01": its front door is at the gate, and it faces the road.
	static glm::vec3 PlaceInStreet() { return { -18.55f, 0.0f, 3.0f }; }

	// Adds it to the scene. Its front looks along +X, turned by yaw. False if the model is missing, which is logged.
	bool Load(Pillar::Scene& scene, const glm::vec3& place = glm::vec3(0.0f), float yaw = 0.0f);
	// Moves the doors. Before Scene::OnUpdate, so that the physics sees it at once.
	void Update(float dt);
	explicit operator bool() const { return static_cast<bool>(Root); }

	enum class DoorKind
	{
		Room,    // 1.2 by 2.25 metres. A child gets through if it makes itself thin.
		Outer,   // The same, from the house to the street or to the garden
		Cupboard // Small. Only a person gets through, or in.
	};
	struct Door
	{
		std::string Name;          // Such as "Bedroom"
		DoorKind Kind = DoorKind::Room;
		glm::vec3 Middle{ 0.0f };  // Of the opening, on the floor, where the leaf is when it is shut
		glm::vec3 Normal{ 0.0f };  // To the side that it opens to
		glm::vec3 Front{ 0.0f };   // A place to stand at on that side, out of reach of the leaf
		glm::vec3 Behind{ 0.0f };  // The same on the other side
		glm::vec3 Hinge{ 0.0f };   // On the floor
		glm::vec2 Size{ 0.0f };    // Width and height
		bool IsOpen = false;       // What was asked for last. It may still be on its way.
		float Share = 0.0f;        // How far open it is now: 0 shut, 1 as wide as it goes
		float Speed = 0.0f;        // How fast it turns, in radians per second. For its sound
		bool IsBlocked = false;    // Somebody stands in its way, and it waits.
		Pillar::Entity Leaf;       // Turns around its hinge
	};
	const std::vector<Door>& GetDoors() const { return m_Doors; }
	// -1 if there is none with this name
	int FindDoor(const std::string& name) const;
	// The one whose handle is nearest, and not farther away than this. -1 if there is none.
	int FindDoorNear(const glm::vec3& point, float reach = 1.5f) const;
	// Takes about that long. Slow ones creak: they stop and go. Below half a second it is slammed.
	void Open(size_t door, bool open = true, float seconds = 1.4f);
	// Puts it there at once, whatever is in the way
	void SetDoor(size_t door, float share);
	glm::vec3 GetHandle(size_t door) const; // Where it is now. For hands

	enum class DoorSound
	{
		Handle, // It begins to open.
		Creak,  // One groan of a slow door. There are several.
		Stop,   // It is as wide open as it goes, or stands against somebody.
		Shut,
		Slam
	};
	// Called from Update. Everybody in the house can hear a door.
	std::function<void(const Door&, DoorSound)> OnSound;
	// Whether a door waits for this. Without it: for characters, and for what is heavier than 8 kilograms.
	std::function<bool(Pillar::Entity)> StopsDoors;

	struct Window
	{
		std::string Name;
		glm::vec3 Middle{ 0.0f };
		glm::vec3 Normal{ 0.0f }; // Points outside
		glm::vec2 Size{ 0.0f };   // Width and height
		int Floor = 0;            // 0 below, 1 above
		Pillar::Entity Beams;     // Of the low sun in the dusty air. Missing where it never shines in
		Pillar::Entity Sunlight;  // A soft lamp: what the floor throws back of the sun
		float Sun = 1.0f;         // How much of it gets in
		bool IsBroken = false;    // There is only a hole left.
	};
	const std::vector<Window>& GetWindows() const { return m_Windows; }
	int FindWindow(const std::string& name) const;
	// 1 while the sun shines in, 0 when it is gone, or when something large stands before the window
	void SetSun(size_t window, float share);
	// The glass is gone, and so are the thin bars that held it. For the picture and for whoever climbs in
	void BreakWindow(size_t window);
	// The place of the camera. Beams are only flat sheets, so they fade for an eye that comes near.
	void SetEye(const glm::vec3& eye);

	enum class HidingKind
	{
		UnderTable, // Crouching
		UnderBed,   // Lying down
		InWardrobe, // Standing. The door has to be shut.
		InCloset,   // The same, but with a room of its own
		Behind      // Standing behind coats or a curtain
	};
	struct HidingPlace
	{
		std::string Name;
		HidingKind Kind = HidingKind::UnderTable;
		glm::vec3 Place{ 0.0f }; // On the floor below whoever hides there
		glm::vec3 Eyes{ 0.0f };
		glm::vec3 Look{ 0.0f };  // Which way they look out
		glm::vec3 Enter{ 0.0f }; // Where one stands before getting in
		float Height = 1.0f;     // How much room there is
		std::vector<int> Doors;  // That have to be shut
	};
	const std::vector<HidingPlace>& GetHidingPlaces() const { return m_HidingPlaces; }

	struct Lamp
	{
		std::string Name;
		glm::vec3 Place{ 0.0f };
		glm::vec3 Switch{ 0.0f };  // Where a hand has to go
		bool IsOn = false;
		float Flicker = 0.0f;      // 0 to 1. Old wires
		Pillar::Entity Body, Beam, Glow; // What is seen, the light that falls down, and the light around it
	};
	const std::vector<Lamp>& GetLamps() const { return m_Lamps; }
	int FindLamp(const std::string& name) const;
	int FindLampNear(const glm::vec3& point, float reach = 1.6f) const; // By its switch, or by the lamp itself
	void Switch(size_t lamp, bool on);
	void SetFlicker(size_t lamp, float amount) { m_Lamps.at(lamp).Flicker = amount; }

	// A box, turned like the house
	struct Room
	{
		std::string Name;
		glm::vec3 Middle{ 0.0f }, HalfSize{ 0.0f };
		int Floor = 0;
		glm::vec3 Open{ 0.0f }; // The place on the floor with the most room around it. For whoever comes to look for somebody
	};
	const std::vector<Room>& GetRooms() const { return m_Rooms; }
	int FindRoom(const std::string& name) const;
	int FindRoomAt(const glm::vec3& point) const; // -1 outside, and in walls and doorways
	bool IsInside(const glm::vec3& point) const;  // Between the outer walls, also in a doorway

	// What can be picked up. They are bodies, and fall.
	const std::vector<Pillar::Entity>& GetThings() const { return m_Things; }

	Pillar::Entity Root;
	glm::quat Turn{ 1.0f, 0.0f, 0.0f, 0.0f };

private:
	struct Moving
	{
		glm::quat Shut{ 1.0f, 0.0f, 0.0f, 0.0f }; // Of the leaf, relative to the house
		float Widest = 0.0f; // Radians, with the sign that opens it
		float From = 0.0f, To = 0.0f, Time = 0.0f, Seconds = 1.0f;
		bool IsMoving = false;
		int Creaks = 0;
		glm::vec3 Middle{ 0.0f }, Half{ 0.0f }; // Of the leaf, from its hinge
	};
	void AddDoor(Pillar::Entity leaf, const std::string& name, const glm::mat4& shut, const glm::mat4& open);
	void AddLamp(Pillar::Entity mark, const std::string& name);
	void AddSunlight(size_t window, Pillar::Entity mark);
	void MakeSolid();
	bool IsFree(size_t door, float share) const;
	void Place(size_t door, float share);
	void Say(size_t door, DoorSound sound) const;

	struct Beam
	{
		size_t Window = 0;
		glm::vec3 From{ 0.0f }, To{ 0.0f }; // From the window to the floor
		float Radius = 0.5f, Strength = 0.0f, Near = 1.0f;
		std::vector<std::pair<std::shared_ptr<Pillar::Material>, float>> Materials; // With how solid they are in full sun
	};
	void Show(const Beam& beam);

	Pillar::Scene* m_Scene = nullptr;
	std::vector<Door> m_Doors;
	std::vector<Moving> m_Moving;
	std::vector<Window> m_Windows;
	std::vector<HidingPlace> m_HidingPlaces;
	std::vector<Lamp> m_Lamps;
	std::vector<Room> m_Rooms;
	std::vector<Pillar::Entity> m_Things;
	std::vector<Beam> m_Beams;
	glm::vec3 m_Middle{ 0.0f }, m_HalfSize{ 0.0f }; // Of all rooms together
	std::vector<std::pair<Pillar::AssetID, Pillar::AssetID>> m_Glowing; // Materials of a lamp that is off, and of one that is on
	float m_Time = 0.0f;
};
