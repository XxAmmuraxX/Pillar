#include "CreatureFixture.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/Creatures/Muscles.h"
#include "Pillar/ECS/Components/Core/UUIDComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/SceneSerializer.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <random>

using namespace Pillar;

namespace {

	float GetUprightness(Entity body) { return (PhysicsWorld::Transform(body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y; }

	class CreatureTests : public ::testing::Test, public CreatureWorld
	{
	protected:
		// How fast it gets ahead, after a second for getting going
		glm::vec3 MeasureSpeed(Entity body, float seconds = 2.0f)
		{
			Play(1.0f);
			const glm::vec3 from = Place(body);
			Play(seconds);
			return (Place(body) - from) / seconds;
		}
	};

	// Everything from two legs to eight
	class CreatureWalkTests : public CreatureTests, public ::testing::WithParamInterface<int>
	{
	protected:
		Walker MakeWalker(const glm::vec3& position = { 0.0f, 0.6f, 0.0f })
		{
			switch (GetParam())
			{
			case 0: return MakeSpider(position);
			case 1: return MakeDog(position + glm::vec3(0.0f, 0.1f, 0.0f));
			case 2: return MakeSpider(position, 4);
			default: return MakeSpider(position, 1);
			}
		}
	};
	std::string NameKind(const ::testing::TestParamInfo<int>& info)
	{
		const char* names[] = { "Spider", "Dog", "EightLegs", "TwoLegs" };
		return names[info.param];
	}
	INSTANTIATE_TEST_SUITE_P(Kinds, CreatureWalkTests, ::testing::Values(0, 1, 2, 3), NameKind);

	TEST_P(CreatureWalkTests, StandsAndFallsAsleep)
	{
		MakeFloor();
		Walker walker = MakeWalker();
		const float built = Level->GetWorldPosition(walker.Feet[0]).y - Place(walker.Body).y;
		Play(2.0f);
		const CreatureState state = Creatures.GetState(walker.Body);
		EXPECT_EQ(state.Legs, walker.Feet.size());
		EXPECT_EQ(state.Planted, state.Legs);
		EXPECT_TRUE(state.IsAsleep);
		EXPECT_FALSE(Physics.IsAwake(walker.Body));
		EXPECT_NEAR(Place(walker.Body).y, -built, 0.05f);
		EXPECT_GT(GetUprightness(walker.Body), 0.99f);
		for (Entity foot : walker.Feet)
			EXPECT_NEAR(Level->GetWorldPosition(foot).y, 0.0f, 0.02f);
	}

	TEST_P(CreatureWalkTests, WalksAsFastAsItIsAsked)
	{
		MakeFloor();
		Walker walker = MakeWalker();
		Play(0.5f);
		const float top = Creatures.GetState(walker.Body).TopSpeed;
		ASSERT_GT(top, 1.0f);
		for (const float share : { 0.3f, 0.9f })
		{
			walker.Settings().Move = { 0.0f, 0.0f, -top * share };
			const glm::vec3 speed = MeasureSpeed(walker.Body);
			EXPECT_NEAR(-speed.z, top * share, top * share * 0.15f);
			EXPECT_NEAR(speed.x, 0.0f, top * 0.05f);
			EXPECT_GT(GetUprightness(walker.Body), 0.9f);
		}
		walker.Settings().Move = glm::vec3(0.0f);
		Play(2.0f);
		EXPECT_LT(glm::length(Physics.GetLinearVelocity(walker.Body)), 0.05f);
	}

	TEST_P(CreatureWalkTests, FeetOnTheGroundDontSlide)
	{
		MakeFloor();
		Walker walker = MakeWalker();
		Play(0.5f);
		walker.Settings().Move = { 0.0f, 0.0f, -0.5f * Creatures.GetState(walker.Body).TopSpeed };
		Play(1.0f);
		std::vector<glm::vec3> before(walker.Feet.size());
		std::vector<bool> stood(walker.Feet.size(), false);
		int stoodOn = 0;
		for (int i = 0; i < 120; ++i)
		{
			Advance();
			for (size_t foot = 0; foot < walker.Feet.size(); ++foot)
			{
				const glm::vec3 place = Creatures.GetFootPosition(walker.Feet[foot]);
				const bool stands = Creatures.IsPlanted(walker.Feet[foot]);
				if (stands && stood[foot])
				{
					++stoodOn;
					EXPECT_LT(glm::distance(place, before[foot]), 1e-3f);
					// And the leg really reaches it.
					EXPECT_LT(glm::distance(place, Level->GetWorldPosition(walker.Feet[foot])), 0.08f);
				}
				before[foot] = place;
				stood[foot] = stands;
			}
		}
		EXPECT_GT(stoodOn, 60);
	}

	TEST_P(CreatureWalkTests, TurnsAround)
	{
		MakeFloor();
		Walker walker = MakeWalker();
		Play(0.5f);
		walker.Settings().Turn = 1.2f;
		Play(1.0f);
		EXPECT_NEAR(Physics.GetAngularVelocity(walker.Body).y, 1.2f, 0.3f);
	}

	TEST_P(CreatureWalkTests, CatchesItselfWhenItIsPushed)
	{
		MakeFloor();
		Walker walker = MakeWalker();
		Play(1.0f);
		const float height = Place(walker.Body).y;
		Physics.AddVelocity(walker.Body, { 2.0f, 0.0f, 0.0f });
		Play(0.1f);
		EXPECT_GT(Place(walker.Body).x, 0.05f);
		Play(2.5f);
		EXPECT_LT(glm::length(Physics.GetLinearVelocity(walker.Body)), 0.05f);
		EXPECT_NEAR(Place(walker.Body).y, height, 0.05f);
		EXPECT_GT(GetUprightness(walker.Body), 0.97f);
	}

	TEST_P(CreatureWalkTests, FallsLikeARagDollAndGetsUp)
	{
		MakeFloor();
		Walker walker = MakeWalker();
		Play(1.0f);
		const float height = Place(walker.Body).y;
		walker.Settings().IsLimp = true;
		Play(2.0f);
		EXPECT_TRUE(Creatures.GetState(walker.Body).IsLimp);
		EXPECT_LT(Place(walker.Body).y, height * 0.75f);
		for (Entity foot : walker.Feet)
			EXPECT_GT(Level->GetWorldPosition(foot).y, -0.05f); // The legs lie on the floor, not in it.
		walker.Settings().IsLimp = false;
		Play(3.0f);
		EXPECT_FALSE(Creatures.GetState(walker.Body).IsLimp);
		EXPECT_NEAR(Place(walker.Body).y, height, 0.05f);
		EXPECT_GT(GetUprightness(walker.Body), 0.97f);
		EXPECT_EQ(Creatures.GetState(walker.Body).Planted, walker.Feet.size());
		// What it was given for falling is gone again.
		for (Entity foot : walker.Feet)
			EXPECT_FALSE(foot.HasComponent<Rigidbody3DComponent>());
	}

	TEST_F(CreatureTests, ClimbsStairs)
	{
		MakeFloor();
		for (int i = 0; i < 8; ++i)
			Make(Collider3DComponent::Box({ 2.0f, 0.06f * (i + 1), 0.2f }), { 0.0f, 0.06f * (i + 1), -2.0f - i * 0.4f }, BodyType::Static);
		Make(Collider3DComponent::Box({ 2.0f, 0.48f, 3.0f }), { 0.0f, 0.48f, -8.2f }, BodyType::Static);
		for (int kind = 0; kind < 2; ++kind)
		{
			Walker walker = kind == 0 ? MakeSpider({ 0.0f, 0.6f, 0.0f }) : MakeDog({ 0.0f, 0.7f, 0.0f });
			Play(0.5f);
			const float height = Place(walker.Body).y;
			walker.Settings().Move = { 0.0f, 0.0f, -1.0f };
			Play(7.0f);
			EXPECT_LT(Place(walker.Body).z, -5.8f);
			EXPECT_NEAR(Place(walker.Body).y, height + 0.96f, 0.15f);
			Level->DestroyEntity(walker.Body);
		}
	}

	// Where a certain walk over steps and stones ends. If a new version of Jolt, or a change of ours, makes
	// creatures walk differently, this is where it shows. Look at the demo, and if the walk is still good, put
	// the new numbers in.
	TEST_F(CreatureTests, WalksAKnownWalk)
	{
		MakeFloor();
		for (int i = 0; i < 24; ++i) // Steps, and stones that lie askew
		{
			Entity stone = Make(Collider3DComponent::Box({ 0.4f, 0.05f, 0.14f }), { std::sin(i * 2.1f) * 0.8f, 0.03f + 0.02f * (i % 4), -0.8f - i * 0.3f }, BodyType::Static);
			stone.GetComponent<TransformComponent>().Rotation = glm::angleAxis(i * 0.7f, glm::vec3(0.0f, 1.0f, 0.0f));
		}
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Settings().Move = { 0.0f, 0.0f, -1.5f };
		Play(2.0f);
		Physics.AddVelocity(spider.Body, { 1.5f, 0.0f, 0.0f });
		Play(2.0f);
		spider.Settings().Turn = 0.5f;
		Play(1.0f);
		const glm::vec3 place = Place(spider.Body);

		EXPECT_LT(glm::distance(place, glm::vec3(0.179f, 0.524f, -7.247f)), 0.05f) << place.x << ", " << place.y << ", " << place.z;
	}

	TEST_F(CreatureTests, RidesOnAMovingPlatform)
	{
		Entity platform = Make(Collider3DComponent::Box({ 3.0f, 0.25f, 3.0f }), { 0.0f, -0.25f, 0.0f }, BodyType::Kinematic);
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		Play(1.0f);
		Physics.SetLinearVelocity(platform, { 1.0f, 0.3f, 0.0f });
		Play(3.0f);
		EXPECT_NEAR(Place(spider.Body).x, Place(platform).x, 0.4f);
		EXPECT_NEAR(Place(spider.Body).y - Place(platform).y, 0.75f, 0.1f);
	}

	TEST_F(CreatureTests, WalksUpAWallAndOverTheTop)
	{
		MakeFloor();
		Make(Collider3DComponent::Box({ 4.0f, 1.5f, 1.5f }), { 0.0f, 1.5f, -4.0f }, BodyType::Static);
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Settings().Climbs = true;
		bool wasOnWall = false, wasOnTop = false, wasOnOtherSide = false;
		for (int i = 0; i < 1100; ++i)
		{
			spider.Settings().Move = Transform(spider.Body).Rotation * glm::vec3(0.0f, 0.0f, -1.2f);
			Advance();
			const glm::vec3 up = Creatures.GetState(spider.Body).Up, place = Place(spider.Body);
			wasOnWall |= up.z > 0.9f && place.y > 1.0f;
			wasOnTop |= up.y > 0.9f && place.y > 3.2f;
			wasOnOtherSide |= wasOnTop && up.z < -0.9f && place.z < -5.5f;
		}
		EXPECT_TRUE(wasOnWall);
		EXPECT_TRUE(wasOnTop);
		EXPECT_TRUE(wasOnOtherSide);
	}

	TEST_F(CreatureTests, WalksInFlatGamesSeenFromTheSide)
	{
		MakeFlat(ColliderComponent::Box({ 50.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static);
		MakeFlat(ColliderComponent::Box({ 1.0f, 0.1f }), { 3.0f, 0.1f }, BodyType::Static);
		Walker bird = MakeFlatBird({ 0.0f, 0.85f });
		Play(1.0f);
		const float height = Place(bird.Body).y;
		EXPECT_NEAR(height, 0.78f, 0.06f);
		bird.Settings().Move = { 1.0f, 0.0f, 0.0f };
		Play(6.0f);
		EXPECT_NEAR(Place(bird.Body).x, 6.0f, 1.0f); // It went over the step.
		EXPECT_NEAR(Place(bird.Body).y, height, 0.06f);
		EXPECT_NEAR(Place(bird.Body).z, 0.0f, 1e-3f);
	}

	TEST_F(CreatureTests, WalksInFlatGamesSeenFromAbove)
	{
		Physics.SetGravity(glm::vec3(0.0f));
		Walker crab;
		crab.Body = MakeFlat(ColliderComponent::Circle(0.3f), { 0.0f, 0.0f });
		crab.Body.AddComponent<CreatureComponent>().SeenFromAbove = true;
		for (const float side : { -1.0f, 1.0f })
			for (const float front : { -0.3f, 0.0f, 0.3f })
				AddLeg(crab, { { front, side * 0.2f, 0.0f }, { front * 1.8f, side * 0.6f, 0.0f }, { front * 2.2f, side * 0.9f, 0.0f } });
		crab.Settings().Move = { 0.5f, 0.35f, 0.0f };
		crab.Settings().Turn = 0.7f;
		int steps = 0;
		crab.Settings().OnStep = [&](const Footstep&) { ++steps; };
		const glm::vec3 speed = MeasureSpeed(crab.Body);
		EXPECT_NEAR(speed.x, 0.5f, 0.06f);
		EXPECT_NEAR(speed.y, 0.35f, 0.05f);
		EXPECT_NEAR(Physics.GetAngularVelocity(crab.Body).z, 0.7f, 0.1f);
		EXPECT_GT(steps, 10);
	}

	TEST_F(CreatureTests, TheGameCanMoveItItself)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.5f, 0.0f });
		spider.Body.GetComponent<Rigidbody3DComponent>().Type = BodyType::Kinematic;
		int steps = 0;
		spider.Settings().OnStep = [&](const Footstep& step) { ++steps; EXPECT_NEAR(step.Point.y, 0.0f, 0.02f); };
		for (int i = 0; i < 180; ++i)
		{
			Transform(spider.Body).Position.x += 1.0f / 60.0f;
			Advance();
		}
		EXPECT_GT(steps, 15); // The feet came along.
		for (Entity foot : spider.Feet)
			EXPECT_NEAR(Level->GetWorldPosition(foot).x, Place(spider.Body).x, 1.6f);
		EXPECT_NEAR(Place(spider.Body).y, 0.5f, 1e-3f);
	}

	TEST_F(CreatureTests, AHardHitKnocksItOver)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Settings().LimpAt = 3.0f;
		spider.Settings().LimpTime = 1.0f;
		Play(1.0f);
		Physics.AddVelocity(spider.Body, { 1.5f, 0.0f, 0.0f });
		Play(0.2f);
		EXPECT_FALSE(Creatures.GetState(spider.Body).IsLimp);
		Physics.AddVelocity(spider.Body, { 5.0f, 1.0f, 0.0f });
		Play(0.2f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).IsLimp);
		Play(4.0f);
		EXPECT_FALSE(Creatures.GetState(spider.Body).IsLimp);
		EXPECT_GT(Place(spider.Body).y, 0.44f);
	}

	TEST_F(CreatureTests, GoesOnWithoutALeg)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		Play(1.0f);
		spider.Settings().Move = { 0.0f, 0.0f, -1.0f };
		const entt::entity loose = Creatures.TearOff(spider.Feet[1]);
		ASSERT_TRUE(loose != entt::null);
		EXPECT_TRUE(Creatures.TearOff(spider.Feet[1]) == entt::null); // It is off already.
		const glm::vec3 speed = MeasureSpeed(spider.Body);
		EXPECT_EQ(Creatures.GetState(spider.Body).Legs, 5u);
		EXPECT_NEAR(-speed.z, 1.0f, 0.2f);
		EXPECT_FALSE(Entity(loose, Level.get()).GetParent());
		EXPECT_LT(Level->GetWorldPosition(Entity(loose, Level.get())).y, 0.2f); // It has fallen down.
	}

	TEST_F(CreatureTests, EveryFrameRateWalksTheSame)
	{
		float places[3];
		int i = 0;
		for (const float frame : { 1.0f / 60.0f, 1.0f / 144.0f, 1.0f / 25.0f })
		{
			CreatureWorld world;
			world.MakeFloor();
			Walker spider = world.MakeSpider({ 0.0f, 0.6f, 0.0f });
			spider.Settings().Move = { 0.0f, 0.0f, -1.5f };
			world.Play(4.0f, frame);
			places[i++] = Place(spider.Body).z;
		}
		EXPECT_NEAR(places[1], places[0], 0.06f);
		EXPECT_NEAR(places[2], places[0], 0.12f);
	}

	TEST_F(CreatureTests, StaysACreatureInFiles)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		auto& settings = spider.Settings();
		settings.Bounce = 0.6f;
		settings.StepHeight = 0.31f;
		settings.LimpAt = 7.0f;
		settings.Climbs = true;
		spider.Feet[2].GetComponent<LegComponent>().Rhythm = 0.4f;
		spider.Feet[2].GetComponent<LegComponent>().Thickness = 0.07f;
		auto& muscles = spider.Body.AddComponent<MuscleComponent>();
		muscles.BrainID = AssetID(0x1234567);
		muscles.Strength = 1.5f;
		muscles.GetsUp = false;

		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		PrefabSerializer prefabs(Level.get());
		const Entity copies[] = { loaded.FindEntityByUUID(spider.Body.GetUUID()), prefabs.DeserializeFromString(prefabs.SerializeToString(spider.Body)), Level->DuplicateEntity(spider.Body) };
		for (Entity copy : copies)
		{
			ASSERT_TRUE(copy);
			const auto& now = copy.GetComponent<CreatureComponent>();
			EXPECT_FLOAT_EQ(now.Bounce, 0.6f);
			EXPECT_FLOAT_EQ(now.StepHeight, 0.31f);
			EXPECT_FLOAT_EQ(now.LimpAt, 7.0f);
			EXPECT_TRUE(now.Climbs);
			const auto feet = FindFeet(copy);
			ASSERT_EQ(feet.size(), 6u);
			EXPECT_EQ(std::count_if(feet.begin(), feet.end(), [](Entity foot) { return foot.GetComponent<LegComponent>().Rhythm == 0.4f && foot.GetComponent<LegComponent>().Thickness == 0.07f; }), 1);
			ASSERT_TRUE(copy.HasComponent<MuscleComponent>());
			EXPECT_EQ(copy.GetComponent<MuscleComponent>().BrainID, AssetID(0x1234567));
			EXPECT_FLOAT_EQ(copy.GetComponent<MuscleComponent>().Strength, 1.5f);
			EXPECT_FALSE(copy.GetComponent<MuscleComponent>().GetsUp);
		}
	}

	TEST_F(CreatureTests, CanBeDeletedAtAnyTime)
	{
		MakeFloor();
		Walker spiders[4];
		for (int i = 0; i < 4; ++i)
			spiders[i] = MakeSpider({ i * 3.0f, 0.6f, 0.0f });
		Play(0.5f);
		Level->DestroyEntity(spiders[1].Body);
		Play(0.2f);
		spiders[0].Settings().IsLimp = true;
		Play(0.2f);
		Level->DestroyEntity(spiders[0].Body); // While it lies there
		Level->DestroyEntity(spiders[2].Hips[0]); // Only a leg
		Play(0.5f);
		EXPECT_EQ(Creatures.GetState(spiders[2].Body).Legs, 5u);
		spiders[3].Body.RemoveComponent<CreatureComponent>();
		Play(1.0f);
		EXPECT_LT(Place(spiders[3].Body).y, 0.3f); // Nothing holds it any more.
	}

	TEST_F(CreatureTests, ReadyMadeOnesStandAsTheyWereBuilt)
	{
		MakeFloor();
		const size_t legs[] = { 6, 8, 4, 2 };
		for (int i = 0; i < 4; ++i)
		{
			Entity creature = MakeCreature(*Level, static_cast<CreatureShape>(i), { i * 4.0f, 0.0f, 0.0f });
			const float height = Place(creature).y;
			Play(1.5f);
			EXPECT_EQ(FindFeet(creature).size(), legs[i]);
			EXPECT_EQ(Creatures.GetState(creature).Planted, legs[i]);
			EXPECT_NEAR(Place(creature).y, height, 0.05f);
		}
	}

	TEST_F(CreatureTests, HundredsAreQuick)
	{
		MakeFloor();
#ifdef NDEBUG
		const int count = 200;
#else
		const int count = 50;
#endif
		std::vector<Walker> spiders;
		for (int i = 0; i < count; ++i)
		{
			spiders.push_back(MakeSpider({ (i % 20) * 2.2f - 21.0f, 0.6f, (i / 20) * 2.2f - 21.0f }));
			spiders.back().Settings().Move = { 0.7f, 0.0f, 0.3f };
		}
		Play(1.0f);
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < 60; ++i)
			Creatures.OnUpdate(0.0f);
		const float perFrame = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() / 60.0f;
		RecordProperty("Milliseconds", std::to_string(perFrame));
		// Far more than it takes, so that a busy computer doesn't matter.
