#include "../Physics/PhysicsFixture.h"
#include "HouseBody.h"
#include "HouseWays.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Ways/WayMap.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <set>

using namespace Pillar;

namespace {

	const std::filesystem::path Assets = std::filesystem::path(PILLAR_TEST_DATA) / "../../Sandbox/assets";

	// The house from the project, with everything that is solid. It stands turned, and somewhere else than at the origin.
	class HouseTests : public ::testing::Test, public PhysicsWorld
	{
	protected:
		explicit HouseTests(float yaw = 0.6f) : m_Yaw(yaw) {}

		void SetUp() override
		{
			ASSERT_TRUE(AssetRegistry::Get().Open(Assets));
			AssetManager::SetAssetsDirectory(Assets.u8string());
			MakeFloor();
			ASSERT_TRUE(House.Load(*Level, Home, m_Yaw));
			House.OnSound = [this](const HouseBody::Door&, HouseBody::DoorSound sound) { Heard.push_back(sound); };
			PlayHouse(0.05f);
		}
		void TearDown() override
		{
			House = {};
			AssetManager::SetAssetsDirectory(m_OldAssets);
			AssetRegistry::Get().Close();
		}

		void PlayHouse(float seconds)
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / Frame)); i < count; ++i)
			{
				House.Update(Frame);
				Physics.OnUpdate(Frame);
			}
		}
		// From the axes of the house to those of the world
		glm::vec3 At(float x, float y, float z) const { return Home + House.Turn * glm::vec3(x, y, z); }
		Entity MakePerson(const glm::vec3& feet, float height = 1.8f)
		{
			Entity person = Level->CreateEntity("Person");
			person.GetComponent<TransformComponent>().Position = feet;
			person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, height));
			person.AddComponent<CharacterComponent>();
			return person;
		}
		// Whether somebody could walk through, at the height of the chest
		bool IsShut(const HouseBody::Door& door) const
		{
			const glm::vec3 up(0.0f, 1.2f, 0.0f), way = door.Normal * 0.5f;
			return Physics.Raycast(door.Middle + up + way, door.Middle + up - way, HouseBody::DoorBit).Entity != entt::null;
		}
		static WayMapSettings ForPeople(const glm::vec3& middle)
		{
			WayMapSettings settings;
			settings.Low = middle + glm::vec3(-9.0f, -0.5f, -9.0f);
			settings.High = middle + glm::vec3(9.0f, 8.5f, 9.0f);
			settings.CellSize = 0.2f;
			settings.Radius = 0.3f;
			settings.Height = 1.8f;
			settings.StepUp = 0.4f; // Two steps of the stairs, which is what lies within the radius
			settings.Mask = static_cast<uint16_t>(~(HouseBody::DoorBit | HouseBody::GlassBit));
			return settings;
		}
		// How many square metres of each room somebody reaches from there
		std::vector<float> MeasureRooms(const WayMap& map, const glm::vec3& from) const
		{
			std::vector<float> area(House.GetRooms().size());
			for (const glm::vec3& place : map.FindAround(from, 100.0f))
				if (const int room = House.FindRoomAt(place + glm::vec3(0.0f, 0.3f, 0.0f)); room >= 0)
					area[room] += map.GetSettings().CellSize * map.GetSettings().CellSize;
			return area;
		}
		std::string NameOf(entt::entity entity) { return Entity(entity, Level.get()).GetComponent<TagComponent>().Tag; }
		void ShutIn(WayMap& map, const std::string& name) const
		{
			const HouseBody::Door& door = House.GetDoors()[House.FindDoor(name)];
			const glm::vec3 half = glm::abs(glm::cross(door.Normal, glm::vec3(0.0f, 1.0f, 0.0f))) * door.Size.x * 0.5f + glm::abs(door.Normal) * 0.2f;
			map.Mark(door.Middle - half - glm::vec3(0.0f, 0.3f, 0.0f), door.Middle + half + glm::vec3(0.0f, 1.0f, 0.0f), -1.0f);
		}

		const glm::vec3 Home{ 7.0f, 0.0f, -4.0f };
		HouseBody House;
		std::vector<HouseBody::DoorSound> Heard;

	private:
		float m_Yaw;
		std::string m_OldAssets = AssetManager::GetAssetsDirectory();
	};

	// As it stands in the street, where the grid of a WayMap fits its walls
	class HouseWayTests : public HouseTests
	{
	protected:
		HouseWayTests() : HouseTests(0.0f) {}
	};

}

