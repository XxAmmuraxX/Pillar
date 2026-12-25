// Hands that wander, feel for things around them and hold on to what they are given
#include "BodyFixture.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	class ArmTests : public ::testing::Test, public BodyWorld
	{
	protected:
		// A body with arms that hangs in the air. Each arm has two bones of a metre and a hand with five fingers.
		struct Reacher
		{
			Entity Body;
			std::vector<Entity> Shoulders, Hands;
			std::vector<std::vector<Entity>> Tips; // The last bone of each finger
			std::vector<glm::mat4> BuiltHands;
			ArmComponent& Arm(size_t i = 0) { return Hands[i].GetComponent<ArmComponent>(); }
		};
		Reacher MakeReacher(const glm::vec3& place, const std::vector<glm::vec3>& shoulders = { { 0.0f, 0.0f, 0.0f } }, float size = 1.0f)
		{
			Reacher made;
			made.Body = Make(Collider3DComponent::Box({ 0.2f, 0.2f, 0.2f }), place, BodyType::Kinematic);
			Transform(made.Body).Scale = glm::vec3(size);
			for (const glm::vec3& shoulder : shoulders)
			{
				// Forward and a little down. The elbow sticks out below, and the palm looks down.
				Entity upper = Hang(made.Body, shoulder), lower = Hang(upper, { 0.0f, -0.6f, -0.8f }), hand = Hang(lower, { 0.0f, 0.3f, -0.95f });
				std::vector<Entity> tips;
				for (int finger = 0; finger < 5; ++finger)
				{
					const float side = (finger - 2) * 0.05f;
					Entity bone = Hang(hand, { side, 0.0f, -0.1f });
					bone = Hang(bone, { side * 0.2f, 0.0f, -0.08f });
					bone = Hang(bone, { side * 0.2f, -0.012f, -0.07f });
					tips.push_back(bone);
				}
				hand.AddComponent<ArmComponent>().Palm = { 0.0f, -1.0f, 0.0f };
				made.Shoulders.push_back(upper);
				made.Hands.push_back(hand);
				made.Tips.push_back(tips);
			}
			Drawn();
			for (Entity hand : made.Hands)
				made.BuiltHands.push_back(Matrix(hand));
			return made;
		}
		// Which way the palm looks. It was built to look down.
		glm::vec3 Palm(Entity hand) { return glm::normalize(glm::vec3(Matrix(hand) * glm::vec4(0.0f, -1.0f, 0.0f, 0.0f))); }
		glm::vec3 Fingers(Entity hand) { return glm::normalize(glm::vec3(Matrix(hand) * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f))); }
		static float BoneError(BodyWorld& world, const Reacher& made, size_t arm)
		{
			const glm::vec3 a = world.Seen(made.Shoulders[arm]), c = world.Seen(made.Hands[arm]);
			const Entity lower = Entity(made.Hands[arm]).GetParent();
			const glm::vec3 b = world.Seen(lower);
			return std::max(std::abs(glm::distance(a, b) - 1.0f), std::abs(glm::distance(b, c) - std::sqrt(0.09f + 0.9025f)));
		}
	};

	TEST_F(ArmTests, RestingHandsWanderAndNeverKeepStep)
	{
		Reacher made = MakeReacher({ 0.0f, 5.0f, 0.0f }, { { -0.3f, 0.0f, 0.0f }, { 0.3f, 0.0f, 0.0f }, { 0.0f, 0.3f, 0.0f } });
		std::array<std::vector<glm::vec3>, 3> ways;
		std::array<glm::vec3, 3> last;
		float furthest = 0.0f, fastest = 0.0f, bones = 0.0f;
		for (int i = 0; i < 1800; ++i)
		{
			Advance();
			Drawn();
			for (size_t arm = 0; arm < 3; ++arm)
			{
				const glm::vec3 now = Seen(made.Hands[arm]);
				furthest = std::max(furthest, glm::distance(now, glm::vec3(made.BuiltHands[arm][3])));
				bones = std::max(bones, BoneError(*this, made, arm));
				if (i > 0)
				{
					fastest = std::max(fastest, glm::distance(now, last[arm]) * 60.0f);
					ways[arm].push_back(now - last[arm]);
				}
				last[arm] = now;
			}
		}
		EXPECT_LT(furthest, 0.3f);
		EXPECT_GT(furthest, 0.05f);
		EXPECT_LT(fastest, 0.6f);
		EXPECT_LT(bones, 1e-3f);
		// How alike their movements are: 1 would be the same, 0 is nothing in common.
		for (size_t a = 0; a < 3; ++a)
			for (size_t b = a + 1; b < 3; ++b)
			{
				float together = 0.0f, first = 0.0f, second = 0.0f;
				for (size_t i = 0; i < ways[a].size(); ++i)
				{
					together += glm::dot(ways[a][i], ways[b][i]);
					first += glm::dot(ways[a][i], ways[a][i]);
					second += glm::dot(ways[b][i], ways[b][i]);
				}
				EXPECT_LT(std::abs(together) / std::sqrt(first * second), 0.35f) << a << " " << b;
			}
		// Without any restlessness it is as it was built.
		for (size_t arm = 0; arm < 3; ++arm)
			made.Arm(arm).Restless = 0.0f;
		Play(1.0f);
		Drawn();
		for (size_t arm = 0; arm < 3; ++arm)
		{
			EXPECT_LT(glm::distance(Seen(made.Hands[arm]), glm::vec3(made.BuiltHands[arm][3])), 1e-3f);
			EXPECT_LT(Turned(Matrix(made.Hands[arm]), made.BuiltHands[arm]), 2e-3f);
		}
	}

	TEST_F(ArmTests, FeelingHandsLieFlatOnWhatTheyFind)
	{
		// A room: floor, walls and ceiling
		Make(Collider3DComponent::Box({ 4.0f, 0.5f, 4.0f }), { 0.0f, -0.5f, 0.0f }, BodyType::Static);
		Make(Collider3DComponent::Box({ 4.0f, 0.5f, 4.0f }), { 0.0f, 3.5f, 0.0f }, BodyType::Static);
		Make(Collider3DComponent::Box({ 0.5f, 2.0f, 4.0f }), { -2.0f, 1.5f, 0.0f }, BodyType::Static);
		Make(Collider3DComponent::Box({ 0.5f, 2.0f, 4.0f }), { 2.0f, 1.5f, 0.0f }, BodyType::Static);
		Reacher made = MakeReacher({ 0.0f, 1.5f, 0.0f }, { { -0.3f, 0.0f, 0.0f }, { 0.3f, 0.0f, 0.0f }, { 0.0f, 0.3f, 0.0f }, { 0.0f, -0.3f, 0.0f } });
		int touches = 0, told = 0;
		std::array<int, 6> sides{};
		std::array<bool, 4> was{};
		std::vector<HandTouch> news;
		for (size_t arm = 0; arm < 4; ++arm)
		{
			made.Arm(arm).Mode = ArmMode::Feels;
			made.Arm(arm).OnTouch = [&](const HandTouch& touch) { ++told; news.push_back(touch); };
		}
		float flat = 0.0f, above = 0.0f, inside = -10.0f, tips = 0.0f, slipped = 0.0f, fastest = 0.0f;
		int tipsSeen = 0, tipsOn = 0;
		std::array<glm::vec3, 4> last;
		std::array<std::vector<glm::vec3>, 4> places;
		// The elbow is a hinge: the lower arm always folds the way it was built, as the upper arm sees it.
		const glm::vec3 fold = glm::cross(glm::vec3(0.0f, -0.6f, -0.8f), glm::vec3(0.0f, 0.3f, -0.95f));
		float elbows = 1.0f;
		for (int i = 0; i < 3600; ++i)
		{
			Advance();
			Drawn();
			for (size_t arm = 0; arm < 4; ++arm)
			{
				const Entity hand = made.Hands[arm];
				const glm::vec3 place = Seen(hand);
				inside = std::max({ inside, -place.y, place.y - 3.0f, std::abs(place.x) - 1.5f });
				const Entity lower = Entity(hand).GetParent();
				const glm::vec3 folds = glm::cross(Transform(lower).Position, Transform(lower).Rotation * Transform(hand).Position);
				elbows = std::min(elbows, glm::dot(glm::normalize(folds), glm::normalize(fold)));
				if (i > 0)
					fastest = std::max(fastest, glm::distance(place, last[arm]) * 60.0f);
				const ArmState state = Bodies.GetArm(hand);
				if (state.IsTouching)
				{
					if (!was[arm])
					{
						++touches;
						places[arm].push_back(state.Position);
					}
					else
						slipped = std::max(slipped, glm::distance(place, last[arm]));
					// The closest of the surfaces is the one it lies on.
					const std::array<float, 4> away{ place.y, 3.0f - place.y, place.x + 1.5f, 1.5f - place.x };
					const std::array<glm::vec3, 4> normals{ glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f) };
					const size_t side = std::min_element(away.begin(), away.end()) - away.begin();
					sides[side] += !was[arm];
					flat = std::max(flat, glm::distance(Palm(hand), -normals[side]));
					above = std::max(above, std::abs(std::array<float, 4>{ state.Position.y, 3.0f - state.Position.y, state.Position.x + 1.5f, 1.5f - state.Position.x }[side]));
					for (Entity tip : made.Tips[arm])
					{
						const glm::vec3 at = Matrix(tip) * glm::vec4(0.0f, -0.01f, -0.063f, 1.0f);
						const float height = std::array<float, 4>{ at.y, 3.0f - at.y, at.x + 1.5f, 1.5f - at.x }[side];
						tips = std::max(tips, -height);
						++tipsSeen;
						tipsOn += height < 0.05f;
					}
				}
				was[arm] = state.IsTouching;
				last[arm] = place;
			}
		}
		std::printf("elbows %.3f, %d touches: floor %d, ceiling %d, walls %d and %d. Flat to %.4f, height off by %.3f, tips below %.3f, %.0f%% of them close, fastest %.1f m/s\n",
			elbows, touches, sides[0], sides[1], sides[2], sides[3], flat, above, tips, 100.0f * tipsOn / std::max(tipsSeen, 1), fastest);
		EXPECT_GT(touches, 40);
		EXPECT_LT(above, 1e-4f); // The palm touches it.
		EXPECT_EQ(told, touches);
		int used = 0;
		for (int side = 0; side < 4; ++side)
			used += sides[side] >= 5;
		EXPECT_GE(used, 3); // Also sideways and up
		EXPECT_LT(flat, 0.02f);
		EXPECT_LT(slipped, 1e-6f); // While it lies there, it lies still.
		EXPECT_LT(inside, 0.0f);
		EXPECT_LT(tips, 0.02f);
		EXPECT_GT(tipsOn, tipsSeen * 4 / 5); // The others tap, or hang over an edge.
		EXPECT_LT(fastest, 8.0f);
		EXPECT_GT(elbows, 0.99f);
		for (const auto& hand : places) // It moves on.
		{
			EXPECT_GT(hand.size(), 6u);
			for (size_t i = 1; i < hand.size(); ++i)
				EXPECT_GT(glm::distance(hand[i], hand[i - 1]), 0.1f) << i;
		}
	}

	TEST_F(ArmTests, HoldsOnExactlyToWhatMoves)
	{
		Reacher made = MakeReacher({ 0.0f, 5.0f, 0.0f }, { { -0.3f, 0.0f, 0.0f }, { 0.3f, 0.0f, 0.0f } });
		Entity crate = Make(Collider3DComponent::Box(glm::vec3(0.4f)), { 0.0f, 4.6f, -1.5f }, BodyType::Kinematic);
		auto& arm = made.Arm();
		Play(0.5f);
		arm.Mode = ArmMode::Holds;
		arm.TargetUUID = crate.GetUUID();
		arm.Target = { -0.4f, 0.1f, 0.0f }; // Its left side
		arm.TargetNormal = { -1.0f, 0.0f, 0.0f };
		float off = 0.0f, tilted = 0.0f, fastest = 0.0f, slipped = 0.0f;
		glm::vec3 last(0.0f), relative(0.0f);
		int arrived = 0;
		for (int i = 0; i < 600; ++i)
		{
			const float time = i / 60.0f;
			Transform(crate).Position = { 0.2f * std::sin(time), 4.6f + 0.2f * std::sin(1.7f * time), -1.5f + 0.15f * std::sin(1.3f * time) };
			Transform(crate).Rotation = glm::quat(glm::vec3(0.3f * std::sin(time), 0.3f * std::sin(1.4f * time), 0.0f));
			Transform(made.Body).Position.y = 5.0f + 0.1f * std::sin(2.0f * time);
			Advance();
			Drawn();
			const glm::vec3 now = Seen(made.Hands[0]);
			if (i > 0)
				fastest = std::max(fastest, glm::distance(now, last) * 60.0f);
			last = now;
			const ArmState state = Bodies.GetArm(made.Hands[0]);
			if (!state.HasArrived)
				continue;
			++arrived;
			const glm::mat4 box = Matrix(crate);
			off = std::max(off, glm::distance(state.Position, glm::vec3(box * glm::vec4(arm.Target, 1.0f))));
			tilted = std::max(tilted, glm::distance(Palm(made.Hands[0]), glm::vec3(box * glm::vec4(1.0f, 0.0f, 0.0f, 0.0f))));
			const glm::vec3 seen = glm::inverse(box) * glm::vec4(now, 1.0f);
			if (arrived > 1)
				slipped = std::max(slipped, glm::distance(seen, relative));
			relative = seen;
		}
		std::printf("holds: arrived in %d of 600 pictures, off by %.6f, tilted %.5f, slipped %.6f, fastest %.1f m/s\n", arrived, off, tilted, slipped, fastest);
		EXPECT_GT(arrived, 500);
		EXPECT_LT(off, 1e-5f);
		EXPECT_LT(slipped, 1e-5f);
		EXPECT_LT(tilted, 1e-3f);
		EXPECT_LT(fastest, 7.0f);

		// It goes away. The arm stretches after it as far as it goes.
		Transform(crate).Position = { 0.0f, 5.0f, -9.0f };
		Play(1.5f);
		Drawn();
		EXPECT_TRUE(Bodies.GetArm(made.Hands[0]).IsTooShort);
		EXPECT_GT(glm::distance(Seen(made.Hands[0]), Seen(made.Shoulders[0])), 1.9f);
		EXPECT_LT(BoneError(*this, made, 0), 1e-3f);
		Level->DestroyEntity(crate); // Nothing to hold on to: it rests.
		Play(1.5f);
		Drawn();
		EXPECT_LT(glm::distance(Seen(made.Hands[0]), glm::vec3(made.BuiltHands[0][3])), 0.35f);
	}

	// The mother holds the hand of her child, while both of them move.
	TEST_F(ArmTests, AHandCanHoldAHand)
	{
		Reacher mother = MakeReacher({ 0.0f, 6.0f, 0.0f }), child = MakeReacher({ 0.0f, 4.0f, -1.0f }, { { 0.0f, 0.0f, 0.0f } }, 0.6f);
		for (Reacher* one : { &mother, &child })
			one->Arm().Restless = 1.0f;
		// Either of them may be the one that comes first.
		for (int round = 0; round < 2; ++round)
		{
			Reacher &holds = round == 0 ? mother : child, &held = round == 0 ? child : mother;
			holds.Arm().Mode = ArmMode::Holds;
			holds.Arm().TargetUUID = held.Hands[0].GetUUID();
			holds.Arm().Target = glm::vec3(0.0f, 0.02f, -0.05f);
			holds.Arm().TargetNormal = { 0.0f, 1.0f, 0.0f };
			holds.Arm().Grip = 0.6f;
			held.Arm().Mode = ArmMode::Rests;
			float off = 0.0f;
			int arrived = 0;
			for (int i = 0; i < 300; ++i)
			{
				Transform(mother.Body).Position.y = 5.0f + 0.1f * std::sin(i * 0.05f);
				Transform(child.Body).Position = { 0.1f * std::sin(i * 0.03f), 4.3f, round == 0 ? -0.5f : -1.0f };
				Advance();
				Drawn();
				const ArmState state = Bodies.GetArm(holds.Hands[0]);
				if (!state.HasArrived)
					continue;
				++arrived;
				off = std::max(off, glm::distance(state.Position, glm::vec3(Matrix(held.Hands[0]) * glm::vec4(holds.Arm().Target, 1.0f))));
			}
			EXPECT_GT(arrived, 150) << round;
			EXPECT_LT(off, 2e-5f) << round;
		}
	}

	TEST_F(ArmTests, ReachesOutWithItsFingertips)
	{
		Reacher made = MakeReacher({ 0.0f, 5.0f, 0.0f });
		auto& arm = made.Arm();
		arm.Mode = ArmMode::Reaches;
		arm.Restless = 0.0f;
		for (const glm::vec3& target : { glm::vec3(1.0f, 5.5f, -1.2f), glm::vec3(-0.5f, 4.0f, -1.5f), glm::vec3(0.0f, 6.8f, -0.4f) })
		{
			arm.Target = target;
			Play(2.0f);
			Drawn();
			EXPECT_TRUE(Bodies.GetArm(made.Hands[0]).HasArrived);
			const glm::vec3 tip = Matrix(made.Tips[0][2]) * glm::vec4(0.0f, -0.01f, -0.063f, 1.0f);
			EXPECT_LT(glm::distance(tip, target), 0.06f);
			EXPECT_LT(BoneError(*this, made, 0), 1e-3f);
			const glm::vec3 way = glm::normalize(target - Seen(made.Shoulders[0]));
			EXPECT_GT(glm::dot(Fingers(made.Hands[0]), way), 0.95f);
		}
		arm.Target = { 0.0f, 5.0f, -20.0f };
		Play(2.0f);
		Drawn();
		EXPECT_TRUE(Bodies.GetArm(made.Hands[0]).IsTooShort);
		EXPECT_FALSE(Bodies.GetArm(made.Hands[0]).HasArrived);
		EXPECT_NEAR(Seen(made.Hands[0]).z, -1.98f, 0.03f);
	}

	TEST_F(ArmTests, MovementsStartAndEndSoftly)
	{
		Reacher made = MakeReacher({ 0.0f, 5.0f, 0.0f });
		auto& arm = made.Arm();
		arm.Mode = ArmMode::Reaches;
		arm.Restless = 0.0f;
		arm.MoveTime = 1.0f;
		arm.Target = { 1.0f, 5.5f, -1.2f };
		Play(1.5f);
		arm.Target = { -1.0f, 4.5f, -1.2f };
		Drawn();
		glm::vec3 last = Seen(made.Hands[0]);
		std::vector<float> speeds;
		for (int i = 0; i < 70; ++i)
		{
			Advance();
			Drawn();
			speeds.push_back(glm::distance(Seen(made.Hands[0]), last) * 60.0f);
			last = Seen(made.Hands[0]);
		}
		const float fastest = *std::max_element(speeds.begin(), speeds.end());
		EXPECT_LT(speeds[1], 0.1f * fastest);
		EXPECT_LT(speeds[57], 0.1f * fastest);
		EXPECT_LT(speeds[62], 1e-4f);
		EXPECT_NEAR(std::max_element(speeds.begin(), speeds.end()) - speeds.begin(), 30, 6);
		for (size_t i = 1; i < speeds.size(); ++i)
			EXPECT_LT(std::abs(speeds[i] - speeds[i - 1]), 0.12f * fastest) << i;
	}

	TEST_F(ArmTests, WanderingHandsStayOnThisSideOfAWall)
	{
		Reacher made = MakeReacher({ 0.0f, 5.0f, 0.0f });
		made.Arm().Restless = 2.0f;
		Entity wall = Make(Collider3DComponent::Box({ 3.0f, 3.0f, 0.5f }), { 0.0f, 5.0f, -4.0f }, BodyType::Kinematic);
		Play(0.5f);
		float closest = 10.0f, jump = 0.0f;
		Drawn();
		glm::vec3 last = Seen(made.Hands[0]);
		for (int i = 0; i < 900; ++i)
		{
			Transform(wall).Position.z = std::min(-4.0f + i * 0.01f, -1.9f); // The hand was built at -1.75.
			Advance();
			Drawn();
			const glm::vec3 now = Seen(made.Hands[0]);
			if (i > 260)
				closest = std::min(closest, now.z + 1.4f);
			jump = std::max(jump, glm::distance(now, last) * 60.0f);
			last = now;
		}
		EXPECT_GT(closest, 0.02f);
		EXPECT_LT(jump, 3.0f);
	}

	TEST_F(ArmTests, AreTheSameAtAnySize)
	{
		Reacher small = MakeReacher({ 0.0f, 5.0f, 0.0f }), big = MakeReacher({ 40.0f, 5.0f, 0.0f }, { { 0.0f, 0.0f, 0.0f } }, 3.0f);
		for (Reacher* one : { &small, &big })
		{
			const float size = one == &big ? 3.0f : 1.0f;
			const glm::vec3 from = Place(one->Body);
			one->Arm().Mode = ArmMode::Holds;
			one->Arm().Target = from + glm::vec3(0.5f, 0.2f, -1.4f) * size;
			one->Arm().TargetNormal = { 0.0f, 0.0f, 1.0f };
			one->Arm().Restless = 0.0f;
		}
		Play(3.0f);
		Drawn();
		EXPECT_LT(glm::distance((Seen(big.Hands[0]) - Place(big.Body)) / 3.0f, Seen(small.Hands[0]) - Place(small.Body)), 1e-3f);
		EXPECT_LT(glm::distance(Palm(big.Hands[0]), Palm(small.Hands[0])), 1e-3f);
		EXPECT_LT(glm::distance(Bodies.GetArm(big.Hands[0]).Position, big.Arm().Target), 1e-4f);
	}

	TEST_F(ArmTests, CanBeChangedAtAnyTime)
	{
		std::vector<Reacher> made;
		for (int i = 0; i < 5; ++i)
		{
			made.push_back(MakeReacher({ i * 5.0f, 1.2f, 0.0f }));
			made[i].Arm().Mode = ArmMode::Feels;
		}
		MakeFloor();
		Entity crate = MakeCrate({ 0.0f, 0.5f, -1.2f });
		Play(3.0f);
		EXPECT_EQ(Bodies.GetStats().Arms, 5u);
		Level->DestroyEntity(crate);
		made[0].Hands[0].RemoveComponent<ArmComponent>();
		Level->DestroyEntity(made[1].Hands[0]);
		Level->DestroyEntity(made[2].Shoulders[0]);
		Level->DestroyEntity(made[3].Body);
		Play(0.5f);
		EXPECT_EQ(Bodies.GetStats().Arms, 1u);
		made[0].Hands[0].AddComponent<ArmComponent>().Mode = ArmMode::Holds; // On to nothing
		made[0].Arm().TargetUUID = 12345;
		Play(0.5f);
		EXPECT_EQ(Bodies.GetStats().Arms, 2u);
		EXPECT_FALSE(Bodies.GetArm(made[0].Hands[0]).HasArrived);
	}

	TEST_F(ArmTests, AreTheSameInFiles)
	{
		Reacher made = MakeReacher({ 0.0f, 5.0f, 0.0f });
		auto& arm = made.Arm();
		arm.Mode = ArmMode::Holds;
		arm.Target = { 1.0f, 2.0f, 3.0f };
		arm.TargetNormal = { 0.0f, 1.0f, 0.0f };
		arm.TargetUUID = made.Body.GetUUID();
		arm.Grip = 0.4f;
		arm.Restless = 0.6f;
		arm.MoveTime = 0.8f;
		arm.Palm = { 0.0f, -1.0f, 0.0f };
		arm.Thickness = 0.02f;
		arm.TouchMask = 5;
		Scene other("Other");
		ASSERT_TRUE(SceneSerializer(&other).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const Entity copy = other.FindEntityByUUID(made.Hands[0].GetUUID());
		ASSERT_TRUE(copy && copy.HasComponent<ArmComponent>());
		const auto& read = copy.GetComponent<ArmComponent>();
		EXPECT_EQ(read.Parts, 2u);
		EXPECT_EQ(read.Mode, ArmMode::Holds);
		EXPECT_EQ(read.Target, arm.Target);
		EXPECT_EQ(read.TargetNormal, arm.TargetNormal);
		EXPECT_EQ(read.TargetUUID, arm.TargetUUID);
		EXPECT_FLOAT_EQ(read.Grip, 0.4f);
		EXPECT_FLOAT_EQ(read.Restless, 0.6f);
		EXPECT_FLOAT_EQ(read.MoveTime, 0.8f);
		EXPECT_EQ(read.Palm, arm.Palm);
		EXPECT_FLOAT_EQ(read.Thickness, 0.02f);
		EXPECT_EQ(read.TouchMask, 5);
	}

}
