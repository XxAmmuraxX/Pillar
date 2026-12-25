#include <gtest/gtest.h>

#include "CreatureFixture.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/Creatures/CreatureLegs.h"
#include "Pillar/Creatures/WalkPlan.h"
#include "Pillar/Creatures/WalkingSchool.h"
#include "Pillar/ECS/PrefabSerializer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numeric>

using namespace Pillar;

namespace {

	const std::filesystem::path Assets = std::filesystem::path(PILLAR_TEST_DATA) / "../../Sandbox/assets";
	constexpr float Pace = 1.4f;

	// The Matriarch of The Brood with real muscles: twenty tons on two huge limbs and six thin ones. Without her skin.
	class TwinTests : public ::testing::Test, public CreatureWorld
	{
	protected:
		Walker MakeTwin(const std::shared_ptr<const Brain>& mind = nullptr)
		{
			Walker twin;
			twin.Body = PrefabSerializer(Level.get()).DeserializeFromFile((Assets / "models/Mother/MotherLegs.prefab.json").string());
			if (!twin.Body)
				return twin;
			auto& place = Transform(twin.Body).Position;
			place = { 0.0f, place.y, 0.0f };
			twin.Feet = FindFeet(twin.Body);
			twin.Body.AddComponent<MuscleComponent>().Mind = mind;
			return twin;
		}
		float GetUpright(Entity body) { return (Transform(body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y; }

		struct Diary
		{
			glm::vec3 Way{ 0.0f }; // From start to end
			float Lowest = 1e9f, Highest = 0.0f, Upright = 1.0f, Aside = 0.0f;
			int MostInTheAir = 0;
		};
		// Walks along -Z. Somebody steers, as in the game.
		Diary Watch(Walker& twin, float seconds, float pace)
		{
			Diary diary;
			const glm::vec3 from = Place(twin.Body);
			twin.Settings().Move = { 0.0f, 0.0f, -pace };
			for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i)
			{
				const glm::vec3 looks = Transform(twin.Body).Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
				twin.Settings().Turn = pace > 0.0f ? glm::clamp(-std::atan2(-looks.x, -looks.z) * 0.6f, -0.3f, 0.3f) : 0.0f;
				Advance();
				const glm::vec3 now = Place(twin.Body);
				diary.Lowest = std::min(diary.Lowest, now.y);
				diary.Highest = std::max(diary.Highest, now.y);
				diary.Aside = std::max(diary.Aside, std::abs(now.x - from.x));
				diary.Upright = std::min(diary.Upright, GetUpright(twin.Body));
				diary.MostInTheAir = std::max(diary.MostInTheAir, 8 - static_cast<int>(Creatures.GetState(twin.Body).Planted));
			}
			diary.Way = Place(twin.Body) - from;
			return diary;
		}
	};

	TEST_F(TwinTests, StandsLikeAStatue)
	{
		MakeFloor();
		Walker twin = MakeTwin();
		ASSERT_EQ(twin.Feet.size(), 8u);
		Play(9.0f); // She was built standing higher, and first sinks down.
		const Diary diary = Watch(twin, 5.0f, 0.0f);
		std::printf("Stands %.3f m high, and moves by %.4f m in 5 s\n", diary.Highest, glm::length(diary.Way));
		EXPECT_EQ(Creatures.GetState(twin.Body).Planted, 8u);
		EXPECT_FALSE(Creatures.GetState(twin.Body).HasBrain);
		EXPECT_LT(glm::length(diary.Way), 0.002f);
		EXPECT_LT(diary.Highest - diary.Lowest, 0.002f);
		EXPECT_GT(diary.Upright, 0.9995f);
	}

	// Nothing moves her but her own joints.
	TEST_F(TwinTests, WalksWithHerOwnMuscles)
	{
		MakeFloor();
		Walker twin = MakeTwin();
		ASSERT_EQ(twin.Feet.size(), 8u);
		Play(2.0f);
		Watch(twin, 6.0f, Pace); // Until she is on her way
		const Diary diary = Watch(twin, 16.0f, Pace);
		std::printf("Walks %.2f m/s, %.2f to %.2f m high, upright %.4f, at most %.2f m aside, %d feet in the air\n", -diary.Way.z / 16.0f, diary.Lowest, diary.Highest, diary.Upright, diary.Aside, diary.MostInTheAir);
		EXPECT_NEAR(-diary.Way.z / 16.0f, Pace, 0.15f);
		EXPECT_LT(diary.Highest - diary.Lowest, 0.35f);
		EXPECT_GT(diary.Upright, 0.997f); // 4.4 degrees
		EXPECT_LT(diary.Aside, 1.0f);
		EXPECT_GE(diary.MostInTheAir, 2);
		EXPECT_LE(diary.MostInTheAir, 5);
		// Then she stops, and all of her feet are on the ground again.
		Watch(twin, 6.0f, 0.0f);
		EXPECT_EQ(Creatures.GetState(twin.Body).Planted, 8u);
		EXPECT_LT(glm::length(Physics.GetLinearVelocity(twin.Body)), 0.05f);
	}

