#include <gtest/gtest.h>
// Physics2DTests: flat bodies from start to end, that they move the way they did when Pillar used Box2D
// for them, and that flat and 3D objects meet in one world.
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace Pillar;

namespace {

	constexpr float Frame = 1.0f / 60.0f;

	class Physics2DTests : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			Level = std::make_shared<Scene>("Physics");
			Physics.OnAttach(Level.get());
		}
		void TearDown() override
		{
			if (Level)
				Physics.OnDetach();
		}

		Entity Make(const ColliderComponent& collider, const glm::vec2& position, BodyType type = BodyType::Dynamic)
		{
			Entity entity = Level->CreateEntity("Thing");
			entity.GetComponent<TransformComponent>().SetPosition(position);
			entity.AddComponent<ColliderComponent>(collider);
			entity.AddComponent<RigidbodyComponent>(type);
			return entity;
		}
		// The top is at a height of 0.
		Entity MakeFloor() { return Make(ColliderComponent::Box({ 50.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static); }
		void Run(float seconds, float frame = Frame)
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / frame)); i < count; ++i)
				Physics.OnUpdate(frame);
		}
		// Where the physics has it. What is drawn is up to one step behind.
		glm::vec2 Place(Entity entity) const { return Physics.GetCenterOfMass(entity); }
		glm::vec2 Speed(Entity entity) const { return Physics.GetLinearVelocity(entity); }
		float Turning(Entity entity) const { return Physics.GetAngularVelocity(entity).z; }
		static TransformComponent& Transform(Entity entity) { return entity.GetComponent<TransformComponent>(); }
		static RigidbodyComponent& Body(Entity entity) { return entity.GetComponent<RigidbodyComponent>(); }
		static ColliderComponent& Collider(Entity entity) { return entity.GetComponent<ColliderComponent>(); }

		std::shared_ptr<Scene> Level;
		PhysicsSystem Physics;
	};

}

// ------------------------------------------------------------------
// The same scenes were once run with Box2D 2.4.2, with 60 steps a second as here. Games were tuned with
// it, so its numbers are the ones to meet.

TEST_F(Physics2DTests, FallingAndSlowingDownAreAsInBox2D)
{
	Entity ball = Make(ColliderComponent::Circle(0.5f), { 0.0f, 100.0f });
	Body(ball).LinearDamping = 0.5f;
	Run(2.0f);
	EXPECT_NEAR(Place(ball).y, 85.5045f, 0.001f);
	EXPECT_NEAR(Speed(ball).y, -12.3722f, 0.001f);

	Physics.SetGravity(glm::vec2(0.0f));
	Entity player = Make(ColliderComponent::Circle(0.6f), { 0.0f, 0.0f });
	Body(player).LinearDamping = 8.0f;
	Physics.SetLinearVelocity(player, glm::vec2(10.0f, 0.0f));
	Run(1.0f);
	EXPECT_NEAR(Place(player).x, 1.2493f, 0.001f);
}

TEST_F(Physics2DTests, AKickIsAsStrongAsInBox2D)
{
	Physics.SetGravity(glm::vec2(0.0f));
	Entity enemy = Make(ColliderComponent::Circle(0.42f), { 0.0f, 0.0f });
	Body(enemy).LinearDamping = 4.0f;
	Physics.AddImpulse(enemy, { 8.0f, 0.0f });
	EXPECT_NEAR(Speed(enemy).x, 14.4358f, 0.001f);
	EXPECT_NEAR(Physics.GetMass(enemy), 0.5542f, 0.0001f);
	Run(1.0f);
	EXPECT_NEAR(Place(enemy).x, 3.5338f, 0.001f);

	Entity box = Make(ColliderComponent::Box({ 1.0f, 0.5f }), { 0.0f, 10.0f });
	Physics.AddImpulse(box, glm::vec2(0.0f, 3.0f), glm::vec2(0.8f, 10.0f));
	EXPECT_NEAR(Speed(box).y, 1.5f, 0.001f);
	EXPECT_NEAR(Turning(box), 2.88f, 0.002f);
}

