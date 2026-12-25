#include <gtest/gtest.h>
// TouchTests: messages about what touches what, and looking for what is in an area.
#include "PhysicsFixture.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace Pillar;

namespace {

	class TouchTests : public ::testing::Test, public PhysicsWorld
	{
	protected:
		// What an object was told so far
		struct Notes
		{
			std::vector<Touch> Begins, Ends;
		};
		Notes& Listen(Entity entity)
		{
			Notes* notes = &*m_Notes.emplace_back(std::make_unique<Notes>());
			auto& touch = entity.AddComponent<TouchComponent>();
			touch.OnBegin = [notes](const Touch& touch) { notes->Begins.push_back(touch); };
			touch.OnEnd = [notes](const Touch& touch) { notes->Ends.push_back(touch); };
			return *notes;
		}
		static const std::vector<entt::entity>& Touching(Entity entity) { return entity.GetComponent<TouchComponent>().Touching; }

	private:
		std::vector<std::unique_ptr<Notes>> m_Notes;
	};

}

TEST_F(TouchTests, SaysWhereAndHowHardSomethingLands)
{
	Entity floor = MakeFloor();
	Entity crate = MakeCrate({ 3.0f, 5.5f, 2.0f }, 10.0f);
	const Notes& notes = Listen(crate);
	Play(4.0f);

	ASSERT_EQ(notes.Begins.size(), 1u) << "It lies still, so nothing new began.";
	const Touch& touch = notes.Begins[0];
	EXPECT_EQ(touch.Self, entt::entity(crate));
	EXPECT_EQ(touch.Other, entt::entity(floor));
	EXPECT_TRUE(touch.Began);
	EXPECT_FALSE(touch.IsSensor);
	EXPECT_NEAR(touch.Speed, std::sqrt(2.0f * 9.81f * 5.0f), 0.3f);
	EXPECT_NEAR(touch.Impulse, 10.0f * touch.Speed, 1.0f);
	EXPECT_NEAR(glm::distance(touch.Point, glm::vec3(3.0f, 0.0f, 2.0f)), 0.0f, 0.2f);
	EXPECT_NEAR(touch.Normal.y, 1.0f, 1e-3f) << "Out of the floor";

	EXPECT_FALSE(Physics.IsAwake(crate));
	EXPECT_TRUE(notes.Ends.empty()) << "It sleeps, but it still lies there.";
	EXPECT_TRUE(crate.GetComponent<TouchComponent>().IsTouching(floor));
}

TEST_F(TouchTests, BothSidesHearOfItTheirWay)
{
	Entity floor = MakeFloor();
	Entity crate = MakeCrate({ 0.0f, 2.0f, 0.0f });
	const Notes &above = Listen(crate), &below = Listen(floor);
	Play(2.0f);
	ASSERT_EQ(above.Begins.size(), 1u);
	ASSERT_EQ(below.Begins.size(), 1u);
	EXPECT_EQ(below.Begins[0].Self, entt::entity(floor));
	EXPECT_EQ(below.Begins[0].Other, entt::entity(crate));
	EXPECT_EQ(below.Begins[0].Normal, -above.Begins[0].Normal);
	EXPECT_EQ(below.Begins[0].Speed, above.Begins[0].Speed);
}

