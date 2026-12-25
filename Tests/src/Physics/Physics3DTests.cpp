#include <gtest/gtest.h>
// Physics3DTests: 3D bodies from start to end. Falling, landing, stacking, sliding and pushing, and
// that the scene and the physics stay in step whatever a game does to the scene.
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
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

	class Physics3DTests : public ::testing::Test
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

		Entity Make(const Collider3DComponent& collider, const glm::vec3& position, BodyType type = BodyType::Dynamic)
		{
			Entity entity = Level->CreateEntity("Thing");
			entity.GetComponent<TransformComponent>().Position = position;
			entity.AddComponent<Collider3DComponent>(collider);
			entity.AddComponent<Rigidbody3DComponent>(type);
			return entity;
		}
		// The top is at a height of 0.
		Entity MakeFloor()
		{
			Entity floor = Level->CreateEntity("Floor");
			floor.GetComponent<TransformComponent>().Position = { 0.0f, -0.5f, 0.0f };
			floor.GetComponent<TransformComponent>().Scale = { 100.0f, 1.0f, 100.0f };
			floor.AddComponent<Collider3DComponent>();
			return floor;
		}
		void Run(float seconds, float frame = Frame)
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / frame)); i < count; ++i)
				Physics.OnUpdate(frame);
		}
		static glm::vec3& Position(Entity entity) { return entity.GetComponent<TransformComponent>().Position; }

		std::shared_ptr<Scene> Level;
		PhysicsSystem Physics;
	};

}

// ------------------------------------------------------------------
// Falling and landing

TEST_F(Physics3DTests, ABallFallsTheWayARealOneDoes)
{
	Entity ball = Make(Collider3DComponent::Sphere(0.5f), { 0.0f, 100.0f, 0.0f });
	ball.GetComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
	Run(2.0f);
	// Half of 9.81 times the seconds squared. What is drawn is one step behind.
	EXPECT_NEAR(Position(ball).y, 100.0f - 0.5f * 9.81f * 4.0f, 0.5f);
	EXPECT_NEAR(Physics.GetLinearVelocity(ball).y, -9.81f * 2.0f, 0.05f);
}

TEST_F(Physics3DTests, EveryShapeLandsOnItsOwnSurfaceAndFallsAsleep)
{
	MakeFloor();
	Entity box = Make(Collider3DComponent::Box({ 0.5f, 0.25f, 0.5f }), { -6.0f, 2.0f, 0.0f });
	Entity ball = Make(Collider3DComponent::Sphere(0.4f), { -2.0f, 2.0f, 0.0f });
	Entity capsule = Make(Collider3DComponent::Capsule(0.5f, 2.0f), { 2.0f, 2.0f, 0.0f });
	capsule.GetComponent<Rigidbody3DComponent>().LockRotation = glm::bvec3(true);
	Entity cylinder = Make(Collider3DComponent::Cylinder(0.5f, 0.6f), { 6.0f, 2.0f, 0.0f });
	Run(4.0f);
	EXPECT_NEAR(Position(box).y, 0.25f, 0.03f);
	EXPECT_NEAR(Position(ball).y, 0.4f, 0.03f);
	EXPECT_NEAR(Position(capsule).y, 1.0f, 0.03f);
	EXPECT_NEAR(Position(cylinder).y, 0.3f, 0.03f);
	EXPECT_EQ(Physics.GetStats().Bodies, 5u);
	EXPECT_EQ(Physics.GetStats().AwakeBodies, 0u);
}

TEST_F(Physics3DTests, AStackOfTenBoxesStandsStill)
{
	MakeFloor();
	std::vector<Entity> boxes;
	for (int i = 0; i < 10; ++i)
		boxes.push_back(Make({}, { 0.0f, 0.5f + i, 0.0f }));
	Run(5.0f);
	for (int i = 0; i < 10; ++i)
	{
		// It settles by up to 2 cm per box, and may lean a little while it does.
		EXPECT_NEAR(Position(boxes[i]).y, 0.5f + i, 0.01f + i * 0.025f);
		EXPECT_LT(glm::length(glm::vec2(Position(boxes[i]).x, Position(boxes[i]).z)), 0.02f + i * 0.01f);
	}
	EXPECT_EQ(Physics.GetStats().AwakeBodies, 0u);
}

TEST_F(Physics3DTests, TheScaleOfTheObjectAndOfItsParentsCounts)
{
	MakeFloor();
	Entity ball = Make(Collider3DComponent::Sphere(0.5f), { 0.0f, 3.0f, 0.0f });
	ball.GetComponent<TransformComponent>().Scale = glm::vec3(2.0f);
	Entity parent = Level->CreateEntity("Parent");
	parent.GetComponent<TransformComponent>().Scale = glm::vec3(3.0f);
	parent.GetComponent<TransformComponent>().Position = { 9.0f, 3.0f, 0.0f };
	Entity box = Level->CreateEntity("Child");
	box.SetParent(parent, false);
	box.AddComponent<Collider3DComponent>();
	box.AddComponent<Rigidbody3DComponent>();
	Run(3.0f);
	EXPECT_NEAR(Position(ball).y, 1.0f, 0.03f);
	EXPECT_NEAR(Level->GetWorldPosition(box).y, 1.5f, 0.03f);
	EXPECT_NEAR(Level->GetWorldPosition(box).x, 9.0f, 0.01f);
	EXPECT_EQ(box.GetComponent<TransformComponent>().Scale, glm::vec3(1.0f));

	// Growing pushes it out of the floor.
	ball.GetComponent<TransformComponent>().Scale = glm::vec3(4.0f);
	Run(3.0f);
	EXPECT_NEAR(Position(ball).y, 2.0f, 0.05f);
}

