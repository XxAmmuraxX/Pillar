// Bodies from which something hangs down, such as a belly, and that glide over roofs and wires with it
#include "BodyFixture.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	// A house across the way of whoever comes along -Z, with a ridge along X
	struct House
	{
		float Middle = -20.0f, Depth = 5.0f, Width = 7.0f, Eaves = 4.5f, Ridge = 8.0f; // Depth and width are half of it.

		bool Covers(const glm::vec3& at, float edge = 0.0f) const { return std::abs(at.x) < Width - edge && std::abs(at.z - Middle) < Depth - edge; }
		float RoofAt(float z) const { return Ridge - (Ridge - Eaves) * std::min(std::abs(z - Middle) / Depth, 1.0f); }
	};

	class ClearanceTests : public ::testing::Test, protected CreatureWorld
	{
	protected:
		void Build(const House& house)
		{
			const float rise = house.Ridge - house.Eaves, slope = std::atan2(rise, house.Depth), half = 0.5f * std::sqrt(rise * rise + house.Depth * house.Depth);
			for (const float side : { -1.0f, 1.0f })
			{
				const glm::quat turn = glm::angleAxis(side * slope, glm::vec3(1.0f, 0.0f, 0.0f));
				const glm::vec3 middle(0.0f, house.Eaves + 0.5f * rise, house.Middle + side * 0.5f * house.Depth);
				Entity roof = Make(Collider3DComponent::Box({ house.Width, 0.1f, half }), middle - turn * glm::vec3(0.0f, 0.1f, 0.0f), BodyType::Static);
				Transform(roof).Rotation = turn;
				// The walls are thin, so there is a floor inside that a foot could stand on by mistake.
				Make(Collider3DComponent::Box({ house.Width, 0.5f * house.Eaves - 0.1f, 0.1f }), { 0.0f, 0.5f * house.Eaves - 0.1f, house.Middle + side * (house.Depth - 0.1f) }, BodyType::Static);
			}
		}
		void BuildWire(float z, float height) { Make(Collider3DComponent::Box({ 30.0f, 0.03f, 0.03f }), { 0.0f, height, z }, BodyType::Static); }

		glm::vec3 Seen(Entity entity) { return Level->ComputeWorldTransform(entity)[3]; }

		// How straight its legs are. 1 is a stick.
		struct Legs
		{
			std::vector<Entity> Hips, Ankles;
			std::vector<float> Lengths;
		};
		Legs Measure(const BigBody& big)
		{
			Legs legs;
			for (Entity foot : big.Feet)
			{
				const LegComponent& leg = foot.GetComponent<LegComponent>();
				Entity part = foot;
				for (uint32_t i = 0; i < leg.FootParts; ++i)
					part = part.GetParent();
				legs.Ankles.push_back(part);
				float length = 0.0f;
				for (uint32_t i = leg.FootParts; i < leg.Parts; ++i, part = part.GetParent())
					length += glm::distance(Seen(part), Seen(part.GetParent()));
				legs.Hips.push_back(part);
				legs.Lengths.push_back(length);
			}
			return legs;
		}
		float Straight(const Legs& legs, size_t leg) { return glm::distance(Seen(legs.Hips[leg]), Seen(legs.Ankles[leg])) / legs.Lengths[leg]; }
	};

	// Everything that is written down on the way
	struct Trip
	{
		int Touches = 0, StandsInside = 0; // Pictures in which its belly touched something, and in which a foot stood below the roof
		float Highest = 0.0f, Lowest = 100.0f, Up = 0.0f, Down = 0.0f, Stick = 0.0f; // Stick: how long a leg was as straight as a stick, in seconds
	};

	class GiantOnTheWay : public ClearanceTests
	{
	protected:
		void Start(float clearance = 5.0f, float scale = 1.0f)
		{
			Big = BigBody::Make(*Level, glm::vec3(0.0f));
			Transform(Big.Body).Scale = glm::vec3(scale);
			Transform(Big.Body).Position *= scale;
			auto& walk = Walk();
			walk.Clearance = clearance;
			walk.Height = 0.85f;
			walk.Firmness = 0.8f / std::sqrt(scale);
			walk.StepTime = 1.25f * std::sqrt(scale);
			for (Entity foot : Big.Feet)
				foot.GetComponent<LegComponent>().StepTime *= std::sqrt(scale);
			walk.FollowsGround = 0.45f;
			Size = scale;
			All = Measure(Big);
			Play(3.0f);
		}
		CreatureComponent& Walk() { return Big.Body.GetComponent<CreatureComponent>(); }
		float Height() { return Place(Big.Body).y; }

		Trip Go(float seconds, const House* house = nullptr)
		{
			Trip trip;
			std::array<float, 8> sticks{};
			const float belly = 2.25f * Size;
			for (int i = 0, count = static_cast<int>(std::lround(seconds * 60.0f)); i < count; ++i)
			{
				Advance();
				const glm::vec3 body = Place(Big.Body);
				const std::vector<entt::entity> found = Physics.FindInSphere(body - glm::vec3(0.0f, 5.0f * Size - belly, 0.0f), belly);
				trip.Touches += std::any_of(found.begin(), found.end(), [this](entt::entity entity) { return entity != Big.Body; });
				trip.Highest = std::max(trip.Highest, body.y);
				trip.Lowest = std::min(trip.Lowest, body.y);
				const float speed = Physics.GetLinearVelocity(Big.Body).y;
				trip.Up = std::max(trip.Up, speed);
				trip.Down = std::min(trip.Down, speed);
				for (size_t leg = 0; leg < 8; ++leg)
				{
					const glm::vec3 foot = Creatures.GetFootPosition(Big.Feet[leg]);
					const bool stands = Creatures.IsPlanted(Big.Feet[leg]);
					trip.StandsInside += house && stands && house->Covers(foot, 0.3f) && foot.y < house->RoofAt(foot.z) - 0.3f;
					sticks[leg] = stands && Straight(All, leg) > 0.985f ? sticks[leg] + 1.0f / 60.0f : 0.0f;
					trip.Stick = std::max(trip.Stick, sticks[leg]);
				}
			}
			return trip;
		}

		BigBody Big;
		Legs All;
		float Size = 1.0f;
	};

	TEST_F(GiantOnTheWay, GlidesOverAHouse)
	{
		MakeFloor();
		House house;
		Build(house);
		BuildWire(-9.0f, 7.5f); // A power line in front of it, as in every street
		Start();
		Walk().Move = { 0.0f, 0.0f, -1.3f };
		const Trip over = Go(20.0f, &house), down = Go(12.0f, &house);
		std::printf("over a house: %.2f to %.2f m high, up to %.2f m/s up and %.2f down, a leg was straight for %.1f s\n", over.Lowest, over.Highest, std::max(over.Up, down.Up), std::min(over.Down, down.Down), std::max(over.Stick, down.Stick));
		EXPECT_EQ(over.Touches + down.Touches, 0);
		EXPECT_GT(over.Highest, 13.1f); // The ridge and the belly
		EXPECT_LT(over.Highest, 13.8f);
		EXPECT_LT(std::max(over.Up, down.Up), 0.9f); // It rises at 0.45 at most, and its heavy steps rock it a little.
		EXPECT_GT(std::min(over.Down, down.Down), -0.9f);
		EXPECT_EQ(over.StandsInside + down.StandsInside, 0);
		EXPECT_LT(std::max(over.Stick, down.Stick), 0.5f);
		EXPECT_LT(Place(Big.Body).z, -38.0f); // It didn't have to wait.
		EXPECT_NEAR(Height(), 0.85f * 12.0f, 0.3f); // And it stands as before.
	}

	// The same with a body that moves its weight to and fro, and sinks with every step
	TEST_F(GiantOnTheWay, KeepsItsBellyOutOfTheRoofAlsoIfItIsHeavy)
	{
		MakeFloor();
		House house;
		Build(house);
		BuildWire(-9.0f, 7.5f);
		Start();
		Walk().Heft = 0.6f; // As the Matriarch does it while she climbs
		Walk().Move = { 0.0f, 0.0f, -1.3f };
		const Trip over = Go(20.0f, &house), down = Go(16.0f, &house);
		std::printf("heavy over a house: %.2f to %.2f m high, up to %.2f m/s up and %.2f down, a leg was straight for %.1f s\n", over.Lowest, over.Highest, std::max(over.Up, down.Up), std::min(over.Down, down.Down), std::max(over.Stick, down.Stick));
		EXPECT_EQ(over.Touches + down.Touches, 0);
		EXPECT_GT(over.Highest, 12.9f);
		EXPECT_EQ(over.StandsInside + down.StandsInside, 0);
		EXPECT_LT(std::max(over.Stick, down.Stick), 0.5f);
		EXPECT_LT(Place(Big.Body).z, -38.0f);
	}

	TEST_F(GiantOnTheWay, DoesntJumpWhenAHeavyFootFindsARoof)
	{
		// A long flat roof below its two huge legs. They carry more than the other six together.
		float rises[2] = {}, speeds[2] = {};
		MakeFloor();
		Make(Collider3DComponent::Box({ 3.0f, 2.0f, 30.0f }), { -6.0f, 2.0f, -38.0f }, BodyType::Static);
		Start();
		const float before = Height();
		Walk().Move = { 0.0f, 0.0f, -1.3f };
		const Trip calm = Go(16.0f);
		rises[0] = calm.Highest - before;
		speeds[0] = calm.Up;
		Level->DestroyEntity(Big.Body);
		Start(0.0f);
		Walk().Move = { 0.0f, 0.0f, -1.3f };
		const Trip usual = Go(16.0f);
		rises[1] = usual.Highest - before;
		speeds[1] = usual.Up;
		std::printf("a huge foot on a roof: the body rises by %.2f m at %.2f m/s, and without a belly by %.2f m at %.2f m/s\n", rises[0], speeds[0], rises[1], speeds[1]);
		EXPECT_LT(rises[0], 1.0f);
		EXPECT_LT(speeds[0], 0.6f);
		EXPECT_GT(rises[1], 1.5f * rises[0]);
	}

	TEST_F(GiantOnTheWay, StandsAsUsualOnOpenGround)
	{
		MakeFloor();
		Start();
		EXPECT_NEAR(Height(), 0.85f * 12.0f, 0.12f);
		Play(3.0f);
		EXPECT_TRUE(Creatures.GetState(Big.Body).IsAsleep); // It doesn't keep feeling around when nothing happens.
		EXPECT_EQ(Creatures.GetState(Big.Body).Planted, 8u);
		// What the game asks for happens at once.
		Walk().Height = 1.0f;
		Play(2.0f);
		EXPECT_NEAR(Height(), 12.0f, 0.25f);
		Walk().Height = 0.7f;
		Play(2.0f);
		EXPECT_NEAR(Height(), 0.7f * 12.0f, 0.25f);
	}

	TEST_F(GiantOnTheWay, LiesDownOnARoofAndNotInIt)
	{
		MakeFloor();
		House house;
		house.Middle = 0.0f;
		house.Width = 3.0f; // It stands above it with its legs on both sides.
		house.Eaves = 3.0f;
		house.Ridge = 5.0f;
		Build(house);
		Start();
		const float above = Height();
		EXPECT_GT(above, 10.0f);
		Walk().Height = 0.5f;
		const Trip trip = Go(12.0f, &house);
		EXPECT_EQ(trip.Touches, 0);
		EXPECT_NEAR(Height(), 5.0f + 5.0f + 0.3f, 0.35f); // 6 metres high without the house
		EXPECT_EQ(Creatures.GetState(Big.Body).Planted, 8u);
	}

	TEST_F(GiantOnTheWay, LeavesATowerAlone)
	{
		MakeFloor();
		Make(Collider3DComponent::Box({ 20.0f, 30.0f, 2.0f }), { 0.0f, 30.0f, -20.0f }, BodyType::Static);
		Start();
		Walk().Move = { 0.0f, 0.0f, -1.3f };
		const Trip trip = Go(8.0f);
		EXPECT_LT(trip.Highest, 11.2f); // It doesn't stretch for something that it can't get over anyway.
		EXPECT_LT(Place(Big.Body).z, -5.0f);
	}

	TEST_F(GiantOnTheWay, ItsSizeCounts)
	{
		// Everything ten times smaller, so everything takes 3.2 times less time.
		MakeFloor();
		House house{ -2.0f, 0.5f, 0.7f, 0.45f, 0.8f };
		Build(house);
		Start(5.0f, 0.1f); // The clearance grows and shrinks with the object.
		Walk().Move = { 0.0f, 0.0f, -0.41f };
		const Trip trip = Go(6.3f, nullptr);
		std::printf("ten times smaller: %.3f to %.3f m high, up to %.2f m/s up and %.2f down\n", trip.Lowest, trip.Highest, trip.Up, trip.Down);
		EXPECT_LE(trip.Touches, 0);
		EXPECT_GT(trip.Highest, 1.29f);
		EXPECT_LT(trip.Highest, 1.42f);
	}

	TEST_F(ClearanceTests, ASmallOneLandsOnItsFeet)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 3.0f, 0.0f });
		spider.Settings().Clearance = 0.25f;
		Play(2.5f);
		EXPECT_NEAR(Place(spider.Body).y, 0.5f, 0.06f);
		EXPECT_EQ(Creatures.GetState(spider.Body).Planted, 6u);
	}

	TEST_F(ClearanceTests, AFlatOneGlidesToo)
	{
		MakeFlat(ColliderComponent::Box({ 50.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static);
		MakeFlat(ColliderComponent::Box({ 0.3f, 0.15f }), { 3.0f, 0.15f }, BodyType::Static);
		Walker bird = MakeFlatBird({ 0.0f, 0.8f });
		bird.Settings().Clearance = 0.55f;
		Play(1.0f);
		const float usual = Place(bird.Body).y;
		bird.Settings().Move = { 1.0f, 0.0f, 0.0f };
		float above = 0.0f;
		for (int i = 0; i < 240; ++i)
		{
			Advance();
			if (std::abs(Place(bird.Body).x - 3.0f) < 0.2f)
				above = std::max(above, Place(bird.Body).y);
		}
		EXPECT_NEAR(usual, 0.78f, 0.06f);
		EXPECT_GT(above, 0.3f + 0.53f);
		EXPECT_GT(Place(bird.Body).x, 3.6f);
	}

	TEST_F(ClearanceTests, IsSavedAndCopied)
	{
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Settings().Clearance = 0.3f;
		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const auto copy = Scene::Copy(Level);
		for (Scene* scene : { &loaded, copy.get() })
		{
			Entity same = scene->FindEntityByUUID(spider.Body.GetUUID());
			ASSERT_TRUE(same);
			EXPECT_FLOAT_EQ(same.GetComponent<CreatureComponent>().Clearance, 0.3f);
		}
	}
}
