#include "PhysicsFixture.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/Ways/WayMap.h"

#include <gtest/gtest.h>

#include <chrono>
#include <random>

using namespace Pillar;

namespace {

	struct Town : PhysicsWorld
	{
		WayMap Map;
		WayMapSettings Settings;

		Town()
		{
			MakeBox({ 0.0f, -0.5f, 0.0f }, { 30.0f, 0.5f, 30.0f }); // The ground, with its top at 0
			Settings.Low = { -12.0f, -1.0f, -12.0f };
			Settings.High = { 12.0f, 14.0f, 12.0f };
		}
		Entity MakeBox(const glm::vec3& place, const glm::vec3& halfExtents) { return Make(Collider3DComponent::Box(halfExtents), place, BodyType::Static); }
		// A wall along X at this Z, from the ground up, with a door
		void MakeWall(float z, float doorFrom, float doorTo, float height = 3.0f)
		{
			const float left = (doorFrom + 14.0f) * 0.5f, right = (14.0f - doorTo) * 0.5f;
			MakeBox({ -14.0f + left, height * 0.5f, z }, { left, height * 0.5f, 0.15f });
			MakeBox({ 14.0f - right, height * 0.5f, z }, { right, height * 0.5f, 0.15f });
		}
		bool Look()
		{
			Play(0.05f);
			return Map.Build(Physics, Settings);
		}
		static float Length(const std::vector<glm::vec3>& way)
		{
			float length = 0.0f;
			for (size_t i = 1; i < way.size(); ++i)
				length += glm::distance(way[i - 1], way[i]);
			return length;
		}
	};

}

TEST(WayMapTests, GoesStraightOverOpenGround)
{
	Town town;
	ASSERT_TRUE(town.Look());
	const auto way = town.Map.Find({ -8.0f, 0.0f, -6.0f }, { 9.0f, 0.0f, 5.0f });
	ASSERT_EQ(way.size(), 2u) << "no corners where nothing is in the way";
	EXPECT_NEAR(glm::distance(way.front(), glm::vec3(-8.0f, 0.0f, -6.0f)), 0.0f, 0.4f);
	EXPECT_NEAR(glm::distance(way.back(), glm::vec3(9.0f, 0.0f, 5.0f)), 0.0f, 0.4f);
	EXPECT_NEAR(way.back().y, 0.0f, 0.01f);
	EXPECT_TRUE(town.Map.IsStraight({ -8.0f, 0.0f, -6.0f }, { 9.0f, 0.0f, 5.0f }));
	EXPECT_TRUE(town.Map.Find({ -8.0f, 0.0f, -6.0f }, { 40.0f, 0.0f, 0.0f }).empty()) << "off the map";
}

TEST(WayMapTests, FindsTheDoorAndKeepsAwayFromTheFrame)
{
	Town town;
	town.MakeWall(0.0f, 4.0f, 5.6f);
	ASSERT_TRUE(town.Look());
	const auto way = town.Map.Find({ -6.0f, 0.0f, -5.0f }, { -6.0f, 0.0f, 5.0f });
	ASSERT_GE(way.size(), 3u);
	// Wherever it crosses the wall, it is inside the door, with room to each side.
	bool hasCrossed = false;
	for (size_t i = 1; i < way.size(); ++i)
		for (int step = 0; step <= 100; ++step)
		{
			const glm::vec3 place = glm::mix(way[i - 1], way[i], step / 100.0f);
			if (std::abs(place.z) < 0.15f)
			{
				hasCrossed = true;
				EXPECT_GT(place.x, 4.0f + 0.25f);
				EXPECT_LT(place.x, 5.6f - 0.25f);
			}
		}
	EXPECT_TRUE(hasCrossed);
	EXPECT_LT(Town::Length(way), 25.0f) << "not much longer than the 23.1 m of a tight string";
	EXPECT_FALSE(town.Map.IsStraight({ -6.0f, 0.0f, -5.0f }, { -6.0f, 0.0f, 5.0f }));
}