TEST_F(Physics3DTests, ABallRollsDownASlopeAndABoxWithGripStays)
{
	Entity slope = MakeFloor();
	slope.GetComponent<TransformComponent>().SetRotationZDegrees(-15.0f);
	const glm::vec3 up = slope.GetComponent<TransformComponent>().Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
	const glm::vec3 surface = Position(slope) + up * 0.5f;
	Entity ball = Make(Collider3DComponent::Sphere(0.5f), surface + up * 0.5f);
	Entity box = Make({}, surface + up * 0.5f + glm::vec3(0.0f, 0.0f, 5.0f));
	box.GetComponent<TransformComponent>().SetRotationZDegrees(-15.0f);
	Run(2.0f);
	EXPECT_GT(Position(ball).x, 2.0f);
	EXPECT_LT(Physics.GetAngularVelocity(ball).z, -2.0f); // It rolls and doesn't slide.
	EXPECT_NEAR(Position(box).x, surface.x + up.x * 0.5f, 0.05f);
}

// Without the extra passes in JoltTouches, only about a third of these towers ever stop swaying, and
// half of them fall over.
TEST_F(Physics3DTests, ATallTowerOfCratesStands)
{
	constexpr int Towers = 12, High = 15;
	MakeFloor();
	std::vector<Entity> crates;
	for (int i = 0; i < Towers * High; ++i)
	{
		const int tower = i / High, floor = i % High;
		const float gap = tower % 3 * 0.2f, crooked = tower % 2 * (floor * 7 % 5 - 2) * 0.02f;
		crates.push_back(Make({}, { tower % 4 * 25.0f - 37.0f + crooked, 0.5f + gap + floor * (1.0f + gap), tower / 4 * 25.0f - 25.0f - crooked }));
	}
	Run(40.0f);
	int resting = 0;
	for (int tower = 0; tower < Towers; ++tower)
	{
		EXPECT_GT(Position(crates[(tower + 1) * High - 1]).y, High - 1.5f) << "tower " << tower << " fell over";
		resting += !Physics.IsAwake(crates[tower * High]);
	}
	EXPECT_GE(resting, Towers * 3 / 4);
}

TEST_F(Physics3DTests, RollingAndSpinningThingsComeToRestLikeRealOnes)
{
	Entity floor = MakeFloor();
	floor.GetComponent<Collider3DComponent>().RollingResistance = 0.0f;
	std::vector<Entity> balls;
	for (const float resistance : { 0.0f, 0.02f, 0.1f })
	{
		balls.push_back(Make(Collider3DComponent::Sphere(0.5f), { -4.0f, 0.5f, balls.size() * 2.0f }));
		balls.back().GetComponent<Collider3DComponent>().RollingResistance = resistance;
		balls.back().GetComponent<Rigidbody3DComponent>().LinearDamping = balls.back().GetComponent<Rigidbody3DComponent>().AngularDamping = 0.0f;
		Physics.SetLinearVelocity(balls.back(), { 1.0f, 0.0f, 0.0f });
		Physics.SetAngularVelocity(balls.back(), { 0.0f, 0.0f, -2.0f });
	}
	Entity top = Make(Collider3DComponent::Sphere(0.5f), { 0.0f, 0.5f, -3.0f });
	Physics.SetAngularVelocity(top, { 0.0f, 3.0f, 0.0f });
	Entity inTheAir = Make(Collider3DComponent::Sphere(0.5f), { 0.0f, 9.0f, 0.0f });
	inTheAir.GetComponent<Rigidbody3DComponent>().GravityScale = inTheAir.GetComponent<Rigidbody3DComponent>().AngularDamping = 0.0f;
	Physics.SetAngularVelocity(inTheAir, { 0.0f, 5.0f, 0.0f });

	Run(4.0f);
	EXPECT_NEAR(Physics.GetLinearVelocity(balls[0]).x, 1.0f, 0.02f); // Nothing brakes this one.
	// A ball slows down by 5/7 of resistance times gravity each second, whatever its weight and size.
	EXPECT_NEAR(Physics.GetLinearVelocity(balls[1]).x, 1.0f - 4.0f * 0.02f * 9.81f * 5.0f / 7.0f, 0.03f);
	EXPECT_FALSE(Physics.IsAwake(balls[2]));
	EXPECT_NEAR(Position(balls[2]).x, -4.0f + 0.5f / (0.1f * 9.81f * 5.0f / 7.0f), 0.05f);
	EXPECT_FALSE(Physics.IsAwake(top));
	EXPECT_NEAR(Physics.GetAngularVelocity(inTheAir).y, 5.0f, 0.01f);

	// It can change while the ball rolls. The floor counts as well.
	floor.GetComponent<Collider3DComponent>().RollingResistance = 0.2f;
	Run(2.5f);
	EXPECT_FALSE(Physics.IsAwake(balls[0]));
	EXPECT_FALSE(Physics.IsAwake(balls[1]));
}