TEST_F(HouseTests, KnowsAllOfItsParts)
{
	const auto names = [](const auto& list) {
		std::set<std::string> result;
		for (const auto& thing : list)
			result.insert(thing.Name);
		return result;
	};
	const std::set<std::string> doors = names(House.GetDoors());
	EXPECT_EQ(doors, (std::set<std::string>{ "Back", "Bathroom", "Bathroom back", "Bedroom", "Broom closet", "Child's room", "Cupboard under the stairs", "Dressing room", "Front", "Kitchen",
	                                        "Linen closet", "Living room", "Stairs", "Wardrobe left", "Wardrobe right" }));
	const std::set<std::string> rooms = names(House.GetRooms());
	for (const char* name : { "Hallway below", "Living room", "Kitchen", "Cloakroom", "Stairs", "Hallway above", "Landing", "Child's room", "Bedroom", "Bathroom", "Dressing room" })
		EXPECT_EQ(rooms.count(name), 1u) << name;
	EXPECT_EQ(House.GetDoors()[House.FindDoor("Front")].Kind, HouseBody::DoorKind::Outer);
	EXPECT_EQ(House.GetDoors()[House.FindDoor("Back")].Kind, HouseBody::DoorKind::Outer);
	EXPECT_EQ(House.GetDoors()[House.FindDoor("Bedroom")].Kind, HouseBody::DoorKind::Room);
	EXPECT_EQ(House.GetDoors()[House.FindDoor("Wardrobe left")].Kind, HouseBody::DoorKind::Cupboard);

	EXPECT_EQ(House.GetWindows().size(), 13u);
	for (const auto& window : House.GetWindows())
	{
		const glm::vec3 way = window.Normal * 0.4f;
		EXPECT_TRUE(House.IsInside(window.Middle - way)) << window.Name;
		EXPECT_FALSE(House.IsInside(window.Middle + way)) << window.Name;
		EXPECT_EQ(window.Floor, window.Middle.y > 3.5f ? 1 : 0) << window.Name;

		// One can look through most of it, but not climb.
		const glm::vec3 up(0.0f, 1.0f, 0.0f), right = glm::cross(up, window.Normal);
		int seen = 0, passed = 0;
		for (int i = 0; i < 100; ++i)
		{
			const glm::vec3 point = window.Middle + right * window.Size.x * ((i % 10 + 0.5f) / 10.0f - 0.5f) + up * window.Size.y * ((i / 10 + 0.5f) / 10.0f - 0.5f);
			seen += Physics.Raycast(point - way, point + way, static_cast<uint16_t>(~HouseBody::GlassBit)).Entity == entt::null;
			passed += Physics.Raycast(point - way, point + way).Entity == entt::null;
		}
		EXPECT_GT(seen, 55) << window.Name;
		EXPECT_LE(passed, window.Name == "Child's room" ? 8 : 0) << window.Name << ": only that one has a broken pane";
	}
	// The sun shines in at the back only.
	EXPECT_TRUE(House.GetWindows()[House.FindWindow("Hallway above")].Sunlight);
	EXPECT_FALSE(House.GetWindows()[House.FindWindow("Child's room")].Sunlight);

	EXPECT_GE(House.GetLamps().size(), 9u);
	EXPECT_GE(House.GetThings().size(), 8u);
	EXPECT_FALSE(House.IsInside(At(9.0f, 1.0f, 0.0f)));
	const HouseBody::Door& door = House.GetDoors()[House.FindDoor("Bedroom")];
	const glm::vec3 doorway = door.Middle - door.Normal * 0.07f + glm::vec3(0.0f, 1.0f, 0.0f); // Between two rooms
	EXPECT_TRUE(House.IsInside(doorway));
	EXPECT_EQ(House.FindRoomAt(doorway), -1);
	EXPECT_EQ(House.GetRooms()[House.FindRoomAt(At(-1.0f, 4.5f, -2.0f))].Name, "Hallway above");
}