	TEST_F(TwinTests, HerHugeLimbsCarryTheMost)
	{
		MakeFloor();
		Walker twin = MakeTwin();
		ASSERT_EQ(twin.Feet.size(), 8u);
		Play(4.0f);
		std::vector<float> loads;
		for (Entity foot : twin.Feet)
			loads.push_back(Creatures.GetLoad(foot));
		std::printf("Her feet carry");
		for (float load : loads)
			std::printf(" %.0f%%", 100.0f * load);
		std::printf("\n");
		EXPECT_NEAR(std::accumulate(loads.begin(), loads.end(), 0.0f), 1.0f, 0.01f);
		for (size_t i = 0; i < loads.size(); ++i)
		{
			EXPECT_GT(loads[i], 0.0f);
			for (size_t k = 0; k < loads.size(); ++k)
				if (twin.Feet[i].GetComponent<LegComponent>().Share > 2.0f * twin.Feet[k].GetComponent<LegComponent>().Share)
				{
					EXPECT_GT(loads[i], loads[k]);
				}
		}
	}

	TEST_F(TwinTests, StaysOnHerFeetWhenSheIsPushed)
	{
#ifdef NDEBUG
		const std::vector<float> pushes{ -2.5f, 2.5f, -4.0f, 4.0f }; // To the left and to the right, in m/s
#else
		const std::vector<float> pushes{ -4.0f }; // Without optimisation, everything takes fifty times as long.
#endif
		for (const float push : pushes)
		{
			const Entity floor = MakeFloor();
			Walker twin = MakeTwin();
			ASSERT_EQ(twin.Feet.size(), 8u);
			Play(2.0f);
			Watch(twin, 5.0f, Pace);
			Physics.AddImpulse(twin.Body, { push * Physics.GetMass(twin.Body), 0.0f, 0.0f });
			const Diary diary = Watch(twin, 9.0f, Pace);
			std::printf("Pushed by %+.1f m/s: %.2f m aside, upright %.4f, %.2f m lower\n", push, diary.Aside, diary.Upright, diary.Highest - diary.Lowest);
			EXPECT_GT(diary.Aside, 0.25f); // It did move her.
			EXPECT_LT(diary.Aside, 2.5f);
			EXPECT_GT(diary.Upright, 0.98f);
			EXPECT_LT(diary.Highest - diary.Lowest, 0.8f);
			EXPECT_NEAR(-diary.Way.z / 9.0f, Pace, 0.25f); // And she goes on.
			Level->DestroyEntity(twin.Body);
			Level->DestroyEntity(floor);
			Play(0.1f);
		}
	}