TEST_F(Physics3DTests, BouncyThingsBounceAndDullOnesDoNot)
{
	MakeFloor();
	Collider3DComponent bouncy = Collider3DComponent::Sphere(0.5f);
	bouncy.Restitution = 0.8f;
	Entity ball = Make(bouncy, { 0.0f, 5.0f, 0.0f });
	Entity stone = Make(Collider3DComponent::Sphere(0.5f), { 5.0f, 5.0f, 0.0f });
	Run(1.0f); // Both have landed.
	float highestBall = 0.0f, highestStone = 0.0f;
	for (int i = 0; i < 90; ++i)
	{
		Physics.OnUpdate(Frame);
		highestBall = std::max(highestBall, Position(ball).y);
		highestStone = std::max(highestStone, Position(stone).y);
	}
	EXPECT_GT(highestBall, 2.5f);
	EXPECT_LT(highestStone, 0.6f);
}

// ------------------------------------------------------------------
// Pushing

TEST_F(Physics3DTests, MassComesFromSizeAndDensityUnlessItIsGiven)
{
	Entity crate = Make({}, glm::vec3(0.0f));
	Entity small = Make(Collider3DComponent::Box(glm::vec3(0.05f)), { 3.0f, 0.0f, 0.0f });
	Entity given = Make({}, { 6.0f, 0.0f, 0.0f });
	given.GetComponent<Rigidbody3DComponent>().Mass = 7.0f;
	Entity bare = Level->CreateEntity("No collider");
	bare.AddComponent<Rigidbody3DComponent>();
	Entity lift = Make({}, { 9.0f, 0.0f, 0.0f }, BodyType::Kinematic);
	EXPECT_NEAR(Physics.GetMass(crate), 1000.0f, 0.1f);
	EXPECT_NEAR(Physics.GetMass(small), 1.0f, 0.001f);
	EXPECT_NEAR(Physics.GetMass(given), 7.0f, 0.001f);
	EXPECT_NEAR(Physics.GetMass(bare), 1.0f, 0.001f);
	EXPECT_EQ(Physics.GetMass(lift), 0.0f);
}

TEST_F(Physics3DTests, AKickChangesTheSpeedAtOnce)
{
	Physics.SetGravity(glm::vec3(0.0f));
	Entity box = Make({}, glm::vec3(0.0f)); // 1000 kg, made just now
	Physics.AddImpulse(box, { 5000.0f, 0.0f, 0.0f });
	EXPECT_NEAR(Physics.GetLinearVelocity(box).x, 5.0f, 0.001f);
	Physics.AddImpulse(box, { 0.0f, 1000.0f, 0.0f }, glm::vec3(0.5f, 0.0f, 0.0f)); // At its right side
	EXPECT_GT(Physics.GetAngularVelocity(box).z, 0.1f);
}

// As if its weight sat further out: harder to turn, and just as easy to move
TEST_F(Physics3DTests, BulkIsHarderToTurn)
{
	Physics.SetGravity(glm::vec3(0.0f));
	const auto kick = [&](float bulk, float x) {
		Entity rod = Make(Collider3DComponent::Capsule(0.1f, 2.0f), { x, 0.0f, 0.0f });
		auto& body = rod.GetComponent<Rigidbody3DComponent>();
		body.Mass = 100.0f;
		body.Bulk = bulk;
		Physics.AddImpulse(rod, { 100.0f, 0.0f, 0.0f });
		Physics.AddTorque(rod, { 0.0f, 600.0f, 0.0f });
		Run(Frame);
		return glm::vec2(Physics.GetLinearVelocity(rod).x, Physics.GetAngularVelocity(rod).y);
	};
	const glm::vec2 thin = kick(0.0f, 0.0f), bulky = kick(0.5f, 5.0f), more = kick(1.0f, 10.0f);
	EXPECT_NEAR(thin.x, bulky.x, 1e-3f);
	EXPECT_NEAR(thin.x, more.x, 1e-3f);
	EXPECT_GT(thin.y, 5.0f * bulky.y);
	EXPECT_NEAR(more.y, 10.0f / 101.0f, 0.03f); // 10 newton metre seconds, for 100 kg that sit a metre out
	EXPECT_GT(bulky.y, 3.0f * more.y);
}

TEST_F(Physics3DTests, ASteadyPushIsEquallyStrongAtAnyFrameRate)
{
	Physics.SetGravity(glm::vec3(0.0f));
	for (const float frame : { 1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 144.0f, 1.0f / 1000.0f })
	{
		Entity box = Make({}, glm::vec3(0.0f));
		box.GetComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
		for (int i = 0, count = static_cast<int>(std::lround(1.0f / frame)); i < count; ++i)
		{
			Physics.AddForce(box, { 2000.0f, 0.0f, 0.0f });
			Physics.OnUpdate(frame);
		}
		Physics.OnUpdate(Frame); // What was asked for last
		Physics.OnUpdate(Frame);
		EXPECT_NEAR(Physics.GetLinearVelocity(box).x, 2.0f, 0.03f) << "at " << 1.0f / frame << " frames per second";
		Level->DestroyEntity(box);
	}
}