TEST_F(Physics2DTests, SlidingRollingAndBouncingAreAsInBox2D)
{
	MakeFloor();
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 0.5f });
	Run(0.5f);
	Physics.SetLinearVelocity(box, { 5.0f, 0.0f });
	Run(1.0f);
	EXPECT_NEAR(Place(box).x, 3.5040f, 0.05f);
	Run(3.0f);
	EXPECT_NEAR(Place(box).x, 4.2057f, 0.05f);

	const float angle = glm::radians(20.0f);
	Entity slope = Make(ColliderComponent::Box({ 50.0f, 0.5f }), { 0.5f * std::sin(angle), 200.0f - 0.5f * std::cos(angle) }, BodyType::Static);
	Transform(slope).SetRotationZ(-angle);
	Collider(slope).Friction = 0.6f;
	Entity ball = Make(ColliderComponent::Circle(0.5f), { 0.5f * std::sin(angle), 200.0f + 0.5f * std::cos(angle) });
	Collider(ball).Friction = 0.6f;
	Run(2.0f);
	EXPECT_NEAR(Place(ball).x / std::cos(angle), 4.7185f, 0.1f);
	EXPECT_NEAR(Turning(ball), -8.9584f, 0.2f);

	Entity bouncy = Make(ColliderComponent::Circle(0.5f), { -20.0f, 5.5f });
	Collider(bouncy).Restitution = 0.8f;
	std::vector<float> tops;
	for (float before = 0.0f; tops.size() < 4;)
	{
		Run(Frame);
		const float now = Speed(bouncy).y;
		if (before <= 0.0f && now > 0.0f)
			tops.push_back(0.0f);
		if (!tops.empty())
			tops.back() = std::max(tops.back(), Place(bouncy).y - 0.5f);
		before = now;
	}
	EXPECT_NEAR(tops[0], 3.3012f, 0.2f);
	EXPECT_NEAR(tops[1], 2.1092f, 0.2f);
	EXPECT_NEAR(tops[2], 1.3965f, 0.2f);
}

TEST_F(Physics2DTests, PushingEachOtherIsAsInBox2D)
{
	Physics.SetGravity(glm::vec2(0.0f));
	Entity small = Make(ColliderComponent::Circle(0.5f), { -3.0f, 0.0f });
	Entity large = Make(ColliderComponent::Circle(1.0f), { 3.0f, 0.0f });
	for (Entity ball : { small, large })
		Collider(ball).Restitution = 0.5f;
	Physics.SetLinearVelocity(small, glm::vec2(6.0f, 0.0f));
	Physics.SetLinearVelocity(large, glm::vec2(-2.0f, 0.0f));
	Run(1.0f);
	EXPECT_NEAR(Speed(small).x, -3.6f, 0.01f);
	EXPECT_NEAR(Speed(large).x, 0.4f, 0.01f);

	// A player who runs into a wall at an angle slides along it.
	Make(ColliderComponent::Box({ 0.5f, 20.0f }), { 3.0f, 100.0f }, BodyType::Static);
	Entity player = Make(ColliderComponent::Circle(0.6f), { 0.0f, 100.0f });
	Body(player).LinearDamping = 8.0f;
	Body(player).FixedRotation = true;
	Collider(player).Friction = 0.0f;
	for (int i = 0; i < 90; ++i)
	{
		Physics.SetLinearVelocity(player, glm::vec2(4.0f));
		Run(Frame);
	}
	EXPECT_NEAR(Place(player).x, 1.8950f, 0.03f);
	EXPECT_NEAR(Place(player).y, 105.2941f, 0.05f);
}

TEST_F(Physics2DTests, AnEnemyPushesThePlayerAsHardAsInBox2D)
{
	Physics.SetGravity(glm::vec2(0.0f));
	Entity player = Make(ColliderComponent::Circle(0.6f), { 0.0f, 0.0f });
	Body(player).LinearDamping = 8.0f;
	Collider(player).Friction = 0.0f;
	Entity enemy = Make(ColliderComponent::Circle(0.42f), { -1.1f, 0.1f });
	Body(enemy).LinearDamping = 4.0f;
	for (Entity entity : { player, enemy })
		Body(entity).FixedRotation = true;
	for (int i = 0; i < 120; ++i) // As in Swarm Slayer: both get their speed in every frame.
	{
		Physics.SetLinearVelocity(player, glm::vec2(0.0f));
		Physics.SetLinearVelocity(enemy, 3.0f * glm::normalize(Place(player) - Place(enemy)));
		Run(Frame);
	}
	EXPECT_NEAR(Place(player).x, 1.8129f, 0.05f);
	EXPECT_NEAR(Place(player).y, -0.1648f, 0.05f);
	EXPECT_NEAR(Place(enemy).x, 0.8021f, 0.05f);
}

