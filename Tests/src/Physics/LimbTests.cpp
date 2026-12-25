// Limbs that are legs and arms in turns: a small body that walks on four, lifts two of them to reach for things, and
// comes down on them again
#include "../Assets/AssetTestFolder.h"
#include "BodyFixture.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace Pillar;

namespace {

	// Two thin legs behind, and two arms with large hands in front. Those hang from a bone of its back, so it can get up.
	struct FourLimbs
	{
		Entity Body, Chest;
		std::array<Entity, 2> Shoulders, Hands, Palms, Feet; // The palms stand on the ground, and the hands are above them.
		std::array<Entity, 2> Aims;                          // In front of its chest
		std::vector<Entity> Bones;                           // Of the arms, with all fingers
		std::vector<TransformComponent> Built;

		static FourLimbs Make(CreatureWorld& world, const glm::vec3& ground, float handsLower = 0.0f)
		{
			FourLimbs made;
			made.Body = world.Make(Collider3DComponent::Box({ 0.2f, 0.14f, 0.42f }), ground + glm::vec3(0.0f, 1.0f, 0.0f), BodyType::Dynamic, 40.0f);
			made.Body.AddComponent<CreatureComponent>();
			const glm::vec3 chest(0.0f, 0.05f, -0.2f);
			made.Chest = world.Hang(made.Body, chest);
			for (int side = 0; side < 2; ++side)
			{
				const float x = side == 0 ? -1.0f : 1.0f;
				const glm::vec3 shoulder(0.26f * x, 0.02f, -0.45f), elbow(0.58f * x, -0.28f, -0.36f), wrist(0.46f * x, -0.9f - handsLower, -0.62f), palm(0.46f * x, -1.0f - handsLower, -0.74f);
				Entity upper = world.Hang(made.Chest, shoulder - chest), lower = world.Hang(upper, elbow - shoulder), hand = world.Hang(lower, wrist - elbow);
				made.Bones.insert(made.Bones.end(), { upper, lower, hand });
				for (int finger = 0; finger < 4; ++finger)
				{
					Entity bone = world.Hang(hand, { (finger - 1.5f) * 0.05f, -0.055f, -0.1f });
					made.Bones.push_back(bone);
					for (int i = 0; i < 2; ++i)
						made.Bones.push_back(bone = world.Hang(bone, { (finger - 1.5f) * 0.01f, -0.018f, -0.075f }));
				}
				made.Shoulders[side] = upper;
				made.Hands[side] = hand;
				made.Palms[side] = world.Hang(hand, palm - wrist);
				made.Bones.push_back(made.Palms[side]);
				auto& leg = made.Palms[side].AddComponent<LegComponent>();
				leg.Parts = 3;
				leg.FootParts = 1;
				leg.LiesFlat = true;
				auto& arm = hand.AddComponent<ArmComponent>();
				arm.Parts = 2;
				arm.Mode = ArmMode::Off;
				arm.Palm = { 0.0f, -1.0f, 0.0f };

				Entity thigh = world.Hang(made.Body, { 0.18f * x, -0.05f, 0.42f }), shin = world.Hang(thigh, { 0.04f * x, -0.37f, -0.2f });
				made.Feet[side] = world.Hang(shin, { -0.02f * x, -0.58f, 0.18f });
				made.Feet[side].AddComponent<LegComponent>();
				made.Aims[side] = world.Hang(made.Body, { 0.62f * x, 0.35f, -1.15f });
			}
			for (Entity bone : made.Bones)
				made.Built.push_back(bone.GetComponent<TransformComponent>());
			return made;
		}
		CreatureComponent& Walk() { return Body.GetComponent<CreatureComponent>(); }
		LegComponent& Leg(int side) { return Palms[side].GetComponent<LegComponent>(); }
		ArmComponent& Arm(int side) { return Hands[side].GetComponent<ArmComponent>(); }
		void Reach()
		{
			for (int side = 0; side < 2; ++side)
			{
				Leg(side).IsFree = true;
				Arm(side).Mode = ArmMode::Reaches;
				Arm(side).TargetUUID = Aims[side].GetUUID();
				Arm(side).Target = Arm(side).TargetNormal = glm::vec3(0.0f);
			}
		}
		void ComeDown()
		{
			for (int side = 0; side < 2; ++side)
			{
				Leg(side).IsFree = false;
				Arm(side).Mode = ArmMode::Off;
			}
		}
	};