#ifdef NDEBUG
		EXPECT_LT(perFrame, 10.0f);
#else
		EXPECT_LT(perFrame, 200.0f);
#endif
	}

	// ------------------------------------------------------------------
	// Muscles

	class MuscleTests : public CreatureTests {};

	TEST_F(MuscleTests, WalkWithoutABrain)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Body.AddComponent<MuscleComponent>();
		Play(1.0f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).HasMuscles);
		EXPECT_FALSE(Creatures.GetState(spider.Body).HasBrain);
		EXPECT_EQ(Creatures.GetState(spider.Body).Planted, 6u);
		for (Entity foot : spider.Feet) // Real bodies carry it.
			EXPECT_TRUE(foot.GetParent().HasComponent<Rigidbody3DComponent>());
		int steps = 0;
		spider.Settings().OnStep = [&](const Footstep&) { ++steps; };
		spider.Settings().Move = { 0.0f, 0.0f, -1.0f };
		const glm::vec3 speed = MeasureSpeed(spider.Body);
		EXPECT_NEAR(-speed.z, 1.0f, 0.2f);
		EXPECT_GT(steps, 10);
		EXPECT_GT(GetUprightness(spider.Body), 0.95f);
	}

	TEST_F(MuscleTests, RestOnceItStandsStill)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Body.AddComponent<MuscleComponent>();
		Play(5.0f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).IsAsleep);
		EXPECT_FALSE(Physics.IsAwake(spider.Body));
		EXPECT_GT(Place(spider.Body).y, 0.4f);
	}

	TEST_F(MuscleTests, FallAndGetUpAgain)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Body.AddComponent<MuscleComponent>();
		Play(1.0f);
		spider.Settings().IsLimp = true;
		Play(1.5f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).IsLimp);
		EXPECT_FALSE(Creatures.GetState(spider.Body).HasMuscles);
		EXPECT_LT(Place(spider.Body).y, 0.35f);
		spider.Settings().IsLimp = false;
		Play(3.0f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).HasMuscles);
		EXPECT_GT(Place(spider.Body).y, 0.42f);
	}

	TEST_F(MuscleTests, GoOnWithoutALeg)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Body.AddComponent<MuscleComponent>();
		Play(1.0f);
		const entt::entity loose = Creatures.TearOff(spider.Feet[1]);
		ASSERT_TRUE(loose != entt::null);
		Play(2.0f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).HasMuscles);
		EXPECT_EQ(Creatures.GetState(spider.Body).Legs, 5u);
		EXPECT_GT(Place(spider.Body).y, 0.4f);
		EXPECT_LT(Level->GetWorldPosition(Entity(loose, Level.get())).y, 0.2f);
	}

	// Once things were deleted, new ones get their numbers in any order. A brain that learned to move the front
	// left leg still has to move that one.
	TEST_F(MuscleTests, KnowTheirLegsInAnyScene)
	{
		WalkPlan plan;
		plan.Legs.resize(6);
		// It wants the first foot far to the side and nothing else.
		std::vector<uint8_t> bytes = Brain({ Muscles::GetInputCount(plan), 8, Muscles::GetOutputCount(plan) }, 3).ToBytes();
		std::vector<float> wishes(Muscles::GetOutputCount(plan), 0.0f);
		wishes[1] = -3.0f;
		std::memcpy(bytes.data() + bytes.size() - wishes.size() * sizeof(float), wishes.data(), wishes.size() * sizeof(float));
		auto brain = std::make_shared<Brain>(*Brain::FromBytes(bytes));
		brain->Purpose = Muscles::GetPurpose(plan);

		for (uint32_t seed = 0; seed < 4; ++seed) // The first one is a new scene.
		{
			std::vector<glm::vec3> feet[2];
			for (int with = 0; with < 2; ++with)
			{
				CreatureWorld world;
				std::vector<Entity> old;
				for (int i = 0; seed > 0 && i < 200; ++i)
					old.push_back(world.Level->CreateEntity("Old"));
				std::shuffle(old.begin(), old.end(), std::mt19937(seed));
				for (Entity entity : old)
					world.Level->DestroyEntity(entity);

				world.MakeFloor();
				Entity spider = MakeCreature(*world.Level, CreatureShape::Spider, glm::vec3(0.0f));
				const auto tips = FindFeet(spider);
				const auto place = [&](Entity foot) { return world.Level->GetWorldPosition(foot) - world.Place(spider); };
				EXPECT_TRUE(std::is_sorted(tips.begin(), tips.end(), [&](Entity a, Entity b) { return place(a).z * 10.0f + place(a).x < place(b).z * 10.0f + place(b).x; }));
				spider.AddComponent<MuscleComponent>().Mind = with ? brain : nullptr;
				spider.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
				for (int step = 0; step < 50; ++step)
				{
					world.Advance();
					for (Entity foot : tips)
						feet[with].push_back(place(foot));
				}
			}
			std::array<float, 6> moved{};
			for (size_t i = 0; i < feet[0].size(); ++i)
				moved[i % 6] += (feet[1][i].x - feet[0][i].x) / 50.0f;
			const auto frontLeft = std::min_element(moved.begin(), moved.end()) - moved.begin();
			EXPECT_EQ(frontLeft, 0u) << "seed " << seed;
			EXPECT_LT(moved[0], -0.03f);
		}
	}

	TEST_F(MuscleTests, NoticeWhenTheirGroundMovesOrGoes)
	{
		Entity platform = Make(Collider3DComponent::Box({ 6.0f, 0.5f, 6.0f }), { 0.0f, -0.5f, 0.0f }, BodyType::Kinematic);
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Body.AddComponent<MuscleComponent>();
		Play(4.0f);
		ASSERT_TRUE(Creatures.GetState(spider.Body).IsAsleep);
		Physics.SetLinearVelocity(platform, { 1.0f, 0.0f, 0.0f });
		Play(2.0f);
		Physics.SetLinearVelocity(platform, glm::vec3(0.0f));
		EXPECT_NEAR(Place(spider.Body).x, 2.0f, 0.4f);
		Play(4.0f);
		ASSERT_TRUE(Creatures.GetState(spider.Body).IsAsleep);
		Level->DestroyEntity(platform);
		Play(1.0f);
		EXPECT_LT(Place(spider.Body).y, -2.0f);
	}

	TEST_F(MuscleTests, GoAsTheyCame)
	{
		MakeFloor();
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		Play(0.5f);
		spider.Body.AddComponent<MuscleComponent>();
		Play(1.5f);
		EXPECT_TRUE(Creatures.GetState(spider.Body).HasMuscles);
		spider.Body.RemoveComponent<MuscleComponent>();
		Play(1.5f);
		EXPECT_FALSE(Creatures.GetState(spider.Body).HasMuscles);
		EXPECT_NEAR(Place(spider.Body).y, 0.5f, 0.05f);
		for (Entity foot : spider.Feet)
		{
			EXPECT_FALSE(foot.GetParent().HasComponent<Rigidbody3DComponent>());
			EXPECT_FALSE(foot.GetParent().HasComponent<JointComponent>());
		}
	}

	TEST_F(MuscleTests, WalkInFlatGames)
	{
		MakeFlat(ColliderComponent::Box({ 50.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static);
		Walker bird = MakeFlatBird({ 0.0f, 0.85f });
		bird.Body.AddComponent<MuscleComponent>();
		Play(2.0f);
		EXPECT_TRUE(Creatures.GetState(bird.Body).HasMuscles);
		EXPECT_GT(Place(bird.Body).y, 0.7f);
		EXPECT_NEAR(Place(bird.Body).z, 0.0f, 1e-3f);
	}

}
