#include <gtest/gtest.h>
// Physics3DSpeed: how long the physics takes, for comparing before and after a change. Not part of
// a normal run, because the numbers depend on the computer. Use a Release build, and nothing else
// running:
//
//   PillarTests --gtest_filter=Physics3DSpeed.* --gtest_also_run_disabled_tests
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "PhysicsFixture.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/TouchComponent.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/Utils/AssetManager.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <thread>
#include <vector>

using namespace Pillar;

namespace {

	class Physics3DSpeed : public ::testing::Test
	{
	protected:
		Entity Make(const Collider3DComponent& collider, const glm::vec3& position, bool falls)
		{
			Entity entity = Level.CreateEntity("Thing");
			entity.GetComponent<TransformComponent>().Position = position;
			entity.AddComponent<Collider3DComponent>(collider);
			if (falls)
				entity.AddComponent<Rigidbody3DComponent>();
			return entity;
		}
		void MakeFloor() { Make(Collider3DComponent::Box({ 500.0f, 0.5f, 500.0f }), { 0.0f, -0.5f, 0.0f }, false); }

		// Prints the usual update (the middle one of all) and a slow one (only 1 in 100 is slower).
		void Measure(const char* name, int updates, int skip = 0)
		{
			PhysicsSystem physics;
			physics.OnAttach(&Level);
			std::vector<float> steps, rest;
			uint32_t awake = 0;
			for (int i = 0; i < updates + skip; ++i)
			{
				physics.OnUpdate(1.0f / 60.0f);
				if (i < skip || physics.GetStats().Steps != 1)
					continue;
				steps.push_back(physics.GetStats().StepMilliseconds);
				rest.push_back(physics.GetStats().TotalMilliseconds - physics.GetStats().StepMilliseconds);
				awake = std::max(awake, physics.GetStats().AwakeBodies);
			}
			const auto at = [](std::vector<float>& values, float share)
			{
				std::sort(values.begin(), values.end());
				return values[static_cast<size_t>(share * (values.size() - 1))];
			};
			std::printf("%-34s %6u objects, %6u awake: step %6.2f ms (slow %6.2f), scene %5.2f ms (slow %5.2f)\n", name,
				physics.GetStats().Bodies, awake, at(steps, 0.5f), at(steps, 0.99f), at(rest, 0.5f), at(rest, 0.99f));
			physics.OnDetach();
		}

		Scene Level;
	};

}

TEST_F(Physics3DSpeed, DISABLED_APileOfMixedShapes)
{
	MakeFloor();
	const Collider3DComponent shapes[] = { {}, Collider3DComponent::Sphere(0.5f), Collider3DComponent::Capsule(0.3f, 1.2f), Collider3DComponent::Cylinder(0.4f, 0.8f) };
	for (int i = 0; i < 5000; ++i)
		Make(shapes[i % 4], { (i % 16) * 1.3f + (i / 256 % 2) * 0.4f, 1.0f + (i / 256) * 1.3f, (i / 16 % 16) * 1.3f + (i / 256 % 3) * 0.3f }, true);
	Measure("A pile of mixed shapes", 300, 60);
}