TEST_F(HouseTests, EveryHidingPlaceHasRoom)
{
	std::set<HouseBody::HidingKind> kinds;
	for (const auto& hiding : House.GetHidingPlaces())
	{
		kinds.insert(hiding.Kind);
		EXPECT_TRUE(House.IsInside(hiding.Eyes)) << hiding.Name;
		EXPECT_TRUE(House.IsInside(hiding.Enter + glm::vec3(0.0f, 0.5f, 0.0f))) << hiding.Name;
		EXPECT_NEAR(glm::length(hiding.Look), 1.0f, 1e-3f);

		// Somebody who lies, crouches or stands, without a finger's breadth to spare
		const bool isLying = hiding.Kind == HouseBody::HidingKind::UnderBed;
		const bool isLow = isLying || hiding.Kind == HouseBody::HidingKind::UnderTable;
		const float height = isLying ? 0.38f : isLow ? 0.74f : std::min(hiding.Height - 0.05f, 1.75f);
		const glm::vec3 half(isLying ? 0.6f : 0.21f, height * 0.5f - 0.03f, isLying ? 0.24f : 0.21f);
		const auto inTheWay = Physics.FindInBox(hiding.Place + glm::vec3(0.0f, height * 0.5f + 0.01f, 0.0f), half, 0xFFFF, House.Turn);
		for (const entt::entity thing : inTheWay)
			ADD_FAILURE() << NameOf(thing) << " is in the way at " << hiding.Name;
		const size_t doors = hiding.Kind == HouseBody::HidingKind::InWardrobe ? 2 : hiding.Kind == HouseBody::HidingKind::InCloset ? 1 : 0;
		EXPECT_EQ(hiding.Doors.size(), doors) << hiding.Name;
	}
	EXPECT_EQ(kinds.size(), 5u) << "one of each kind";
}

TEST_F(HouseTests, DoorsOpenAndShut)
{
	const auto count = [&](HouseBody::DoorSound sound) { return std::count(Heard.begin(), Heard.end(), sound); };
	for (size_t i = 0; i < House.GetDoors().size(); ++i)
		EXPECT_TRUE(IsShut(House.GetDoors()[i])) << House.GetDoors()[i].Name;

	const int number = House.FindDoor("Bedroom");
	const HouseBody::Door& door = House.GetDoors()[number];
	const glm::vec3 handle = House.GetHandle(number);
	EXPECT_EQ(House.FindDoorNear(handle + door.Normal * 0.4f), number);
	House.Open(number, true, 1.5f);
	PlayHouse(0.7f);
	EXPECT_GT(door.Share, 0.15f);
	EXPECT_LT(door.Share, 0.85f);
	EXPECT_GT(door.Speed, 0.2f);
	PlayHouse(0.9f);
	EXPECT_FLOAT_EQ(door.Share, 1.0f);
	EXPECT_FALSE(IsShut(door));
	EXPECT_GT(glm::distance(House.GetHandle(number), handle), 1.5f) << "it swings wide";
	EXPECT_GT(glm::dot(House.GetHandle(number) - handle, door.Normal), 0.2f) << "to the side of its normal";
	EXPECT_EQ(count(HouseBody::DoorSound::Handle), 1);
	EXPECT_GE(count(HouseBody::DoorSound::Creak), 2) << "a slow door creaks";

	House.Open(number, false, 0.25f);
	PlayHouse(0.4f);
	EXPECT_FLOAT_EQ(door.Share, 0.0f);
	EXPECT_TRUE(IsShut(door));
	EXPECT_EQ(count(HouseBody::DoorSound::Slam), 1);
	EXPECT_LT(glm::distance(House.GetHandle(number), handle), 1e-3f);

	// Nothing stands where they swing.
	for (size_t i = 0; i < House.GetDoors().size(); ++i)
	{
		const HouseBody::Door& each = House.GetDoors()[i];
		std::set<std::string> touched;
		for (int step = 2; step <= 20; ++step)
		{
			House.SetDoor(i, step / 20.0f);
			PlayHouse(Frame);
			const glm::vec3 hinge = each.Hinge, reach = House.GetHandle(i) - hinge;
			const glm::vec3 along = glm::normalize(glm::vec3(reach.x, 0.0f, reach.z)), middle = hinge + along * each.Size.x * 0.55f + glm::vec3(0.0f, each.Size.y * 0.5f, 0.0f);
			const glm::quat turn = glm::quatLookAt(glm::normalize(glm::cross(along, glm::vec3(0.0f, 1.0f, 0.0f))), glm::vec3(0.0f, 1.0f, 0.0f));
			for (const entt::entity thing : Physics.FindInBox(middle, { each.Size.x * 0.42f, each.Size.y * 0.45f, 0.02f }, 0xFFFF, turn))
				if (Entity(thing, Level.get()) != each.Leaf)
					touched.insert(NameOf(thing));
		}
		for (const std::string& name : touched)
			ADD_FAILURE() << each.Name << " swings into " << name;
		House.SetDoor(i, 0.0f);
	}
	for (size_t i = 0; i < House.GetDoors().size(); ++i)
		House.Open(i, true, 1.0f);
	PlayHouse(1.2f);
	for (const HouseBody::Door& each : House.GetDoors())
	{
		EXPECT_FLOAT_EQ(each.Share, 1.0f) << each.Name;
		EXPECT_FALSE(IsShut(each)) << each.Name;
		if (each.Kind == HouseBody::DoorKind::Cupboard)
			continue;
		const glm::quat turn = glm::quatLookAt(each.Normal, glm::vec3(0.0f, 1.0f, 0.0f));
		for (const entt::entity thing : Physics.FindInBox(each.Middle + glm::vec3(0.0f, 1.1f, 0.0f), { 0.42f, 1.0f, 0.5f }, 0xFFFF, turn))
			ADD_FAILURE() << NameOf(thing) << " is in the way of " << each.Name;
	}
}

