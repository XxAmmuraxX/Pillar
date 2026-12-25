// How long creatures take. These tests are switched off. To run them:
//   PillarTests --gtest_also_run_disabled_tests --gtest_filter=BodySpeed.*
#include "CreatureFixture.h"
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
