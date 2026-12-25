#include <gtest/gtest.h>
// AlongsideTests: steps that are taken in the background while the game goes on.
#include "PhysicsFixture.h"
#include <algorithm>
#include <random>
#include <vector>

using namespace Pillar;

namespace {

	class AlongsideTests : public ::testing::Test, public PhysicsWorld
	{
	protected:
		void SetUp() override { Physics.SetRunsAlongside(true); }

		// A step only starts with the first one that is due. From then on, one is always under way.
		void StartRunning() { Play(0.05f); }
	};

	std::vector<Entity> MakeHeap(PhysicsWorld& world, int count)
	{
		std::vector<Entity> things;
		for (int i = 0; i < count; ++i)
		{
			const glm::vec3 place(i % 5 * 1.1f, 1.0f + i / 25 * 1.2f, i / 5 % 5 * 1.1f + i % 3 * 0.01f);
			things.push_back(i % 2 ? world.MakeCrate(place) : world.Make(Collider3DComponent::Sphere(0.5f), place));
		}
		return things;
	}

}

TEST_F(AlongsideTests, LooksExactlyAsWithout)
{
	for (const float frame : { 1.0f / 60.0f, 1.0f / 144.0f, 1.0f / 37.0f, 1.0f / 20.0f })
	{
		PhysicsWorld waiting, alongside;
		alongside.Physics.SetRunsAlongside(true);
		waiting.MakeFloor();
		alongside.MakeFloor();
		const std::vector<Entity> expected = MakeHeap(waiting, 200), things = MakeHeap(alongside, 200);
		for (int i = 0; i < 150; ++i)
		{
			waiting.Physics.OnUpdate(frame);
			alongside.Physics.OnUpdate(frame);
			for (size_t k = 0; k < things.size(); ++k)
			{
				ASSERT_EQ(waiting.Place(expected[k]), alongside.Place(things[k])) << i << " " << k;
				ASSERT_EQ(waiting.Transform(expected[k]).Rotation, alongside.Transform(things[k]).Rotation) << i << " " << k;
			}
		}
	}
}

TEST_F(AlongsideTests, WhatTheGameDoesShowsOneStepLater)
{
	PhysicsWorld waiting;
	std::vector<float> places[2];
	for (PhysicsWorld* world : { &waiting, static_cast<PhysicsWorld*>(this) })
	{
		world->Physics.SetGravity(glm::vec3(0.0f));
		Entity crate = world->MakeCrate({ 0.0f, 0.0f, 0.0f });
		world->Play(0.1f);
		world->Physics.SetLinearVelocity(crate, glm::vec3(6.0f, 0.0f, 0.0f));
		EXPECT_EQ(world->Physics.GetLinearVelocity(crate).x, 6.0f) << "Whoever asks sees it at once.";
		for (int i = 0; i < 10; ++i)
		{
			world->Physics.OnUpdate(Frame);
			places[world == this].push_back(world->Place(crate).x);
		}
	}
	EXPECT_EQ(places[1][0], places[0][0]);
	for (size_t i = 1; i < places[0].size(); ++i)
		EXPECT_NEAR(places[1][i], places[0][i - 1], 1e-5f) << i;
	EXPECT_GT(places[1].back(), 0.5f);
}