TEST_F(Physics2DTests, ACrowdIsAsDenseAsInBox2D)
{
	Physics.SetGravity(glm::vec2(0.0f));
	std::vector<Entity> crowd;
	for (int i = 0; i < 60; ++i)
	{
		const float angle = i * 2.4f, distance = 3.0f + i * 0.2f;
		Entity enemy = Make(ColliderComponent::Circle(0.4f), distance * glm::vec2(std::cos(angle), std::sin(angle)));
		Body(enemy).LinearDamping = 4.0f;
		Body(enemy).FixedRotation = true;
		crowd.push_back(enemy);
	}
	for (int i = 0; i < 600; ++i)
	{
		for (Entity enemy : crowd)
			Physics.SetLinearVelocity(enemy, -3.0f * glm::normalize(Place(enemy)));
		Run(Frame);
	}
	float mean = 0.0f, closest = 10.0f;
	for (size_t i = 0; i < crowd.size(); ++i)
	{
		mean += glm::length(Place(crowd[i])) / crowd.size();
		for (size_t j = 0; j < i; ++j)
			closest = std::min(closest, glm::distance(Place(crowd[i]), Place(crowd[j])));
	}
	EXPECT_NEAR(mean, 2.2483f, 0.1f);
	EXPECT_NEAR(closest, 0.7948f, 0.05f);
}

TEST_F(Physics2DTests, StacksStand)
{
	MakeFloor();
	std::vector<Entity> low, high; // Box2D could do 20 as well.
	for (int i = 0; i < 10; ++i)
		low.push_back(Make(ColliderComponent::Box({ 0.5f, 0.5f }), { -10.0f, 0.5f + i }));
	for (int i = 0; i < 20; ++i)
		high.push_back(Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 10.0f, 0.5f + i }));
	Run(20.0f);
	EXPECT_NEAR(Place(low.back()).x, -10.0f, 0.1f);
	EXPECT_NEAR(Place(low.back()).y, 9.5f, 0.2f);
	EXPECT_NEAR(Place(high.back()).x, 10.0f, 0.3f);
	EXPECT_NEAR(Place(high.back()).y, 19.5f, 0.4f);
	EXPECT_EQ(Physics.GetStats().AwakeBodies, 0u);
}

// ------------------------------------------------------------------
// Shapes and mass

TEST_F(Physics2DTests, MassComesFromAreaAndDensity)
{
	Entity circle = Make(ColliderComponent::Circle(2.0f), { 0.0f, 0.0f });
	Entity box = Make(ColliderComponent::Box({ 1.0f, 1.5f }), { 10.0f, 0.0f });
	Collider(box).Density = 2.0f;
	Entity triangle = Make(ColliderComponent::Polygon({ { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 2.0f } }), { 0.0f, 0.0f });
	Collider(triangle).Density = 2.0f;
	Entity weightless = Make(ColliderComponent::Box({ 1.0f, 1.0f }), { 20.0f, 0.0f });
	Collider(weightless).Density = 0.0f;
	Entity bare = Level->CreateEntity("Without a collider");
	bare.AddComponent<RigidbodyComponent>();
	EXPECT_NEAR(Physics.GetMass(circle), 12.566f, 0.001f);
	EXPECT_NEAR(Physics.GetMass(box), 12.0f, 0.001f);
	EXPECT_NEAR(Physics.GetMass(triangle), 2.0f, 0.001f);
	EXPECT_NEAR(Physics.GetMass(weightless), 4.0f, 0.001f) << "It counts as 1.";
	EXPECT_NEAR(Physics.GetMass(bare), 1.0f, 0.001f);

	EXPECT_NEAR(Place(triangle).x, 1.0f / 3.0f, 0.001f);
	EXPECT_NEAR(Place(triangle).y, 2.0f / 3.0f, 0.001f);
	Physics.AddTorque(triangle, 60.0f); // For one frame, so as strong as a kick of 1
	Run(Frame);
	EXPECT_NEAR(Turning(triangle), 1.8f, 0.01f); // The same as in Box2D
}

