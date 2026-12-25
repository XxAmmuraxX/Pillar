// How long creatures take. These tests are switched off. To run them:
//   PillarTests --gtest_also_run_disabled_tests --gtest_filter=BodySpeed.*
#include "BodyFixture.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace Pillar;

class BodySpeed : public ::testing::Test, protected CreatureWorld {};

// Hundreds of small ones. The number at the end says exactly where all of them are, to see if a change to
// the engine has changed how they walk.
TEST_F(BodySpeed, DISABLED_SmallCreatures)
{
	MakeFloor();
	std::vector<Entity> creatures;
	for (int i = 0; i < 400; ++i)
	{
		Entity creature = MakeCreature(*Level, static_cast<CreatureShape>(i % 4), { (i % 20) * 3.0f - 30.0f, 0.0f, (i / 20) * 3.0f - 30.0f });
		creature.GetComponent<CreatureComponent>().Move = { 0.5f, 0.0f, -0.4f };
		creatures.push_back(creature);
	}
	for (Entity creature : creatures) // The looks don't count here.
		creature.GetComponent<Collider3DComponent>().CategoryBits = 2;
	Play(1.0f);
	std::vector<float> think, pose;
	for (int i = 0; i < 240; ++i)
	{
		Advance();
		think.push_back(Creatures.GetStats().ThinkMilliseconds);
		pose.push_back(Creatures.GetStats().PoseMilliseconds);
	}
	uint32_t sum = 2166136261u;
	for (Entity creature : creatures)
		for (const glm::vec3& place : { Place(creature), Level->GetWorldPosition(FindFeet(creature)[1]) })
		{
			uint32_t bits[3];
			std::memcpy(bits, &place, sizeof(bits));
			for (const uint32_t one : bits)
				sum = (sum ^ one) * 16777619u;
		}
	const auto middle = [](std::vector<float>& all) { std::nth_element(all.begin(), all.begin() + all.size() / 2, all.end()); return all[all.size() / 2]; };
	std::printf("400 small creatures: think %.3f ms, bend %.3f ms, places %08x\n", middle(think), middle(pose), sum);
}