// The same pile, with everything that can be switched on
TEST_F(Physics3DSpeed, DISABLED_APileInOtherWays)
{
	enum class Way { Usual, FourSmallSteps, FiveSmallSteps, AllListen, Alongside };
	const char* names[] = { "as usual", "4 small steps", "5 small steps", "all listen for touches", "alongside" };
	const Collider3DComponent shapes[] = { {}, Collider3DComponent::Sphere(0.5f), Collider3DComponent::Capsule(0.3f, 1.2f), Collider3DComponent::Cylinder(0.4f, 0.8f) };
	MakeFloor();
	for (int round = 0; round < 2; ++round)
	{
		for (int way = 0; way < 5; ++way)
		{
			std::vector<Entity> pile;
			for (int i = 0; i < 5000; ++i)
			{
				pile.push_back(Make(shapes[i % 4], { (i % 16) * 1.3f + (i / 256 % 2) * 0.4f, 1.0f + (i / 256) * 1.3f, (i / 16 % 16) * 1.3f + (i / 256 % 3) * 0.3f }, true));
				if (Way(way) == Way::AllListen)
					pile.back().AddComponent<TouchComponent>();
			}
			PhysicsSystem physics;
			physics.SetSmallSteps(Way(way) == Way::FourSmallSteps ? 4 : Way(way) == Way::FiveSmallSteps ? 5 : 0);
			physics.SetRunsAlongside(Way(way) == Way::Alongside);
			physics.OnAttach(&Level);
			std::vector<float> steps, held;
			for (int i = 0; i < 260; ++i)
			{
				physics.OnUpdate(1.0f / 60.0f);
				if (Way(way) == Way::Alongside && i >= 60)
					std::this_thread::sleep_for(std::chrono::duration<float, std::milli>(physics.GetStats().StepMilliseconds * 1.2f)); // The game draws.
				if (i < 60)
					continue;
				steps.push_back(physics.GetStats().StepMilliseconds);
				held.push_back(physics.GetStats().TotalMilliseconds);
			}
			std::sort(steps.begin(), steps.end());
			std::sort(held.begin(), held.end());
			std::printf("A pile, %-24s step %6.2f ms, holds the game up for %6.2f ms (slow %6.2f)\n", names[way], steps[100], held[100], held[198]);
			physics.OnDetach();
			for (const Entity thing : pile)
				Level.DestroyEntity(thing);
		}
	}
}

TEST_F(Physics3DSpeed, DISABLED_AWallOfBoxes)
{
	MakeFloor();
	for (int row = 0; row < 20; ++row)
		for (int i = 0; i < 100; ++i)
			Make(Collider3DComponent::Box({ 0.5f, 0.25f, 0.25f }), { i * 1.01f + (row % 2) * 0.5f, 0.25f + row * 0.5f, 0.0f }, true);
	Measure("A wall of boxes", 200);
}

TEST_F(Physics3DSpeed, DISABLED_ManyThingsInTheAir)
{
	for (int i = 0; i < 20000; ++i)
		Make(Collider3DComponent::Sphere(0.4f), { (i % 100) * 2.0f, 100.0f + (i / 10000) * 2.0f, (i / 100 % 100) * 2.0f }, true);
	Measure("Many things in the air", 120);
}

TEST_F(Physics3DSpeed, DISABLED_ABigLevelAtRest)
{
	for (int i = 0; i < 20000; ++i)
		Make({}, { (i % 200) * 1.5f, 0.0f, (i / 200) * 1.5f }, false);
	Measure("A big level at rest", 200, 5);
}

// Seen from above: everyone walks to the middle and pushes, like the enemies of a 2D shooter.
TEST_F(Physics3DSpeed, DISABLED_AFlatCrowdThatPushes)
{
	PhysicsSystem physics(glm::vec2(0.0f));
	physics.OnAttach(&Level);
	std::vector<Entity> crowd;
	for (const int count : { 200, 1000, 3000 })
	{
		while (crowd.size() < static_cast<size_t>(count))
		{
			const float angle = crowd.size() * 2.4f, distance = 5.0f + std::sqrt(static_cast<float>(crowd.size())) * 0.8f;
			Entity enemy = Level.CreateEntity("Enemy");
			enemy.GetComponent<TransformComponent>().SetPosition(distance * std::cos(angle), distance * std::sin(angle));
			enemy.AddComponent<ColliderComponent>(ColliderComponent::Circle(0.4f));
			enemy.AddComponent<RigidbodyComponent>().FixedRotation = true;
			crowd.push_back(enemy);
		}
		std::vector<float> times;
		for (int i = 0; i < 600; ++i)
		{
			for (Entity enemy : crowd)
			{
				const glm::vec2 way = -enemy.GetComponent<TransformComponent>().GetPosition2D();
				physics.SetLinearVelocity(enemy, 3.0f * way / std::max(glm::length(way), 0.01f));
			}
			physics.OnUpdate(1.0f / 60.0f);
			if (i >= 300)
				times.push_back(physics.GetStats().TotalMilliseconds);
		}
		std::sort(times.begin(), times.end());
		std::printf("A flat crowd of %4d: %5.2f ms (slow %5.2f)\n", count, times[150], times[297]);
	}
	physics.OnDetach();
}

