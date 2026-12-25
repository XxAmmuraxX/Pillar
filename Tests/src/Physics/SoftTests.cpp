// Bellies, folds of skin and ears: what swings after the body
#include "BodyFixture.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	constexpr float Pi = 3.14159265f;

	class SoftTests : public ::testing::Test, public BodyWorld
	{
	protected:
		// A block with one soft bone below it
		struct Bag
		{
			Entity Body, Bone;
			SoftComponent& Soft() { return Bone.GetComponent<SoftComponent>(); }
		};
		Bag MakeBag(const glm::vec3& place, float firmness, float bounce, float limit = 1.0f, const glm::vec3& middle = glm::vec3(0.0f))
		{
			Bag bag;
			bag.Body = Make(Collider3DComponent::Box(glm::vec3(0.3f)), place, BodyType::Kinematic);
			bag.Bone = Hang(bag.Body, { 0.0f, -0.4f, 0.0f });
			bag.Bone.AddComponent<SoftComponent>(SoftComponent{ firmness, bounce, limit, middle });
			return bag;
		}
	};

	// A belly that swings once a second, given a push and then left alone
	TEST_F(SoftTests, SwingsAsOftenAsItWasAskedTo)
	{
		Bag bag = MakeBag({ 0.0f, 5.0f, 0.0f }, 1.0f, 0.9f);
		Play(0.5f);
		for (int i = 0; i < 12; ++i)
		{
			Transform(bag.Body).Position.x += 0.02f;
			Advance();
		}
		std::vector<float> crossings, tops;
		float before = 0.0f, top = 0.0f;
		for (int i = 0; i < 600; ++i)
		{
			Advance();
			const float now = Transform(bag.Bone).Position.x;
			if (i > 5 && now * before < 0.0f)
			{
				crossings.push_back(i / 60.0f - now / (now - before) / 60.0f);
				tops.push_back(top);
				top = 0.0f;
			}
			top = std::max(top, std::abs(now));
			before = now;
		}
		ASSERT_GT(crossings.size(), 8u);
		const float period = 2.0f * (crossings[7] - crossings[1]) / 6.0f;
		EXPECT_NEAR(period, 1.0f / std::sqrt(1.0f - 0.01f), 0.01f);
		EXPECT_NEAR(tops[4] / tops[2], std::exp(-0.1f * 2.0f * Pi / std::sqrt(0.99f)), 0.02f); // Each swing is smaller by the same share.
	}

	TEST_F(SoftTests, LooksTheSameAtAnyFrameRate)
	{
		// The body moves on a smooth path. The physics is left out, so that only the soft part counts.
		std::vector<std::vector<glm::vec3>> ways;
		for (const int rate : { 30, 60, 240 })
		{
			Scene level("Soft");
			BodySystem bodies(nullptr);
			bodies.OnAttach(&level);
			Entity body = level.CreateEntity("Body"), bone = level.CreateEntity("Bone"), ear = level.CreateEntity("Ear");
			level.SetParent(bone, body, false);
			level.SetParent(ear, body, false);
			Transform(bone).Position = { 0.0f, -0.4f, 0.0f };
			bone.AddComponent<SoftComponent>(SoftComponent{ 1.5f, 0.7f, 0.5f });
			ear.AddComponent<SoftComponent>(SoftComponent{ 2.0f, 0.7f, 0.5f, { 0.0f, 0.4f, 0.0f } });
			std::vector<glm::vec3> way;
			for (int i = 0; i <= rate * 6; ++i)
			{
				const float time = static_cast<float>(i) / rate;
				Transform(body).Position = { std::sin(time * 2.0f), 0.3f * std::sin(time * 3.0f), 0.0f };
				Transform(body).Rotation = glm::angleAxis(0.4f * std::sin(time * 1.5f), glm::vec3(0.0f, 0.0f, 1.0f));
				bodies.OnUpdate(i == 0 ? 0.0f : 1.0f / rate);
				if (i % (rate / 30) == 0)
				{
					way.push_back(Transform(bone).Position);
					way.push_back(Transform(ear).Rotation * glm::vec3(0.0f, 0.4f, 0.0f));
				}
			}
			ways.push_back(way);
			bodies.OnDetach();
		}
		float swing = 0.0f, slow = 0.0f, usual = 0.0f;
		for (size_t i = 0; i < ways[2].size(); ++i)
		{
			swing = std::max(swing, glm::distance(ways[2][i], ways[2][i % 2]));
			slow = std::max(slow, glm::distance(ways[0][i], ways[2][i]));
			usual = std::max(usual, glm::distance(ways[1][i], ways[2][i]));
		}
		std::printf("soft: swings by %.3f, differs by %.4f at 30 and %.4f at 60 pictures a second\n", swing, slow, usual);
		EXPECT_GT(swing, 0.05f);
		EXPECT_LT(slow, 0.012f);
		EXPECT_LT(usual, 0.004f);
	}

	TEST_F(SoftTests, SagsWhenTheBodyLeansAndComesBackExactly)
	{
		Bag bag = MakeBag({ 0.0f, 5.0f, 0.0f }, 1.5f, 0.3f), ear = MakeBag({ 3.0f, 5.0f, 0.0f }, 1.5f, 0.3f, 1.0f, { 0.0f, -0.5f, 0.0f });
		Play(1.0f);
		EXPECT_EQ(Transform(bag.Bone).Position, glm::vec3(0.0f, -0.4f, 0.0f)); // Standing as it was built, nothing pulls at it.
		EXPECT_EQ(Bodies.GetStats().Asleep, 2u);
		const float lean = 0.5f;
		for (Entity body : { bag.Body, ear.Body })
			Transform(body).Rotation = glm::angleAxis(lean, glm::vec3(0.0f, 0.0f, 1.0f));
		Play(4.0f);
		EXPECT_EQ(Bodies.GetStats().Asleep, 2u);
		Drawn();
		// What gravity changes, over the firmness of the spring
		const float stiff = std::pow(2.0f * Pi * 1.5f, 2.0f);
		const glm::vec3 down = glm::vec3(0.0f, -9.81f, 0.0f) - glm::angleAxis(lean, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::vec3(0.0f, -9.81f, 0.0f);
		const glm::vec3 place = Transform(bag.Body).Position + glm::angleAxis(lean, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::vec3(0.0f, -0.4f, 0.0f);
		EXPECT_LT(glm::distance(Seen(bag.Bone), place + down / stiff), 0.001f);
		// The ear hangs more steeply than the head leans, and doesn't leave it.
		const glm::vec3 hangs = glm::normalize(glm::vec3(Matrix(ear.Bone) * glm::vec4(0.0f, -1.0f, 0.0f, 0.0f)));
		EXPECT_LT(hangs.x, std::sin(lean) - 0.03f);
		EXPECT_EQ(Transform(ear.Bone).Position, glm::vec3(0.0f, -0.4f, 0.0f));
		for (Entity body : { bag.Body, ear.Body })
			Transform(body).Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		Play(5.0f);
		EXPECT_LT(glm::distance(Transform(bag.Bone).Position, glm::vec3(0.0f, -0.4f, 0.0f)), 1e-6f); // No drift
		EXPECT_GT(Transform(ear.Bone).Rotation.w, 0.9999999f);
		EXPECT_EQ(Bodies.GetStats().Asleep, 2u);
	}

	TEST_F(SoftTests, StaysInsideItsLimitWhateverHappens)
	{
		std::vector<Bag> bags;
		for (const float firmness : { 0.1f, 1.0f, 8.0f, 50.0f })
			for (const float bounce : { 0.0f, 0.5f, 1.0f })
				bags.push_back(MakeBag({ bags.size() * 2.0f, 5.0f, 0.0f }, firmness, bounce, 0.2f, bags.size() % 2 ? glm::vec3(0.0f, -0.5f, 0.0f) : glm::vec3(0.0f)));
		uint32_t state = 1;
		const auto random = [&] { state = state * 1664525u + 1013904223u; return (state >> 8) / 16777216.0f - 0.5f; };
		for (int i = 0; i < 600; ++i)
		{
			for (Bag& bag : bags)
			{
				Transform(bag.Body).Position += glm::vec3(random(), random(), random()) * (i % 100 < 50 ? 1.5f : 0.0f); // Up to 45 metres per second, this way and that
				Transform(bag.Body).Rotation = glm::normalize(Transform(bag.Body).Rotation * glm::quat(glm::vec3(random(), random(), random())));
			}
			Advance(i % 7 == 0 ? 0.1f : Frame);
			for (Bag& bag : bags)
			{
				const auto& bone = Transform(bag.Bone);
				ASSERT_LT(glm::distance(bone.Position, glm::vec3(0.0f, -0.4f, 0.0f)), 0.2001f) << i;
				ASSERT_NEAR(glm::length(bone.Rotation), 1.0f, 1e-4f);
				if (bag.Soft().Middle.y != 0.0f)
					ASSERT_LT(std::acos(std::min((bone.Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y, 1.0f)), 0.43f);
			}
		}
	}

	TEST_F(SoftTests, TheGameCanStillScaleItAndCarryItsLimitAlong)
	{
		Bag small = MakeBag({ 0.0f, 5.0f, 0.0f }, 0.8f, 0.6f, 0.1f), big = MakeBag({ 9.0f, 5.0f, 0.0f }, 0.8f, 0.6f, 0.1f);
		Transform(big.Body).Scale = glm::vec3(5.0f);
		Play(0.2f);
		Transform(small.Bone).Scale = { 1.2f, 1.1f, 1.2f }; // It breathes.
		float one = 0.0f, five = 0.0f;
		Drawn();
		for (int i = 0; i < 120; ++i)
		{
			Transform(small.Body).Position.x += 0.1f * (i / 20 % 2 ? 1.0f : -1.0f);
			Transform(big.Body).Position.x += 0.5f * (i / 20 % 2 ? 1.0f : -1.0f);
			Advance();
			Drawn();
			one = std::max(one, std::abs(Seen(small.Bone).x - Seen(small.Body).x));
			five = std::max(five, std::abs(Seen(big.Bone).x - Seen(big.Body).x));
		}
		EXPECT_GT(one, 0.05f);
		EXPECT_LT(one, 0.1f);
		EXPECT_NEAR(five / one, 5.0f, 0.05f);
		EXPECT_EQ(Transform(small.Bone).Scale, glm::vec3(1.2f, 1.1f, 1.2f));
	}

	// A row of folds, each hanging from the one before
	TEST_F(SoftTests, WorksInRowsAndCanBeRemoved)
	{
		Entity body = Make(Collider3DComponent::Box(glm::vec3(0.3f)), { 0.0f, 5.0f, 0.0f }, BodyType::Kinematic);
		std::vector<Entity> row;
		for (int i = 0; i < 5; ++i)
		{
			row.push_back(Hang(i ? row.back() : body, { 0.0f, -0.3f, 0.0f }));
			row.back().AddComponent<SoftComponent>(SoftComponent{ 2.0f, 0.5f, 0.3f, { 0.0f, -0.3f, 0.0f } });
		}
		float swing = 0.0f;
		for (int i = 0; i < 240; ++i)
		{
			Transform(body).Position.x = i < 120 ? std::sin(i * 0.1f) : 0.0f;
			Advance();
			Drawn();
			swing = std::max(swing, std::abs(Seen(row[4]).x - Seen(body).x));
			for (int bone = 1; bone < 5; ++bone)
				ASSERT_NEAR(glm::distance(Seen(row[bone]), Seen(row[bone - 1])), 0.3f, 1e-4f);
		}
		EXPECT_GT(swing, 0.15f);
		Play(4.0f);
		EXPECT_EQ(Bodies.GetStats().Asleep, 5u);
		Level->DestroyEntity(row[2]);
		row[1].RemoveComponent<SoftComponent>();
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().SoftParts, 1u);
		Level->DestroyEntity(body);
		Play(0.1f);
		EXPECT_EQ(Bodies.GetStats().SoftParts, 0u);
	}

	TEST_F(SoftTests, AreTheSameInFiles)
	{
		Bag bag = MakeBag({ 0.0f, 5.0f, 0.0f }, 2.5f, 0.7f, 0.4f, { 0.1f, 0.2f, 0.3f });
		Scene other("Other");
		ASSERT_TRUE(SceneSerializer(&other).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const Entity copy = other.FindEntityByUUID(bag.Bone.GetUUID());
		ASSERT_TRUE(copy && copy.HasComponent<SoftComponent>());
		const auto& read = copy.GetComponent<SoftComponent>();
		EXPECT_FLOAT_EQ(read.Firmness, 2.5f);
		EXPECT_FLOAT_EQ(read.Bounce, 0.7f);
		EXPECT_FLOAT_EQ(read.Limit, 0.4f);
		EXPECT_EQ(read.Middle, glm::vec3(0.1f, 0.2f, 0.3f));
	}

}