TEST_F(TouchTests, HeavierHitsHarder)
{
	Physics.SetGravity(glm::vec3(0.0f));
	const auto hit = [&](float z, float mass)
	{
		Entity ball = Make(Collider3DComponent::Sphere(0.5f), { -3.0f, 0.0f, z }, BodyType::Dynamic, mass);
		Make(Collider3DComponent::Sphere(0.5f), { 0.0f, 0.0f, z }, BodyType::Dynamic, 4.0f);
		Physics.SetLinearVelocity(ball, glm::vec3(5.0f, 0.0f, 0.0f));
		return &Listen(ball);
	};
	const Notes *light = hit(0.0f, 4.0f), *heavy = hit(10.0f, 12.0f);
	Play(1.0f);
	ASSERT_EQ(light->Begins.size(), 1u);
	ASSERT_EQ(heavy->Begins.size(), 1u);
	EXPECT_NEAR(light->Begins[0].Speed, 4.9f, 0.05f);
	EXPECT_NEAR(light->Begins[0].Impulse, light->Begins[0].Speed * 2.0f, 0.01f); // 4 against 4 kg is like 2 kg against a wall.
	EXPECT_NEAR(heavy->Begins[0].Impulse, heavy->Begins[0].Speed * 3.0f, 0.01f);
}

TEST_F(TouchTests, SensorsNoticeWithoutStopping)
{
	Entity gate = MakeSensor({ 0.0f, 5.0f, 0.0f }, { 1.0f, 0.5f, 1.0f });
	Entity ball = Make(Collider3DComponent::Sphere(0.25f), { 0.0f, 8.0f, 0.0f });
	Entity free = Make(Collider3DComponent::Sphere(0.25f), { 5.0f, 8.0f, 0.0f });
	const Notes& notes = Listen(gate);
	Play(0.7f);
	EXPECT_EQ(Touching(gate), std::vector<entt::entity>{ entt::entity(ball) });
	Play(0.8f);
	ASSERT_EQ(notes.Begins.size(), 1u);
	ASSERT_EQ(notes.Ends.size(), 1u);
	EXPECT_TRUE(notes.Begins[0].IsSensor);
	EXPECT_GT(notes.Begins[0].Speed, 5.0f);
	EXPECT_EQ(notes.Begins[0].Impulse, 0.0f);
	EXPECT_TRUE(notes.Ends[0].IsSensor);
	EXPECT_EQ(notes.Ends[0].Other, entt::entity(ball));
	EXPECT_TRUE(Touching(gate).empty());
	EXPECT_EQ(Place(ball).y, Place(free).y);
}

TEST_F(TouchTests, ASleepingCrateKeepsItsButtonPressed)
{
	MakeFloor();
	Entity button = MakeSensor({ 0.0f, 0.05f, 0.0f }, { 0.4f, 0.05f, 0.4f });
	Entity crate = MakeCrate({ 0.0f, 1.0f, 0.0f });
	const Notes& notes = Listen(button);
	Play(6.0f);
	EXPECT_FALSE(Physics.IsAwake(crate));
	EXPECT_EQ(notes.Begins.size(), 1u);
	EXPECT_TRUE(notes.Ends.empty());
	EXPECT_EQ(Touching(button).size(), 1u);

	Transform(crate).Position = { 0.0f, 5.0f, 0.0f };
	Play(0.1f);
	EXPECT_EQ(notes.Ends.size(), 1u);
	EXPECT_TRUE(Touching(button).empty());
}

// Neither of the two is moved by the physics.
TEST_F(TouchTests, SensorsNoticeWhatTheGameMovesItself)
{
	Entity floor = MakeFloor();
	Entity coin = MakeSensor({ 3.0f, 1.0f, 0.0f }, glm::vec3(0.3f));
	Entity wall = Make({}, { 3.0f, 1.0f, 2.0f }, BodyType::Static);
	Entity player = Make(Collider3DComponent::Capsule(0.4f, 1.8f), { 0.0f, 1.0f, 0.0f }, BodyType::Kinematic);
	Collider3DComponent feetShape = Collider3DComponent::Sphere(0.2f);
	feetShape.IsSensor = true;
	Entity feet = Make(feetShape, { 0.0f, 0.1f, 0.0f }, BodyType::Kinematic);
	const Notes &taken = Listen(coin), &atWall = Listen(wall), &steps = Listen(feet);
	for (int i = 1; i <= 120; ++i)
	{
		Transform(player).Position = { i * 0.05f, 1.0f, 0.0f };
		Transform(feet).Position = { i * 0.05f, i < 60 ? 0.1f : 1.0f, 0.0f };
		Physics.OnUpdate(Frame);
		if (i == 50)
			EXPECT_TRUE(feet.GetComponent<TouchComponent>().IsTouching(floor));
	}
	ASSERT_GE(taken.Begins.size(), 1u);
	EXPECT_EQ(taken.Begins[0].Other, entt::entity(player));
	EXPECT_EQ(taken.Begins.size(), taken.Ends.size());
	EXPECT_GE(steps.Ends.size(), 1u);
	EXPECT_FALSE(feet.GetComponent<TouchComponent>().IsTouching(floor)) << "It jumped.";
	EXPECT_TRUE(atWall.Begins.empty());
}