TEST(WayMapTests, DoesNotSqueezeThroughAGap)
{
	Town town;
	town.MakeWall(0.0f, 4.0f, 4.4f);
	ASSERT_TRUE(town.Look());
	EXPECT_TRUE(town.Map.Find({ -6.0f, 0.0f, -5.0f }, { -6.0f, 0.0f, 5.0f }).empty()) << "40 cm are not enough for 70";
	town.Settings.Radius = 0.12f;
	town.Settings.CellSize = 0.15f;
	ASSERT_TRUE(town.Look());
	EXPECT_FALSE(town.Map.Find({ -6.0f, 0.0f, -5.0f }, { -6.0f, 0.0f, 5.0f }).empty()) << "but they are for something thin";
}

TEST(WayMapTests, AShutDoorCanBeOpened)
{
	Town town;
	town.MakeWall(0.0f, 4.0f, 5.6f);
	ASSERT_TRUE(town.Look());
	const glm::vec3 from(-6.0f, 0.0f, -5.0f), to(-6.0f, 0.0f, 5.0f);
	town.Map.Mark({ 3.5f, -1.0f, -0.5f }, { 6.0f, 1.0f, 0.5f }, -1.0f);
	EXPECT_TRUE(town.Map.Find(from, to).empty());
	town.Map.Mark({ 3.5f, -1.0f, -0.5f }, { 6.0f, 1.0f, 0.5f }, 1.0f);
	EXPECT_FALSE(town.Map.Find(from, to).empty());
}

TEST(WayMapTests, KnowsFloorsAboveEachOther)
{
	Town town;
	// A floor 3 m up, and stairs that lead to it along X
	town.MakeBox({ 4.0f, 2.9f, 0.0f }, { 4.0f, 0.1f, 4.0f });
	for (int i = 0; i < 12; ++i)
		town.MakeBox({ -4.8f + 0.4f * i + 0.2f, 0.125f * (i + 1), 0.0f }, { 0.2f, 0.125f * (i + 1), 1.0f });
	ASSERT_TRUE(town.Look());
	const auto below = town.Map.Find({ 5.0f, 0.0f, 3.0f }, { 5.0f, 0.0f, -3.0f });
	ASSERT_FALSE(below.empty());
	for (const glm::vec3& place : below)
		EXPECT_LT(place.y, 0.5f) << "it stays on the ground below the floor";
	const auto up = town.Map.Find({ 5.0f, 0.0f, 3.0f }, { 5.0f, 3.0f, 3.0f });
	ASSERT_FALSE(up.empty());
	EXPECT_NEAR(up.back().y, 3.0f, 0.05f);
	EXPECT_GT(Town::Length(up), 15.0f) << "around to the stairs, up, and back";
	EXPECT_NEAR(town.Map.FindNearest({ 5.0f, 2.8f, 0.0f })->y, 3.0f, 0.05f);
	EXPECT_NEAR(town.Map.FindNearest({ 5.0f, 0.4f, 0.0f })->y, 0.0f, 0.05f);
}

TEST(WayMapTests, ClimbsOverAHouseOnlyIfThatIsShorter)
{
	Town town;
	town.MakeBox({ 0.0f, 3.0f, 0.0f }, { 9.0f, 3.0f, 2.0f }); // 6 m high, 18 m long
	town.Settings.OnlyTop = true;
	town.Settings.CellSize = 0.8f;
	town.Settings.StepUp = town.Settings.StepDown = 8.0f;
	town.Settings.ClimbCost = 0.5f;
	ASSERT_TRUE(town.Look());
	const glm::vec3 from(0.0f, 0.0f, -6.0f), to(0.0f, 0.0f, 6.0f);
	const auto highest = [](const std::vector<glm::vec3>& way) {
		float y = 0.0f;
		for (const glm::vec3& place : way)
			y = std::max(y, place.y);
		return y;
	};
	const auto over = town.Map.Find(from, to);
	ASSERT_FALSE(over.empty());
	EXPECT_NEAR(highest(over), 6.0f, 0.1f) << "12 m and a climb are cheaper than 23 m around";
	town.Settings.ClimbCost = 5.0f;
	ASSERT_TRUE(town.Look());
	const auto around = town.Map.Find(from, to);
	ASSERT_FALSE(around.empty());
	EXPECT_NEAR(highest(around), 0.0f, 0.1f);
}