	// Watches where bones are drawn. Anything that jumps shows as a sudden change of speed.
	class Watcher
	{
	public:
		explicit Watcher(const std::vector<Entity>& bones) : m_Bones(bones) {}
		template <typename Seen>
		void Look(float seconds, const Seen& seen)
		{
			std::vector<glm::vec3> now;
			for (Entity bone : m_Bones)
				now.push_back(seen(bone));
			for (size_t i = 0; i < now.size() && !m_Last.empty(); ++i)
			{
				const glm::vec3 moved = now[i] - m_Last[i];
				Fastest = std::max(Fastest, glm::length(moved) / seconds);
				if (!m_Moved.empty())
					Jolt = std::max(Jolt, glm::distance(moved, m_Moved[i]));
			}
			if (!m_Last.empty())
			{
				m_Moved.resize(now.size());
				for (size_t i = 0; i < now.size(); ++i)
					m_Moved[i] = now[i] - m_Last[i];
			}
			m_Last = now;
		}
		void Forget() { Fastest = Jolt = 0.0f; }

		float Fastest = 0.0f; // In metres per second
		float Jolt = 0.0f;    // How much further a bone has moved than in the picture before, in metres

	private:
		std::vector<Entity> m_Bones;
		std::vector<glm::vec3> m_Last, m_Moved;
	};

	struct Pictures
	{
		const char* Name;
		float Seconds;
		bool RunsAlongside;
	};
	class LimbPictureTests : public ::testing::TestWithParam<Pictures>, public BodyWorld
	{
	};
	class LimbTests : public ::testing::Test, public BodyWorld
	{
	};