TEST_F(Physics3DTests, LockedAxesKeepAFlatCharacterFlat)
{
	MakeFloor();
	Entity flat = Make(Collider3DComponent::Box({ 0.5f, 1.0f, 0.05f }), { 0.0f, 1.0f, 0.0f });
	flat.GetComponent<Rigidbody3DComponent>().LockPosition.z = true;
	flat.GetComponent<Rigidbody3DComponent>().LockRotation = glm::bvec3(true, true, false);
	Entity ball = Make(Collider3DComponent::Sphere(0.5f), { -3.0f, 1.0f, -0.3f });
	Physics.SetLinearVelocity(ball, { 15.0f, 0.0f, 3.0f });
	Run(2.0f);
	const TransformComponent& transform = flat.GetComponent<TransformComponent>();
	EXPECT_GT(std::abs(transform.Position.x), 0.3f) << "It was hit.";
	EXPECT_NEAR(transform.Position.z, 0.0f, 0.001f);
	EXPECT_NEAR(transform.Rotation.x, 0.0f, 0.001f);
	EXPECT_NEAR(transform.Rotation.y, 0.0f, 0.001f);

	Entity nailed = Make({}, { 0.0f, 9.0f, 0.0f });
	nailed.GetComponent<Rigidbody3DComponent>().LockPosition = glm::bvec3(true);
	nailed.GetComponent<Rigidbody3DComponent>().LockRotation = glm::bvec3(true);
	Run(0.5f);
	EXPECT_EQ(Position(nailed), glm::vec3(0.0f, 9.0f, 0.0f));
}

TEST_F(Physics3DTests, FastThingsDoNotJumpThroughThinWalls)
{
	Physics.SetGravity(glm::vec3(0.0f));
	Make(Collider3DComponent::Box({ 0.05f, 5.0f, 5.0f }), glm::vec3(0.0f), BodyType::Static);
	const Collider3DComponent kinds[] = { Collider3DComponent::Sphere(0.1f), Collider3DComponent::Box(glm::vec3(0.1f)), Collider3DComponent::Capsule(0.1f, 0.4f), Collider3DComponent::Cylinder(0.1f, 0.2f) };
	std::vector<Entity> shots;
	for (int i = 0; i < 16; ++i)
	{
		shots.push_back(Make(kinds[i % 4], { -5.0f - i * 0.2f, i * 0.5f - 4.0f, 0.0f }));
		Physics.SetLinearVelocity(shots.back(), glm::vec3(200.0f, 0.0f, 0.0f));
	}
	Run(0.5f);
	for (Entity shot : shots)
		EXPECT_LT(Position(shot).x, 0.0f);
}

TEST_F(Physics3DTests, CategoriesAndSensorsDecideWhatTouches)
{
	MakeFloor();
	Entity ghost = Make({}, { 0.0f, 2.0f, 0.0f });
	ghost.GetComponent<Collider3DComponent>().MaskBits = 0x0002;
	Entity sensor = Make({}, { 5.0f, 2.0f, 0.0f });
	sensor.GetComponent<Collider3DComponent>().IsSensor = true;
	Entity solid = Make({}, { 10.0f, 2.0f, 0.0f });
	Run(2.0f);
	EXPECT_LT(Position(ghost).y, -5.0f);
	EXPECT_LT(Position(sensor).y, -5.0f);
	EXPECT_NEAR(Position(solid).y, 0.5f, 0.03f);

	solid.GetComponent<Collider3DComponent>().MaskBits = 0x0002; // The floor lets it go, though it was asleep.
	Run(1.0f);
	EXPECT_LT(Position(solid).y, -1.0f);
}

// ------------------------------------------------------------------
// The scene and the physics stay in step

TEST_F(Physics3DTests, MovementIsSmoothBetweenSteps)
{
	Physics.SetGravity(glm::vec3(0.0f));
	Entity ball = Make(Collider3DComponent::Sphere(0.5f), glm::vec3(0.0f));
	ball.GetComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
	Physics.SetLinearVelocity(ball, { 6.0f, 0.0f, 0.0f });
	Run(0.1f);
	constexpr float frame = 1.0f / 240.0f;
	for (int i = 0; i < 100; ++i)
	{
		const float before = Position(ball).x;
		Physics.OnUpdate(frame);
		EXPECT_NEAR(Position(ball).x - before, 6.0f * frame, 1e-3f) << "in frame " << i;
	}
}

TEST_F(Physics3DTests, MovingAnObjectByHandMovesItsBody)
{
	MakeFloor();
	Entity box = Make({}, { 0.0f, 0.5f, 0.0f });
	Entity upper = Make({}, { 0.0f, 1.5f, 0.0f });
	Run(2.0f);
	ASSERT_EQ(Physics.GetStats().AwakeBodies, 0u);
	Position(box) = { 20.0f, 4.0f, 0.0f };
	Run(3.0f);
	EXPECT_NEAR(Position(box).x, 20.0f, 0.05f);
	EXPECT_NEAR(Position(box).y, 0.5f, 0.03f);
	EXPECT_NEAR(Position(upper).y, 0.5f, 0.03f) << "What stood on it has to fall.";
}

TEST_F(Physics3DTests, RemovingTheFloorWakesWhatLiesOnIt)
{
	Entity floor = MakeFloor();
	Entity box = Make({}, { 0.0f, 0.5f, 0.0f });
	Run(2.0f);
	ASSERT_FALSE(Physics.IsAwake(box));
	Level->DestroyEntity(floor);
	Run(1.0f);
	EXPECT_LT(Position(box).y, -3.0f);
	EXPECT_EQ(Physics.GetStats().Bodies, 1u);
}