// Prints a number for each kind of walk that says exactly where all bodies are and how every joint is bent, over
// the whole time. To see if a change to the engine leaves the usual walks as they were.
TEST_F(BodySpeed, DISABLED_Fingerprints)
{
	std::vector<Entity> added;
	uint32_t sum = 0;
	const auto put = [&](const glm::vec3& half, const glm::vec3& place, const glm::quat& turn = glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
	{
		Entity box = Make(Collider3DComponent::Box(half), place, BodyType::Static);
		box.GetComponent<TransformComponent>().Rotation = turn;
		added.push_back(box);
	};
	const auto walk = [&](const char* name, const std::vector<Entity>& bodies, float seconds)
	{
		std::vector<Entity> parts;
		for (Entity body : bodies)
			for (Entity part : Level->GetEntityAndDescendants(body))
				parts.push_back(part);
		sum = 2166136261u;
		uint32_t planted = 0, looked = 0;
		for (int i = 0, count = static_cast<int>(seconds * 60.0f); i < count; ++i)
		{
			Advance();
			for (Entity part : parts)
			{
				const auto& transform = part.GetComponent<TransformComponent>();
				uint32_t bits[7];
				std::memcpy(bits, &transform.Position, 12);
				std::memcpy(bits + 3, &transform.Rotation, 16);
				for (const uint32_t one : bits)
					sum = (sum ^ one) * 16777619u;
			}
			for (Entity body : bodies)
				planted += Creatures.GetState(body).Planted;
			looked += Creatures.GetStats().Looks;
		}
		std::printf("%-22s %08x  (%u feet on the ground, %u looks)\n", name, sum, planted, looked);
		for (Entity body : bodies)
			Level->DestroyEntity(body);
		for (Entity one : added)
			Level->DestroyEntity(one);
		added.clear();
		Advance();
	};
	const auto small = [&](const glm::vec3& move, float turn = 0.0f)
	{
		std::vector<Entity> bodies;
		for (int i = 0; i < 24; ++i)
		{
			Entity body = MakeCreature(*Level, static_cast<CreatureShape>(i % 4), { (i % 6) * 3.0f - 7.5f, 0.0f, (i / 6) * 3.0f });
			body.GetComponent<CreatureComponent>().Move = move;
			body.GetComponent<CreatureComponent>().Turn = turn;
			bodies.push_back(body);
		}
		return bodies;
	};

	MakeFloor();
	walk("small, flat", small({ 0.5f, 0.0f, -0.9f }), 8.0f);
	walk("small, turning", small({ 0.3f, 0.0f, 0.0f }, 0.8f), 6.0f);
	for (int i = 0; i < 60; ++i)
		put({ 0.5f + 0.1f * (i % 4), 0.03f + 0.05f * (i % 5), 0.4f }, { (i % 10) * 2.0f - 9.0f, 0.03f + 0.05f * (i % 5), -2.0f - 1.5f * (i / 10) }, glm::angleAxis(0.4f * i, glm::vec3(0.0f, 1.0f, 0.0f)));
	walk("small, blocks", small({ 0.1f, 0.0f, -1.0f }), 12.0f);
	for (int i = 0; i < 8; ++i)
		put({ 12.0f, 0.12f * (i + 1), 0.25f }, { 0.0f, 0.12f * (i + 1), -2.0f - 0.5f * i });
	put({ 12.0f, 0.96f, 3.0f }, { 0.0f, 0.96f, -9.0f });
	walk("small, stairs", small({ 0.0f, 0.0f, -1.0f }), 12.0f);
	put({ 3.0f, 3.0f, 3.0f }, { 0.0f, 3.0f, -6.0f });
	{
		std::vector<Entity> spiders;
		for (int i = 0; i < 3; ++i)
		{
			spiders.push_back(MakeCreature(*Level, CreatureShape::Spider, { i * 1.8f - 1.8f, 0.0f, 0.0f }));
			spiders.back().GetComponent<CreatureComponent>().Climbs = true;
			spiders.back().GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f };
		}
		walk("spiders that climb", spiders, 10.0f);
	}
	{
		std::vector<Entity> bodies = small({ 0.0f, 0.0f, -0.6f });
		for (size_t i = 0; i < bodies.size(); ++i)
			bodies[i].GetComponent<CreatureComponent>().IsLimp = i % 3 == 0;
		walk("small, some limp", bodies, 2.0f);
	}
	const auto giant = [&] { std::vector<Entity> bodies{ BigBody::Make(*Level, glm::vec3(0.0f)).Body }; bodies[0].GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -1.0f }; return bodies; };
	walk("giant, flat", giant(), 15.0f);
	for (int i = 0; i < 24; ++i)
		put({ 2.0f, 0.25f * (1 + i % 3), 1.5f }, { (i % 4) * 7.0f - 10.0f, 0.25f * (1 + i % 3), -10.0f - (i / 4) * 5.0f });
	walk("giant, blocks", giant(), 20.0f);
}

class GiantSpeed : public ::testing::Test, protected BodyWorld {};