TEST_F(Physics2DTests, SmallThingsTurnAsEasilyAsTheyShould)
{
	// Jolt would treat the ones below 2.5 cm as if they were hard to turn.
	Physics.SetGravity(glm::vec2(0.0f));
	Entity coin = Make(ColliderComponent::Circle(0.02f), { 0.0f, 0.0f });
	Physics.AddTorque(coin, 1e-6f * 60.0f);
	Run(Frame);
	EXPECT_NEAR(Turning(coin), 3.9789f, 0.01f);
}

TEST_F(Physics2DTests, PolygonsMayHaveManyCornersOrBadOnes)
{
	MakeFloor();
	Entity wheel = Make(ColliderComponent::RegularPolygon(100, 0.5f), { 0.0f, 0.5f });
	EXPECT_NEAR(Physics.GetMass(wheel), 0.785f, 0.01f);
	Physics.SetLinearVelocity(wheel, glm::vec2(2.0f, 0.0f));
	Run(1.0f);
	EXPECT_LT(Turning(wheel), -2.0f) << "It rolls.";

	// A dent is filled in, and the order of the corners doesn't matter.
	Entity arrow = Make(ColliderComponent::Polygon({ { -1.0f, 1.0f }, { 1.0f, -1.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f }, { -1.0f, -1.0f } }), { 10.0f, 3.0f });
	EXPECT_NEAR(Physics.GetMass(arrow), 4.0f, 0.001f);
	Run(3.0f);
	EXPECT_NEAR(Place(arrow).y, 1.0f, 0.03f);

	const float bad = std::numeric_limits<float>::quiet_NaN();
	for (const std::vector<glm::vec2>& corners : { std::vector<glm::vec2>{}, { { 0.0f, 0.0f }, { 1.0f, 0.0f } }, { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 2.0f, 0.0f } }, { { bad, 0.0f }, { 1.0f, bad }, { 0.0f, 0.0f } } })
	{
		Entity broken = Make(ColliderComponent::Polygon(corners), { -10.0f, 2.0f });
		EXPECT_GT(Physics.GetMass(broken), 0.0f);
		Run(1.0f);
		EXPECT_GT(Place(broken).y, 0.0f);
		Physics.AddImpulse(broken, glm::vec2(1.0f, 0.0f));
		Physics.SetLinearVelocity(broken, glm::vec2(0.0f));
		Run(5.0f);
		EXPECT_FALSE(Physics.IsAwake(broken)) << "A bad number is not a change in every frame.";
		Level->DestroyEntity(broken);
	}
	Entity many = Make(ColliderComponent::RegularPolygon(1000, 0.5f), { -20.0f, 2.0f });
	Run(1.0f);
	EXPECT_GT(Physics.GetMass(many), 0.0f);
}

TEST_F(Physics2DTests, TheOffsetMovesTheShapeAndTheScaleDoesNothing)
{
	MakeFloor();
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 5.0f });
	Collider(box).Offset = { 0.0f, 2.0f };
	Body(box).FixedRotation = true;
	Transform(box).SetScale(3.0f);
	Entity ball = Make(ColliderComponent::Circle(0.5f), { 5.0f, 5.0f });
	Collider(ball).Offset = { 0.0f, -1.0f };
	Body(ball).FixedRotation = true;
	Run(3.0f);
	EXPECT_NEAR(Transform(box).Position.y, -1.5f, 0.03f);
	EXPECT_NEAR(Transform(ball).Position.y, 1.5f, 0.03f);
}

// ------------------------------------------------------------------
// What touches what

