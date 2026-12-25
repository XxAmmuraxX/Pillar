// Feet that hold on to places that the game picks: walls, roofs and things that move
#include "../Assets/AssetTestFolder.h"
#include "BodyFixture.h"
#include "MatriarchLegs.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	class HoldTests : public ::testing::Test, public BodyWorld
	{
	protected:
		// Eight legs with three parts, like a spider
		Walker MakeEightLegs(const glm::vec3& ground)
		{
			Walker walker;
			walker.Body = Make(Collider3DComponent::Box({ 0.2f, 0.12f, 0.35f }), ground + glm::vec3(0.0f, 0.6f, 0.0f), BodyType::Dynamic, 12.0f);
			walker.Body.AddComponent<CreatureComponent>();
			for (const float side : { -1.0f, 1.0f })
				for (int i = 0; i < 4; ++i)
				{
					const float z = i / 3.0f - 0.5f;
					AddLeg(walker, { { side * 0.2f, 0.0f, z * 0.6f }, { side * 0.45f, 0.3f, z * 0.9f }, { side * 0.8f, 0.05f, z * 1.3f }, { side * 0.95f, -0.6f, z * 1.5f } });
				}
			return walker;
		}
		static void Hold(Entity foot, const glm::vec3& place, const glm::vec3& normal = glm::vec3(0.0f))
		{
			auto& leg = foot.GetComponent<LegComponent>();
			leg.Holds = true;
			leg.HoldPlace = place;
			leg.HoldNormal = normal;
		}
		static void Release(Entity foot) { foot.GetComponent<LegComponent>().Holds = false; }
		glm::vec3 Place(const Walker& walker) { return Transform(walker.Body).Position; }

		// Things that no foot may go through
		struct Block
		{
			glm::vec3 Middle, Half;
			float GetDepth(const glm::vec3& point) const
			{
				const glm::vec3 in = Half - glm::abs(point - Middle);
				return std::min({ in.x, in.y, in.z });
			}
		};
		std::vector<Block> Blocks;
		Entity Build(const glm::vec3& middle, const glm::vec3& half, BodyType type = BodyType::Static)
		{
			Blocks.push_back({ middle, half });
			return Make(Collider3DComponent::Box(half), middle, type);
		}

		// Plays, and watches all joints and feet as they are drawn.
		struct Watched
		{
			float LowestBody = 1e9f, HighestBody = -1e9f, MostTilt = 0.0f;
			float FastestFoot = 0.0f, FastestKnee = 0.0f, Jolt = 0.0f; // Jolt: how much further a joint moved than in the picture before
			float Slid = 0.0f; // By a foot that stood or held on
			float Deepest = -1e9f; // How far a foot was inside of a block
			float Apart = 0.0f;    // Between where a foot is and where it is drawn
			int MostInTheAir = 0, Steps = 0;
		};
		Watched Watch(Walker& walker, float seconds)
		{
			Watched seen;
			std::vector<Entity> joints;
			std::vector<size_t> isFoot;
			for (Entity foot : walker.Feet)
			{
				isFoot.push_back(joints.size());
				for (Entity part = foot; part != walker.Body; part = part.GetParent())
					joints.push_back(part);
			}
			std::vector<glm::vec3> last, moved(joints.size(), glm::vec3(0.0f));
			std::vector<int> stands(walker.Feet.size());
			std::vector<glm::vec3> stood(walker.Feet.size());
			for (int i = 0; i < static_cast<int>(seconds / Frame); ++i)
			{
				Advance();
				Drawn();
				std::vector<glm::vec3> now;
				for (Entity joint : joints)
					now.push_back(Seen(joint));
				int inTheAir = 0;
				for (size_t foot = 0; foot < walker.Feet.size(); ++foot)
				{
					const bool isPlanted = Creatures.IsPlanted(walker.Feet[foot]);
					inTheAir += !isPlanted;
					seen.Steps += isPlanted && stands[foot] == 0 && i > 0;
					stands[foot] = isPlanted ? stands[foot] + 1 : 0;
					if (stands[foot] <= 2)
						stood[foot] = now[isFoot[foot]];
					seen.Slid = std::max(seen.Slid, glm::distance(stood[foot], now[isFoot[foot]]));
					seen.Apart = std::max(seen.Apart, glm::distance(now[isFoot[foot]], Creatures.GetFootPosition(walker.Feet[foot])));
					for (const Block& block : Blocks)
						seen.Deepest = std::max(seen.Deepest, block.GetDepth(now[isFoot[foot]]));
				}
				seen.MostInTheAir = std::max(seen.MostInTheAir, inTheAir);
				for (size_t joint = 0; joint < now.size() && !last.empty(); ++joint)
				{
					const glm::vec3 step = now[joint] - last[joint];
					const bool foot = std::find(isFoot.begin(), isFoot.end(), joint) != isFoot.end();
					float& fastest = foot ? seen.FastestFoot : seen.FastestKnee;
					fastest = std::max(fastest, glm::length(step) / Frame);
					if (i > 1)
						seen.Jolt = std::max(seen.Jolt, glm::distance(step, moved[joint]));
					moved[joint] = step;
				}
				last = now;
				const auto& body = Transform(walker.Body);
				seen.LowestBody = std::min(seen.LowestBody, body.Position.y);
				seen.HighestBody = std::max(seen.HighestBody, body.Position.y);
				seen.MostTilt = std::max(seen.MostTilt, std::acos(glm::clamp((body.Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y, -1.0f, 1.0f)));
			}
			return seen;
		}
		static void Print(const char* what, const Watched& seen)
		{
			std::printf("%-22s body %.2f to %.2f m, tilt %.1f deg, foot %.1f m/s, knee %.1f m/s, jolt %.3f m, slid %.4f m, %d steps, %d in the air, inside %.2f, apart %.3f\n",
				what, seen.LowestBody, seen.HighestBody, glm::degrees(seen.MostTilt), seen.FastestFoot, seen.FastestKnee, seen.Jolt, seen.Slid, seen.Steps, seen.MostInTheAir, seen.Deepest, seen.Apart);
		}
	};

	// Her huge hand takes hold of a house six metres up. It stays there while the body goes on, lets go when that is too far
	// away, takes hold again when the body comes back, and walks home when it is told to.
	TEST_F(HoldTests, TheMatriarchHoldsAWall)
	{
		MakeFloor();
		Build({ -11.0f, 4.0f, -10.0f }, { 2.0f, 4.0f, 20.0f }); // Its wall is at x = -9.
		Walker her = MatriarchLegs::Make(*this, glm::vec3(0.0f));
		auto& walk = her.Settings();
		walk.Height = 0.88f;
		Entity hand = her.Feet[0];
		Watch(her, 5.0f);
		const glm::vec3 before = Place(her), wall(-9.0f, 6.0f, before.z - 8.0f);
		Hold(hand, wall, { 1.0f, 0.0f, 0.0f });
		const Watched grabs = Watch(her, 4.0f);
		Print("grabs", grabs);
		EXPECT_TRUE(Creatures.IsHolding(hand));
		EXPECT_TRUE(Creatures.IsPlanted(hand));
		EXPECT_FALSE(Creatures.IsHolding(her.Feet[1]));
		EXPECT_LT(glm::distance(Seen(hand), wall), 1e-3f);
		EXPECT_EQ(grabs.Steps, 1);
		EXPECT_LT(grabs.Deepest, 0.01f);
		EXPECT_LT(grabs.Jolt, 0.08f);
		EXPECT_LT(grabs.FastestFoot, 9.0f);
		EXPECT_LT(grabs.MostTilt, glm::radians(4.0f));
		EXPECT_GT(grabs.LowestBody, before.y - 0.2f);
		EXPECT_LT(grabs.HighestBody, before.y + 0.1f); // It doesn't rise as if this was a step.
		// The ankle is as far away from the wall as it was built above the sole.
		EXPECT_NEAR(Seen(hand.GetParent()).x, wall.x + 1.28f, 0.03f);

		walk.Move = { 0.0f, 0.0f, -1.2f };
		const Watched on = Watch(her, 8.0f);
		Print("goes on", on);
		EXPECT_TRUE(Creatures.IsHolding(hand));
		EXPECT_LT(glm::distance(Seen(hand), wall), 1e-3f);
		EXPECT_LT(on.Slid, 1e-3f);
		EXPECT_GE(on.Steps, 8);
		EXPECT_NEAR(before.z - Place(her).z, 9.6f, 1.0f);
		EXPECT_GT(on.LowestBody, before.y - 0.35f);
		bool hasReached = false, hasWalked = false;
		float apart = 0.0f;
		for (int i = 0; i < 28; ++i)
		{
			apart = std::max(apart, Watch(her, 0.5f).Apart);
			const bool isPlanted = Creatures.IsPlanted(hand);
			hasReached |= !isPlanted && glm::distance(Place(her), wall) < 15.0f && !Creatures.IsHolding(hand);
			hasWalked |= isPlanted && !Creatures.IsHolding(hand) && Seen(hand).y < 0.1f;
		}
		EXPECT_FALSE(Creatures.IsHolding(hand));
		EXPECT_TRUE(hasReached); // First it stretches back towards the wall,
		EXPECT_TRUE(hasWalked);  // and once that is hopeless it walks like the others.
		EXPECT_LT(apart, 0.3f);
		EXPECT_NEAR(before.z - Place(her).z, 26.4f, 2.0f); // Nothing holds the body back.

		walk.Move = { 0.0f, 0.0f, 1.2f };
		int waits = 0;
		for (; waits < 60 && !Creatures.IsHolding(hand); ++waits)
			Watch(her, 0.5f);
		EXPECT_TRUE(Creatures.IsHolding(hand));
		EXPECT_LT(glm::distance(Seen(hand), wall), 1e-3f);
		walk.Move = glm::vec3(0.0f);
		Watch(her, 4.0f);
		Release(hand);
		const Watched leaves = Watch(her, 8.0f);
		Print("lets go", leaves);
		EXPECT_FALSE(Creatures.IsHolding(hand));
		EXPECT_LT(leaves.Jolt, 0.08f);
		EXPECT_LT(leaves.Deepest, 0.01f);
		EXPECT_LT(Seen(hand).y, 0.1f);
		EXPECT_NEAR(Place(her).y, before.y, 0.05f);
		EXPECT_TRUE(Creatures.GetState(her.Body).IsAsleep);
		EXPECT_EQ(Creatures.GetState(her.Body).Planted, 8u);
	}

	// She takes hold of two houses with all of her feet, lets her body down between them, and walks back onto the street. No foot
	// goes through a roof on its way, and her body doesn't rise as if these were steps.
	class HangTests : public HoldTests, public ::testing::WithParamInterface<glm::vec2> {}; // How high the roofs are, and how far from the middle they begin
	TEST_P(HangTests, TheMatriarchHangsBetweenTwoHouses)
	{
		const float roof = GetParam().x, edge = GetParam().y;
		MakeFloor();
		for (const float side : { -1.0f, 1.0f })
			Build({ side * (edge + 4.0f), 0.5f * roof, 0.0f }, { 4.0f, 0.5f * roof, 20.0f });
		Walker her = MatriarchLegs::Make(*this, glm::vec3(0.0f));
		auto& walk = her.Settings();
		walk.Height = 0.88f;
		Watch(her, 5.0f);
		const float height = Place(her).y;
		const float sides[] = { -1.0f, -1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, -1.0f }, z[] = { -8.0f, 6.0f, -10.0f, -6.0f, -1.0f, 4.0f, 9.0f, 10.0f };
		const auto placeOf = [&](size_t i) { return glm::vec3(sides[i] * (edge + 0.6f), roof, z[i]); };
		for (size_t i = 0; i < her.Feet.size(); ++i)
			Hold(her.Feet[i], placeOf(i), { 0.0f, 1.0f, 0.0f });
		const Watched grabs = Watch(her, 16.0f);
		Print("grabs", grabs);
		for (size_t i = 0; i < her.Feet.size(); ++i)
		{
			EXPECT_TRUE(Creatures.IsHolding(her.Feet[i])) << "foot " << i;
			EXPECT_LT(glm::distance(Seen(her.Feet[i]), placeOf(i)), 1e-3f) << "foot " << i;
		}
		EXPECT_EQ(grabs.Steps, 8);
		EXPECT_LE(grabs.MostInTheAir, 3); // One after the other
		EXPECT_LT(grabs.Deepest, 0.05f);
		EXPECT_LT(grabs.Jolt, 0.3f);
		EXPECT_GT(grabs.LowestBody, height - 0.4f);
		EXPECT_LT(grabs.HighestBody, height + 0.2f);
		EXPECT_NEAR(Place(her).y, height, 0.1f);

		// Her body comes down between the houses, and nothing but these feet holds it.
		Watched sinks;
		for (int i = 0; i < 10; ++i)
		{
			walk.Height -= 0.04f;
			sinks = Watch(her, 0.8f);
			EXPECT_LT(sinks.Slid, 1e-3f);
			EXPECT_LT(sinks.FastestKnee, 8.0f);
		}
		Print("sinks", Watch(her, 3.0f));
		EXPECT_NEAR(Place(her).y, 0.48f * MatriarchLegs::Height, 0.4f);
		EXPECT_EQ(Creatures.GetState(her.Body).Planted, 8u);
		EXPECT_TRUE(Creatures.GetState(her.Body).IsAsleep);

		// Up again, and then down onto the street
		for (int i = 0; i < 20; ++i)
		{
			walk.Height += 0.02f;
			Watch(her, 0.3f);
		}
		for (Entity foot : her.Feet)
			Release(foot);
		const Watched leaves = Watch(her, 16.0f);
		Print("lets go", leaves);
		EXPECT_LE(leaves.MostInTheAir, 3);
		EXPECT_LT(leaves.Deepest, 0.05f);
		EXPECT_LT(leaves.Jolt, 0.3f);
		EXPECT_GT(leaves.LowestBody, height - 0.4f);
		EXPECT_LT(leaves.HighestBody, height + 0.2f);
		for (Entity foot : her.Feet)
		{
			EXPECT_FALSE(Creatures.IsHolding(foot));
			EXPECT_LT(Seen(foot).y, 0.1f);
		}
		EXPECT_TRUE(Creatures.GetState(her.Body).IsAsleep);
	}
	INSTANTIATE_TEST_SUITE_P(Houses, HangTests, ::testing::Values(glm::vec2(4.0f, 12.0f), glm::vec2(7.0f, 9.0f)),
		[](const ::testing::TestParamInfo<glm::vec2>& info) { return "Roofs" + std::to_string(static_cast<int>(info.param.x)) + "MetresUp"; });

	// Fingers lie on a wall as they lie on the ground, and the foot turns towards it.
	TEST_F(HoldTests, ToesLieOnTheWall)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Build({ -11.0f, 4.0f, -8.0f }, { 2.0f, 4.0f, 12.0f }); // Its wall is at x = -9.
		Entity foot = big.Feet[0], ankle = foot.GetParent();
		Play(4.0f);
		std::vector<Entity> tips;
		for (Entity toe : ankle.GetChildren())
			if (toe != foot)
			{
				Entity last = toe;
				while (!last.GetChildren().empty())
					last = last.GetChildren()[0];
				tips.push_back(last);
			}
		ASSERT_GE(tips.size(), 5u);
		Hold(foot, { -9.0f, 5.5f, -7.0f }, { 1.0f, 0.0f, 0.0f });
		Play(5.0f);
		Drawn();
		ASSERT_TRUE(Creatures.IsHolding(foot));
		float closest = 1e9f, farthest = -1e9f;
		for (Entity tip : tips)
		{
			const float off = Seen(tip).x + 9.0f;
			closest = std::min(closest, off);
			farthest = std::max(farthest, off);
		}
		std::printf("The last bones of its toes begin %.2f to %.2f m away from the wall, the sole %.3f m, the ankle %.2f m\n", closest, farthest, Seen(foot).x + 9.0f, Seen(ankle).x + 9.0f);
		EXPECT_GT(closest, -0.02f);
		EXPECT_LT(farthest, 0.5f);
		EXPECT_NEAR(Seen(foot).x, -9.0f, 0.2f);
	}

	TEST_F(HoldTests, SmallOnesHoldOnAboveTheirBody)
	{
		MakeFloor();
		Build({ 1.6f, 2.0f, 0.0f }, { 0.5f, 2.0f, 3.0f }); // Its wall is at x = 1.1.
		Walker walker = MakeEightLegs(glm::vec3(0.0f));
		Watch(walker, 2.0f);
		ASSERT_TRUE(Creatures.GetState(walker.Body).IsAsleep);
		const float height = Place(walker).y;
		// Nobody says which way the wall faces. It finds that out by itself.
		const glm::vec3 places[] = { { 1.1f, 0.9f, -0.75f }, { 1.1f, 1.2f, -0.2f } };
		Hold(walker.Feet[4], places[0]);
		Hold(walker.Feet[5], places[1]);
		const Watched grabs = Watch(walker, 1.5f);
		Print("grabs", grabs);
		for (int i = 0; i < 2; ++i)
		{
			EXPECT_TRUE(Creatures.IsHolding(walker.Feet[4 + i]));
			EXPECT_LT(glm::distance(Seen(walker.Feet[4 + i]), places[i]), 1e-4f);
		}
		EXPECT_EQ(grabs.Steps, 2);
		EXPECT_LT(grabs.Deepest, 0.002f);
		EXPECT_NEAR(Place(walker).y, height, 0.01f);
		EXPECT_LT(grabs.MostTilt, glm::radians(6.0f));
		EXPECT_EQ(Watch(walker, 2.0f).Steps, 0);
		EXPECT_TRUE(Creatures.GetState(walker.Body).IsAsleep);
		walker.Settings().Move = { 0.0f, 0.0f, -0.3f };
		const Watched walks = Watch(walker, 1.5f);
		Print("walks", walks);
		EXPECT_LT(walks.Slid, 1e-4f);
		EXPECT_TRUE(Creatures.IsHolding(walker.Feet[4]));
		Release(walker.Feet[4]);
		Release(walker.Feet[5]);
		const Watched leaves = Watch(walker, 2.0f);
		Print("lets go", leaves);
		EXPECT_FALSE(Creatures.IsHolding(walker.Feet[4]));
		EXPECT_LT(leaves.Deepest, 0.01f);
		walker.Settings().Move = glm::vec3(0.0f);
		Watch(walker, 2.0f);
		for (Entity foot : walker.Feet)
			EXPECT_LT(Seen(foot).y, 0.01f);
		EXPECT_NEAR(Place(walker).y, height, 0.01f);
	}

	TEST_F(HoldTests, GoesAlongWithWhatItHolds)
	{
		MakeFloor();
		Entity block = Make(Collider3DComponent::Box({ 0.3f, 0.3f, 0.3f }), { 1.35f, 0.9f, -0.5f }, BodyType::Kinematic);
		Walker walker = MakeEightLegs(glm::vec3(0.0f));
		Watch(walker, 2.0f);
		Entity foot = walker.Feet[4];
		Hold(foot, { 1.05f, 0.9f, -0.5f }, { -1.0f, 0.0f, 0.0f });
		Watch(walker, 1.5f);
		ASSERT_TRUE(Creatures.IsHolding(foot));
		const glm::vec3 off = Seen(foot) - Transform(block).Position;
		Physics.SetLinearVelocity(block, { 0.0f, 0.12f, -0.1f });
		float slid = 0.0f;
		for (int i = 0; i < 120; ++i)
		{
			Advance();
			Drawn();
			slid = std::max(slid, glm::distance(Seen(foot) - Transform(block).Position, off));
		}
		std::printf("The block has moved %.2f m, and the foot slid %.5f m on it\n", glm::distance(Transform(block).Position, { 1.35f, 0.9f, -0.5f }), slid);
		EXPECT_TRUE(Creatures.IsHolding(foot));
		EXPECT_GT(Transform(block).Position.y, 1.05f);
		EXPECT_LT(slid, 0.003f); // It knows where the block was at the beginning of a step.
		Level->DestroyEntity(block); // The foot is where it was, but nothing breaks.
		Watch(walker, 1.0f);
		Release(foot);
		Watch(walker, 2.0f);
		EXPECT_LT(Seen(foot).y, 0.01f);
	}

	// The game may move the place slowly, and then the foot slides along with it. For a new place it takes a new step.
	TEST_F(HoldTests, ThePlaceMayChange)
	{
		MakeFloor();
		Build({ 1.6f, 2.0f, 0.0f }, { 0.5f, 2.0f, 3.0f });
		Walker walker = MakeEightLegs(glm::vec3(0.0f));
		Watch(walker, 2.0f);
		Entity foot = walker.Feet[4];
		glm::vec3 place(1.1f, 0.7f, -0.6f);
		Hold(foot, place, { -1.0f, 0.0f, 0.0f });
		Watch(walker, 1.5f);
		ASSERT_TRUE(Creatures.IsHolding(foot));
		for (int i = 0; i < 60; ++i)
		{
			place.y += 0.005f;
			foot.GetComponent<LegComponent>().HoldPlace = place;
			Advance();
			EXPECT_TRUE(Creatures.IsHolding(foot));
		}
		Drawn();
		EXPECT_LT(glm::distance(Seen(foot), place), 0.006f);
		foot.GetComponent<LegComponent>().HoldPlace = place = { 1.1f, 0.6f, -0.2f };
		Watch(walker, 0.1f);
		EXPECT_FALSE(Creatures.IsHolding(foot));
		const Watched steps = Watch(walker, 1.0f);
		Print("another place", steps);
		EXPECT_TRUE(Creatures.IsHolding(foot));
		EXPECT_LT(glm::distance(Seen(foot), place), 1e-4f);
		EXPECT_EQ(steps.Steps, 1);
		EXPECT_LT(steps.Deepest, 0.002f);
		// It changes its mind on the way.
		foot.GetComponent<LegComponent>().HoldPlace = { 1.1f, 1.0f, -0.6f };
		Watch(walker, 0.2f);
		foot.GetComponent<LegComponent>().HoldPlace = place = { 1.1f, 0.9f, -0.3f };
		const Watched turns = Watch(walker, 1.0f);
		Print("changes its mind", turns);
		EXPECT_TRUE(Creatures.IsHolding(foot));
		EXPECT_LT(glm::distance(Seen(foot), place), 1e-4f);
		EXPECT_LT(turns.Jolt, 0.1f); // It is 0.1 in each of its usual steps.
	}

	TEST_F(HoldTests, FreeAndLimpLimbsLetGo)
	{
		MakeFloor();
		Build({ 1.6f, 2.0f, 0.0f }, { 0.5f, 2.0f, 3.0f });
		Walker walker = MakeEightLegs(glm::vec3(0.0f));
		Watch(walker, 2.0f);
		Entity foot = walker.Feet[4];
		const glm::vec3 place(1.1f, 0.8f, -0.6f);
		auto& leg = foot.GetComponent<LegComponent>();
		Hold(foot, place);
		Watch(walker, 1.5f);
		ASSERT_TRUE(Creatures.IsHolding(foot));
		leg.IsFree = true; // Somebody else needs the limb, and that counts more.
		Watch(walker, 0.5f);
		EXPECT_FALSE(Creatures.IsHolding(foot));
		EXPECT_EQ(Creatures.GetState(walker.Body).Legs, 7u);
		leg.IsFree = false; // It goes straight back to the wall.
		bool hasStood = false;
		for (int i = 0; i < 90; ++i)
		{
			Advance();
			hasStood |= Creatures.IsPlanted(foot) && !Creatures.IsHolding(foot);
		}
		EXPECT_FALSE(hasStood);
		EXPECT_TRUE(Creatures.IsHolding(foot));

		walker.Settings().IsLimp = true;
		Watch(walker, 1.0f);
		EXPECT_FALSE(Creatures.IsHolding(foot));
		walker.Settings().IsLimp = false;
		Watch(walker, 4.0f);
		EXPECT_TRUE(Creatures.IsHolding(foot));
		Drawn();
		EXPECT_LT(glm::distance(Seen(foot), place), 1e-3f);
	}

	// Whoever is made or loaded like that hangs there from the first picture on.
	TEST_F(HoldTests, BeginsWhereItHolds)
	{
		for (const float side : { -1.0f, 1.0f })
			Build({ side * 1.4f, 1.0f, 0.0f }, { 0.5f, 1.0f, 3.0f }); // There is no floor at all.
		Walker walker = MakeEightLegs({ 0.0f, 0.9f, 0.0f });
		for (size_t i = 0; i < 8; ++i)
			Hold(walker.Feet[i], { i < 4 ? -0.9f : 0.9f, 1.3f, (i % 4 / 3.0f - 0.5f) * 1.5f });
		const Watched hangs = Watch(walker, 4.0f);
		Print("hangs", hangs);
		EXPECT_EQ(hangs.Steps, 0);
		EXPECT_LT(hangs.Slid, 1e-4f);
		EXPECT_GT(hangs.LowestBody, 1.47f);
		EXPECT_LT(hangs.HighestBody, 1.53f);
		int holds = 0;
		for (Entity foot : walker.Feet)
			holds += Creatures.IsHolding(foot);
		EXPECT_EQ(holds, 8);
	}

	TEST_F(HoldTests, IsSavedAndCopied)
	{
		Walker walker = MakeSpider({ 0.0f, 0.5f, 0.0f });
		Hold(walker.Feet[1], { 1.0f, 2.0f, 3.0f }, { 0.0f, 0.0f, 1.0f });
		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const auto copy = Scene::Copy(Level);
		for (Scene* scene : { &loaded, copy.get() })
		{
			const auto& leg = scene->FindEntityByUUID(walker.Feet[1].GetUUID()).GetComponent<LegComponent>();
			EXPECT_TRUE(leg.Holds);
			EXPECT_EQ(leg.HoldPlace, glm::vec3(1.0f, 2.0f, 3.0f));
			EXPECT_EQ(leg.HoldNormal, glm::vec3(0.0f, 0.0f, 1.0f));
			EXPECT_FALSE(scene->FindEntityByUUID(walker.Feet[0].GetUUID()).GetComponent<LegComponent>().Holds);
		}
	}
}
