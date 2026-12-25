#include "../Renderer/BackendFixture.h"
#include "BroodVoices.h"
#include "ChildWill.h"
#include "HouseWays.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Utils/AssetManager.h"
#include "Stage.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <memory>

using namespace Pillar;

namespace {

	const std::filesystem::path Assets = std::filesystem::path(PILLAR_TEST_DATA) / "../../Sandbox/assets";

	struct Child
	{
		ChildBody Body;
		ChildMind Mind;
		ChildVoice Voice;
		ChildWill Will;
	};

	// Real children with all their limbs, on a floor or in the house. Nothing is drawn.
	class ChildrenTests : public BackendTests::BackendTest
	{
	protected:
		static constexpr float Frame = 1.0f / 60.0f;

		void SetUp() override
		{
			BackendTest::SetUp();
			ASSERT_TRUE(AssetRegistry::Get().Open(Assets));
			AssetManager::SetAssetsDirectory(Assets.u8string());
			World = std::make_unique<Stage>();
		}
		void TearDown() override
		{
			Children.clear();
			Ways = {};
			World.reset();
			AssetManager::SetAssetsDirectory(m_OldAssets);
			AssetRegistry::Get().Close();
			BackendTest::TearDown();
		}

		void MakeFloor() { World->AddBlock({ 0.0f, -1.0f, 0.0f }, { 40.0f, 1.0f, 40.0f }); }
		void MakeHouse()
		{
			ASSERT_TRUE(World->House.Load(World->Level, glm::vec3(0.0f)));
			Play(0.1f); // The physics has to know it first.
			ASSERT_TRUE(Ways.Build(World->Physics, World->House, Stage::GroundBit, { -4.6f, 3.0f, -4.8f }, { 4.6f, 6.1f, 4.8f }));
		}
		Child& AddChild(const glm::vec3& place, float yaw = 0.0f, float size = 1.0f)
		{
			auto child = std::make_unique<Child>();
			EXPECT_TRUE(child->Body.Load(World->Level, place, yaw, size));
			child->Body.Wake();
			child->Mind.Wake(*World, child->Body, 7 + static_cast<uint32_t>(Children.size()));
			child->Mind.PlayAround(place, 9.0f);
			child->Voice.Wake(*World, child->Body);
			child->Will.Wake(*World, child->Body, child->Mind, child->Voice, 21);
			Children.push_back(std::move(child));
			return *Children.back();
		}
		// Before every picture, somebody can decide what they do. Ends as soon as it returns true, and then so does this.
		bool Play(float seconds, const std::function<bool()>& before = {})
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / Frame)); i < count; ++i)
			{
				if (before && before())
					return true;
				Ways.Update(World->House);
				for (const auto& child : Children)
				{
					child->Mind.Update(Frame);
					child->Body.Update(Frame);
				}
				World->Update(Frame);
			}
			return false;
		}
		static float Flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

		std::unique_ptr<Stage> World;
		HouseWays Ways;
		std::vector<std::unique_ptr<Child>> Children;

	private:
		std::string m_OldAssets = AssetManager::GetAssetsDirectory();
	};

	INSTANTIATE_TEST_SUITE_P(Backends, ChildrenTests, ::testing::Values(RendererAPI::OpenGL), BackendTests::BackendName);

}

// It once sat there forever.
TEST_P(ChildrenTests, GetUpAgainWhenTheyGiveUpStanding)
{
	MakeFloor();
	Child& child = AddChild(glm::vec3(0.0f));
	child.Mind.SetMode(ChildMode::Stands);
	const float before = child.Body.GetEyes().y;
	ASSERT_TRUE(Play(6.0f, [&] { return child.Mind.IsUpright(); }));
	EXPECT_GT(child.Body.GetEyes().y, before + 0.4f);
	EXPECT_EQ(child.Mind.GetTries().Count, 1u);

	child.Mind.SetMode(ChildMode::Plays);
	const glm::vec3 place = child.Body.GetPlace();
	EXPECT_TRUE(Play(12.0f, [&] { return Flat(child.Body.GetPlace(), place) > 1.5f; })) << "it never got away from there";
}