TEST_F(TouchTests, BeingCloseIsNotTouching)
{
	MakeFloor();
	Entity left = MakeCrate({ 0.0f, 0.5f, 0.0f });
	Entity right = MakeCrate({ 1.01f, 0.5f, 0.0f });
	Listen(left);
	Play(1.0f);
	EXPECT_FALSE(left.GetComponent<TouchComponent>().IsTouching(right)) << "There is a centimetre between them.";
	Physics.AddImpulse(right, glm::vec3(-1.0f * Physics.GetMass(right), 0.0f, 0.0f));
	Play(0.5f);
	EXPECT_TRUE(left.GetComponent<TouchComponent>().IsTouching(right));
}

TEST_F(TouchTests, WhatIsDeletedNoLongerTouches)
{
	Entity floor = MakeFloor();
	Entity crate = MakeCrate({ 0.0f, 0.5f, 0.0f });
	const Notes& notes = Listen(floor);
	Play(5.0f);
	ASSERT_EQ(Touching(floor).size(), 1u);
	const entt::entity was = crate;
	Level->DestroyEntity(crate);
	Play(0.05f);
	ASSERT_EQ(notes.Ends.size(), 1u);
	EXPECT_EQ(notes.Ends[0].Other, was);
	EXPECT_FALSE(notes.Ends[0].Began);
	EXPECT_TRUE(Touching(floor).empty());
}

TEST_F(TouchTests, AMessageMayDeleteBoth)
{
	MakeFloor();
	int messages = 0;
	std::vector<Entity> crates;
	for (int i = 0; i < 40; ++i)
	{
		Entity crate = MakeCrate({ i % 8 * 1.5f, 3.0f + i / 8 * 1.5f, 0.0f });
		crate.AddComponent<TouchComponent>().OnBegin = [&](const Touch& touch)
		{
			++messages;
			EXPECT_TRUE(Level->GetRegistry().valid(touch.Self));
			EXPECT_TRUE(Level->GetRegistry().valid(touch.Other));
			Entity other(touch.Other, Level.get());
			if (other.HasComponent<TouchComponent>())
				Level->DestroyEntity(other);
			Level->DestroyEntity(Entity(touch.Self, Level.get()));
			MakeCrate({ 30.0f, 1.0f, 0.0f });
		};
		crates.push_back(crate);
	}
	Play(3.0f);
	EXPECT_GT(messages, 20);
	for (const Entity crate : crates)
		EXPECT_FALSE(Level->GetRegistry().valid(crate));
}

TEST_F(TouchTests, HearsOfWhatTouchesItAlready)
{
	Entity floor = MakeFloor();
	Entity crate = MakeCrate({ 0.0f, 0.5f, 0.0f });
	const Notes& early = Listen(crate);
	Play(3.0f);
	EXPECT_FALSE(Physics.IsAwake(crate));
	const Notes& late = Listen(floor);
	Play(0.1f);
	ASSERT_EQ(late.Begins.size(), 1u);
	EXPECT_EQ(late.Begins[0].Other, entt::entity(crate));
	EXPECT_EQ(early.Begins.size(), 1u) << "That one knew.";

	floor.RemoveComponent<TouchComponent>();
	crate.RemoveComponent<TouchComponent>();
	Play(0.1f);
	const Notes& again = Listen(crate);
	Play(0.1f);
	EXPECT_EQ(again.Begins.size(), 1u);
}