TEST_F(HouseTests, DoorsWaitForAPerson)
{
	const int number = House.FindDoor("Bathroom");
	const HouseBody::Door& door = House.GetDoors()[number];
	// In the way of the leaf, close to its hinge
	Entity person = MakePerson(door.Middle + door.Normal * 0.75f);
	PlayHouse(0.2f);
	const glm::vec3 before = Place(person);
	House.Open(number, true, 0.8f);
	PlayHouse(1.5f);
	EXPECT_TRUE(door.IsBlocked);
	EXPECT_LT(door.Share, 0.9f);
	EXPECT_LT(glm::distance(Place(person), before), 0.05f) << "it pushes nobody";
	const float share = door.Share;
	PlayHouse(0.5f);
	EXPECT_FLOAT_EQ(door.Share, share);

	person.GetComponent<TransformComponent>().Position = At(-2.0f, 3.5f, -2.0f);
	PlayHouse(1.2f);
	EXPECT_FALSE(door.IsBlocked);
	EXPECT_FLOAT_EQ(door.Share, 1.0f) << "it goes on by itself";

	// Not even a slam hurts somebody who stands in the doorway.
	person.GetComponent<TransformComponent>().Position = door.Middle;
	PlayHouse(0.1f);
	House.Open(number, false, 0.2f);
	PlayHouse(0.6f);
	EXPECT_TRUE(door.IsBlocked);
	EXPECT_GT(door.Share, 0.1f);

	// The game may think otherwise.
	House.StopsDoors = [](Entity) { return false; };
	PlayHouse(0.6f);
	EXPECT_FLOAT_EQ(door.Share, 0.0f);
}