TEST_F(Physics3DTests, ALiftCarriesWhatStandsOnIt)
{
	for (const float frame : { 1.0f / 30.0f, 1.0f / 144.0f })
	{
		Entity lift = Make(Collider3DComponent::Box({ 2.0f, 0.1f, 2.0f }), { 0.0f, 0.0f, 0.0f }, BodyType::Kinematic);
		Entity box = Make({}, { 0.0f, 0.6f, 0.0f });
		Run(0.5f, frame);
		for (int i = 0, count = static_cast<int>(std::lround(2.0f / frame)); i < count; ++i)
		{
			Position(lift) += glm::vec3(1.0f, 1.0f, 0.0f) * frame;
			Physics.OnUpdate(frame);
			EXPECT_NEAR(Position(box).y - Position(lift).y, 0.6f, 0.06f);
		}
		EXPECT_NEAR(Position(lift).y, 2.0f, 0.02f);
		EXPECT_NEAR(Physics.GetLinearVelocity(box).y, 1.0f, 0.1f);
		EXPECT_NEAR(Position(box).x, 2.0f, 0.15f);
		Run(1.0f, frame);
		EXPECT_NEAR(Position(box).y, 2.6f, 0.03f);
		EXPECT_EQ(Physics.GetLinearVelocity(lift), glm::vec3(0.0f));
		Level->DestroyEntity(lift);
		Level->DestroyEntity(box);
	}
}

TEST_F(Physics3DTests, AKinematicObjectCanAlsoBeGivenASpeed)
{
	Entity belt = Make({}, glm::vec3(0.0f), BodyType::Kinematic);
	Physics.SetLinearVelocity(belt, { 0.0f, 3.0f, 0.0f });
	Run(2.0f);
	EXPECT_NEAR(Position(belt).y, 6.0f, 0.1f);
	Position(belt) = { 5.0f, 0.0f, 0.0f }; // By hand again
	Run(0.5f);
	EXPECT_EQ(Position(belt), glm::vec3(5.0f, 0.0f, 0.0f));
	EXPECT_EQ(Physics.GetLinearVelocity(belt), glm::vec3(0.0f));
}

TEST_F(Physics3DTests, SettingsCanChangeWhileItRuns)
{
	Entity box = Make({}, { 0.0f, 50.0f, 0.0f });
	Physics.SetLinearVelocity(box, { 3.0f, 0.0f, 0.0f });
	box.GetComponent<Rigidbody3DComponent>().GravityScale = 0.0f;
	Run(1.0f);
	EXPECT_NEAR(Position(box).y, 50.0f, 0.01f);
	EXPECT_NEAR(Position(box).x, 2.9f, 0.2f);

	box.GetComponent<Collider3DComponent>() = Collider3DComponent::Sphere(1.0f); // Another shape, the same movement
	Run(Frame);
	EXPECT_NEAR(Physics.GetLinearVelocity(box).x, 2.85f, 0.1f);

	box.GetComponent<Rigidbody3DComponent>().IsEnabled = false;
	Run(Frame);
	const glm::vec3 place = Position(box);
	Run(1.0f);
	EXPECT_EQ(Position(box), place);
	EXPECT_EQ(Physics.GetStats().Bodies, 0u);
	box.GetComponent<Rigidbody3DComponent>().IsEnabled = true;
	Run(1.0f);
	EXPECT_GT(Position(box).x, place.x + 2.0f) << "It goes on where it stopped.";

	box.GetComponent<Rigidbody3DComponent>().Type = BodyType::Static;
	Run(Frame);
	const glm::vec3 end = Position(box);
	Run(1.0f);
	EXPECT_EQ(Position(box), end);
}

TEST_F(Physics3DTests, ComponentsCanComeAndGo)
{
	MakeFloor();
	Entity box = Make({}, { 0.0f, 5.0f, 0.0f });
	Run(0.1f);
	EXPECT_EQ(Physics.GetStats().Bodies, 2u);
	box.RemoveComponent<Rigidbody3DComponent>(); // Scenery now
	Run(0.1f);
	const float height = Position(box).y;
	Run(1.0f);
	EXPECT_EQ(Position(box).y, height);
	EXPECT_EQ(Physics.GetStats().Bodies, 2u);
	box.RemoveComponent<Collider3DComponent>();
	Run(Frame);
	EXPECT_EQ(Physics.GetStats().Bodies, 1u);
	box.AddComponent<Rigidbody3DComponent>(); // Falls, but touches nothing
	Run(2.0f);
	EXPECT_LT(Position(box).y, -5.0f);
	Level->DestroyEntity(box);
	Run(Frame);
	EXPECT_EQ(Physics.GetStats().Bodies, 1u);
}

TEST_F(Physics3DTests, ScenerySticksToAMovingParentAndDynamicChildrenDoNot)
{
	Entity parent = Level->CreateEntity("Parent");
	Entity shelf = Level->CreateEntity("Shelf");
	shelf.SetParent(parent, false);
	shelf.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 2.0f, 0.1f, 2.0f }));
	Entity box = Make({}, { 0.0f, 0.6f, 0.0f });
	box.SetParent(parent, false);
	Run(1.0f);
	EXPECT_NEAR(Level->GetWorldPosition(box).y, 0.6f, 0.03f);

	Position(parent).x = 10.0f; // The shelf is gone, and the box falls where it was.
	parent.GetComponent<TransformComponent>().SetRotationZDegrees(90.0f);
	Run(1.0f);
	EXPECT_NEAR(Level->GetWorldPosition(box).x, 0.0f, 0.1f);
	EXPECT_LT(Level->GetWorldPosition(box).y, -3.0f);
	Entity ball = Make(Collider3DComponent::Sphere(0.5f), { 10.0f, 5.0f, 0.0f });
	Run(1.0f);
	EXPECT_GT(Position(ball).y, 2.0f) << "The shelf stands upright now, with its end at 2.";
}

