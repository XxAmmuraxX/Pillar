#include "CreatureFixture.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/Creatures/Muscles.h"
#include "Pillar/Creatures/WalkingSchool.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

using namespace Pillar;

namespace {

	// Without optimisation everything takes fifty times as long, so there it only has to work, not to get good.
#ifdef NDEBUG
	constexpr bool IsFast = true;
#else
	constexpr bool IsFast = false;
#endif

	SchoolSettings SmallSchool(uint32_t pupils = IsFast ? 96 : 12)
	{
		SchoolSettings settings;
		settings.Pupils = pupils;
		return settings;
	}

	class WalkingSchoolTests : public ::testing::Test, public CreatureWorld {};

	TEST_F(WalkingSchoolTests, TheExampleAloneCanWalk)
	{
		SchoolSettings easy = SmallSchool();
		easy.LostLegs = easy.Bumps = easy.Pushes = 0.0f;
		WalkingSchool school(MakeSpider({ 0.0f, 0.6f, 0.0f }).Body, easy);
		ASSERT_EQ(school.GetProblem(), "");
		const auto report = school.Examine(nullptr, 6.0f);
		EXPECT_GT(report.Reward, 0.5f);
		EXPECT_LT(report.Falls, 1.0f);
	}

	// What a lesson teaches is little, so it takes some of them. Compared with the example, they fall less often.
	TEST_F(WalkingSchoolTests, PractiseHelps)
	{
		WalkingSchool school([](Scene& scene) { return MakeCreature(scene, CreatureShape::Spider, glm::vec3(0.0f)); }, SmallSchool(IsFast ? 256 : 12));
		ASSERT_EQ(school.GetProblem(), "");
		const uint32_t lessons = IsFast ? 30 : 2;
		for (uint32_t i = 0; i < lessons; ++i)
			school.TeachLesson();
		EXPECT_EQ(school.GetReport().Lessons, lessons);
		EXPECT_GT(school.GetReport().Practice, 0.0f);
		if (!IsFast)
			return;
		EXPECT_GT(school.GetReport().Practice, 1.0f); // Hours, in some seconds
		const auto before = school.Examine(nullptr, 10.0f), after = school.Examine(school.GetBrain().get(), 10.0f);
		EXPECT_GT(after.Reward, before.Reward - 0.01f);
		EXPECT_LT(after.Falls, before.Falls);
	}

	TEST_F(WalkingSchoolTests, TheBrainFitsTheCreatureInTheGame)
	{
		WalkingSchool school(MakeSpider({ 0.0f, 0.6f, 0.0f }).Body, SmallSchool());
		school.TeachLesson();

		CreatureWorld world;
		world.MakeFloor();
		Entity spider = MakeCreature(*world.Level, CreatureShape::Spider, glm::vec3(0.0f));
		spider.AddComponent<MuscleComponent>().Mind = school.GetBrain();
		world.Play(1.0f);
		EXPECT_TRUE(world.Creatures.GetState(spider).HasBrain);
		spider.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		world.Play(2.0f);
		EXPECT_LT(world.Place(spider).z, -0.6f);

		// Another body can't use it, and says so instead of stumbling.
		Entity dog = MakeCreature(*world.Level, CreatureShape::Dog, { 5.0f, 0.0f, 0.0f });
		dog.AddComponent<MuscleComponent>().Mind = school.GetBrain();
		world.Play(0.5f);
		EXPECT_TRUE(world.Creatures.GetState(dog).HasMuscles);
		EXPECT_FALSE(world.Creatures.GetState(dog).HasBrain);

		// Brains can change while it walks.
		spider.GetComponent<MuscleComponent>().Mind = nullptr;
		world.Play(0.2f);
		EXPECT_FALSE(world.Creatures.GetState(spider).HasBrain);
		EXPECT_TRUE(world.Creatures.GetState(spider).HasMuscles);
	}

	TEST_F(WalkingSchoolTests, GoesOnWithWhatABrainKnows)
	{
		WalkingSchool first(MakeSpider({ 0.0f, 0.6f, 0.0f }).Body, SmallSchool(32));
		first.TeachLesson();
		WalkingSchool second(MakeSpider({ 5.0f, 0.6f, 0.0f }).Body, SmallSchool(32));
		EXPECT_TRUE(second.StartFrom(*first.GetBrain()));
		EXPECT_FALSE(second.StartFrom(Brain({ 3, 4, 2 }, 1)));
	}