// Something that lies still should cost nothing. Prints how many are still being worked on.
TEST_F(Physics3DSpeed, DISABLED_ABoxFullOfThingsComesToRest)
{
	MakeFloor();
	for (const float side : { -1.0f, 1.0f })
	{
		Make(Collider3DComponent::Box({ 0.25f, 1.5f, 8.5f }), { side * 8.0f, 1.5f, 0.0f }, false);
		Make(Collider3DComponent::Box({ 8.5f, 1.5f, 0.25f }), { 0.0f, 1.5f, side * 8.0f }, false);
	}
	std::mt19937 random(7);
	const auto between = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(random); };
	std::vector<Entity> things;
	for (int i = 0; i < 1000; ++i)
	{
		const float size = between(0.4f, 1.0f);
		const Collider3DComponent shapes[] = { Collider3DComponent::Box(glm::vec3(0.5f) * glm::vec3(size, between(0.4f, 1.0f), between(0.4f, 1.0f))),
			Collider3DComponent::Sphere(0.5f * size), Collider3DComponent::Capsule(0.3f * size, 1.2f * size), Collider3DComponent::Cylinder(0.5f * size, size) };
		things.push_back(Make(shapes[i % 4], { between(-6.0f, 6.0f), 4.0f + i * 0.05f, between(-6.0f, 6.0f) }, true));
		things.back().GetComponent<TransformComponent>().Rotation = glm::normalize(glm::quat(between(-1, 1), between(-1, 1), between(-1, 1), between(0.1f, 1)));
	}

	PhysicsSystem physics;
	physics.OnAttach(&Level);
	for (int second = 1; second <= 60; ++second)
	{
		for (int i = 0; i < 60; ++i)
			physics.OnUpdate(1.0f / 60.0f);
		if (second % 10 != 0)
			continue;
		int fast[4] = {}, veryFast[4] = {};
		for (int i = 0; i < 1000; ++i)
		{
			const float speed = glm::length(physics.GetLinearVelocity(things[i])) + 0.4f * glm::length(physics.GetAngularVelocity(things[i]));
			fast[i % 4] += speed > 0.03f;
			veryFast[i % 4] += speed > 0.1f;
		}
		std::printf("After %2d s: %4u awake, %5.2f ms. Over 3 cm/s: %d boxes, %d balls, %d capsules, %d cylinders. Over 10 cm/s: %d, %d, %d, %d\n", second, physics.GetStats().AwakeBodies,
			physics.GetStats().TotalMilliseconds, fast[0], fast[1], fast[2], fast[3], veryFast[0], veryFast[1], veryFast[2], veryFast[3]);
	}
}

// Single crates on top of each other, dropped a little crooked, are the hardest thing to keep standing.
// Prints how many towers of each height have come to rest, are still swaying, or fell over.
TEST_F(Physics3DSpeed, DISABLED_TowersOfCratesComeToRest)
{
	MakeFloor();
	const int heights[] = { 5, 10, 15, 20 };
	constexpr int each = 24;
	std::mt19937 random(7);
	const auto between = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(random); };
	std::vector<Entity> tops;
	for (int kind = 0; kind < 4; ++kind)
		for (int tower = 0; tower < each; ++tower)
		{
			const float gap = tower % 3 * 0.2f, crooked = tower % 2 * 0.05f;
			for (int i = 0; i < heights[kind]; ++i)
				tops.push_back(Make({}, { kind * 50.0f + between(-crooked, crooked), 0.5f + gap + i * (1.0f + gap), tower * 20.0f - 230.0f + between(-crooked, crooked) }, true));
		}

	PhysicsSystem physics;
	physics.OnAttach(&Level);
	float milliseconds = 0.0f;
	for (int second = 1; second <= 60; ++second)
	{
		for (int i = 0; i < 60; ++i)
		{
			physics.OnUpdate(1.0f / 60.0f);
			milliseconds += physics.GetStats().StepMilliseconds;
		}
		if (second != 5 && second != 15 && second != 60)
			continue;
		std::printf("After %2d s:", second);
		size_t next = 0;
		for (const int height : heights)
		{
			int resting = 0, fallen = 0;
			for (int tower = 0; tower < each; ++tower)
			{
				bool rests = true;
				for (int i = 0; i < height; ++i)
					rests &= !physics.IsAwake(tops[next + i]);
				next += height;
				if (tops[next - 1].GetComponent<TransformComponent>().Position.y < height * 0.9f - 0.5f)
					++fallen;
				else
					resting += rests;
			}
			std::printf("  %2d high: %2d rest %2d sway %2d fell", height, resting, each - resting - fallen, fallen);
		}
		std::printf("  (%.0f ms so far)\n", milliseconds);
	}
}