TEST_F(Physics2DTests, CategoriesGroupsAndSensorsDecideWhatTouches)
{
	struct Rules { uint16_t Category, Mask; int16_t Group; };
	const auto touch = [&](const Rules& below, const Rules& above)
	{
		const auto set = [](Entity entity, const Rules& rules)
		{
			Collider(entity).CategoryBits = rules.Category;
			Collider(entity).MaskBits = rules.Mask;
			Collider(entity).GroupIndex = rules.Group;
		};
		Entity platform = Make(ColliderComponent::Box({ 2.0f, 0.5f }), { 0.0f, 0.0f }, BodyType::Static);
		Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 1.1f });
		set(platform, below);
		set(box, above);
		Run(1.0f);
		const bool landed = Place(box).y > 0.0f;
		Level->DestroyEntity(platform);
		Level->DestroyEntity(box);
		return landed;
	};
	EXPECT_TRUE(touch({ 0x0001, 0xFFFF, 0 }, { 0x0001, 0xFFFF, 0 }));
	EXPECT_TRUE(touch({ 0x0002, 0x0004, 0 }, { 0x0004, 0x0002, 0 }));
	EXPECT_FALSE(touch({ 0x0002, 0x0004, 0 }, { 0x0004, 0x0001, 0 })) << "Both have to want it.";
	EXPECT_FALSE(touch({ 0x0002, 0x0001, 0 }, { 0x0004, 0x0002, 0 }));
	// The highest category takes another way inside.
	EXPECT_TRUE(touch({ 0x8000, 0x0004, 0 }, { 0x0004, 0x8000, 0 }));
	EXPECT_TRUE(touch({ 0x0004, 0x8000, 0 }, { 0x8000, 0x0004, 0 }));
	EXPECT_TRUE(touch({ 0x8000, 0x8000, 0 }, { 0x8000, 0x8000, 0 }));
	EXPECT_FALSE(touch({ 0x8000, 0xFFFF, 0 }, { 0x0004, 0x7FFF, 0 }));
	EXPECT_FALSE(touch({ 0x0004, 0x7FFF, 0 }, { 0x8000, 0xFFFF, 0 }));
	// The same group beats the categories, a different one doesn't count.
	EXPECT_TRUE(touch({ 0x0002, 0x0000, 3 }, { 0x0004, 0x0000, 3 }));
	EXPECT_FALSE(touch({ 0x0001, 0xFFFF, -3 }, { 0x0001, 0xFFFF, -3 }));
	EXPECT_TRUE(touch({ 0x0001, 0xFFFF, -3 }, { 0x0001, 0xFFFF, 3 }));
	EXPECT_TRUE(touch({ 0x0001, 0xFFFF, -3 }, { 0x0001, 0xFFFF, 0 }));
	EXPECT_FALSE(touch({ 0x0002, 0x0001, 5 }, { 0x0004, 0x0001, 6 }));

	MakeFloor();
	Entity sensor = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 2.0f });
	Collider(sensor).IsSensor = true;
	Entity solid = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 5.0f, 2.0f });
	Run(2.0f);
	EXPECT_LT(Place(sensor).y, -5.0f);
	EXPECT_NEAR(Place(solid).y, 0.5f, 0.03f);
	Collider(solid).GroupIndex = -1; // Changed while it lies there
	Run(1.0f);
	EXPECT_NEAR(Place(solid).y, 0.5f, 0.03f) << "The floor is not in that group.";
	Collider(solid).MaskBits = 0;
	Run(1.0f);
	EXPECT_LT(Place(solid).y, -3.0f);
}

TEST_F(Physics2DTests, FastThingsDoNotJumpThroughThinWalls)
{
	Physics.SetGravity(glm::vec2(0.0f));
	Make(ColliderComponent::Box({ 0.05f, 20.0f }), { 0.0f, 0.0f }, BodyType::Static);
	std::vector<Entity> shots;
	for (int i = 0; i < 20; ++i)
	{
		shots.push_back(Make(i % 2 ? ColliderComponent::Box({ 0.1f, 0.1f }) : ColliderComponent::Circle(0.1f), { -5.0f - i * 0.1f, i - 10.0f }));
		Physics.SetLinearVelocity(shots.back(), glm::vec2(200.0f, 0.0f));
	}
	Run(0.5f);
	for (Entity shot : shots)
		EXPECT_LT(Place(shot).x, 0.0f);
}

TEST_F(Physics2DTests, FixedRotationKeepsACharacterUpright)
{
	MakeFloor();
	Entity character = Make(ColliderComponent::Box({ 0.3f, 1.0f }), { 0.0f, 1.0f });
	Body(character).FixedRotation = true;
	Entity plank = Make(ColliderComponent::Box({ 0.3f, 1.0f }), { 20.0f, 1.0f });
	for (Entity target : { character, plank })
		Physics.AddImpulse(target, glm::vec2(8.0f, 0.0f), Place(target) + glm::vec2(0.0f, 0.9f));
	Run(2.0f);
	EXPECT_EQ(Transform(character).GetRotationZ(), 0.0f);
	EXPECT_GT(std::abs(Transform(plank).GetRotationZ()), 1.0f);
}