TEST_F(Physics3DTests, AColliderBelowABodyIsNotAWallInItsWay)
{
	MakeFloor();
	Entity car = Make({}, { 0.0f, 3.0f, 0.0f });
	Entity wheel = Level->CreateEntity("Wheel");
	wheel.SetParent(car, false);
	wheel.AddComponent<Collider3DComponent>(Collider3DComponent::Sphere(0.3f));
	Run(2.0f);
	EXPECT_NEAR(Position(car).x, 0.0f, 0.01f);
	EXPECT_NEAR(Position(car).y, 0.5f, 0.03f);
	EXPECT_EQ(Physics.GetStats().Bodies, 2u);
}

TEST_F(Physics3DTests, ImpossibleNumbersDoNoHarm)
{
	MakeFloor();
	const float broken = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
	Entity flat = Make({}, { 0.0f, 2.0f, 0.0f });
	flat.GetComponent<TransformComponent>().Scale = glm::vec3(0.0f);
	Entity negative = Make(Collider3DComponent::Capsule(-1.0f, -5.0f), { 5.0f, 9.0f, 0.0f });
	negative.GetComponent<TransformComponent>().Scale = glm::vec3(-1.0f, 1.0f, 1.0f);
	Entity weightless = Make({}, { 10.0f, 2.0f, 0.0f });
	weightless.GetComponent<Collider3DComponent>().Density = 0.0f;
	Entity lost = Make(Collider3DComponent::Sphere(endless), { broken, 0.0f, 0.0f });
	lost.GetComponent<TransformComponent>().Rotation = glm::quat(0.0f, 0.0f, 0.0f, 0.0f);
	Physics.AddForce(flat, glm::vec3(broken));
	Physics.AddImpulse(flat, glm::vec3(endless));
	Physics.SetLinearVelocity(flat, glm::vec3(broken));
	Physics.OnUpdate(broken);
	Physics.OnUpdate(-1.0f);
	Run(1.0f);
	EXPECT_TRUE(std::isfinite(Position(flat).y));
	EXPECT_NEAR(Position(weightless).y, 0.5f, 0.03f);

	// A bad number is not a change in every frame: things with one still come to rest.
	std::vector<Entity> bad;
	for (int i = 0; i < 12; ++i)
		bad.push_back(Make({}, { -5.0f * i, 0.5f, 20.0f }));
	bad[0].GetComponent<Collider3DComponent>() = Collider3DComponent::Sphere(broken);
	bad[1].GetComponent<Collider3DComponent>().Friction = broken;
	bad[2].GetComponent<Collider3DComponent>().Density = broken;
	bad[3].GetComponent<Rigidbody3DComponent>().Mass = broken;
	bad[4].GetComponent<Rigidbody3DComponent>().LinearDamping = broken;
	bad[5].GetComponent<TransformComponent>().Scale.x = broken;
	bad[6].GetComponent<TransformComponent>().Scale.z = endless;
	bad[7].GetComponent<Rigidbody3DComponent>().AngularDamping = endless;
	bad[8].GetComponent<Rigidbody3DComponent>().Mass = endless;
	bad[9].GetComponent<Collider3DComponent>().Friction = -1.0f;
	bad[10].GetComponent<Collider3DComponent>().RollingResistance = broken;
	bad[11].GetComponent<Rigidbody3DComponent>().GravityScale = broken;
	Run(5.0f);
	for (size_t i = 0; i < bad.size(); ++i)
	{
		EXPECT_GT(Position(bad[i]).y, 0.0f) << i;
		EXPECT_FALSE(Physics.IsAwake(bad[i])) << i;
	}
	Physics.AddForce(entt::null, glm::vec3(1.0f));
	Physics.WakeUp(entt::null);
	EXPECT_EQ(Physics.GetLinearVelocity(entt::null), glm::vec3(0.0f));
}

TEST_F(Physics3DTests, AFullWorldLeavesTheRestAlone)
{
	PhysicsSystem small(glm::vec3(0.0f, -9.81f, 0.0f), 3);
	Physics.OnDetach();
	small.OnAttach(Level.get());
	std::vector<Entity> boxes;
	for (int i = 0; i < 5; ++i)
		boxes.push_back(Make({}, { i * 3.0f, 0.0f, 0.0f }));
	for (int i = 0; i < 30; ++i)
		small.OnUpdate(Frame);
	EXPECT_EQ(small.GetStats().Bodies, 3u);
	EXPECT_EQ(std::count_if(boxes.begin(), boxes.end(), [](Entity box) { return Position(box).y < -0.5f; }), 3);
	small.OnDetach();
}

// ------------------------------------------------------------------
// Saving, copying and the life of a scene