// What characters cost that walk about between boxes
TEST_F(Physics3DSpeed, DISABLED_Characters)
{
	for (const int count : { 1, 50, 500 })
	{
		PhysicsWorld world;
		world.MakeFloor();
		for (int i = 0; i < 1600; ++i)
			world.Make(Collider3DComponent::Box({ 0.4f, 0.1f + i % 5 * 0.1f, 0.4f }), { (i % 40 - 20) * 2.5f, 0.1f, (i / 40 - 20) * 2.5f }, BodyType::Static);
		std::vector<Entity> people;
		for (int i = 0; i < count; ++i)
		{
			people.push_back(world.Level->CreateEntity("Somebody"));
			people.back().GetComponent<TransformComponent>().Position = { (i % 25 - 12) * 2.5f + 1.2f, 0.0f, (i / 25 - 10) * 2.5f + 1.2f };
			people.back().AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
			people.back().AddComponent<CharacterComponent>();
		}
		float sum = 0.0f;
		for (int frame = 0; frame < 360; ++frame)
		{
			for (int i = 0; i < count; ++i)
				people[i].GetComponent<CharacterComponent>().Move = glm::vec3(std::cos(i + frame / 90), 0.0f, std::sin(i + frame / 90)) * 3.0f;
			world.Physics.OnUpdate(PhysicsWorld::Frame);
			if (frame >= 60)
				sum += world.Physics.GetStats().TotalMilliseconds;
		}
		std::printf("%d characters: %.3f ms a frame, %.1f microseconds each\n", count, sum / 300.0f, sum / 300.0f / count * 1000.0f);
	}
}

// How long it takes to make the street and the Matriarch solid, and which shapes they get
TEST_F(Physics3DSpeed, DISABLED_SolidModels)
{
	auto& assets = AssetRegistry::Get();
	ASSERT_TRUE(assets.Open(AssetManager::GetAssetsDirectory()));
	for (const char* name : { "Matriarch-Street", "Matriarch-Static" })
	{
		Scene level;
		PhysicsSystem physics;
		physics.OnAttach(&level);
		Entity model = PrefabSerializer(&level).DeserializeFromFile(AssetManager::GetAssetPath(std::string("models/") + name + "/" + name + ".prefab.json"));
		ASSERT_TRUE(model);
		const auto start = std::chrono::steady_clock::now();
		const size_t count = MakeSolid(model);
		const auto suggested = std::chrono::steady_clock::now();
		physics.OnUpdate(1.0f / 60.0f);
		const auto built = std::chrono::steady_clock::now();
		size_t kinds[6] = {};
		for (Entity part : level.GetEntityAndDescendants(model))
			if (const auto* collider = part.TryGetComponent<Collider3DComponent>())
				++kinds[static_cast<int>(collider->Type)];
		const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
		std::printf("%s: %zu solid (%zu boxes, %zu balls, %zu capsules, %zu cylinders, %zu meshes, %zu hulls), choosing %.0f ms, building %.0f ms\n",
			name, count, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], ms(start, suggested), ms(suggested, built));
		physics.OnDetach();
	}
	assets.Close();
}