TEST_P(ChildrenTests, HoldTheirEyesAsHighAsYours)
{
	MakeFloor();
	Child& child = AddChild(glm::vec3(0.0f));
	child.Mind.SetMode(ChildMode::Stares);
	for (const float height : { 1.65f, 0.85f, 1.40f })
	{
		child.Mind.Watch(glm::vec3(0.0f, height, -5.0f));
		child.Mind.Hold(ChildMind::Posture{ height, 0.0f });
		Play(4.0f);
		EXPECT_NEAR(child.Body.GetEyes().y, height, 0.12f);
		EXPECT_GT(glm::dot(child.Body.GetGaze(), glm::normalize(glm::vec3(0.0f, height, -5.0f) - child.Body.GetEyes())), 0.85f);
	}
}

TEST_P(ChildrenTests, LeaveEachOtherSomeRoom)
{
	MakeFloor();
	Child& first = AddChild({ -0.35f, 0.0f, 0.0f });
	Child& second = AddChild({ 0.35f, 0.0f, 0.2f });
	first.Mind.Others = { &second.Body };
	second.Mind.Others = { &first.Body };
	for (const auto& child : Children)
	{
		child->Mind.SetMode(ChildMode::Stares);
		child->Mind.Watch(glm::vec3(0.0f, 1.6f, -5.0f));
		child->Mind.Hold(ChildMind::Posture{ 1.6f, 0.0f });
	}
	Play(5.0f);
	EXPECT_GT(Flat(first.Body.GetPlace(), second.Body.GetPlace()), 1.2f);
	EXPECT_GT(glm::distance(first.Body.GetEyes(), second.Body.GetEyes()), 0.6f) << "their heads are in each other";
}

TEST_P(ChildrenTests, GoThroughDoorwaysButNotThroughDoors)
{
	MakeHouse();
	HouseBody& house = World->House;
	const int door = house.FindDoor("Bedroom"), bedroom = house.FindRoom("Bedroom");
	for (const char* name : { "Bathroom", "Child's room" }) // There are other ways in.
		house.SetDoor(house.FindDoor(name), 0.0f);
	house.SetDoor(door, 0.0f);
	Child& child = AddChild({ -1.4f, 3.5f, -2.0f }, -1.6f, 0.78f);
	child.Will.LiveIn(house, Ways);
	const glm::vec3 goal = house.GetRooms()[bedroom].Open;
	const auto isIn = [&] { return house.FindRoomAt(child.Body.GetPlace()) == bedroom; };
	EXPECT_FALSE(Play(8.0f, [&] { child.Mind.GoTo(goal, 1.6f); return isIn(); })) << "the door is shut";
	EXPECT_LT(Flat(child.Body.GetPlace(), house.GetDoors()[door].Middle), 2.2f) << "it should wait near the door";
	house.SetDoor(door, 1.0f);
	EXPECT_TRUE(Play(15.0f, [&] { child.Mind.GoTo(goal, 1.6f); return isIn(); })) << "the door is open";
}

// Somebody opens a door before its eyes. A little later it does the same with another one.
TEST_P(ChildrenTests, LearnFromYouHowADoorWorks)
{
	MakeHouse();
	HouseBody& house = World->House;
	Child& child = AddChild({ -0.4f, 3.5f, -2.0f }, -1.5f, 0.78f);
	child.Will.LiveIn(house, Ways);
	const int yours = house.FindDoor("Child's room");
	house.Open(yours);

	ChildWill::You you;
	you.Sight.Head = { 3.6f, 5.1f, -2.0f };
	you.Sight.Chest = { 3.6f, 4.6f, -2.0f };
	you.Sight.Feet = { 3.6f, 3.6f, -2.0f };
	you.Sight.Darkness = 0.2f;
	you.Gaze = { -1.0f, 0.0f, 0.0f };
	std::vector<Player::Note> diary;
	you.Diary = &diary;
	bool hasSeen = false;
	const auto isOpen = [&] {
		child.Will.Update(Frame, you);
		if (!hasSeen && child.Will.GetSenses().GetSeen() > 0.5f)
		{
			hasSeen = true;
			diary.push_back({ Deed::OpensDoor, you.Sight.Head, 0.0f, yours });
		}
		for (int i = 0; i < static_cast<int>(house.GetDoors().size()); ++i)
			if (i != yours && house.GetDoors()[i].IsOpen && house.GetDoors()[i].Share > 0.3f)
				return true;
		return false;
	};
	const float before = child.Will.GetMemory().GetSkill(Deed::OpensDoor);
	EXPECT_TRUE(Play(90.0f, isOpen));
	EXPECT_TRUE(hasSeen);
	EXPECT_GT(child.Will.GetMemory().GetSkill(Deed::OpensDoor), before) << "it gets better at it";
}