TEST_F(Physics3DTests, EverythingIsSavedLoadedAndCopied)
{
	Entity thing = Make({}, { 1.0f, 2.0f, 3.0f }, BodyType::Kinematic);
	auto& body = thing.GetComponent<Rigidbody3DComponent>();
	body.Mass = 12.0f;
	body.Bulk = 0.3f;
	body.GravityScale = 0.5f;
	body.LinearDamping = 0.1f;
	body.AngularDamping = 0.2f;
	body.LockPosition = { true, false, true };
	body.LockRotation = { false, true, false };
	body.IsEnabled = false;
	auto& collider = thing.GetComponent<Collider3DComponent>();
	collider = Collider3DComponent::Cylinder(0.25f, 1.5f);
	collider.HalfExtents = { 1.0f, 2.0f, 3.0f };
	collider.Offset = { 0.1f, 0.2f, 0.3f };
	collider.Friction = 0.9f;
	collider.Restitution = 0.4f;
	collider.RollingResistance = 0.3f;
	collider.Density = 600.0f;
	collider.CategoryBits = 0x0004;
	collider.MaskBits = 0x00F0;
	collider.IsSensor = true;

	const std::string file = (std::filesystem::temp_directory_path() / "pillar_physics3d_test.scene").string();
	ASSERT_TRUE(SceneSerializer(Level.get()).Serialize(file));
	Scene loaded("Loaded");
	ASSERT_TRUE(SceneSerializer(&loaded).Deserialize(file));
	std::filesystem::remove(file);
	Entity same = loaded.FindEntityByName("Thing");
	ASSERT_TRUE(same);
	EXPECT_EQ(same.GetComponent<Rigidbody3DComponent>(), body);
	EXPECT_EQ(same.GetComponent<Collider3DComponent>(), collider);

	Entity copy = Level->DuplicateEntity(thing);
	EXPECT_EQ(copy.GetComponent<Rigidbody3DComponent>(), body);
	EXPECT_EQ(copy.GetComponent<Collider3DComponent>(), collider);
}

TEST_F(Physics3DTests, ASavedSceneBehavesTheSameAfterLoading)
{
	MakeFloor();
	for (int i = 0; i < 5; ++i)
		Make({}, { i * 0.3f, 0.5f + i * 1.2f, 0.0f });
	const std::shared_ptr<Scene> copy = Scene::Copy(Level);
	const auto play = [](Scene& scene)
	{
		PhysicsSystem physics;
		physics.OnAttach(&scene);
		for (int i = 0; i < 240; ++i)
			physics.OnUpdate(Frame);
		glm::vec3 sum(0.0f);
		for (Entity entity : scene.GetAllEntities())
			sum += Position(entity);
		physics.OnDetach();
		return sum;
	};
	Physics.OnDetach();
	const glm::vec3 first = play(*copy), second = play(*Scene::Copy(Level));
	EXPECT_EQ(first, second) << "The same scene has to play out the same way twice.";
}

TEST_F(Physics3DTests, LoadingIntoASceneThatIsPlayingStartsAfresh)
{
	Entity old = Make({}, { 0.0f, 10.0f, 0.0f });
	Physics.SetLinearVelocity(old, { 0.0f, 50.0f, 0.0f });
	Run(0.5f);

	Scene next("Next");
	Entity box = next.CreateEntity("Box");
	box.AddComponent<Collider3DComponent>();
	box.AddComponent<Rigidbody3DComponent>();
	const std::string file = (std::filesystem::temp_directory_path() / "pillar_physics3d_next.scene").string();
	ASSERT_TRUE(SceneSerializer(&next).Serialize(file));
	ASSERT_TRUE(SceneSerializer(Level.get()).Deserialize(file));
	std::filesystem::remove(file);

	Entity loaded = Level->FindEntityByName("Box");
	ASSERT_TRUE(loaded);
	Run(0.5f);
	EXPECT_EQ(Physics.GetStats().Bodies, 1u);
	EXPECT_NEAR(Position(loaded).y, -1.2f, 0.2f);
}