// One giant that uses all it has: 8 legs, 6 arms that feel around, a neck of 12 bones and 20 soft parts. It walks
// along walls that its hands can reach.
TEST_F(GiantSpeed, DISABLED_AGiant)
{
	MakeFloor();
	for (int i = 0; i < 40; ++i)
		for (const float side : { -1.0f, 1.0f })
			Make(Collider3DComponent::Box({ 2.0f, 9.0f, 2.0f }), { side * 14.0f, 9.0f, 60.0f - i * 5.0f }, BodyType::Static);
	for (const int count : { 1, 8 })
	{
		std::vector<BigBody> giants;
		std::vector<Bending> backs;
		for (int i = 0; i < count; ++i)
		{
			giants.push_back(BigBody::Make(*Level, { 0.0f, 0.0f, 40.0f - i * 30.0f }));
			BigBody& big = giants.back();
			backs.emplace_back(big);
			big.Head.AddComponent<NeckComponent>().Parts = 12;
			for (size_t hand = 0; hand < big.Hands.size(); ++hand)
			{
				auto& arm = big.Hands[hand].AddComponent<ArmComponent>();
				arm.Parts = big.ArmParts[hand];
				arm.Mode = ArmMode::Feels;
			}
			for (Entity bone : big.Belly)
				bone.AddComponent<SoftComponent>(SoftComponent{ 0.7f, 0.7f, 0.5f });
			for (Entity bone : big.Folds)
				bone.AddComponent<SoftComponent>(SoftComponent{ 1.5f, 0.7f, 0.3f, { 0.0f, 0.6f, 0.0f } });
			big.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -0.8f };
		}
		std::vector<float> legsThink, legsBend, think, pose;
		uint32_t looks = 0;
		for (int i = 0; i < 900; ++i)
		{
			for (Bending& back : backs)
				back.Bend(i / 60.0f, 0.03f);
			Advance();
			if (i < 120)
				continue;
			legsThink.push_back(Creatures.GetStats().ThinkMilliseconds);
			legsBend.push_back(Creatures.GetStats().PoseMilliseconds);
			think.push_back(Bodies.GetStats().ThinkMilliseconds);
			pose.push_back(Bodies.GetStats().PoseMilliseconds);
			looks += Bodies.GetStats().Looks;
		}
		const auto part = [](std::vector<float>& all, float share) { const size_t place = static_cast<size_t>((all.size() - 1) * share); std::nth_element(all.begin(), all.begin() + place, all.end()); return all[place]; };
		const auto print = [&](const char* what, std::vector<float>& all) { const float middle = part(all, 0.5f); std::printf("  %-14s %.3f ms, in the slowest of 100 pictures %.3f ms\n", what, middle, part(all, 0.99f)); return middle; };
		std::printf("%d giants, %u necks, %u arms, %u soft parts, %.1f looks per picture\n", count, Bodies.GetStats().Necks, Bodies.GetStats().Arms, Bodies.GetStats().SoftParts, looks / static_cast<float>(think.size()));
		const float all = print("legs think", legsThink) + print("legs bend", legsBend) + print("bodies think", think) + print("bodies bend", pose);
		std::printf("  together       %.3f ms\n", all);
		for (BigBody& big : giants)
			Level->DestroyEntity(big.Body);
		Advance();
	}
}

// Hundreds of small ones with a neck of three bones and two arms
TEST_F(GiantSpeed, DISABLED_ACrowd)
{
	MakeFloor();
	for (int i = 0; i < 300; ++i)
	{
		Entity body = Make(Collider3DComponent::Box({ 0.1f, 0.1f, 0.2f }), { (i % 20) * 1.0f, 1.0f, (i / 20) * 1.0f }, BodyType::Kinematic);
		body.GetComponent<Collider3DComponent>().CategoryBits = 2;
		Entity head = Hang(Hang(Hang(Hang(body, { 0.0f, 0.1f, -0.2f }), { 0.0f, 0.1f, -0.05f }), { 0.0f, 0.1f, 0.02f }), { 0.0f, 0.08f, -0.05f });
		head.AddComponent<NeckComponent>();
		for (const float side : { -1.0f, 1.0f })
		{
			Entity hand = Hang(Hang(Hang(body, { side * 0.1f, 0.0f, -0.1f }), { side * 0.05f, -0.15f, 0.0f }), { 0.0f, -0.1f, -0.12f });
			for (int finger = 0; finger < 4; ++finger)
				Hang(Hang(hand, { finger * 0.01f, 0.0f, -0.02f }), { 0.0f, -0.004f, -0.02f });
			hand.AddComponent<ArmComponent>();
		}
	}
	std::vector<float> think, pose;
	for (int i = 0; i < 300; ++i)
	{
		for (auto [entity, transform, neck] : Level->GetRegistry().view<TransformComponent, Rigidbody3DComponent>().each())
			transform.Position.x += 0.4f / 60.0f;
		Advance();
		if (i >= 60)
		{
			think.push_back(Bodies.GetStats().ThinkMilliseconds);
			pose.push_back(Bodies.GetStats().PoseMilliseconds);
		}
	}
	const auto middle = [](std::vector<float>& all) { std::nth_element(all.begin(), all.begin() + all.size() / 2, all.end()); return all[all.size() / 2]; };
	std::printf("300 small ones that walk, with necks and arms: think %.3f ms, bend %.3f ms\n", middle(think), middle(pose));
}