TEST(WayMapTests, AvoidsWhatCostsMore)
{
	Town town;
	ASSERT_TRUE(town.Look());
	const glm::vec3 from(-8.0f, 0.0f, 0.0f), to(8.0f, 0.0f, 0.0f);
	const auto light = [](const glm::vec3& place) { return glm::length(place) < 4.0f ? 6.0f : 1.0f; }; // A lamp in the middle
	const auto way = town.Map.Find(from, to, 2.0f, light);
	ASSERT_GE(way.size(), 3u);
	for (size_t i = 1; i < way.size(); ++i)
		for (int step = 0; step <= 50; ++step)
			EXPECT_GT(glm::length(glm::mix(way[i - 1], way[i], step / 50.0f)), 3.2f) << "it goes around the light";
	EXPECT_EQ(town.Map.Find(from, to).size(), 2u);
}

TEST(WayMapTests, FindsWhatCanBeReached)
{
	Town town;
	town.MakeWall(0.0f, 4.0f, 5.6f);
	ASSERT_TRUE(town.Look());
	const auto near = town.Map.FindAround({ -6.0f, 0.0f, -3.0f }, 4.0f);
	ASSERT_GT(near.size(), 100u);
	for (const glm::vec3& place : near)
		EXPECT_LT(place.z, 0.0f) << "the other side of the wall is farther than that on foot";
}

// Whoever follows the way with a character arrives.
TEST(WayMapTests, ACharacterCanWalkIt)
{
	Town town;
	town.MakeWall(-4.0f, -9.0f, -7.6f);
	town.MakeWall(0.0f, 6.0f, 7.4f);
	town.MakeWall(4.0f, -2.0f, -0.6f);
	ASSERT_TRUE(town.Look());
	Entity walker = town.Level->CreateEntity("Walker");
	walker.GetComponent<TransformComponent>().Position = { 8.0f, 0.0f, -8.0f };
	walker.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
	walker.AddComponent<CharacterComponent>();
	const auto way = town.Map.Find({ 8.0f, 0.0f, -8.0f }, { 8.0f, 0.0f, 8.0f });
	ASSERT_GE(way.size(), 5u);
	size_t corner = 1;
	for (int frame = 0; frame < 60 * 40 && corner < way.size(); ++frame)
	{
		glm::vec3 to = way[corner] - town.Place(walker);
		to.y = 0.0f;
		if (glm::length(to) < 0.15f)
			++corner;
		else
			walker.GetComponent<CharacterComponent>().Move = glm::normalize(to) * 3.0f;
		town.Play(1.0f / 60.0f);
	}
	EXPECT_EQ(corner, way.size());
}

TEST(WayMapTests, IsFastEnoughForAGame)
{
	Town town;
	std::mt19937 random(5);
	std::uniform_real_distribution<float> place(-11.0f, 11.0f);
	for (int i = 0; i < 60; ++i)
		town.MakeBox({ place(random), 1.0f, place(random) }, { 0.6f, 1.0f, 0.3f });
	town.Settings.CellSize = 0.2f;
	const auto start = std::chrono::steady_clock::now();
	ASSERT_TRUE(town.Look());
	const auto built = std::chrono::steady_clock::now();
	int found = 0;
	for (int i = 0; i < 200; ++i)
		found += !town.Map.Find({ place(random), 0.0f, place(random) }, { place(random), 0.0f, place(random) }).empty();
	const auto done = std::chrono::steady_clock::now();
	const float build = std::chrono::duration<float, std::milli>(built - start).count(), find = std::chrono::duration<float, std::milli>(done - built).count() / 200.0f;
	std::cout << town.Map.GetPlaceCount() << " places in " << build << " ms, " << find << " ms for a way" << std::endl;
	EXPECT_GT(found, 150);
#ifdef NDEBUG
	EXPECT_LT(find, 8.0f);
#endif
}