// ------------------------------------------------------------------
// The scene and the physics stay in step

TEST_F(Physics2DTests, DepthOnlyCountsForDrawing)
{
	MakeFloor();
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 0.5f });
	Transform(box).Position.z = 30.0f;
	Entity ball = Make(ColliderComponent::Circle(0.5f), { 0.0f, 3.0f });
	Transform(ball).Position.z = -7.0f;
	Run(2.0f);
	EXPECT_NEAR(Transform(ball).Position.y, 1.5f, 0.03f);
	EXPECT_EQ(Transform(ball).Position.z, -7.0f);
	EXPECT_EQ(Transform(box).Position.z, 30.0f);
	EXPECT_EQ(Physics.GetStats().AwakeBodies, 0u);
	Transform(ball).Position.z = 4.0f;
	Run(Frame);
	EXPECT_EQ(Physics.GetStats().AwakeBodies, 0u) << "A new depth is not a push.";
	EXPECT_EQ(Transform(ball).Position.z, 4.0f);
}

TEST_F(Physics2DTests, WhatTheGameTurnsKeepsMoving)
{
	// A player that looks at the mouse in every frame. What the scene shows is a little behind the
	// physics, so writing all of it back would hold the player up.
	Physics.SetGravity(glm::vec2(0.0f));
	for (const float frame : { 1.0f / 60.0f, 1.0f / 144.0f })
	{
		Entity player = Make(ColliderComponent::Circle(0.5f), { 0.0f, 0.0f });
		Body(player).FixedRotation = true;
		Entity solid = Level->CreateEntity("The same in 3D");
		solid.GetComponent<TransformComponent>().Position = { 0.0f, 0.0f, 50.0f };
		solid.AddComponent<Collider3DComponent>();
		solid.AddComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
		Physics.SetLinearVelocity(player, glm::vec2(6.0f, 0.0f));
		Physics.SetLinearVelocity(solid, glm::vec3(6.0f, 0.0f, 0.0f));
		for (int i = 0, count = static_cast<int>(std::lround(1.0f / frame)); i < count; ++i)
		{
			Transform(player).SetRotationZ(i * 0.01f);
			Transform(solid).SetRotationZ(i * 0.01f);
			Physics.OnUpdate(frame);
			EXPECT_NEAR(Transform(player).GetRotationZ(), i * 0.01f, 1e-3f);
		}
		EXPECT_NEAR(Place(player).x, 6.0f, 0.11f);
		EXPECT_NEAR(Place(solid).x, 6.0f, 0.11f);
		Level->DestroyEntity(player);
		Level->DestroyEntity(solid);
	}
}

TEST_F(Physics2DTests, MovingAnObjectByHandMovesItsBody)
{
	MakeFloor();
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 0.5f });
	Entity upper = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 1.5f });
	Run(2.0f);
	ASSERT_EQ(Physics.GetStats().AwakeBodies, 0u);
	Transform(box).SetPosition(20.0f, 4.0f);
	Run(3.0f);
	EXPECT_NEAR(Place(box).x, 20.0f, 0.05f);
	EXPECT_NEAR(Place(box).y, 0.5f, 0.03f);
	EXPECT_NEAR(Place(upper).y, 0.5f, 0.03f) << "What stood on it has to fall.";
}

TEST_F(Physics2DTests, AKinematicPlatformCarriesAndPushes)
{
	Entity platform = Make(ColliderComponent::Box({ 2.0f, 0.1f }), { 0.0f, 0.0f }, BodyType::Kinematic);
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 0.6f });
	Run(0.5f);
	for (int i = 0; i < 120; ++i)
	{
		Transform(platform).Translate(1.0f * Frame, 1.0f * Frame);
		Physics.OnUpdate(Frame);
	}
	EXPECT_NEAR(Transform(platform).Position.y, 2.0f, 0.02f);
	EXPECT_NEAR(Place(box).x, 2.0f, 0.15f);
	EXPECT_NEAR(Place(box).y, 2.6f, 0.05f);

	Entity belt = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 30.0f, 0.0f }, BodyType::Kinematic);
	Physics.SetLinearVelocity(belt, glm::vec2(0.0f, 3.0f));
	Physics.SetAngularVelocity(belt, 0.5f);
	Run(2.0f);
	EXPECT_NEAR(Transform(belt).Position.y, 6.0f, 0.1f);
	EXPECT_NEAR(Transform(belt).GetRotationZ(), 1.0f, 0.02f);
}