TEST_F(AlongsideTests, KicksAndForcesAddUp)
{
	Physics.SetGravity(glm::vec3(0.0f));
	Entity crate = MakeCrate({ 0.0f, 0.0f, 0.0f }, 2.0f);
	Entity pushed = MakeCrate({ 10.0f, 0.0f, 0.0f }, 2.0f);
	StartRunning();
	Physics.AddImpulse(crate, glm::vec3(4.0f, 0.0f, 0.0f));
	Physics.AddImpulse(crate, glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.5f, 0.0f, 0.0f));
	const glm::vec3 speed = Physics.GetLinearVelocity(crate), turning = Physics.GetAngularVelocity(crate);
	EXPECT_NEAR(glm::distance(speed, glm::vec3(2.0f, 1.0f, 0.0f)), 0.0f, 1e-4f);
	EXPECT_NEAR(turning.z, 1.0f / (2.0f / 6.0f), 1e-3f); // Half a metre x 2 Ns, over a sixth of 2 kg m2
	for (int i = 0; i < 60; ++i)
	{
		Physics.AddForce(pushed, glm::vec3(6.0f, 0.0f, 0.0f));
		Physics.OnUpdate(Frame);
	}
	Play(0.1f);
	EXPECT_NEAR(glm::distance(Physics.GetLinearVelocity(crate), speed * std::pow(1.0f - 0.05f / 60.0f, 66.0f)), 0.0f, 0.12f) << "Only the usual damping";
	EXPECT_NEAR(Physics.GetLinearVelocity(pushed).x, 3.0f, 0.1f);

	Physics.SetLinearVelocity(crate, glm::vec3(1.0f, 0.0f, 0.0f));
	Physics.AddImpulse(crate, glm::vec3(2.0f, 0.0f, 0.0f));
	EXPECT_NEAR(Physics.GetLinearVelocity(crate).x, 2.0f, 1e-4f);
	Physics.AddImpulse(crate, glm::vec3(2.0f, 0.0f, 0.0f));
	Physics.SetLinearVelocity(crate, glm::vec3(1.0f, 0.0f, 0.0f));
	EXPECT_EQ(Physics.GetLinearVelocity(crate).x, 1.0f) << "The last word counts.";
	Play(0.05f);
	EXPECT_NEAR(Physics.GetLinearVelocity(crate).x, 1.0f, 0.01f);
}

TEST_F(AlongsideTests, NewObjectsCanBeUsedAtOnce)
{
	Physics.SetGravity(glm::vec3(0.0f));
	MakeCrate({ 0.0f, 20.0f, 0.0f });
	StartRunning();
	Entity shot = MakeCrate({ 0.0f, 0.0f, 0.0f }, 2.0f);
	Physics.SetLinearVelocity(shot, glm::vec3(5.0f, 0.0f, 0.0f));
	EXPECT_EQ(Physics.GetLinearVelocity(shot).x, 5.0f);
	Entity kicked = MakeCrate({ 0.0f, 0.0f, 5.0f }, 2.0f);
	Physics.AddImpulse(kicked, glm::vec3(10.0f, 0.0f, 0.0f));
	Entity weighed = MakeCrate({ 0.0f, 0.0f, 10.0f }, 2.0f);
	EXPECT_NEAR(Physics.GetMass(weighed), 2.0f, 1e-4f);
	Physics.AddImpulse(weighed, glm::vec3(5.0f * Physics.GetMass(weighed), 0.0f, 0.0f));
	Play(1.0f);
	for (const Entity crate : { shot, kicked, weighed })
		EXPECT_NEAR(Place(crate).x, 5.0f, 0.35f);
}

// Between two steps, only the drawing moves on. What the game does then must not get lost.
TEST_F(AlongsideTests, TheGameMayChangeEverythingBetweenSteps)
{
	constexpr float quick = 1.0f / 600.0f;
	MakeFloor();
	std::vector<Entity> crates = MakeHeap(*this, 50);
	Entity parent = Level->CreateEntity("Parent");
	Entity child = MakeCrate({ 0.0f, 3.0f, 20.0f });
	child.SetParent(parent);
	Play(0.1f, quick);
	Physics.OnUpdate(quick);

	Transform(crates[0]).Position = { 20.0f, 0.5f, 0.0f };
	Physics.OnUpdate(quick);
	EXPECT_EQ(Place(crates[0]), glm::vec3(20.0f, 0.5f, 0.0f)) << "Not written over";
	Level->DestroyEntity(crates[1]);
	crates[2].RemoveComponent<Rigidbody3DComponent>();
	crates[3].RemoveComponent<Rigidbody3DComponent>();
	crates[3].RemoveComponent<Collider3DComponent>();
	const glm::vec3 left = Place(crates[3]);
	crates[4].GetComponent<Rigidbody3DComponent>().Type = BodyType::Static;
	crates[5].SetParent(parent);
	Transform(crates[6]).Scale = glm::vec3(0.5f);
	Level->DestroyEntity(parent);
	for (int i = 0; i < 30; ++i)
		Physics.OnUpdate(quick);
	Play(1.0f);
	EXPECT_NEAR(glm::distance(Place(crates[0]), glm::vec3(20.0f, 0.5f, 0.0f)), 0.0f, 0.05f);
	EXPECT_EQ(Place(crates[3]), left) << "It no longer has anything to do with the physics.";
	EXPECT_FALSE(static_cast<bool>(Physics.Raycast(glm::vec3(20.0f, 5.0f, 3.0f), glm::vec3(20.0f, 0.5f, 3.0f))));
	EXPECT_EQ(Physics.Raycast(glm::vec3(20.0f, 5.0f, 0.0f), glm::vec3(20.0f, -5.0f, 0.0f)).Entity, entt::entity(crates[0]));
}