TEST_F(Physics3DTests, CanPutAnObjectSomewhereAtOnce)
{
	for (const bool isAlongside : { false, true })
	{
		Physics.SetRunsAlongside(isAlongside);
		Entity box = Make({}, { 0.0f, 10.0f, 0.0f });
		Run(0.1f);
		const glm::quat turn = glm::angleAxis(0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
		Physics.SetLinearVelocity(box, { 1.0f, 0.0f, 0.0f });
		Physics.SetPose(box, { { 5.0f, 20.0f, 3.0f }, turn * 2.0f }); // Any length will do for the turn.
		EXPECT_LT(glm::distance(Physics.GetPose(box).Position, glm::vec3(5.0f, 20.0f, 3.0f)), 1e-4f);
		Run(0.1f);
		EXPECT_LT(glm::distance(Position(box), glm::vec3(5.1f, 20.0f, 3.0f)), 0.12f) << isAlongside;
		EXPECT_GT(std::abs(glm::dot(box.GetComponent<TransformComponent>().Rotation, turn)), 0.9999f);

		// One that sleeps is written as well, and scenery moves by its transform.
		Entity floor = Make({}, { 50.0f, 0.0f, 0.0f }, BodyType::Static);
		Physics.SetPose(floor, { { 60.0f, 1.0f, 0.0f } });
		Run(0.05f);
		EXPECT_EQ(Position(floor), glm::vec3(60.0f, 1.0f, 0.0f));
		EXPECT_TRUE(Physics.Raycast(glm::vec3(60.0f, 5.0f, 0.0f), glm::vec3(60.0f, 0.0f, 0.0f)));
		Physics.SetPose(box, { { std::nanf(""), 0.0f, 0.0f } }); // Ignored
		EXPECT_TRUE(std::isfinite(Physics.GetPose(box).Position.x));
		Level->DestroyEntity(box);
		Level->DestroyEntity(floor);
	}
}

// Such as the parts of one body: they must not push each other away, but still touch everything else.
TEST_F(Physics3DTests, AGroupDecidesBeforeTheCategoriesDo)
{
	MakeFloor();
	const auto drop = [&](float x, float y, int16_t group, uint16_t mask = 0xFFFF)
	{
		Collider3DComponent box;
		box.GroupIndex = group;
		box.MaskBits = mask;
		return Make(box, { x, y, 0.0f });
	};
	const uint16_t onlyFloor = 0x0002;
	Level->GetRegistry().view<Collider3DComponent>().each([&](auto, Collider3DComponent& floor) { floor.CategoryBits = 0x0003; });
	drop(0.0f, 0.55f, -3);
	Entity same = drop(0.0f, 2.0f, -3);
	drop(5.0f, 0.55f, -3);
	Entity other = drop(5.0f, 2.0f, -4);
	drop(10.0f, 0.55f, 7, onlyFloor);
	Entity friends = drop(10.0f, 2.0f, 7, onlyFloor);
	drop(15.0f, 0.55f, 0, onlyFloor);
	Entity strangers = drop(15.0f, 2.0f, 0, onlyFloor);
	Run(2.0f);
	EXPECT_NEAR(Position(same).y, 0.5f, 0.05f);
	EXPECT_NEAR(Position(other).y, 1.5f, 0.05f);
	EXPECT_NEAR(Position(friends).y, 1.5f, 0.05f);
	EXPECT_NEAR(Position(strangers).y, 0.5f, 0.05f);

	// It can change while they are there, is saved, and copied.
	same.GetComponent<Collider3DComponent>().GroupIndex = 12;
	Entity copy = Level->DuplicateEntity(same);
	EXPECT_EQ(copy.GetComponent<Collider3DComponent>().GroupIndex, 12);
	SceneSerializer serializer(Level.get());
	const std::string saved = serializer.SerializeToString();
	Scene again;
	ASSERT_TRUE(SceneSerializer(&again).DeserializeFromString(saved));
	int found = 0;
	again.GetRegistry().view<Collider3DComponent>().each([&](auto, const Collider3DComponent& box) { found += box.GroupIndex == 12; });
	EXPECT_EQ(found, 2);
}

// A loose object below another one has its size from there, but goes its own way.
TEST_F(Physics3DTests, ALooseChildGrowsWithItsParent)
{
	MakeFloor();
	Entity above = Level->CreateEntity("Above");
	std::vector<Entity> balls;
	for (int i = 0; i < 300; ++i) // Enough for several threads
	{
		Entity ball = Make(Collider3DComponent::Sphere(0.25f), { (i % 20 - 10) * 3.0f, 0.25f, (i / 20 - 7) * 3.0f });
		ball.SetParent(above, false);
		balls.push_back(ball);
	}
	Run(0.5f);
	for (Entity ball : balls)
		ASSERT_NEAR(Level->GetWorldPosition(ball).y, 0.25f, 0.02f);
	std::vector<glm::vec3> before;
	for (Entity ball : balls)
		before.push_back(Level->GetWorldPosition(ball));
	above.GetComponent<TransformComponent>().Scale = glm::vec3(2.0f);
	above.GetComponent<TransformComponent>().Position.y = 0.5f;
	Run(2.0f);
	for (size_t i = 0; i < balls.size(); ++i)
	{
		const glm::vec3 now = Level->GetWorldPosition(balls[i]);
		ASSERT_NEAR(now.y, 0.5f, 0.03f) << i; // Twice the radius
		ASSERT_LT(glm::distance(glm::vec2(now.x, now.z), glm::vec2(before[i].x, before[i].z)), 0.2f) << i;
	}
}

TEST_F(Physics3DTests, KnowsTheBoxAroundABody)
{
	Entity table = Make(Collider3DComponent::Box({ 1.0f, 0.05f, 0.5f }), { 2.0f, 1.0f, 0.0f }, BodyType::Kinematic);
	Entity leg = Level->CreateEntity("Leg");
	leg.SetParent(table, false);
	leg.GetComponent<TransformComponent>().Position = { 0.0f, -0.5f, 0.0f };
	leg.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 0.05f, 0.5f, 0.05f }));
	table.GetComponent<TransformComponent>().Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
	Run(0.05f);
	const BodyBox box = Physics.GetBox(table);
	EXPECT_LT(glm::distance(box.HalfExtents, glm::vec3(1.0f, 0.525f, 0.5f)), 0.02f);
	EXPECT_LT(glm::distance(box.Pose.Position, glm::vec3(2.0f, 0.525f, 0.0f)), 0.02f);
	EXPECT_LT(glm::distance(box.GetClosest({ 2.0f, 0.5f, 5.0f }), glm::vec3(2.0f, 0.5f, 1.0f)), 0.02f); // Its long side now lies along Z.
	EXPECT_EQ(Physics.GetBox(leg).HalfExtents, glm::vec3(0.0f)); // It is a part of the table.
}

TEST_F(Physics3DTests, TheSceneMayGoFirst)
{
	Make({}, glm::vec3(0.0f));
	Run(0.1f);
	EXPECT_EQ(Level->GetPhysicsSystem(), &Physics);
	Level.reset();
	Physics.OnUpdate(Frame);
	EXPECT_EQ(Physics.GetStats().Bodies, 0u);
}