	TEST_F(WalkingSchoolTests, SaysWhyItCantTeach)
	{
		EXPECT_NE(WalkingSchool(MakeCrate({ 0.0f, 1.0f, 0.0f }), SmallSchool(4)).GetProblem(), "");
		Entity noLegs = MakeCrate({ 0.0f, 1.0f, 0.0f });
		noLegs.AddComponent<CreatureComponent>();
		EXPECT_NE(WalkingSchool(noLegs, SmallSchool(4)).GetProblem(), "");
		Walker moved = MakeSpider({ 0.0f, 0.6f, 0.0f });
		moved.Body.GetComponent<Rigidbody3DComponent>().Type = BodyType::Kinematic;
		EXPECT_NE(WalkingSchool(moved.Body, SmallSchool(4)).GetProblem(), "");
	}

	// The editor trains on a thread of its own while its preview goes on.
	TEST_F(WalkingSchoolTests, WorksBesideTheGame)
	{
		WalkingSchool school(MakeSpider({ 0.0f, 0.6f, 0.0f }).Body, SmallSchool());
		std::thread other([&] { for (int i = 0; i < 3; ++i) school.TeachLesson(); });
		CreatureWorld world;
		world.MakeFloor();
		Walker spider = world.MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Settings().Move = { 0.0f, 0.0f, -1.0f };
		world.Play(3.0f);
		other.join();
		EXPECT_NEAR(world.Place(spider.Body).z, -2.8f, 0.5f);
		EXPECT_EQ(school.GetReport().Lessons, 3u);
	}

	// What the mirror says has to be what really happens: something that is pushed and told to go left has to
	// see and do the mirror image of what one does that goes right.
	TEST_F(WalkingSchoolTests, TheMirrorImageWalksTheOtherWay)
	{
		std::vector<std::vector<float>> seen[2];
		BrainMirror mirror;
		for (int side = 0; side < 2; ++side)
		{
			PhysicsWorld world;
			world.MakeFloor();
			Entity body = MakeCreature(*world.Level, CreatureShape::Spider, glm::vec3(0.0f));
			WalkPlan plan;
			plan.Kind = WalkKind::Solid;
			std::vector<LegChain> chains(6);
			std::vector<LegChain*> legs;
			const auto feet = FindFeet(body);
			for (size_t i = 0; i < feet.size(); ++i)
			{
				WalkPlan::Leg leg;
				ASSERT_TRUE(MeasureLeg(*world.Level, body, feet[i], WalkKind::Solid, chains[i], leg));
				plan.Legs.push_back(leg);
				legs.push_back(&chains[i]);
			}
			plan.WorkOut(glm::vec3(1.0f), 1.0f, 0.0f, 0.0f, true);
			world.Physics.OnUpdate(0.0f);
			const float way = side == 0 ? 1.0f : -1.0f;
			world.Physics.AddVelocity(body, { way * 0.6f, 0.2f, -0.4f }, { 0.4f, way * 0.7f, way * 0.5f });
			Muscles muscles;
			muscles.Start(*world.Level, world.Physics, body, plan, legs, {});
			muscles.SetClock(side * 0.5f); // Left legs step half a cycle after right ones.
			mirror = Muscles::GetMirror(plan);
			ASSERT_FALSE(mirror.IsEmpty());

			// Moves that have nothing to do with each other
			std::vector<float> moves(Muscles::GetOutputCount(plan)), own(moves.size());
			for (size_t i = 0; i < moves.size(); ++i)
				moves[i] = std::sin(i * 2.4f) * 0.5f;
			for (size_t i = 0; i < moves.size(); ++i)
				own[i] = side == 0 ? moves[i] : moves[mirror.OutputFrom[i]] * mirror.OutputSign[i];
			for (int turn = 0; turn < 3; ++turn)
			{
				seen[side].emplace_back(Muscles::GetInputCount(plan));
				muscles.See(world.Physics, { way * 0.8f, 0.0f, -0.6f }, way * 0.5f, seen[side].back().data());
				muscles.Decide(own.data());
				for (int step = 0; step < 2; ++step)
				{
					muscles.Pull(*world.Level, step / 60.0f);
					world.Physics.OnUpdate(world.Frame);
				}
			}
		}
		// Later on they drift apart a little, because the physics goes through the touches in another order.
		for (int turn = 0; turn < 3; ++turn)
		{
			ASSERT_EQ(mirror.InputFrom.size(), seen[0][turn].size());
			for (size_t i = 0; i < seen[0][turn].size(); ++i)
				EXPECT_NEAR(seen[1][turn][mirror.InputFrom[i]] * mirror.InputSign[i], seen[0][turn][i], turn < 2 ? 0.04f : 0.12f) << "turn " << turn << ", number " << i;
		}
		EXPECT_GT(std::abs(seen[0][2][0]) + std::abs(seen[0][2][1]), 0.01f); // It really was shaken.
	}

}