	TEST_P(LimbPictureTests, WalksReachesAndWalksAgain)
	{
		const float frame = GetParam().Seconds;
		Physics.SetRunsAlongside(GetParam().RunsAlongside);
		MakeFloor();
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		Watcher watch(child.Bones);
		float lowest = 100.0f, highest = 0.0f, upright = 1.0f;
		const auto play = [&](float seconds, auto&& each)
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / frame)); i < count; ++i)
			{
				Advance(frame);
				Drawn();
				watch.Look(frame, [&](Entity bone) { return Seen(bone); });
				const float height = Seen(child.Body).y;
				lowest = std::min(lowest, height);
				highest = std::max(highest, height);
				upright = std::min(upright, (Transform(child.Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y);
				each((i + 1) * frame);
			}
		};
		const auto nothing = [](float) {};
		play(1.0f, nothing);
		EXPECT_EQ(Creatures.GetState(child.Body).Legs, 4u);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 4u);
		EXPECT_TRUE(Bodies.GetArm(child.Hands[0]).IsOff);
		child.Walk().Move = { 0.0f, 0.0f, -0.5f };
		lowest = 100.0f, highest = 0.0f;
		play(4.0f, nothing);
		const float walksLow = lowest, walksHigh = highest, usual = watch.Jolt, usually = watch.Fastest;

		// Up, while it still walks
		watch.Forget();
		child.Reach();
		play(0.15f, nothing);
		const float jolt = watch.Jolt;
		child.Walk().Move = glm::vec3(0.0f);
		play(1.35f, nothing);
		const float up = watch.Fastest;
		for (int side = 0; side < 2; ++side)
		{
			EXPECT_TRUE(Bodies.GetArm(child.Hands[side]).HasArrived);
			EXPECT_FALSE(Bodies.GetArm(child.Hands[side]).IsOff);
			EXPECT_FALSE(Creatures.IsPlanted(child.Palms[side]));
			EXPECT_LT(glm::distance(Creatures.GetFootPosition(child.Palms[side]), Seen(child.Palms[side])), 1e-4f);
			EXPECT_GT(Seen(child.Hands[side]).y, 0.9f);
		}
		EXPECT_EQ(Creatures.GetState(child.Body).Legs, 2u);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 2u);

		// It goes on two legs.
		child.Walk().Move = { 0.0f, 0.0f, -0.25f };
		const float from = Place(child.Body).z;
		int steps = 0, late = 0;
		std::array<bool, 2> stood{ true, true };
		play(4.0f, [&](float)
		{
			for (int side = 0; side < 2; ++side)
			{
				const bool stands = Creatures.IsPlanted(child.Feet[side]);
				steps += stood[side] && !stands;
				stood[side] = stands;
				late += !Bodies.GetArm(child.Hands[side]).HasArrived;
			}
		});
		const float went = from - Place(child.Body).z, standsLow = lowest, standsHigh = highest;

		// Down
		watch.Forget();
		child.ComeDown();
		std::array<float, 2> landed{};
		float jumped = 0.0f, slipped = 0.0f, high = 0.0f;
		std::array<glm::vec3, 2> stand{};
		std::array<int, 2> stands{};
		play(1.0f, [&](float time)
		{
			if (time < 0.05f)
				jumped = watch.Jolt;
			for (int side = 0; side < 2; ++side)
			{
				stands[side] = Creatures.IsPlanted(child.Palms[side]) ? stands[side] + 1 : 0;
				if (stands[side] == 1 && landed[side] == 0.0f)
					landed[side] = time;
				const glm::vec3 now = Seen(child.Palms[side]);
				if (stands[side] > static_cast<int>(std::ceil(0.05f / frame))) // What is drawn is up to three steps of the physics behind.
				{
					slipped = std::max(slipped, glm::distance(now, stand[side]));
					high = std::max(high, std::abs(now.y));
				}
				stand[side] = now;
			}
		});
		const float down = watch.Fastest;
		std::array<int, 2> walks{};
		std::array<bool, 2> was{ true, true };
		child.Walk().Move = { 0.0f, 0.0f, -0.5f };
		play(4.0f, [&](float)
		{
			for (int side = 0; side < 2; ++side)
			{
				const bool is = Creatures.IsPlanted(child.Palms[side]);
				walks[side] += was[side] && !is;
				was[side] = is;
			}
		});
		child.Walk().Move = glm::vec3(0.0f);
		play(3.0f, nothing);
		std::printf("%s: height %.3f to %.3f while it walks, %.3f to %.3f with its arms up, upright %.4f, went %.2f m with %d steps on two legs\n", GetParam().Name, walksLow, walksHigh, standsLow, standsHigh, upright, went, steps);
		std::printf("   usual: %.1f m/s, jolt %.4f m. Up: %.1f m/s, jolt %.4f. Down: %.1f m/s, jolt %.4f, stands after %.3f and %.3f s, slips %.5f, height %.5f, steps again %d %d\n", usually, usual, up, jolt, down, jumped, landed[0], landed[1], slipped, high, walks[0], walks[1]);
		EXPECT_LT(walksLow - standsLow, 0.04f);
		EXPECT_LT(standsHigh - walksHigh, 0.04f);
		EXPECT_GT(upright, 0.985f);
		EXPECT_NEAR(went, 1.0f, 0.15f);
		EXPECT_GE(steps, 4);
		EXPECT_EQ(late, 0);
		EXPECT_LT(jolt, 1.5f * usual);
		EXPECT_LT(jumped, 1.5f * usual);
		EXPECT_LT(up, 8.0f);
		EXPECT_LT(down, 12.0f);
		for (int side = 0; side < 2; ++side)
		{
			EXPECT_GT(landed[side], 0.1f);
			EXPECT_LT(landed[side], 0.45f);
			EXPECT_GE(walks[side], 2);
			EXPECT_TRUE(Creatures.IsPlanted(child.Palms[side]));
		}
		EXPECT_LT(slipped, 0.002f);
		EXPECT_LT(high, 0.002f);
		// Nothing of the arm is left in its bones.
		for (size_t i = 0; i < child.Bones.size(); ++i)
		{
			EXPECT_EQ(Place(child.Bones[i]), child.Built[i].Position) << i;
			if (child.Bones[i].GetParent() != child.Hands[0].GetParent() && child.Bones[i] != child.Hands[0] && child.Bones[i] != child.Hands[1] && i % 16 >= 3)
				EXPECT_LT(1.0f - std::abs(glm::dot(Transform(child.Bones[i]).Rotation, child.Built[i].Rotation)), 1e-5f) << i;
		}
		EXPECT_TRUE(Creatures.GetState(child.Body).IsAsleep);
	}

	INSTANTIATE_TEST_SUITE_P(Physics, LimbPictureTests, ::testing::Values(Pictures{ "Sixty", 1.0f / 60.0f, false }, Pictures{ "SixtyAlongside", 1.0f / 60.0f, true }, Pictures{ "Many", 1.0f / 240.0f, false }, Pictures{ "ManyAlongside", 1.0f / 240.0f, true }, Pictures{ "Few", 1.0f / 30.0f, false }),
		[](const auto& info) { return std::string(info.param.Name); });

	// Its chest goes up until it stands like a person, and its hands can't get to the ground from there. Then it falls.
	TEST_F(LimbTests, CatchesItselfWithItsHands)
	{
		MakeFloor();
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		Play(1.0f);
		child.Reach();
		const TransformComponent built = Transform(child.Chest);
		const auto lean = [&](float share)
		{
			const glm::vec3 hips(0.0f, -0.05f, 0.42f);
			const glm::quat turn = glm::angleAxis(1.2f * share, glm::vec3(1.0f, 0.0f, 0.0f));
			Transform(child.Chest).Position = hips + turn * (built.Position - hips);
			Transform(child.Chest).Rotation = turn;
		};
		for (int i = 1; i <= 90; ++i)
		{
			lean(glm::smoothstep(0.0f, 1.0f, i / 90.0f));
			Advance();
		}
		Play(0.5f);
		Drawn();
		EXPECT_GT(Seen(child.Shoulders[0]).y, 1.7f);
		EXPECT_NEAR(Seen(child.Body).y, 1.0f, 0.02f);
		child.ComeDown();
		std::array<float, 2> landed{};
		float inReach = 0.0f, lowest = 1.0f;
		for (int i = 1; i <= 60; ++i)
		{
			const float time = i * Frame, fallen = std::min(time / 0.45f, 1.0f);
			lean(1.0f - fallen * fallen);
			Advance();
			Drawn();
			for (int side = 0; side < 2; ++side)
			{
				if (landed[side] == 0.0f && Creatures.IsPlanted(child.Palms[side]))
					landed[side] = time;
				if (inReach == 0.0f && glm::distance(Seen(child.Shoulders[side]), glm::vec3(0.46f * (side * 2 - 1), 0.1f, -0.62f)) < 1.1f)
					inReach = time;
			}
			for (Entity bone : child.Bones)
				lowest = std::min(lowest, Seen(bone).y);
		}
		std::printf("falls: the ground is in reach after %.3f s, stands on its hands after %.3f and %.3f s, lowest %.3f m, height %.3f\n", inReach, landed[0], landed[1], lowest, Seen(child.Body).y);
		for (int side = 0; side < 2; ++side)
		{
			EXPECT_GT(landed[side], 0.0f);
			EXPECT_LT(landed[side], 0.55f); // The fall takes 0.45 s.
			EXPECT_LT(landed[side], inReach + 0.2f);
		}
		EXPECT_GT(lowest, -0.03f);
		Play(1.0f);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 4u);
	}

	// The straight way down from there leads through its shoulders. Its elbows would whip around.
	TEST_F(LimbTests, HandsGoAroundItsShoulders)
	{
		MakeFloor();
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		for (int side = 0; side < 2; ++side)
			Transform(child.Aims[side]).Position = { 0.3f * (side * 2 - 1), 1.25f, -0.5f };
		Watcher watch({ child.Bones[1], child.Bones[child.Bones.size() / 2 + 1] });
		float closest = 10.0f, landed = 0.0f;
		const auto play = [&](float seconds)
		{
			for (int i = 0; i < static_cast<int>(seconds * 240.0f); ++i)
			{
				Advance(Frame * 0.25f);
				Drawn();
				watch.Look(Frame * 0.25f, [&](Entity bone) { return Seen(bone); });
				for (int side = 0; side < 2; ++side)
					closest = std::min(closest, glm::distance(Seen(child.Shoulders[side]), Seen(child.Hands[side])));
				if (landed == 0.0f && Creatures.GetState(child.Body).Planted == 4)
					landed = i / 240.0f;
			}
		};
		play(1.0f);
		watch.Forget();
		child.Reach();
		play(1.5f);
		const float up = watch.Fastest, upJolt = watch.Jolt, near1 = closest;
		EXPECT_TRUE(Bodies.GetArm(child.Hands[0]).HasArrived);
		EXPECT_GT(Seen(child.Hands[0]).y, 1.7f);
		watch.Forget();
		landed = 0.0f;
		closest = 10.0f;
		child.ComeDown();
		play(1.0f);
		std::printf("around the shoulder: up with elbows at %.1f m/s, jolt %.4f, hands no closer than %.2f m. Down in %.3f s with %.1f m/s, jolt %.4f, %.2f m\n", up, upJolt, near1, landed, watch.Fastest, watch.Jolt, closest);
		EXPECT_GT(near1, 0.38f);
		EXPECT_GT(closest, 0.38f);
		EXPECT_LT(up, 6.0f);
		EXPECT_LT(watch.Fastest, 12.0f);
		EXPECT_GT(landed, 0.2f);
		EXPECT_LT(landed, 0.45f);
	}

	// It sleeps while the game moves its back. When that sinks quickly, its hands have to hurry.
	TEST_F(LimbTests, HurriesWhenItsShouldersSink)
	{
		MakeFloor();
		std::array<float, 2> landed{};
		for (int falls = 0; falls < 2; ++falls)
		{
			FourLimbs child = FourLimbs::Make(*this, { falls * 4.0f, 0.0f, 0.0f });
			child.Reach();
			const TransformComponent built = Transform(child.Chest);
			const auto lift = [&](float height) { Transform(child.Chest).Position = built.Position + glm::vec3(0.0f, height, 0.0f); };
			lift(0.2f);
			Play(3.0f);
			EXPECT_TRUE(Creatures.GetState(child.Body).IsAsleep);
			for (int i = 1; i <= 12; ++i) // 0.2 m in 0.2 s, or in 2 s
			{
				lift(0.2f - (falls ? 0.2f : 0.02f) * i / 12.0f);
				Advance();
			}
			child.ComeDown();
			for (int i = 1; i <= 60 && landed[falls] == 0.0f; ++i)
			{
				Advance();
				if (Creatures.GetState(child.Body).Planted == 4)
					landed[falls] = i * Frame;
			}
		}
		std::printf("shoulders sink slowly: stands on its hands after %.3f s, quickly: %.3f s\n", landed[0], landed[1]);
		EXPECT_GT(landed[1], 0.0f);
		EXPECT_LT(landed[1], 0.25f);
		EXPECT_GT(landed[0], 1.4f * landed[1]);
	}

	TEST_F(LimbTests, ComesDownAsQuicklyAsAsked)
	{
		MakeFloor();
		// One that is told how long its step takes, and one that falls through the air
		FourLimbs told = FourLimbs::Make(*this, { -4.0f, 0.0f, 0.0f }), falls = FourLimbs::Make(*this, { 4.0f, 1.2f, 0.0f });
		for (int side = 0; side < 2; ++side)
			told.Leg(side).StepTime = 0.25f;
		told.Reach();
		falls.Reach();
		Play(0.2f);
		falls.ComeDown();
		float landed = 0.0f;
		for (int i = 1; i <= 120 && landed == 0.0f; ++i)
		{
			Advance();
			if (Creatures.GetState(falls.Body).Planted == 4)
				landed = i * Frame;
		}
		EXPECT_GT(landed, 0.0f);
		EXPECT_LT(landed, 0.55f); // It falls for 0.5 s all in all.
		Play(1.0f);
		EXPECT_NEAR(Place(falls.Body).y, 1.0f, 0.02f);
		told.ComeDown();
		float slowest = 0.0f;
		for (int i = 1; i <= 60; ++i)
		{
			Advance();
			for (int side = 0; side < 2; ++side)
				if (!Creatures.IsPlanted(told.Palms[side]))
					slowest = i * Frame;
		}
		std::printf("comes down: %.3f s when told so, %.3f s after a fall\n", slowest + Frame, landed);
		EXPECT_NEAR(slowest + Frame, 0.25f, 0.02f);
	}

	TEST_F(LimbTests, StaysAsHighAndLevelAsBefore)
	{
		MakeFloor();
		struct Case { float Lower, Height; };
		std::vector<Case> cases{ { 0.0f, 1.0f }, { 0.04f, 1.0f }, { -0.08f, 1.0f }, { 0.08f, 0.8f } };
		std::vector<FourLimbs> children;
		for (size_t i = 0; i < cases.size(); ++i)
		{
			children.push_back(FourLimbs::Make(*this, { i * 4.0f - 6.0f, 0.1f, 0.0f }, cases[i].Lower));
			children.back().Walk().Height = cases[i].Height;
		}
		const auto look = [&]
		{
			std::vector<std::pair<float, glm::vec3>> all;
			for (FourLimbs& child : children)
				all.push_back({ Place(child.Body).y, Transform(child.Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f) });
			return all;
		};
		Play(2.5f);
		const auto before = look();
		for (FourLimbs& child : children)
			child.Reach();
		Play(2.5f);
		const auto up = look();
		for (FourLimbs& child : children)
			child.ComeDown();
		Play(2.5f);
		const auto after = look();
		for (size_t i = 0; i < cases.size(); ++i)
		{
			std::printf("hands %.2f m lower, height %.1f: stands at %.4f, %.4f with its arms up, %.4f after that. Leans by %.4f, then %.4f, then %.4f\n", cases[i].Lower, cases[i].Height, before[i].first, up[i].first, after[i].first, before[i].second.z, up[i].second.z, after[i].second.z);
			EXPECT_NEAR(up[i].first, before[i].first, 0.003f) << i;
			EXPECT_NEAR(after[i].first, before[i].first, 0.003f) << i;
			EXPECT_LT(glm::distance(up[i].second, before[i].second), 0.004f) << i;
			EXPECT_LT(glm::distance(after[i].second, before[i].second), 0.004f) << i;
			EXPECT_EQ(Creatures.GetState(children[i].Body).Planted, 4u) << i;
		}
	}

	// Asked for both by mistake
	TEST(LimbsInTwoWorlds, TheLegWins)
	{
		AssetTests::LogCapture log;
		std::array<std::vector<TransformComponent>, 2> ways;
		for (int both = 0; both < 2; ++both)
		{
			BodyWorld world;
			world.MakeFloor();
			FourLimbs child = FourLimbs::Make(world, glm::vec3(0.0f));
			for (int side = 0; side < 2; ++side)
			{
				if (both == 0)
					child.Hands[side].RemoveComponent<ArmComponent>();
				else
					child.Arm(side).Mode = ArmMode::Reaches;
			}
			child.Walk().Move = { 0.1f, 0.0f, -0.6f };
			for (int i = 0; i < 180; ++i)
			{
				world.Advance();
				for (Entity bone : child.Bones)
					ways[both].push_back(bone.GetComponent<TransformComponent>());
				if (both == 1)
					EXPECT_TRUE(world.Bodies.GetArm(child.Hands[0]).IsOff);
			}
		}
		ASSERT_EQ(ways[0].size(), ways[1].size());
		size_t others = 0;
		for (size_t i = 0; i < ways[0].size(); ++i)
			others += ways[0][i] != ways[1][i];
		EXPECT_EQ(others, 0u);
		EXPECT_EQ(log.Count("The leg wins"), 2); // Once for each arm
	}

	TEST_F(LimbTests, GoesLimpAndGetsUpWithItsArmsFree)
	{
		MakeFloor();
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		Play(1.0f);
		child.Reach();
		Play(1.5f);
		EXPECT_TRUE(Bodies.GetArm(child.Hands[0]).HasArrived);
		child.Walk().IsLimp = true;
		Play(1.5f);
		Drawn();
		for (int side = 0; side < 2; ++side)
		{
			EXPECT_TRUE(Bodies.GetArm(child.Hands[side]).IsOff);
			EXPECT_LT(Seen(child.Hands[side]).y, 0.5f);
			EXPECT_TRUE(child.Shoulders[side].HasComponent<Rigidbody3DComponent>());
		}
		child.Walk().IsLimp = false;
		Watcher watch(child.Bones);
		for (int i = 0; i < 720; ++i)
		{
			Advance(Frame * 0.25f);
			Drawn();
			watch.Look(Frame * 0.25f, [&](Entity bone) { return Seen(bone); });
		}
		std::printf("gets up: %.1f m/s, jolt %.4f m\n", watch.Fastest, watch.Jolt);
		EXPECT_LT(watch.Jolt, 0.03f);
		EXPECT_EQ(Creatures.GetState(child.Body).Legs, 2u);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 2u);
		EXPECT_NEAR(Seen(child.Body).y, 1.0f, 0.02f);
		for (int side = 0; side < 2; ++side)
		{
			EXPECT_TRUE(Bodies.GetArm(child.Hands[side]).HasArrived);
			EXPECT_FALSE(child.Shoulders[side].HasComponent<Rigidbody3DComponent>());
		}
		child.ComeDown();
		Play(1.0f);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 4u);
	}

	TEST_F(LimbTests, SleepsWhileItsHandsWander)
	{
		MakeFloor();
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		Play(3.0f);
		EXPECT_TRUE(Creatures.GetState(child.Body).IsAsleep);
		for (int side = 0; side < 2; ++side)
		{
			child.Leg(side).IsFree = true;
			child.Arm(side).Mode = ArmMode::Rests;
			child.Arm(side).Restless = 2.0f;
		}
		Advance();
		EXPECT_FALSE(Creatures.IsPlanted(child.Palms[0])); // It hears that in its sleep.
		Play(3.0f);
		EXPECT_TRUE(Creatures.GetState(child.Body).IsAsleep);
		Drawn();
		const glm::vec3 hand = Seen(child.Hands[0]);
		Play(1.0f);
		Drawn();
		EXPECT_GT(glm::distance(Seen(child.Hands[0]), hand), 0.01f);
		child.ComeDown();
		Play(0.7f);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 4u);
		Play(2.0f);
		EXPECT_TRUE(Creatures.GetState(child.Body).IsAsleep);
	}

	// Lets go and comes back at any moment, also in the middle of a step, and also when nobody takes the limb
	TEST_F(LimbTests, ChangesItsMindAllTheTime)
	{
		MakeFloor();
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		std::mt19937 luck(5);
		const auto some = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(luck); };
		constexpr float frame = Frame * 0.25f;
		Watcher watch(child.Bones);
		child.Walk().Move = { 0.0f, 0.0f, -0.5f };
		const auto look = [&] { Advance(frame); Drawn(); watch.Look(frame, [&](Entity bone) { return Seen(bone); }); };
		for (int i = 0; i < 960; ++i)
			look();
		const float usual = watch.Jolt;
		watch.Forget();
		child.Reach();
		std::array<float, 2> next{};
		float lowest = 10.0f, highest = 0.0f, worst = 0.0f;
		int changes = 0, stood = 0, landings = 0, since = 0;
		std::array<bool, 2> was{};
		for (int i = 0; i < 7200; ++i)
		{
			for (int side = 0; side < 2; ++side)
				if ((next[side] -= frame) < 0.0f)
				{
					next[side] = some(0.0f, 1.0f) < 0.3f ? some(0.004f, 0.1f) : some(0.1f, 0.9f);
					child.Leg(side).IsFree = !child.Leg(side).IsFree;
					child.Arm(side).Mode = child.Leg(side).IsFree && some(0.0f, 1.0f) < 0.7f ? (some(0.0f, 1.0f) < 0.5f ? ArmMode::Reaches : ArmMode::Rests) : ArmMode::Off;
					++changes;
				}
			if (i % 480 == 0)
				child.Walk().Move = { some(-0.4f, 0.4f), 0.0f, some(-0.6f, 0.2f) };
			watch.Forget();
			look();
			bool lands = false;
			for (int side = 0; side < 2; ++side)
			{
				const bool is = Creatures.IsPlanted(child.Palms[side]);
				lands |= is && !was[side];
				stood += is;
				was[side] = is;
			}
			landings += lands;
			// They come down with a slap, and that is meant to be sudden.
			since = lands ? 0 : since + 1;
			if (since > 8)
				worst = std::max(worst, watch.Jolt);
			ASSERT_TRUE(std::isfinite(watch.Fastest)) << i;
			lowest = std::min(lowest, Seen(child.Body).y);
			highest = std::max(highest, Seen(child.Body).y);
		}
		std::printf("changes its mind %d times: usual jolt %.4f m, worst %.4f, height %.3f to %.3f, stands on a hand %.0f%% of the time, %d landings\n", changes, usual, worst, lowest, highest, 100.0f * stood / 14400.0f, landings);
		EXPECT_LT(worst, 1.6f * usual); // A usual step is very smooth.
		EXPECT_GT(lowest, 0.94f);
		EXPECT_LT(highest, 1.04f);
		EXPECT_GT(landings, 20);
		child.ComeDown();
		child.Walk().Move = glm::vec3(0.0f);
		Play(4.0f);
		EXPECT_EQ(Creatures.GetState(child.Body).Planted, 4u);
		EXPECT_TRUE(Creatures.GetState(child.Body).IsAsleep);
		for (size_t i = 0; i < child.Bones.size(); ++i)
			EXPECT_EQ(Place(child.Bones[i]), child.Built[i].Position) << i;
	}

	// Muscles have learned to walk on all legs, so they keep them.
	TEST(LimbsInTwoWorlds, MusclesKeepAllLegs)
	{
		std::array<std::vector<glm::vec3>, 2> ways;
		for (int asks = 0; asks < 2; ++asks)
		{
			CreatureWorld world;
			world.MakeFloor();
			CreatureWorld::Walker spider = world.MakeSpider({ 0.0f, 0.6f, 0.0f });
			spider.Feet[0].GetComponent<LegComponent>().IsFree = spider.Feet[3].GetComponent<LegComponent>().IsFree = asks == 1;
			spider.Body.AddComponent<MuscleComponent>();
			spider.Settings().Move = { 0.0f, 0.0f, -0.8f };
			for (int i = 0; i < 240; ++i)
			{
				world.Advance();
				ways[asks].push_back(world.Place(spider.Body));
			}
			EXPECT_TRUE(world.Creatures.GetState(spider.Body).HasMuscles);
			EXPECT_EQ(world.Creatures.GetState(spider.Body).Legs, 6u);
			spider.Settings().Move = glm::vec3(0.0f);
			spider.Body.RemoveComponent<MuscleComponent>(); // Now it listens.
			world.Play(4.0f);
			EXPECT_EQ(world.Creatures.GetState(spider.Body).Legs, asks ? 4u : 6u);
			EXPECT_EQ(world.Creatures.GetState(spider.Body).Planted, asks ? 4u : 6u);
			EXPECT_GT(world.Place(spider.Body).y, 0.45f);
		}
		EXPECT_EQ(ways[0], ways[1]);
	}

	// A huge front leg that carries a third of her, while her belly glides over the ground
	TEST_F(LimbTests, AGiantLiftsAHand)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Entity hand = big.Feet[0].GetParent();
		auto& arm = hand.AddComponent<ArmComponent>();
		arm.Parts = 4;
		arm.Mode = ArmMode::Off;
		auto& walk = big.Body.GetComponent<CreatureComponent>();
		walk.Clearance = 2.4f;
		walk.Move = { 0.0f, 0.0f, -1.0f };
		Entity aim = Hang(big.Body, { -4.0f, 1.0f, -9.0f });
		std::vector<Entity> bones;
		for (Entity part = hand; part != big.Back[1]; part = part.GetParent())
			bones.push_back(part);
		Watcher watch(bones);
		float lowest = 100.0f, highest = 0.0f, landed = 0.0f;
		const auto play = [&](float seconds, bool comesBack)
		{
			lowest = 100.0f, highest = 0.0f;
			for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i)
			{
				Advance();
				Drawn();
				watch.Look(Frame, [&](Entity bone) { return Seen(bone); });
				lowest = std::min(lowest, Seen(big.Body).y);
				highest = std::max(highest, Seen(big.Body).y);
				if (comesBack && landed == 0.0f && Creatures.IsPlanted(big.Feet[0]))
					landed = i * Frame;
			}
		};
		play(12.0f, false);
		const float usual = watch.Jolt, low = lowest, high = highest;
		watch.Forget();
		big.Feet[0].GetComponent<LegComponent>().IsFree = true;
		arm.Mode = ArmMode::Reaches;
		arm.TargetUUID = aim.GetUUID();
		arm.Target = glm::vec3(0.0f);
		play(12.0f, false);
		const float up = watch.Jolt, lowUp = lowest, highUp = highest;
		EXPECT_TRUE(Bodies.GetArm(hand).HasArrived);
		EXPECT_EQ(Creatures.GetState(big.Body).Legs, 7u);
		watch.Forget();
		big.Feet[0].GetComponent<LegComponent>().IsFree = false;
		arm.Mode = ArmMode::Off;
		play(8.0f, true);
		std::printf("giant: usual jolt %.3f m and height %.2f to %.2f. One hand up: jolt %.3f, height %.2f to %.2f. Down again after %.2f s: jolt %.3f, height %.2f to %.2f\n", usual, low, high, up, lowUp, highUp, landed, watch.Jolt, lowest, highest);
		EXPECT_GT(lowUp, low - 0.35f); // Once, when the hand goes while another heavy foot is in the air
		EXPECT_LT(highUp, high + 0.25f);
		EXPECT_GT(landed, 0.5f);
		EXPECT_LT(landed, 3.0f);
		EXPECT_LT(up, 1.5f * usual);
	}

	TEST_F(LimbTests, AreSavedAndCopied)
	{
		FourLimbs child = FourLimbs::Make(*this, glm::vec3(0.0f));
		child.Leg(0).IsFree = true;
		child.Arm(0).Mode = ArmMode::Reaches;
		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const auto copy = Scene::Copy(Level);
		for (Scene* scene : { &loaded, copy.get() })
			for (int side = 0; side < 2; ++side)
			{
				Entity foot = scene->FindEntityByUUID(child.Palms[side].GetUUID()), hand = scene->FindEntityByUUID(child.Hands[side].GetUUID());
				ASSERT_TRUE(foot && hand);
				EXPECT_EQ(foot.GetComponent<LegComponent>().IsFree, side == 0);
				EXPECT_EQ(hand.GetComponent<ArmComponent>().Mode, side == 0 ? ArmMode::Reaches : ArmMode::Off);
			}
	}
}