TEST_F(HouseWayTests, WaysLeadToEveryRoom)
{
	WayMap map;
	const WayMapSettings settings = ForPeople(Home);
	ASSERT_TRUE(map.Build(Physics, settings));
	const glm::vec3 street = At(8.0f, 0.0f, -2.0f);
	const auto length = [](const std::vector<glm::vec3>& way) {
		float sum = 0.0f;
		for (size_t i = 1; i < way.size(); ++i)
			sum += glm::distance(way[i - 1], way[i]);
		return sum;
	};
	const std::vector<float> area = MeasureRooms(map, street);
	for (size_t i = 0; i < area.size(); ++i)
	{
		const HouseBody::Room& room = House.GetRooms()[i];
		const auto& doors = House.GetDoors();
		const bool isCloset = std::any_of(doors.begin(), doors.end(), [&](const auto& door) { return door.Kind == HouseBody::DoorKind::Cupboard && door.Name == room.Name; });
		EXPECT_GT(area[i], isCloset ? 0.1f : 0.5f) << room.Name;
		const auto way = map.Find(street, room.Open, 0.4f);
		ASSERT_FALSE(way.empty()) << "no way to " << room.Name;
		EXPECT_EQ(House.FindRoomAt(way.back() + glm::vec3(0.0f, 0.3f, 0.0f)), static_cast<int>(i)) << room.Name;
		if (room.Floor == 1) // Only the stairs lead up.
			EXPECT_TRUE(std::any_of(way.begin(), way.end(), [&](const glm::vec3& corner) { return House.FindRoomAt(corner + glm::vec3(0.0f, 0.3f, 0.0f)) == House.FindRoom("Stairs"); })) << room.Name;
	}
	for (const auto& hiding : House.GetHidingPlaces())
		EXPECT_FALSE(map.Find(street, hiding.Enter, 0.5f).empty()) << hiding.Name;
	for (const auto& door : House.GetDoors())
		if (door.Kind != HouseBody::DoorKind::Cupboard)
			EXPECT_FALSE(map.Find(door.Front, door.Behind, 0.5f).empty()) << door.Name;

	// Not through a shut door, but around it
	const glm::vec3 bath = House.GetRooms()[House.FindRoom("Bathroom")].Open, hall = House.GetDoors()[House.FindDoor("Bathroom")].Behind;
	const float near = length(map.Find(hall, bath));
	EXPECT_LT(near, 5.0f);
	ShutIn(map, "Bathroom");
	const auto around = map.Find(hall, bath);
	ASSERT_FALSE(around.empty()) << "through the bedroom and the dressing room";
	EXPECT_GT(length(around), near + 5.0f);
	ShutIn(map, "Bathroom back");
	EXPECT_TRUE(map.Find(hall, bath, 0.5f).empty());
	ShutIn(map, "Front");
	ShutIn(map, "Back");
	EXPECT_TRUE(map.Find(street, At(-1.0f, 0.45f, -2.0f), 0.5f).empty());

	// A child is wider, but not as high when it crawls. It gets everywhere but into cupboards.
	WayMapSettings child = settings;
	child.Radius = 0.42f;
	child.Height = 1.4f;
	child.StepUp = 0.6f;
	WayMap wide;
	ASSERT_TRUE(wide.Build(Physics, child));
	const std::vector<float> wideArea = MeasureRooms(wide, street);
	for (const char* name : { "Hallway below", "Living room", "Kitchen", "Hallway above", "Landing", "Child's room", "Bedroom", "Bathroom", "Dressing room" })
		EXPECT_GT(wideArea[House.FindRoom(name)], 0.5f) << name;
	// Around in circles, with each of these doors shut
	for (const char* name : { "Living room", "Kitchen", "Bedroom", "Bathroom" })
	{
		WayMap circle = wide;
		ShutIn(circle, name);
		const HouseBody::Door& door = House.GetDoors()[House.FindDoor(name)];
		EXPECT_FALSE(circle.Find(door.Behind, door.Front, 0.6f).empty()) << name;
	}
}

// Children have two maps: one with the doors as they are, and one as if there were none.
TEST_F(HouseWayTests, ChildrenGetThroughEveryDoorwayOnTheirFloor)
{
	HouseWays ways;
	EXPECT_TRUE(ways.IsEmpty());
	ASSERT_TRUE(ways.Build(Physics, House, 0x0001, At(-4.6f, 3.0f, -4.8f), At(4.6f, 6.1f, 4.8f)));
	const glm::vec3 hall = At(-1.0f, 3.5f, -2.0f);
	for (const char* name : { "Child's room", "Bedroom", "Bathroom" })
	{
		const HouseBody::Door& door = House.GetDoors()[House.FindDoor(name)];
		const glm::vec3 front = glm::distance(door.Front, hall) < glm::distance(door.Behind, hall) ? door.Front : door.Behind, inside = front == door.Front ? door.Behind : door.Front;
		const auto through = ways.GetThroughDoors().Find(front, inside, 0.8f);
		ASSERT_FALSE(through.empty()) << name;
		float length = 0.0f;
		for (size_t i = 1; i < through.size(); ++i)
			length += glm::distance(through[i - 1], through[i]);
		EXPECT_LT(length, glm::distance(front, inside) + 1.5f) << name << ": the way leads around, not through it";
	}

	// Everything is shut. The first map ends at the doors, until one of them opens.
	const glm::vec3 bed = House.GetRooms()[House.FindRoom("Bedroom")].Open;
	EXPECT_TRUE(ways.Get().Find(hall, bed, 0.6f).empty());
	EXPECT_FALSE(ways.GetThroughDoors().Find(hall, bed, 0.6f).empty());
	House.SetDoor(House.FindDoor("Bedroom"), 1.0f);
	ways.Update(House);
	EXPECT_FALSE(ways.Get().Find(hall, bed, 0.6f).empty());
	House.SetDoor(House.FindDoor("Bedroom"), 0.0f);
	ways.Update(House);
	EXPECT_TRUE(ways.Get().Find(hall, bed, 0.6f).empty());
}