TEST_F(AlongsideTests, LookingAroundWaitsForTheStep)
{
	MakeFloor();
	std::vector<Entity> crates;
	for (int i = 0; i < 300; ++i)
		crates.push_back(MakeCrate({ i % 20 * 2.0f - 20.0f, 0.5f, i / 20 * 2.0f - 15.0f }));
	for (int i = 0; i < 60; ++i)
	{
		Physics.OnUpdate(Frame);
		const Entity crate = crates[i * 5];
		const RaycastHit hit = Physics.Raycast(Place(crate) + glm::vec3(0.0f, 5.0f, 0.0f), Place(crate));
		ASSERT_EQ(hit.Entity, entt::entity(crate));
		ASSERT_NEAR(hit.Point.y, 1.0f, 0.02f);
		ASSERT_EQ(Physics.FindInSphere(Place(crate), 0.9f).size(), 2u) << "The crate and the floor";
		Physics.SetGravity(glm::vec3(0.0f, -9.81f - i * 0.01f, 0.0f));
	}
}

TEST_F(AlongsideTests, SendsTheSameMessages)
{
	const auto play = [](bool isAlongside)
	{
		PhysicsWorld world;
		world.Physics.SetRunsAlongside(isAlongside);
		world.MakeFloor();
		std::vector<std::vector<uint32_t>> told;
		for (Entity thing : MakeHeap(world, 100))
			thing.AddComponent<TouchComponent>();
		for (int i = 0; i < 300; ++i)
		{
			world.Physics.OnUpdate(1.0f / 90.0f);
			told.emplace_back();
			for (const Touch& touch : world.Physics.GetTouches())
				told.back().insert(told.back().end(), { entt::to_integral(touch.Self), entt::to_integral(touch.Other), static_cast<uint32_t>(touch.Began) });
		}
		return told;
	};
	EXPECT_EQ(play(false), play(true)) << "In the same updates, too";
}

TEST_F(AlongsideTests, LiftsStillCarry)
{
	Entity lift = Make(Collider3DComponent::Box({ 2.0f, 0.2f, 2.0f }), { 0.0f, 0.0f, 0.0f }, BodyType::Kinematic);
	Entity rider = MakeCrate({ 0.5f, 0.7f, 0.0f });
	float time = 0.0f;
	std::vector<float> speeds;
	for (int i = 0; i < 432; ++i)
	{
		time += 1.0f / 144.0f;
		Transform(lift).Position = { time, time * 2.0f, 0.0f };
		Physics.OnUpdate(1.0f / 144.0f);
		if (i > 72)
			speeds.push_back(Physics.GetLinearVelocity(rider).y);
	}
	EXPECT_NEAR(Place(rider).x - Place(lift).x, 0.5f, 0.1f);
	EXPECT_NEAR(Place(rider).y - Place(lift).y, 0.7f, 0.12f) << "Up to two steps behind";
	for (const float speed : speeds)
		ASSERT_NEAR(speed, 2.0f, 0.1f) << "Smoothly";
}