TEST_F(TouchTests, ChangingTheShapeDoesNotEndATouch)
{
	Entity floor = MakeFloor();
	Entity crate = MakeCrate({ 0.0f, 0.5f, 0.0f });
	const Notes& notes = Listen(crate);
	Play(0.5f);
	for (int i = 0; i < 30; ++i)
	{
		Transform(crate).Scale = glm::vec3(1.0f + i * 0.01f);
		crate.GetComponent<Collider3DComponent>().Friction = 0.3f + i * 0.01f;
		Physics.OnUpdate(Frame);
	}
	EXPECT_EQ(notes.Begins.size(), 1u);
	EXPECT_TRUE(notes.Ends.empty());
	EXPECT_TRUE(crate.GetComponent<TouchComponent>().IsTouching(floor));
}

TEST_F(TouchTests, ABulletTellsWhatItHit)
{
	Physics.SetGravity(glm::vec3(0.0f));
	Entity wall = Make(Collider3DComponent::Box({ 0.05f, 2.0f, 2.0f }), { 20.0f, 0.0f, 0.0f }, BodyType::Static);
	Entity bullet = Make(Collider3DComponent::Sphere(0.05f), { 0.0f, 0.3f, 0.2f }, BodyType::Dynamic, 0.01f);
	Physics.SetLinearVelocity(bullet, glm::vec3(300.0f, 0.0f, 0.0f));
	const Notes& notes = Listen(bullet);
	Play(0.2f);
	ASSERT_GE(notes.Begins.size(), 1u);
	EXPECT_EQ(notes.Begins[0].Other, entt::entity(wall));
	EXPECT_NEAR(notes.Begins[0].Speed, 300.0f, 1.0f);
	EXPECT_NEAR(notes.Begins[0].Impulse, 3.0f, 0.05f);
	EXPECT_NEAR(glm::distance(notes.Begins[0].Point, glm::vec3(19.95f, 0.3f, 0.2f)), 0.0f, 0.05f);
	EXPECT_NEAR(notes.Begins[0].Normal.x, -1.0f, 1e-3f);
}