TEST_F(HouseTests, ABrokenWindowIsAHole)
{
	const int number = House.FindWindow("Child's room");
	ASSERT_GE(number, 0);
	const HouseBody::Window& window = House.GetWindows()[number];
	// Whether something that is thrown gets out, at four places of the pane. That way, the thin bars don't matter. From
	// outside, a pane is only a picture: it has one side.
	const auto isFree = [&](const HouseBody::Window& it) {
		int free = 0;
		const glm::vec3 along = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), it.Normal));
		for (const float x : { -0.2f, 0.2f })
			for (const float y : { -0.2f, 0.2f })
			{
				const glm::vec3 place = it.Middle + along * (x * it.Size.x) + glm::vec3(0.0f, y * it.Size.y, 0.0f);
				free += Physics.Raycast(place - it.Normal * 0.5f, place + it.Normal * 0.5f, HouseBody::GlassBit | 0x0001).Entity == entt::null;
			}
		return free;
	};
	EXPECT_FALSE(window.IsBroken);
	for (const HouseBody::Window& it : House.GetWindows())
		EXPECT_EQ(isFree(it), 0) << it.Name << ", before anything is broken";
	House.BreakWindow(number);
	PlayHouse(0.05f);
	EXPECT_TRUE(window.IsBroken);
	EXPECT_EQ(isFree(window), 4);
	House.BreakWindow(number); // Twice doesn't matter.
	for (size_t i = 0; i < House.GetWindows().size(); ++i)
		if (static_cast<int>(i) != number)
		{
			EXPECT_FALSE(House.GetWindows()[i].IsBroken);
			EXPECT_EQ(isFree(House.GetWindows()[i]), 0) << House.GetWindows()[i].Name;
		}
}

TEST_F(HouseTests, SomebodyWalksFromTheStreetToTheBathroom)
{
	for (size_t i = 0; i < House.GetDoors().size(); ++i)
		if (House.GetDoors()[i].Kind != HouseBody::DoorKind::Cupboard)
			House.SetDoor(i, 1.0f);
	PlayHouse(0.05f);
	WayMap map;
	WayMapSettings settings = ForPeople(Home);
	settings.Mask = 0xFFFF; // The open doors are in the way too.
	ASSERT_TRUE(map.Build(Physics, settings));
	const glm::vec3 end = House.GetRooms()[House.FindRoom("Bathroom")].Open;
	const auto way = map.Find(At(8.0f, 0.0f, -2.0f), end, 0.6f);
	ASSERT_GE(way.size(), 4u);

	Entity person = MakePerson(way.front());
	size_t next = 1;
	float seconds = 0.0f;
	for (; seconds < 40.0f && next < way.size(); seconds += Frame)
	{
		glm::vec3 there = way[next] - Place(person);
		there.y = 0.0f;
		if (glm::length(there) < 0.12f)
		{
			++next;
			continue;
		}
		person.GetComponent<CharacterComponent>().Move = glm::normalize(there) * 2.2f;
		PlayHouse(Frame);
	}
	EXPECT_EQ(next, way.size()) << "stuck at " << Place(person).x << ' ' << Place(person).y << ' ' << Place(person).z;
	EXPECT_LT(glm::distance(Place(person), end), 0.7f);
	EXPECT_EQ(House.FindRoomAt(Place(person) + glm::vec3(0.0f, 1.0f, 0.0f)), House.FindRoom("Bathroom"));
}