TEST_F(AlongsideTests, CanBeSwitchedAtAnyTime)
{
	PhysicsWorld waiting;
	waiting.MakeFloor();
	MakeFloor();
	const std::vector<Entity> expected = MakeHeap(waiting, 60), things = MakeHeap(*this, 60);
	for (int i = 0; i < 200; ++i)
	{
		Physics.SetRunsAlongside(i / 7 % 2 == 0);
		waiting.Physics.OnUpdate(1.0f / 75.0f);
		Physics.OnUpdate(1.0f / 75.0f);
		for (size_t k = 0; k < things.size(); ++k)
			ASSERT_EQ(waiting.Place(expected[k]), Place(things[k])) << i << " " << k;
	}
}

TEST_F(AlongsideTests, CanBeLeftInTheMiddleOfAStep)
{
	for (int i = 0; i < 10; ++i)
	{
		auto scene = std::make_shared<Scene>("Short");
		auto physics = std::make_unique<PhysicsSystem>();
		physics->SetRunsAlongside(true);
		physics->OnAttach(scene.get());
		for (int k = 0; k < 200; ++k)
		{
			Entity ball = scene->CreateEntity("Ball");
			ball.GetComponent<TransformComponent>().Position = { k % 10 * 0.9f, k / 100 * 1.0f, k / 10 % 10 * 0.9f };
			ball.AddComponent<Collider3DComponent>(Collider3DComponent::Sphere(0.5f));
			ball.AddComponent<Rigidbody3DComponent>();
		}
		physics->OnUpdate(Frame);
		if (i % 2)
			physics->OnDetach();
		physics.reset();
	}
}

TEST_F(AlongsideTests, SurvivesAWildGame)
{
	std::mt19937 random(7);
	const auto number = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(random); };
	const auto somewhere = [&] { return glm::vec3(number(-8.0f, 8.0f), number(0.5f, 10.0f), number(-8.0f, 8.0f)); };
	MakeFloor();
	std::vector<Entity> things;
	size_t messages = 0;
	for (int i = 0; i < 1500; ++i)
	{
		Physics.SetRunsAlongside(i % 400 < 350);
		Physics.SetSmallSteps(i / 100 % 3 * 3);
		for (int k = 0; k < 2 && things.size() < 250; ++k)
		{
			things.push_back(k ? MakeCrate(somewhere(), 0.0f, number(0.2f, 0.6f)) : MakeFlat(ColliderComponent::Circle(number(0.2f, 0.6f)), somewhere()));
			if (i % 3 == 0)
				things.back().AddComponent<TouchComponent>().OnBegin = [&](const Touch& touch) { ++messages; Physics.AddImpulse(touch.Self, touch.Normal); };
			Physics.SetLinearVelocity(things.back(), somewhere());
		}
		const size_t index = static_cast<size_t>(number(0.0f, static_cast<float>(things.size()) - 0.01f));
		const Entity thing = things[index];
		switch (i % 9)
		{
		case 0: Level->DestroyEntity(thing); things.erase(things.begin() + index); break;
		case 1: Transform(thing).Position = somewhere(); break;
		case 2: Physics.AddImpulse(thing, somewhere(), Place(thing)); break;
		case 3: Physics.AddForce(thing, somewhere() * 100.0f); break;
		case 4: Physics.WakeUp(thing); break;
		case 5: Physics.Raycast(somewhere(), somewhere()); break;
		case 6: Physics.FindInSphere(somewhere(), 3.0f); break;
		case 7: Transform(thing).Scale = glm::vec3(number(0.5f, 1.5f)); break;
		case 8: Physics.SetAngularVelocity(thing, somewhere()); break;
		}
		Physics.OnUpdate(i % 5 ? number(0.001f, 0.02f) : number(0.02f, 0.05f));
	}
	EXPECT_GT(messages, 100u);
	for (const Entity thing : things)
	{
		const glm::vec3 place = Place(thing);
		ASSERT_TRUE(std::isfinite(place.x + place.y + place.z));
	}
}
