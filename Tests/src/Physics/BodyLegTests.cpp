// Legs that begin at the bones of a back, stiff feet with toes, and legs that are very different from each other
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

	class BodyLegTests : public ::testing::Test, protected CreatureWorld
	{
	protected:
		// Where it is drawn, and how it is turned there
		TransformComponent Seen(Entity entity)
		{
			TransformComponent world;
			world.SetFromMatrix(Level->ComputeWorldTransform(entity));
			return world;
		}
		static float Angle(const glm::quat& a, const glm::quat& b) { return 2.0f * std::acos(std::min(std::abs(glm::dot(a, b)), 1.0f)); }
	};

	TEST_F(BodyLegTests, AGiantStandsAsItWasBuilt)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		std::vector<TransformComponent> before;
		for (Entity foot : big.Feet)
			for (Entity part = foot; part != big.Body; part = part.GetParent())
				before.push_back(Seen(part));
		Play(2.0f);
		EXPECT_EQ(Creatures.GetState(big.Body).Legs, 8u);
		EXPECT_EQ(Creatures.GetState(big.Body).Planted, 8u);
		EXPECT_TRUE(Creatures.GetState(big.Body).IsAsleep);
		size_t i = 0;
		for (Entity foot : big.Feet)
			for (Entity part = foot; part != big.Body; part = part.GetParent(), ++i)
			{
				EXPECT_LT(glm::distance(Seen(part).Position, before[i].Position), 0.02f) << part.Name();
				EXPECT_LT(Angle(Seen(part).Rotation, before[i].Rotation), 0.01f) << part.Name();
			}
	}

	TEST_F(BodyLegTests, AGiantWalks)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Bending back(big);
		Play(0.5f);
		big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		std::array<int, 8> steps{};
		std::array<float, 8> inTheAir{};
		std::array<bool, 8> was{};
		was.fill(true);
		float lowest = 100.0f, highest = 0.0f, upright = 1.0f, off = 0.0f;
		int both = 0;
		glm::vec3 start(0.0f);
		for (int i = 0; i < 900; ++i)
		{
			back.Bend(i / 60.0f, 0.06f); // It breathes and sways as it goes.
			Advance();
			if (i == 180)
				start = Place(big.Body);
			for (int leg = 0; leg < 8; ++leg)
			{
				const bool is = Creatures.IsPlanted(big.Feet[leg]);
				steps[leg] += was[leg] && !is;
				inTheAir[leg] += is ? 0.0f : 1.0f / 60.0f;
				if (is && was[leg])
					off = std::max(off, glm::distance(Creatures.GetFootPosition(big.Feet[leg]), Seen(big.Feet[leg]).Position));
				was[leg] = is;
			}
			both += !was[0] && !was[1];
			lowest = std::min(lowest, Place(big.Body).y);
			highest = std::max(highest, Place(big.Body).y);
			upright = std::min(upright, (Transform(big.Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y);
		}
		EXPECT_NEAR(-(Place(big.Body).z - start.z) / 11.98f, 1.0f, 0.15f);
		EXPECT_NEAR(Place(big.Body).x, 0.0f, 0.5f);
		EXPECT_GT(lowest, 11.4f);
		EXPECT_LT(highest, 12.4f);
		EXPECT_GT(upright, 0.97f);
		EXPECT_LT(off, 0.006f); // Feet that stand are drawn where they stand, however the back moves.
		EXPECT_EQ(both, 0); // The two huge legs carry most of the weight. One of them always stands.
		for (int leg = 0; leg < 8; ++leg)
			EXPECT_GE(steps[leg], 3) << leg;
		// The huge ones take their time.
		const float big1 = inTheAir[0] / steps[0], big2 = inTheAir[1] / steps[1], thin = inTheAir[3] / steps[3];
		EXPECT_NEAR(big1, 1.5f, 0.3f);
		EXPECT_NEAR(big2, 1.7f, 0.35f);
		EXPECT_LT(thin, 1.0f);
	}

	TEST_F(BodyLegTests, FeetStayWhereTheyAreWhileTheBackBends)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Bending back(big);
		Play(3.0f);
		ASSERT_TRUE(Creatures.GetState(big.Body).IsAsleep);
		std::vector<TransformComponent> feet;
		for (Entity foot : big.Feet)
			feet.push_back(Seen(foot));
		float moved = 0.0f, turned = 0.0f, hips = 0.0f;
		const glm::vec3 hip = Seen(big.Back[1]).Position;
		for (int i = 0; i < 600; ++i)
		{
			back.Bend(i / 60.0f, 0.08f * std::min(i / 60.0f, 1.0f));
			Advance();
			for (size_t foot = 0; foot < feet.size(); ++foot)
			{
				moved = std::max(moved, glm::distance(Seen(big.Feet[foot]).Position, feet[foot].Position));
				turned = std::max(turned, Angle(Seen(big.Feet[foot]).Rotation, feet[foot].Rotation));
			}
			hips = std::max(hips, glm::distance(Seen(big.Back[2]).Position, hip));
		}
		EXPECT_GT(hips, 0.15f); // Its back does move.
		EXPECT_LT(moved, 0.006f); // A leg that is nearly straight may be less than a thousandth of its length off. All others are exact.
		EXPECT_LT(turned, 0.002f);
		EXPECT_TRUE(Creatures.GetState(big.Body).IsAsleep); // Breathing doesn't wake up the physics.
	}

	TEST_F(BodyLegTests, ABackThatBendsFarMakesItStep)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Play(3.0f);
		const glm::vec3 before = Creatures.GetFootPosition(big.Feet[0]);
		auto& spine = Transform(big.Back[0]);
		const glm::quat built = spine.Rotation;
		for (int i = 1; i <= 120; ++i)
		{
			spine.Rotation = glm::angleAxis(0.6f * i / 120.0f, glm::vec3(0.0f, 1.0f, 0.0f)) * built; // It looks to the left with its whole front.
			Advance();
		}
		Play(4.0f);
		// The front leg has followed its hip.
		const glm::vec3 now = Creatures.GetFootPosition(big.Feet[0]), wanted = glm::angleAxis(0.6f, glm::vec3(0.0f, 1.0f, 0.0f)) * (before - glm::vec3(0.0f, 0.0f, 1.0f)) + glm::vec3(0.0f, 0.0f, 1.0f);
		EXPECT_LT(glm::distance(now, wanted), 1.6f);
		EXPECT_GT(glm::distance(now, before), 2.0f);
		EXPECT_LT(glm::distance(Creatures.GetFootPosition(big.Feet[1]), { -4.3f, 0.0f, 7.0f }), 0.1f); // The hips had no reason to.
		EXPECT_EQ(Creatures.GetState(big.Body).Planted, 8u);
	}

	TEST_F(BodyLegTests, StiffFeetLieOnTheGround)
	{
		// A slope that leans to the side, below everything
		Entity floor = Make(Collider3DComponent::Box({ 60.0f, 0.5f, 60.0f }), { 0.0f, -0.5f, 0.0f }, BodyType::Static);
		const glm::quat slope = glm::angleAxis(0.15f, glm::vec3(0.0f, 0.0f, 1.0f));
		Transform(floor).Rotation = slope;
		BigBody big = BigBody::Make(*Level, { 0.0f, 0.4f, 0.0f });
		big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -0.8f };
		Play(1.0f);
		std::array<glm::quat, 8> stood;
		std::array<int, 8> stands{};
		float twisted = 0.0f, tilted = 0.0f, ankles = 0.0f;
		for (int i = 0; i < 600; ++i)
		{
			big.Body.GetComponent<CreatureComponent>().Turn = 0.1f;
			Advance();
			for (int leg = 0; leg < 8; ++leg)
			{
				stands[leg] = Creatures.IsPlanted(big.Feet[leg]) ? stands[leg] + 1 : 0;
				if (stands[leg] < 2) // What is drawn is up to one step behind.
					continue;
				const TransformComponent sole = Seen(big.Feet[leg]), ankle = Seen(big.Feet[leg].GetParent());
				if (stands[leg] == 2)
					stood[leg] = sole.Rotation;
				twisted = std::max(twisted, Angle(sole.Rotation, stood[leg]));
				// As it was built, the sole object's own Y points along -Z, so its Z axis says where up is.
				const glm::vec3 up = sole.Rotation * (glm::conjugate(BigBody::Along({ 0.0f, 0.0f, -1.0f })) * glm::vec3(0.0f, 1.0f, 0.0f));
				tilted = std::max(tilted, std::acos(std::min(glm::dot(up, slope * glm::vec3(0.0f, 1.0f, 0.0f)), 1.0f)));
				ankles = std::max(ankles, std::abs(glm::dot(ankle.Position - sole.Position, up) - (leg == 0 ? 1.3f : leg == 1 ? 2.1f : leg == 2 ? 0.5f : 0.4f)));
			}
		}
		EXPECT_LT(twisted, 0.02f); // A foot that stands doesn't turn with the body.
		EXPECT_LT(tilted, 0.02f);
		EXPECT_LT(ankles, 0.02f);
	}

	// The wrist of a huge hand is far behind the place where it stands. The leg only has to reach the wrist.
	TEST_F(BodyLegTests, AStiffFootFindsTheGroundAgain)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Entity hand = big.Feet[0], wrist = hand.GetParent();
		const glm::vec3 ahead = Level->GetWorldPosition(hand) + glm::vec3(0.0f, 0.0f, -3.0f);
		hand.GetComponent<TransformComponent>().Position = glm::vec3(glm::inverse(Level->ComputeWorldTransform(wrist)) * glm::vec4(ahead, 1.0f));
		Play(1.0f);
		ASSERT_EQ(Creatures.GetState(big.Body).Planted, 8u);

		// Something lifts it up and puts it down again.
		const float height = Place(big.Body).y;
		const auto carry = [&](float from, float to, float seconds)
		{
			for (int i = 1, count = static_cast<int>(seconds * 60.0f); i <= count; ++i)
			{
				BodyPose pose = Physics.GetPose(big.Body);
				pose.Position.y = height + glm::mix(from, to, i / static_cast<float>(count));
				Physics.SetPose(big.Body, pose);
				Physics.SetLinearVelocity(big.Body, glm::vec3(0.0f));
				Physics.SetAngularVelocity(big.Body, glm::vec3(0.0f));
				Advance();
			}
		};
		carry(0.0f, 9.0f, 1.5f);
		EXPECT_EQ(Creatures.GetState(big.Body).Planted, 0u);
		carry(9.0f, 0.0f, 1.5f);
		Play(3.0f);
		EXPECT_EQ(Creatures.GetState(big.Body).Planted, 8u);
		EXPECT_TRUE(Creatures.IsPlanted(hand));
		EXPECT_NEAR(Place(big.Body).y, height, 0.1f);

		// And it goes on stepping with it.
		big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		int steps = 0;
		float stands = 0.0f;
		for (int i = 0; i < 900; ++i)
		{
			const bool was = Creatures.IsPlanted(hand);
			Advance();
			steps += was && !Creatures.IsPlanted(hand);
			stands += Creatures.IsPlanted(hand) ? 1.0f / 900.0f : 0.0f;
		}
		EXPECT_GE(steps, 3);
		EXPECT_GT(stands, 0.45f);
	}

	// A leg that is built nearly straight can't reach the places that it would like to step on.
	TEST_F(BodyLegTests, AStraightLegTakesTheClosestPlace)
	{
		MakeFloor();
		// How long each foot stands on the ground while it walks, as a share
		const auto walk = [&](BigBody& big)
		{
			Play(2.0f);
			big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
			std::array<float, 8> stands{};
			for (int i = 0; i < 1200; ++i)
			{
				Advance();
				for (int leg = 0; leg < 8; ++leg)
					stands[leg] += Creatures.IsPlanted(big.Feet[leg]) ? 1.0f / 1200.0f : 0.0f;
			}
			EXPECT_NEAR(Place(big.Body).y, 12.0f, 0.8f);
			Level->DestroyEntity(big.Body);
			return stands;
		};
		BigBody usual = BigBody::Make(*Level, glm::vec3(0.0f));
		const std::array<float, 8> before = walk(usual);

		// Put the joints of the huge front leg on one line from the hip to the ankle.
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Entity hand = big.Feet[0];
		std::vector<Entity> parts;
		for (Entity part = hand.GetParent(); parts.size() < 5; part = part.GetParent())
			parts.insert(parts.begin(), part);
		std::vector<TransformComponent> seen;
		for (Entity part : parts)
			seen.push_back(Seen(part));
		const TransformComponent sole = Seen(hand);
		float length = 0.0f, gone = 0.0f;
		for (size_t i = 1; i < parts.size(); ++i)
			length += glm::distance(seen[i].Position, seen[i - 1].Position);
		const glm::vec3 hip = seen[0].Position, way = glm::normalize(seen.back().Position - hip);
		const float stretched = glm::distance(seen.back().Position, hip) * 1.002f;
		std::vector<glm::vec3> places{ hip };
		for (size_t i = 1; i < parts.size(); ++i)
		{
			gone += glm::distance(seen[i].Position, seen[i - 1].Position);
			places.push_back(hip + way * (stretched * gone / length) + glm::vec3(0.0f, i + 1 < parts.size() ? 0.3f : 0.0f, 0.0f));
		}
		const auto put = [&](Entity entity, TransformComponent there)
		{
			auto& transform = entity.GetComponent<TransformComponent>();
			const glm::vec3 scale = transform.Scale;
			transform.SetFromMatrix(glm::inverse(Level->ComputeWorldTransform(entity.GetParent())) * there.GetTransform());
			transform.Scale = scale;
		};
		for (size_t i = 0; i < parts.size(); ++i)
		{
			seen[i].Position = places[i];
			seen[i].Scale = glm::vec3(1.0f);
			put(parts[i], seen[i]);
		}
		put(hand, sole);
		const std::array<float, 8> stands = walk(big);
		for (int leg = 0; leg < 8; ++leg)
			EXPECT_GT(stands[leg], before[leg] * 0.75f) << leg << " stood for " << before[leg] << " of the time before";
	}

	TEST_F(BodyLegTests, ToesBendToTheGround)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		const auto toesOf = [&](Entity sole)
		{
			std::vector<Entity> tips;
			for (Entity toe : sole.GetParent().GetChildren())
				if (toe != sole)
				{
					Entity last = toe;
					while (!last.GetChildren().empty())
						last = last.GetChildren().front();
					tips.push_back(last);
				}
			return tips;
		};
		const auto toes = toesOf(big.Feet[0]);
		ASSERT_EQ(toes.size(), 5u);
		std::vector<glm::vec3> built;
		for (Entity toe : toes)
			built.push_back(Seen(toe).Position);
		// A slab below two of the toes, and a hole that the others hang over
		const float middle = 0.5f * (built[0].x + built[4].x);
		Make(Collider3DComponent::Box({ 2.0f, 0.15f, 1.5f }), { middle - 2.4f, 0.15f, -9.6f }, BodyType::Static);
		Play(2.0f);
		int up = 0, same = 0;
		for (size_t i = 0; i < toes.size(); ++i)
		{
			const float risen = Seen(toes[i]).Position.y - built[i].y;
			if (built[i].x < middle - 0.5f)
			{
				EXPECT_GT(risen, 0.1f) << i;
				EXPECT_LT(risen, 0.45f) << i;
				++up;
			}
			else if (built[i].x > middle + 0.2f)
			{
				EXPECT_NEAR(risen, 0.0f, 0.02f) << i;
				++same;
			}
		}
		EXPECT_GE(up, 1);
		EXPECT_GE(same, 2);
	}

	// How far the parts of its legs have come apart, and the lowest of them. One leg is left out: its hip hangs
	// so far below the body that it is in the ground when the body lies there.
	static std::pair<float, float> Gaps(const BigBody& big, const std::vector<std::vector<glm::vec3>>& built)
	{
		float gap = 0.0f, lowest = 100.0f;
		for (size_t leg = 0; leg < big.Feet.size(); ++leg)
		{
			if (leg == 4)
				continue;
			size_t i = 0;
			for (Entity part = big.Feet[leg]; i < built[leg].size(); part = part.GetParent(), ++i)
			{
				gap = std::max(gap, glm::distance(part.GetComponent<TransformComponent>().Position, built[leg][i]));
				lowest = std::min(lowest, glm::vec3(part.GetScene()->ComputeWorldTransform(part)[3]).y);
			}
		}
		return { gap, lowest };
	}
	static std::vector<std::vector<glm::vec3>> PlacesOf(const BigBody& big)
	{
		std::vector<std::vector<glm::vec3>> built(big.Feet.size());
		for (size_t leg = 0; leg < big.Feet.size(); ++leg)
		{
			Entity part = big.Feet[leg];
			for (uint32_t i = 0; i <= big.Feet[leg].GetComponent<LegComponent>().Parts; ++i, part = part.GetParent())
				built[leg].push_back(part.GetComponent<TransformComponent>().Position);
		}
		return built;
	}

	TEST_F(BodyLegTests, AGiantFallsAndGetsUpAgain)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		const auto built = PlacesOf(big);
		Play(1.0f);
		auto& settings = big.Body.GetComponent<CreatureComponent>();
		settings.IsLimp = true;
		float gap = 0.0f, lowest = 100.0f, fastest = 0.0f;
		for (int i = 0; i < 300; ++i)
		{
			Advance();
			const auto [apart, low] = Gaps(big, built);
			gap = std::max(gap, apart);
			lowest = std::min(lowest, low);
			fastest = std::max(fastest, glm::length(Physics.GetLinearVelocity(big.Body)));
		}
		std::printf("limp giant: at %.1f m, its joints were up to %.3f m apart, its lowest one at %.2f m, fastest %.1f m/s\n", Place(big.Body).y, gap, lowest, fastest);
		EXPECT_TRUE(Creatures.GetState(big.Body).IsLimp);
		EXPECT_LT(Place(big.Body).y, 7.0f);
		EXPECT_LT(gap, 0.45f); // 20 tons have just hit the ground.
		EXPECT_GT(lowest, -0.3f);
		EXPECT_LT(fastest, 18.0f);
		EXPECT_LT(Gaps(big, built).first, 0.08f); // Now that it lies there, everything is where it belongs.
		settings.IsLimp = false;
		Play(9.0f);
		EXPECT_FALSE(Creatures.GetState(big.Body).IsLimp);
		EXPECT_EQ(Creatures.GetState(big.Body).Planted, 8u);
		EXPECT_NEAR(Place(big.Body).y, 12.0f, 0.3f);
		EXPECT_GT((Transform(big.Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y, 0.98f);
		EXPECT_LT(Gaps(big, built).first, 1e-5f);
		for (Entity foot : big.Feet)
			EXPECT_FALSE(foot.GetParent().HasComponent<Rigidbody3DComponent>());
	}

	TEST_F(BodyLegTests, AGiantLosesALeg)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Play(1.0f);
		big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		Play(1.0f);
		const Entity thigh = big.Feet[3].GetParent().GetParent().GetParent().GetParent().GetParent();
		const entt::entity loose = Creatures.TearOff(big.Feet[3]);
		ASSERT_TRUE(loose == thigh); // Only the leg, not the back that it hung from
		EXPECT_FALSE(Entity(loose, Level.get()).GetParent());
		EXPECT_EQ(big.Back[1].GetParent(), big.Back[0]);
		const float start = Place(big.Body).z;
		Play(8.0f);
		EXPECT_EQ(Creatures.GetState(big.Body).Legs, 7u);
		EXPECT_NEAR(start - Place(big.Body).z, 7.5f, 1.2f);
		EXPECT_GT(Place(big.Body).y, 11.4f);
		EXPECT_LT(Seen(thigh).Position.y, 1.0f);
	}

	// The same small creature twice, each in a world of its own. The legs of one hang from the body, and those of
	// the other from crooked bones in between. Nothing else about them is different, so they have to do the same.
	class BackTests : public ::testing::Test
	{
	protected:
		struct World : CreatureWorld
		{
			Walker Spider;
			std::vector<Entity> Bones;
			glm::vec3 Seen(Entity entity) { return Level->ComputeWorldTransform(entity)[3]; }
			CreatureState State() { return Creatures.GetState(Spider.Body); }
		};

		void SetUp() override
		{
			for (World* world : { &Plain, &Backed })
			{
				world->MakeFloor();
				world->Spider = world->MakeSpider({ 0.0f, 0.6f, 0.0f });
			}
			Entity above = Backed.Hang(Backed.Spider.Body, { 0.05f, 0.02f, 0.1f });
			above.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(0.4f, -0.3f, 0.2f));
			Entity below = Backed.Hang(above, { -0.1f, 0.06f, -0.2f });
			below.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(-0.9f, 0.5f, 1.1f));
			Backed.Bones = { above, below };
			for (size_t leg = 0; leg < 6; ++leg)
			{
				Backed.Spider.Feet[leg].GetComponent<LegComponent>().Parts = 2;
				Backed.Level->SetParent(Backed.Spider.Hips[leg], leg < 3 ? below : above, true); // It stays where it is.
			}
		}
		void Play(float seconds)
		{
			for (World* world : { &Plain, &Backed })
				world->Play(seconds);
		}
		void ExpectTheSame(float most, float mostOfFeet)
		{
			EXPECT_LT(glm::distance(CreatureWorld::Place(Plain.Spider.Body), CreatureWorld::Place(Backed.Spider.Body)), most);
			for (size_t leg = 0; leg < 6; ++leg)
				EXPECT_LT(glm::distance(Plain.Seen(Plain.Spider.Feet[leg]), Backed.Seen(Backed.Spider.Feet[leg])), mostOfFeet) << leg;
		}

		World Plain, Backed;
	};

	TEST_F(BackTests, WalksTheSame)
	{
		for (World* world : { &Plain, &Backed })
			world->Spider.Settings().Move = { 0.3f, 0.0f, -1.0f };
		Play(4.0f);
		EXPECT_EQ(Backed.State().Legs, 6u);
		EXPECT_LT(CreatureWorld::Place(Backed.Spider.Body).z, -3.0f);
		ExpectTheSame(0.01f, 0.03f);
	}

	TEST_F(BackTests, FallsAndGetsUpTheSame)
	{
		Play(1.0f);
		for (World* world : { &Plain, &Backed })
			world->Spider.Settings().IsLimp = true;
		Play(0.4f); // Later on, the smallest difference may let it roll to another side.
		ExpectTheSame(0.01f, 0.03f);
		Play(2.0f);
		EXPECT_LT(CreatureWorld::Place(Backed.Spider.Body).y, 0.35f);
		for (World* world : { &Plain, &Backed })
			world->Spider.Settings().IsLimp = false;
		Play(3.0f);
		EXPECT_EQ(Backed.State().Planted, 6u);
		EXPECT_NEAR(CreatureWorld::Place(Backed.Spider.Body).y, CreatureWorld::Place(Plain.Spider.Body).y, 0.01f);
		for (size_t leg = 0; leg < 6; ++leg) // Its parts are back where they were built.
			EXPECT_LT(glm::distance(CreatureWorld::Place(Backed.Spider.Feet[leg].GetParent()), CreatureWorld::Place(Plain.Spider.Feet[leg].GetParent())), 1e-5f);
	}

	TEST_F(BackTests, UsesItsMusclesTheSame)
	{
		for (World* world : { &Plain, &Backed })
		{
			world->Spider.Body.AddComponent<MuscleComponent>();
			world->Spider.Settings().Move = { 0.0f, 0.0f, -1.0f };
		}
		Play(0.5f); // Later, the smallest difference decides which foot touches the ground first.
		EXPECT_TRUE(Backed.State().HasMuscles);
		ExpectTheSame(0.01f, 0.05f);
		Play(4.0f);
		// The same spider comes 2.97 or 3.31 m far by now if it starts a hundredth of a millimetre higher.
		EXPECT_NEAR(CreatureWorld::Place(Backed.Spider.Body).z, CreatureWorld::Place(Plain.Spider.Body).z, 0.6f);
		EXPECT_LT(CreatureWorld::Place(Backed.Spider.Body).z, -3.0f);
		// And without them again
		Backed.Spider.Body.RemoveComponent<MuscleComponent>();
		Play(2.0f);
		EXPECT_FALSE(Backed.State().HasMuscles);
		EXPECT_FALSE(Backed.Spider.Hips[0].HasComponent<Rigidbody3DComponent>());
		EXPECT_GT(CreatureWorld::Place(Backed.Spider.Body).y, 0.4f);
	}

	TEST_F(BackTests, LosesALeg)
	{
		Play(1.0f);
		for (World* world : { &Plain, &Backed })
			ASSERT_TRUE(world->Creatures.TearOff(world->Spider.Feet[2]) == world->Spider.Hips[2]);
		EXPECT_EQ(Backed.Bones[1].GetParent(), Backed.Bones[0]); // Its back stays where it is.
		Play(2.0f);
		EXPECT_EQ(Backed.State().Legs, 5u);
		EXPECT_LT(Backed.Seen(Backed.Spider.Hips[2]).y, 0.2f);
		EXPECT_NEAR(CreatureWorld::Place(Backed.Spider.Body).y, CreatureWorld::Place(Plain.Spider.Body).y, 0.01f);
	}

	TEST_F(BodyLegTests, AreTheSameInFiles)
	{
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		for (Entity copy : { loaded.FindEntityByUUID(big.Feet[0].GetUUID()) })
		{
			ASSERT_TRUE(copy);
			const auto& leg = copy.GetComponent<LegComponent>();
			EXPECT_EQ(leg.Parts, 5u);
			EXPECT_EQ(leg.FootParts, 1u);
			EXPECT_FLOAT_EQ(leg.StepTime, 1.5f);
			EXPECT_FLOAT_EQ(leg.StepHeight, 0.1f);
			EXPECT_FLOAT_EQ(leg.Share, 4.0f);
		}
	}

	TEST_F(BodyLegTests, DISABLED_LookAtTheGiant)
	{
		MakeFloor();
		BigBody big = BigBody::Make(*Level, glm::vec3(0.0f));
		for (int i = 0; i < 120; ++i)
			Advance();
		std::printf("stands: %u legs, %u planted, top speed %.2f, height %.2f\n", Creatures.GetState(big.Body).Legs, Creatures.GetState(big.Body).Planted, Creatures.GetState(big.Body).TopSpeed, Place(big.Body).y);
		for (Entity foot : big.Feet)
		{
			const glm::vec3 at = Creatures.GetFootPosition(foot), drawn = Seen(foot).Position;
			std::printf("  %s at (%.2f %.2f %.2f) drawn (%.2f %.2f %.2f)\n", foot.Name().c_str(), at.x, at.y, at.z, drawn.x, drawn.y, drawn.z);
		}
		big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.5f };
		std::vector<int> steps(8, 0);
		std::vector<bool> was(8, true);
		std::vector<float> offs(8, 0.0f), stretched(8, 0.0f);
		for (int i = 0; i < 1200; ++i)
		{
			Advance();
			for (int leg = 0; leg < 8; ++leg)
			{
				const bool is = Creatures.IsPlanted(big.Feet[leg]);
				steps[leg] += was[leg] && !is;
				if (is && was[leg])
				{
					offs[leg] = std::max(offs[leg], glm::distance(Creatures.GetFootPosition(big.Feet[leg]), Seen(big.Feet[leg]).Position));
					Entity top = big.Feet[leg].GetParent();
					float length = 0.0f;
					for (uint32_t part = 1; part < big.Feet[leg].GetComponent<LegComponent>().Parts; ++part, top = top.GetParent())
						length += glm::length(Place(top));
					stretched[leg] = std::max(stretched[leg], glm::distance(Seen(top).Position, Seen(big.Feet[leg].GetParent()).Position) / length);
				}
				was[leg] = is;
			}
			if (i % 60 == 0)
			{
				const glm::vec3 place = Place(big.Body), up = Transform(big.Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
				std::printf("%5.1f s: (%.2f %.2f %.2f) up %.3f planted %u  ", i / 60.0f, place.x, place.y, place.z, up.y, Creatures.GetState(big.Body).Planted);
				for (int leg = 0; leg < 8; ++leg)
					std::printf("%c", was[leg] ? '_' : '^');
				float worst = 0.0f;
				for (Entity foot : big.Feet)
					worst = std::max(worst, glm::distance(Creatures.GetFootPosition(foot), Seen(foot).Position));
				std::printf("  drawn feet are off by up to %.3f\n", worst);
			}
		}
		for (int leg = 0; leg < 8; ++leg)
			std::printf("  %s took %d steps, drawn up to %.3f off, stretched up to %.4f\n", big.Feet[leg].Name().c_str(), steps[leg], offs[leg], stretched[leg]);
	}

}