TEST_F(HouseTests, LampsAndTheSunCanBeTurnedOff)
{
	const auto strength = [](Entity light) { return light.GetComponent<LampComponent>().Intensity; };
	const int number = House.FindLamp("Bedroom");
	const HouseBody::Lamp& lamp = House.GetLamps()[number];
	EXPECT_TRUE(lamp.IsOn);
	EXPECT_GT(strength(lamp.Beam), 0.5f);
	House.Switch(number, false);
	EXPECT_FALSE(lamp.IsOn);
	EXPECT_EQ(strength(lamp.Beam), 0.0f);
	EXPECT_EQ(strength(lamp.Glow), 0.0f);
	House.Switch(number, true);
	EXPECT_GT(strength(lamp.Beam), 0.5f);
	const int hall = House.FindLamp("Hallway above");
	EXPECT_EQ(House.FindLampNear(House.GetLamps()[hall].Switch + glm::vec3(0.0f, 0.2f, 0.0f)), hall);

	const int window = House.FindWindow("Hallway above");
	const HouseBody::Window& sunny = House.GetWindows()[window];
	const float full = strength(sunny.Sunlight);
	EXPECT_GT(full, 0.5f);
	House.SetSun(window, 0.0f); // The Matriarch stands before it.
	EXPECT_EQ(strength(sunny.Sunlight), 0.0f);
	EXPECT_FALSE(sunny.Beams.GetComponent<MeshRendererComponent>().Visible);
	House.SetSun(window, 1.0f);
	EXPECT_FLOAT_EQ(strength(sunny.Sunlight), full);
	EXPECT_TRUE(sunny.Beams.GetComponent<MeshRendererComponent>().Visible);
}

TEST_F(HouseTests, ThingsLieStillUntilSomebodyThrowsThem)
{
	std::vector<glm::vec3> before;
	for (const Entity& thing : House.GetThings())
		before.push_back(Place(thing));
	PlayHouse(2.0f);
	for (size_t i = 0; i < before.size(); ++i)
	{
		EXPECT_LT(glm::distance(Place(House.GetThings()[i]), before[i]), 0.06f) << NameOf(House.GetThings()[i]);
	}
	Entity bottle;
	for (const Entity& thing : House.GetThings())
		if (NameOf(thing) == "Prop | Bottle")
			bottle = thing;
	ASSERT_TRUE(bottle);
	Physics.AddImpulse(bottle, glm::vec3(0.0f, 0.5f, 0.0f) * Physics.GetMass(bottle) * 6.0f);
	PlayHouse(0.2f);
	EXPECT_GT(Place(bottle).y, 1.4f);
}

TEST_F(HouseWayTests, FitsIntoTheStreet)
{
	constexpr uint16_t streetBit = 0x0400;
	Entity street = PrefabSerializer(Level.get()).DeserializeFromFile((Assets / "models/Matriarch-Street/Matriarch-Street.prefab.json").u8string());
	ASSERT_TRUE(street);
	ASSERT_TRUE(Level->FindEntityByName("West | House 01")) << "the one that it stands for";
	for (Entity part : Level->GetEntityAndDescendants(street))
		if (part.HasComponent<MeshRendererComponent>() && part.GetComponent<TagComponent>().Tag != "West | House 01")
			part.AddComponent<Collider3DComponent>(Collider3DComponent::Mesh()).CategoryBits = streetBit;
	PlayHouse(0.05f);

	struct Part
	{
		const char* Name;
		glm::vec3 Middle, Half;
	};
	for (const Part& part : { Part{ "walls", { 0.0f, 3.3f, 0.0f }, { 4.6f, 3.0f, 4.85f } }, Part{ "eaves", { 0.0f, 6.3f, 0.0f }, { 4.95f, 0.4f, 5.3f } },
	                          Part{ "roof", { 0.0f, 8.3f, 0.0f }, { 4.95f, 1.6f, 2.0f } }, Part{ "porch", { 5.45f, 1.9f, -2.4f }, { 0.85f, 1.5f, 2.2f } },
	                          Part{ "way from the gate", { 7.6f, 1.3f, -2.0f }, { 1.3f, 0.95f, 0.8f } } })
		for (const entt::entity thing : Physics.FindInBox(HouseBody::PlaceInStreet() + part.Middle, part.Half, streetBit))
			ADD_FAILURE() << NameOf(thing) << " stands in the " << part.Name;
}