TEST_F(Physics2DTests, SettingsAndComponentsCanChangeWhileItRuns)
{
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 0.0f, 50.0f });
	Physics.SetLinearVelocity(box, glm::vec2(3.0f, 0.0f));
	Body(box).GravityScale = 0.0f;
	Run(1.0f);
	EXPECT_NEAR(Place(box).x, 3.0f, 0.01f);
	EXPECT_NEAR(Place(box).y, 50.0f, 0.01f);
	Collider(box) = ColliderComponent::Circle(1.0f); // Another shape, the same movement
	Run(Frame);
	EXPECT_NEAR(Speed(box).x, 3.0f, 0.01f);
	EXPECT_NEAR(Physics.GetMass(box), 3.1416f, 0.001f);

	Body(box).IsEnabled = false;
	Run(1.0f);
	EXPECT_EQ(Physics.GetStats().Bodies, 0u);
	Body(box).IsEnabled = true;
	Run(1.0f);
	EXPECT_GT(Place(box).x, 5.5f) << "It goes on where it stopped.";
	Body(box).BodyType = BodyType::Static;
	Run(Frame);
	const glm::vec2 end = Place(box);
	Run(1.0f);
	EXPECT_EQ(Place(box), end);

	// If an object has both kinds of components, only the 3D ones count.
	box.AddComponent<Rigidbody3DComponent>().Mass = 7.0f;
	Run(Frame);
	EXPECT_EQ(Physics.GetStats().Bodies, 1u);
	EXPECT_NEAR(Physics.GetMass(box), 7.0f, 0.001f);
	box.RemoveComponent<Rigidbody3DComponent>();
	Run(1.0f);
	EXPECT_EQ(Physics.GetMass(box), 0.0f);
	EXPECT_EQ(Physics.GetStats().Bodies, 1u);
	box.RemoveComponent<RigidbodyComponent>(); // A flat collider alone does nothing.
	Run(Frame);
	EXPECT_EQ(Physics.GetStats().Bodies, 0u);
}

TEST_F(Physics2DTests, TheSceneKnowsItsPhysics)
{
	EXPECT_EQ(Level->GetPhysicsSystem(), &Physics);
	EXPECT_EQ(PhysicsSystem({ 0.0f, -5.0f }).GetGravity(), glm::vec3(0.0f, -5.0f, 0.0f));
	Physics.OnDetach();
	EXPECT_EQ(Level->GetPhysicsSystem(), nullptr);
	Physics.OnUpdate(Frame);
	EXPECT_FALSE(Physics.Raycast(glm::vec2(0.0f), glm::vec2(1.0f)));
	Physics.OnAttach(Level.get());
	Level.reset(); // The scene may go first.
	Physics.OnUpdate(Frame);
}

TEST_F(Physics2DTests, CollidersAreSavedLoadedAndCopied)
{
	Entity thing = Make(ColliderComponent::RegularPolygon(5, 0.7f), { 1.0f, 2.0f });
	auto& collider = Collider(thing);
	collider.Offset = { 0.1f, 0.2f };
	collider.Friction = 0.9f;
	collider.Restitution = 0.4f;
	collider.Density = 6.0f;
	collider.CategoryBits = 0x8004;
	collider.MaskBits = 0x00F0;
	collider.GroupIndex = -12;
	collider.IsSensor = true;

	const std::string file = (std::filesystem::temp_directory_path() / "pillar_physics2d_test.scene").string();
	ASSERT_TRUE(SceneSerializer(Level.get()).Serialize(file));
	Scene loaded("Loaded");
	ASSERT_TRUE(SceneSerializer(&loaded).Deserialize(file));
	std::filesystem::remove(file);
	EXPECT_EQ(Collider(loaded.FindEntityByName("Thing")), collider);
	EXPECT_EQ(Body(loaded.FindEntityByName("Thing")), Body(thing));
	EXPECT_EQ(Collider(Scene::Copy(Level)->FindEntityByName("Thing")), collider);
}

// ------------------------------------------------------------------
// Flat and 3D in one world