TEST_F(TouchTests, WorksForFlatThings)
{
	Entity floor = MakeFlat(ColliderComponent::Box({ 20.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static);
	ColliderComponent coinShape = ColliderComponent::Circle(0.3f);
	coinShape.IsSensor = true;
	Entity coin = MakeFlat(coinShape, { 4.0f, 0.5f }, BodyType::Static);
	Entity player = MakeFlat(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 0.5f });
	player.GetComponent<RigidbodyComponent>().FixedRotation = true;
	bool isTaken = false;
	coin.AddComponent<TouchComponent>().OnBegin = [&](const Touch& touch)
	{
		EXPECT_EQ(touch.Other, entt::entity(player));
		isTaken = true;
		Level->DestroyEntity(Entity(touch.Self, Level.get()));
	};
	const Notes& steps = Listen(player);
	for (int i = 0; i < 120; ++i)
	{
		Physics.SetLinearVelocity(player, glm::vec2(4.0f, 0.0f));
		Physics.OnUpdate(Frame);
	}
	EXPECT_TRUE(isTaken);
	EXPECT_EQ(Touching(player), std::vector<entt::entity>{ entt::entity(floor) });
	EXPECT_EQ(steps.Begins.size(), 1u) << "The coin was gone before the player's turn to hear of it.";
}

TEST_F(TouchTests, TheListHasEachPairOnceAndAlwaysInTheSameOrder)
{
	const auto play = []
	{
		PhysicsWorld world;
		world.MakeFloor();
		std::vector<Entity> balls;
		for (int i = 0; i < 300; ++i)
		{
			balls.push_back(world.Make(Collider3DComponent::Sphere(0.4f), { i % 6 * 0.9f, 1.0f + i / 36 * 1.1f, i / 6 % 6 * 0.9f + (i % 5) * 0.02f }));
			balls.back().AddComponent<TouchComponent>();
		}
		std::vector<std::pair<uint32_t, uint32_t>> told;
		for (int i = 0; i < 120; ++i)
		{
			world.Physics.OnUpdate(PhysicsWorld::Frame);
			std::vector<std::pair<uint32_t, uint32_t>> pairs;
			for (const Touch& touch : world.Physics.GetTouches())
				pairs.emplace_back(entt::to_integral(touch.Self) * 2 + touch.Began, entt::to_integral(touch.Other));
			told.insert(told.end(), pairs.begin(), pairs.end());
			std::sort(pairs.begin(), pairs.end());
			EXPECT_EQ(std::adjacent_find(pairs.begin(), pairs.end()), pairs.end());
		}
		return told;
	};
	const auto first = play();
	EXPECT_GT(first.size(), 500u);
	EXPECT_EQ(first, play());
}

// ------------------------------------------------------------------
// What is in this area?

TEST_F(TouchTests, FindsWhatIsInABallOrABox)
{
	Entity crate = MakeCrate({ 3.0f, 0.0f, 0.0f });
	Entity far = MakeCrate({ 9.0f, 0.0f, 0.0f });
	Entity flat = MakeFlat(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 3.0f });
	MakeSensor({ 0.0f, 0.0f, 0.0f }, glm::vec3(1.0f));
	using List = std::vector<entt::entity>;

	EXPECT_EQ(Physics.FindInSphere(glm::vec3(0.0f), 2.6f), (List{ crate, flat })) << "Also before the first update, and if only a part is inside";
	EXPECT_TRUE(Physics.FindInSphere(glm::vec3(0.0f), 2.4f).empty()) << "Sensors don't count.";
	EXPECT_EQ(Physics.FindInSphere(glm::vec3(0.0f), 20.0f).size(), 3u);
	EXPECT_EQ(Physics.FindInBox(glm::vec3(5.0f, 0.0f, 0.0f), glm::vec3(3.6f, 0.1f, 0.1f)), (List{ crate, far }));
	EXPECT_EQ(Physics.FindInCircle(glm::vec2(0.0f), 2.6f), (List{ crate, flat }));
	EXPECT_EQ(Physics.FindInBox(glm::vec2(0.0f, 3.0f), glm::vec2(0.1f)), List{ flat });

	const glm::vec3 corner(4.0f, 1.0f, 0.0f); // Of the crate is at (3.5, 0.5).
	EXPECT_TRUE(Physics.FindInBox(corner, glm::vec3(0.45f)).empty());
	EXPECT_TRUE(Physics.FindInBox(corner, glm::vec3(0.6f), 0xFFFF, glm::angleAxis(glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f))).empty());
	EXPECT_EQ(Physics.FindInBox(corner, glm::vec3(0.6f)), List{ crate });

	far.GetComponent<Collider3DComponent>().CategoryBits = 0x0004;
	Level->DestroyEntity(crate);
	EXPECT_EQ(Physics.FindInSphere(glm::vec3(0.0f), 20.0f), (List{ far, flat })) << "What was deleted is not found, even before the update.";
	Play(0.05f);
	EXPECT_EQ(Physics.FindInSphere(glm::vec3(0.0f), 20.0f, 0x0004), List{ far });

	EXPECT_TRUE(Physics.FindInSphere(glm::vec3(0.0f), 0.0f).empty());
	EXPECT_TRUE(Physics.FindInSphere(glm::vec3(NAN), 1.0f).empty());
	EXPECT_TRUE(Physics.FindInBox(glm::vec3(0.0f), glm::vec3(INFINITY)).empty());
}