	TEST_F(TwinTests, WalksWithWhatSheHasLearned)
	{
		const auto mind = Brain::Load(Assets / "brains/matriarch.brain");
		ASSERT_TRUE(mind);
		MakeFloor();
		Walker twin = MakeTwin(mind);
		ASSERT_EQ(twin.Feet.size(), 8u);
		Play(2.0f);
		EXPECT_TRUE(Creatures.GetState(twin.Body).HasBrain); // It fits her.
		Watch(twin, 6.0f, Pace);
		const Diary diary = Watch(twin, 12.0f, Pace);
		std::printf("Walks %.2f m/s, %.2f to %.2f m high, upright %.4f, at most %.2f m aside\n", -diary.Way.z / 12.0f, diary.Lowest, diary.Highest, diary.Upright, diary.Aside);
		EXPECT_NEAR(-diary.Way.z / 12.0f, Pace, 0.15f);
		EXPECT_LT(diary.Highest - diary.Lowest, 0.6f);
		EXPECT_GT(diary.Upright, 0.99f);
		EXPECT_LT(diary.Aside, 1.2f);
	}

#ifdef NDEBUG
	// She gets pushed by 8 m/s, from all sides and in the middle of all kinds of steps.
	TEST_F(TwinTests, WhatSheHasLearnedCatchesHer)
	{
		const auto mind = Brain::Load(Assets / "brains/matriarch.brain");
		ASSERT_TRUE(mind);
		MakeFloor();
		const char* sides[] = { "to the right", "back", "to the left", "ahead" };
		int falls[2] = {};
		for (int learned = 0; learned < 2; ++learned)
		{
			std::printf(learned ? "With her brain, she falls" : "Without a brain, she falls");
			for (int side = 0; side < 4; ++side)
			{
				int here = 0;
				for (int step = 0; step < 8; ++step)
				{
					Walker twin = MakeTwin(learned ? mind : nullptr);
					Play(2.0f);
					Watch(twin, 4.0f + 0.43f * step, Pace);
					const float way = glm::radians(90.0f * side + 20.0f);
					Physics.AddImpulse(twin.Body, glm::vec3(std::cos(way), 0.0f, std::sin(way)) * 8.0f * Physics.GetMass(twin.Body));
					const Diary diary = Watch(twin, 9.0f, Pace);
					here += diary.Upright < 0.6f || diary.Lowest < 6.0f;
					Level->DestroyEntity(twin.Body);
					Play(0.1f);
				}
				std::printf(" %d of 8 times when pushed %s%s", here, sides[side], side < 3 ? "," : "\n");
				falls[learned] += here;
			}
		}
		EXPECT_GE(falls[0], 4); // Otherwise this says nothing.
		EXPECT_LE(falls[1], 1);
	}

	// In school she also loses legs. The score isn't compared: it takes points off for every foot that is somewhere else than in
	// the example, and such steps are how she catches herself.
	TEST_F(TwinTests, PractiseHasHelpedHer)
	{
		const auto mind = Brain::Load(Assets / "brains/matriarch.brain");
		ASSERT_TRUE(mind);
		SchoolSettings settings;
		settings.Pupils = 128;
		settings.LostLegs = 0.25f;
		settings.Bumps = 0.02f;
		settings.Pushes = 2.5f;
		settings.Hurry = 1.0f;
		WalkingSchool school(MakeTwin().Body, settings);
		ASSERT_EQ(school.GetProblem(), "");
		const auto before = school.Examine(nullptr, 16.0f), after = school.Examine(mind.get(), 16.0f);
		std::printf("Without a brain: score %.3f, %.2f falls a minute, speed off by %.2f m/s\n", before.Reward, before.Falls, before.SpeedOff);
		std::printf("With her brain:  score %.3f, %.2f falls a minute, speed off by %.2f m/s\n", after.Reward, after.Falls, after.SpeedOff);
		EXPECT_LT(after.Falls, 0.75f * before.Falls);
		EXPECT_LT(after.SpeedOff, 0.95f * before.SpeedOff);
		EXPECT_GT(after.Reward, before.Reward - 0.03f);
	}
#endif

	// What is made for giants must not change the small ones: their brains learned without it.
	TEST_F(TwinTests, OnlyGiantsAreSlow)
	{
		const auto measure = [&](Entity body) {
			WalkPlan plan;
			for (Entity foot : FindFeet(body))
			{
				LegChain chain;
				WalkPlan::Leg leg;
				if (MeasureLeg(*Level, body, foot, WalkKind::Solid, chain, leg, foot.GetComponent<LegComponent>().FootParts))
					plan.Legs.push_back(leg);
			}
			const auto& creature = body.GetComponent<CreatureComponent>();
			plan.WorkOut(Transform(body).Scale, creature.Height, creature.MaxSpeed, creature.StepTime, true, 1.0f, creature.Heft);
			return plan;
		};
		for (const CreatureShape shape : { CreatureShape::Spider, CreatureShape::Crab, CreatureShape::Dog, CreatureShape::Strider })
		{
			const WalkPlan plan = measure(MakeCreature(*Level, shape, { 40.0f, 0.0f, 0.0f }));
			EXPECT_EQ(plan.GetSlowness(), 1.0f);
			EXPECT_GT(plan.GetQuickness(), 0.4f);
		}
		const WalkPlan plan = measure(MakeTwin().Body);
		std::printf("The giant is %.2f times as slow, and has a quickness of %.3f\n", plan.GetSlowness(), plan.GetQuickness());
		EXPECT_GT(plan.GetSlowness(), 2.5f);
		EXPECT_LT(plan.GetQuickness(), 0.2f);
	}
}