TEST_F(Physics2DTests, FlatAnd3DObjectsMeet)
{
	Entity platform = Make(ColliderComponent::Box({ 5.0f, 0.5f }), { 0.0f, 0.0f }, BodyType::Static);
	Transform(platform).Position.z = 20.0f; // Its depth doesn't count here either.
	const auto drop = [&](float x, float depth)
	{
		Entity ball = Level->CreateEntity("Ball");
		ball.GetComponent<TransformComponent>().Position = { x, 3.0f, depth };
		ball.AddComponent<Collider3DComponent>(Collider3DComponent::Sphere(0.5f));
		ball.AddComponent<Rigidbody3DComponent>();
		return ball;
	};
	Entity above = drop(0.0f, 0.0f), beside = drop(2.0f, 5.0f);
	Run(2.0f);
	EXPECT_NEAR(Place(above).y, 1.0f, 0.03f);
	EXPECT_LT(Place(beside).y, -5.0f);

	// A 3D floor carries flat things.
	Entity floor = Level->CreateEntity("Floor");
	floor.GetComponent<TransformComponent>().Position = { 100.0f, -0.5f, 0.0f };
	floor.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 10.0f, 0.5f, 10.0f }));
	Entity box = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 100.0f, 3.0f });
	Run(2.0f);
	EXPECT_NEAR(Place(box).y, 0.5f, 0.03f);

	// A large flat circle is a disc, though the physics works with a ball.
	Make(ColliderComponent::Circle(4.0f), { 200.0f, 0.0f }, BodyType::Static);
	Entity inFront = drop(200.0f, 2.0f), onTop = drop(200.0f, 0.0f);
	Transform(inFront).Position.y = Transform(onTop).Position.y = 6.0f;
	Run(1.0f);
	EXPECT_NEAR(Place(onTop).y, 4.5f, 0.05f);
	EXPECT_LT(Place(inFront).y, 2.0f);
}

TEST_F(Physics2DTests, ALineFindsTheFirstThingInItsWay)
{
	Entity owner = Make(ColliderComponent::Circle(0.5f), { 1.0f, 0.0f }, BodyType::Static);
	Entity sensor = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 3.0f, 0.0f }, BodyType::Static);
	Collider(sensor).IsSensor = true;
	Entity friendly = Make(ColliderComponent::Box({ 0.5f, 0.5f }), { 5.0f, 0.0f }, BodyType::Static);
	Collider(friendly).CategoryBits = 0x0002;
	Entity crate = Level->CreateEntity("Crate"); // 3D
	crate.GetComponent<TransformComponent>().Position = { 7.0f, 0.0f, 0.0f };
	crate.AddComponent<Collider3DComponent>().CategoryBits = 0x8000;
	const glm::vec2 start(-1.0f, 0.1f), end(20.0f, 0.1f);

	RaycastHit hit = Physics.Raycast(start, end);
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit.Entity, owner);
	EXPECT_NEAR(hit.Distance, 2.0f - std::sqrt(0.24f), 0.001f);
	EXPECT_NEAR(hit.Point.x, 1.0f - std::sqrt(0.24f), 0.001f);
	EXPECT_NEAR(hit.Normal.x, -std::sqrt(0.24f) * 2.0f, 0.001f);
	EXPECT_NEAR(glm::length(hit.Normal), 1.0f, 0.001f);

	hit = Physics.Raycast(start, end, 0xFFFF, owner);
	EXPECT_EQ(hit.Entity, friendly) << "Not the sensor";
	EXPECT_NEAR(hit.Distance, 5.5f, 0.001f);
	EXPECT_EQ(Physics.Raycast(start, end, 0x8000).Entity, crate);
	EXPECT_FALSE(Physics.Raycast(start, end, 0x0010));
	EXPECT_FALSE(Physics.Raycast(start, { 0.4f, 0.1f })) << "It ends before the first one.";
	EXPECT_EQ(Physics.Raycast({ 1.0f, 0.1f }, end).Entity, friendly) << "It starts inside the first one.";
	EXPECT_FALSE(Physics.Raycast(start, start));
	EXPECT_FALSE(Physics.Raycast(start, { std::numeric_limits<float>::quiet_NaN(), 0.0f }));

	Level->DestroyEntity(owner);
	Physics.OnUpdate(0.0f);
	EXPECT_EQ(Physics.Raycast(start, end).Entity, friendly);
}
