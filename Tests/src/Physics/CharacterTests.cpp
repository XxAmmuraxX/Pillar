#include "PhysicsFixture.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/SceneSerializer.h"

#include <gtest/gtest.h>
#include <glm/gtc/constants.hpp>
#include <random>

using namespace Pillar;

namespace {

#ifdef NDEBUG
	constexpr bool IsFast = true;
#else
	constexpr bool IsFast = false;
#endif

	struct Walk : PhysicsWorld
	{
		Entity Player;

		explicit Walk(const glm::vec3& place = glm::vec3(0.0f), bool hasFloor = true)
		{
			if (hasFloor)
				MakeFloor();
			Player = Level->CreateEntity("Player");
			Player.GetComponent<TransformComponent>().Position = place;
			Player.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
			Player.AddComponent<CharacterComponent>();
		}
		CharacterComponent& It() { return Player.GetComponent<CharacterComponent>(); }
		glm::vec3 At() { return Place(Player); }
		Entity MakeBox(const glm::vec3& halfExtents, const glm::vec3& place, BodyType type = BodyType::Static) { return Make(Collider3DComponent::Box(halfExtents), place, type); }
		void Go(const glm::vec3& way, float seconds)
		{
			It().Move = way;
			Play(seconds);
		}
		// Up along +X, starting at 1 m
		void MakeStairs(int count, float height, float depth)
		{
			for (int i = 0; i < count; ++i)
				MakeBox({ depth * 0.5f, height * (i + 1) * 0.5f, 2.0f }, { 1.0f + depth * (i + 0.5f), height * (i + 1) * 0.5f, 0.0f });
			MakeBox({ 5.0f, height * count * 0.5f, 2.0f }, { 1.0f + depth * count + 5.0f, height * count * 0.5f, 0.0f });
		}
		Entity MakeSlope(float degrees)
		{
			Entity slope = MakeBox({ 10.0f, 0.5f, 3.0f }, glm::vec3(0.0f));
			auto& transform = slope.GetComponent<TransformComponent>();
			transform.Rotation = glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f));
			transform.Position = transform.Rotation * glm::vec3(10.0f, -0.5f, 0.0f); // Its upper edge starts at the origin.
			return slope;
		}
	};

}

TEST(CharacterTests, LandsAndStands)
{
	Walk world({ 0.0f, 2.0f, 0.0f });
	world.Play(0.2f);
	EXPECT_FALSE(world.It().IsOnGround);
	EXPECT_GT(world.It().AirTime, 0.1f);
	world.Play(1.0f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.01f) << "its feet are on the floor";
	EXPECT_TRUE(world.It().IsOnGround);
	EXPECT_EQ(world.It().AirTime, 0.0f);
	EXPECT_NE(world.It().Ground, static_cast<entt::entity>(entt::null));
	EXPECT_NEAR(glm::length(world.It().Velocity), 0.0f, 0.01f);
	const glm::vec3 before = world.At();
	world.Play(5.0f);
	EXPECT_EQ(before, world.At()) << "it doesn't creep";
}

TEST(CharacterTests, WalksAsFastAsAskedAndStops)
{
	Walk world;
	world.Play(0.2f);
	world.Go({ 3.0f, 5.0f, 0.0f }, 1.0f); // Up doesn't count.
	EXPECT_NEAR(world.It().Velocity.x, 3.0f, 0.01f);
	EXPECT_NEAR(world.At().x, 3.0f, 0.15f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.01f);
	const float then = world.At().x;
	world.Go(glm::vec3(0.0f), 0.5f);
	EXPECT_LT(world.At().x - then, 0.2f);
	EXPECT_NEAR(world.It().Velocity.x, 0.0f, 0.001f);
	EXPECT_NEAR(world.Physics.GetLinearVelocity(world.Player).x, 0.0f, 0.001f);
}

// ----------------------------------------------------------------------
// Stairs and slopes

TEST(CharacterTests, WalksUpAndDownStairs)
{
	Walk world;
	world.MakeStairs(10, 0.18f, 0.28f);
	world.Play(0.2f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 3.0f);
	EXPECT_NEAR(world.At().y, 1.8f, 0.02f);
	EXPECT_GT(world.At().x, 4.5f) << "hardly slower than on flat ground";
	world.It().Move = { -2.0f, 0.0f, 0.0f };
	int inTheAir = 0;
	for (int i = 0; i < 200; ++i)
	{
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		inTheAir += !world.It().IsOnGround;
	}
	EXPECT_NEAR(world.At().y, 0.0f, 0.02f);
	EXPECT_LT(inTheAir, 5) << "it steps down instead of flying";
}

TEST(CharacterTests, StairsLookSmooth)
{
	Walk world;
	world.MakeStairs(10, 0.18f, 0.28f);
	world.Play(0.2f);
	world.It().Move = { 2.0f, 0.0f, 0.0f };
	float last = world.At().y, largest = 0.0f;
	for (int i = 0; i < 120; ++i)
	{
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		largest = std::max(largest, std::abs(world.At().y - last));
		last = world.At().y;
	}
	EXPECT_LT(largest, 0.09f) << "never a whole step from one picture to the next";
	EXPECT_GT(last, 1.0f);
}

TEST(CharacterTests, StopsAtStepsThatAreTooHigh)
{
	Walk world;
	world.MakeBox({ 0.5f, 0.25f, 2.0f }, { 2.0f, 0.25f, 0.0f }); // Half a metre
	world.Play(0.2f);
	world.Go({ 3.0f, 0.0f, 0.0f }, 1.5f);
	EXPECT_NEAR(world.At().x, 1.2f, 0.05f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.02f);
	EXPECT_NEAR(world.It().Velocity.x, 0.0f, 0.8f) << "the wall takes its speed";
	world.It().StepHeight = 0.6f;
	world.Go({ 3.0f, 0.0f, 0.0f }, 0.3f);
	EXPECT_NEAR(world.At().y, 0.5f, 0.1f);
}

TEST(CharacterTests, WalksSlopesAtFullSpeedAndStaysOnThem)
{
	Walk world(glm::vec3(0.0f), false);
	world.MakeSlope(30.0f);
	world.Player.GetComponent<TransformComponent>().Position = { 2.0f, 1.25f, 0.0f };
	world.Play(1.0f);
	const glm::vec3 before = world.At();
	world.Play(2.0f);
	EXPECT_NEAR(glm::distance(before, world.At()), 0.0f, 0.005f) << "it doesn't slide";

	world.Go({ 3.0f, 0.0f, 0.0f }, 1.0f);
	EXPECT_NEAR(world.At().x - before.x, 3.0f, 0.2f);
	EXPECT_NEAR(world.At().y - before.y, (world.At().x - before.x) * std::tan(glm::radians(30.0f)), 0.03f);
	EXPECT_TRUE(world.It().IsOnGround);
	EXPECT_NEAR(world.It().GroundNormal.y, std::cos(glm::radians(30.0f)), 0.01f);

	world.It().Move = { -5.0f, 0.0f, 0.0f };
	for (int i = 0; i < 40; ++i)
	{
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		ASSERT_TRUE(world.It().IsOnGround) << "it runs down without hopping";
	}
}

TEST(CharacterTests, SlidesDownWhatIsTooSteep)
{
	Walk world(glm::vec3(0.0f), false);
	world.MakeSlope(60.0f);
	world.Player.GetComponent<TransformComponent>().Position = { 3.0f, 5.5f, 0.0f };
	world.It().Move = { 3.0f, 0.0f, 0.0f }; // It tries.
	world.Play(1.0f);
	EXPECT_LT(world.At().y, 4.5f);
	EXPECT_FALSE(world.It().IsOnGround);
	world.It().MaxSlope = glm::radians(70.0f);
	world.Play(0.5f);
	const float then = world.At().y;
	world.Play(0.5f);
	EXPECT_GT(world.At().y, then);
}

// Nothing may catch on the seams between triangles, and a mesh is as good as a box.
TEST(CharacterTests, WalksOnMeshes)
{
	Walk world(glm::vec3(0.0f), false);
	Entity ground = world.Make(Collider3DComponent::Mesh(BuiltinAssets::Plane), glm::vec3(0.0f), BodyType::Static);
	ground.GetComponent<TransformComponent>().Scale = { 30.0f, 1.0f, 30.0f };
	Entity block = world.Make(Collider3DComponent::Mesh(BuiltinAssets::Cube), { 3.0f, 0.05f, 0.0f }, BodyType::Static);
	block.GetComponent<TransformComponent>().Scale = { 1.0f, 0.5f, 4.0f };
	world.Play(0.2f);
	world.Go({ 3.0f, 0.0f, 0.5f }, 2.0f);
	EXPECT_NEAR(world.At().x, 6.0f, 0.3f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.02f);
}

// The same steps as boxes and as one mesh, straight and at an angle, slowly and fast
TEST(CharacterTests, StepsOfAllKindsAreTheSame)
{
	for (const bool isMesh : { false, true })
		for (const float height : { 0.1f, 0.2f, 0.3f, 0.34f })
			for (const glm::vec3 way : { glm::vec3(0.4f, 0.0f, 0.0f), glm::vec3(2.0f, 0.0f, 0.0f), glm::vec3(2.0f, 0.0f, 1.5f), glm::vec3(6.0f, 0.0f, 0.0f) })
			{
				Walk world;
				for (int i = 0; i < 3; ++i)
				{
					Entity step = world.Make(isMesh ? Collider3DComponent::Mesh(BuiltinAssets::Cube) : Collider3DComponent(), { 6.0f + i * 0.5f, height * (i + 0.5f), 0.0f }, BodyType::Static);
					step.GetComponent<TransformComponent>().Scale = { 10.0f, height, 20.0f };
				}
				world.Play(0.2f);
				world.Go(way, 3.0f / way.x + 0.1f);
				world.Go(glm::vec3(0.0f), 0.3f);
				EXPECT_NEAR(world.At().y, height * 3.0f, 0.02f) << (isMesh ? "mesh " : "box ") << height << " m high, at " << way.x << " m/s";
				EXPECT_GT(world.At().x, 2.4f) << (isMesh ? "mesh " : "box ") << height << " m high, at " << way.x << " m/s";
			}
}

// It is no climber: the edge of a shelf at its chest doesn't hold it.
TEST(CharacterTests, DoesNotHangFromLedges)
{
	for (const bool isMesh : { false, true })
	{
		Walk world;
		Entity shelf = world.Make(isMesh ? Collider3DComponent::Mesh(BuiltinAssets::Cube) : Collider3DComponent(), { 1.5f, 0.75f, 0.0f }, BodyType::Static);
		shelf.GetComponent<TransformComponent>().Scale = { 1.0f, 1.5f, 4.0f };
		world.Play(0.2f);
		world.It().Move = { 3.0f, 0.0f, 0.0f };
		world.It().JumpHeight = 1.0f;
		for (int i = 0; i < 180; ++i)
		{
			world.It().Jump = true; // As fast as anybody can press the key
			world.Physics.OnUpdate(PhysicsWorld::Frame);
			ASSERT_LT(world.At().y, 1.05f) << "it can't get up there";
		}
		EXPECT_LT(world.At().x, 0.75f);
	}
}

TEST(CharacterTests, SlidesAlongWalls)
{
	Walk world;
	Entity wall = world.MakeBox({ 0.2f, 2.0f, 10.0f }, { 1.0f, 2.0f, 0.0f });
	(void)wall;
	world.Play(0.2f);
	world.Go({ 2.0f, 0.0f, 2.0f }, 2.0f);
	EXPECT_LT(world.At().x, 0.51f);
	EXPECT_NEAR(world.At().z, 4.0f, 0.3f);
}

// ----------------------------------------------------------------------
// Jumps

TEST(CharacterTests, JumpsExactlyAsHighAsAsked)
{
	for (const float height : { 0.5f, 1.1f, 3.0f })
	{
		Walk world;
		world.It().JumpHeight = height;
		world.Play(0.2f);
		world.It().Jump = true;
		float highest = 0.0f;
		for (int i = 0; i < 150; ++i)
		{
			world.Physics.OnUpdate(PhysicsWorld::Frame);
			highest = std::max(highest, world.At().y);
		}
		EXPECT_NEAR(highest, height, 0.03f);
		EXPECT_FALSE(world.It().Jump) << "it turns itself off";
		EXPECT_TRUE(world.It().IsOnGround);
	}
}

TEST(CharacterTests, JumpsOnlyFromTheGround)
{
	Walk world({ 0.0f, 10.0f, 0.0f });
	world.Play(0.5f);
	world.It().Jump = true;
	const float before = world.At().y;
	world.Play(0.2f);
	EXPECT_LT(world.At().y, before);
}

// A little too late at the edge, and a little too early before landing: both should work.
TEST(CharacterTests, ForgivesJumpsThatAreSlightlyOff)
{
	Walk late({ 0.0f, 3.0f, 0.0f });
	late.MakeBox({ 1.0f, 1.5f, 1.0f }, { 0.0f, 1.5f, 0.0f });
	late.Play(0.2f);
	late.It().Move = { 4.0f, 0.0f, 0.0f };
	int steps = 0;
	while (late.It().IsOnGround && ++steps < 120)
		late.Physics.OnUpdate(PhysicsWorld::Frame);
	ASSERT_LT(steps, 120);
	late.Play(0.05f);
	late.It().Jump = true;
	late.Play(0.2f);
	EXPECT_GT(late.At().y, 3.4f);

	Walk early({ 0.0f, 1.0f, 0.0f });
	while (early.At().y > 0.25f)
		early.Physics.OnUpdate(PhysicsWorld::Frame);
	early.It().Jump = true;
	early.Play(0.4f);
	EXPECT_GT(early.At().y, 0.6f);
}

TEST(CharacterTests, BumpsItsHeadAndFallsAtOnce)
{
	Walk world;
	world.MakeBox({ 2.0f, 0.2f, 2.0f }, { 0.0f, 2.5f, 0.0f }); // Half a metre above its head
	world.It().JumpHeight = 3.0f;
	world.Play(0.2f);
	world.It().Jump = true;
	world.Play(0.7f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.02f) << "it doesn't hang below the ceiling";
}

TEST(CharacterTests, KeepsItsWayInTheAir)
{
	Walk world;
	world.Play(0.2f);
	world.Go({ 4.0f, 0.0f, 0.0f }, 0.5f);
	world.It().AirControl = 0.0f;
	world.It().Jump = true;
	world.Play(0.1f);
	const float then = world.At().x;
	world.Go({ -4.0f, 0.0f, 0.0f }, 0.5f);
	EXPECT_NEAR(world.At().x - then, 2.0f, 0.1f);
}

// ----------------------------------------------------------------------
// With other things

TEST(CharacterTests, RidesOnLifts)
{
	Walk world({ 0.0f, 0.2f, 0.0f });
	Entity lift = world.MakeBox({ 2.0f, 0.1f, 2.0f }, { 0.0f, 0.1f, 0.0f }, BodyType::Kinematic);
	world.Play(0.2f);
	for (int i = 1; i <= 240; ++i)
	{
		// Up and to the side, then down again, quite fast
		const float turn = i / 240.0f * glm::two_pi<float>();
		world.Transform(lift).Position = { std::sin(turn) * 2.0f, 0.1f + (1.0f - std::cos(turn)) * 1.5f, 0.0f };
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		ASSERT_NEAR(world.At().y - world.Transform(lift).Position.y, 0.1f, 0.08f) << i;
		ASSERT_NEAR(world.At().x - world.Transform(lift).Position.x, 0.0f, 0.12f) << i;
	}
	EXPECT_EQ(world.It().Ground, static_cast<entt::entity>(lift));
	EXPECT_LT(glm::length(world.It().Velocity), 3.5f);

	// Down faster than it can follow by falling at first
	const glm::vec3 from(0.0f, 3.1f, 0.0f);
	for (int i = 1; i <= 60; ++i)
	{
		world.Transform(lift).Position.y = 0.1f + i * 3.0f / 60.0f;
		world.Physics.OnUpdate(PhysicsWorld::Frame);
	}
	for (int i = 1; i <= 30; ++i)
	{
		world.Transform(lift).Position.y = from.y - i * 5.0f / 60.0f;
		world.Physics.OnUpdate(PhysicsWorld::Frame);
	}
	EXPECT_NEAR(world.At().y - world.Transform(lift).Position.y, 0.1f, 0.15f);
}

// A lift that takes it against a wall or a ceiling doesn't press it into that.
TEST(CharacterTests, LiftsDontPressItIntoWalls)
{
	Walk world({ 0.0f, 0.2f, 0.0f });
	Entity lift = world.MakeBox({ 3.0f, 0.1f, 2.0f }, { 0.0f, 0.1f, 0.0f }, BodyType::Kinematic);
	world.MakeBox({ 0.2f, 1.0f, 2.0f }, { 1.5f, 1.4f, 0.0f });
	world.Play(0.2f);
	for (int i = 1; i <= 120; ++i)
	{
		world.Transform(lift).Position.x = i * 2.0f / 60.0f;
		world.Physics.OnUpdate(PhysicsWorld::Frame);
	}
	EXPECT_NEAR(world.At().x, 1.0f, 0.06f);
	EXPECT_NEAR(world.At().y, 0.2f, 0.03f);
}

TEST(CharacterTests, PushesLightThingsAndNotHeavyOnes)
{
	Walk world;
	Entity light = world.MakeCrate({ 1.5f, 0.5f, 0.0f }, 40.0f), heavy = world.MakeCrate({ 1.5f, 0.5f, 4.0f }, 2000.0f);
	world.Play(0.2f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 2.0f);
	EXPECT_GT(world.Place(light).x, 2.5f);
	EXPECT_LT(world.Place(light).x, 6.0f);

	world.Transform(world.Player).Position = { 0.0f, 0.0f, 4.0f };
	world.Go({ 2.0f, 0.0f, 0.0f }, 2.0f);
	EXPECT_NEAR(world.Place(heavy).x, 1.5f, 0.02f);
	EXPECT_NEAR(world.At().x, 0.7f, 0.05f);
}

// A stack is harder to push than its lowest box alone. It takes strength, not only speed.
TEST(CharacterTests, BreaksThroughAStackOfBoxes)
{
	Walk world;
	for (int row = 0; row < 4; ++row)
		for (int i = 0; i < 5 - row; ++i)
		{
			Entity box = world.MakeBox(glm::vec3(0.25f), { 2.0f, 0.25f + row * 0.5f, (i + row * 0.5f - 2.0f) * 0.52f }, BodyType::Dynamic);
			box.GetComponent<Rigidbody3DComponent>().Mass = 4.0f;
		}
	world.Play(0.5f);
	world.Go({ 2.6f, 0.0f, 0.0f }, 3.0f);
	EXPECT_GT(world.At().x, 5.0f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.3f);
}

TEST(CharacterTests, ItsWeightCounts)
{
	Walk world({ 1.7f, 0.75f, 0.0f });
	Entity plank = world.MakeBox({ 2.0f, 0.05f, 0.5f }, { 0.0f, 0.6f, 0.0f }, BodyType::Dynamic);
	plank.GetComponent<Rigidbody3DComponent>().Mass = 20.0f;
	world.MakeBox({ 0.1f, 0.25f, 0.5f }, { 0.0f, 0.25f, 0.0f });
	world.Play(1.0f);
	const glm::vec3 right = world.Transform(plank).Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
	EXPECT_LT(right.y, -0.1f) << "its end of the seesaw goes down";
}

TEST(CharacterTests, StandsOnCratesAndOthersStandOnIt)
{
	Walk world({ 0.0f, 1.0f, 0.0f });
	Entity crate = world.MakeCrate({ 0.0f, 0.5f, 0.0f }, 50.0f), hat = world.MakeCrate({ 0.0f, 3.5f, 0.0f }, 1.0f);
	world.Play(2.0f);
	EXPECT_NEAR(world.At().y, 1.0f, 0.03f);
	EXPECT_NEAR(world.Place(crate).y, 0.5f, 0.03f);
	EXPECT_EQ(world.It().Ground, static_cast<entt::entity>(crate));
	EXPECT_GT(world.Place(hat).y, 1.0f);
}

TEST(CharacterTests, TwoOfThemDontWalkThroughEachOther)
{
	Walk world;
	Entity other = world.Level->CreateEntity("Other");
	world.Transform(other).Position = { 2.0f, 0.0f, 0.0f };
	other.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
	other.AddComponent<CharacterComponent>();
	world.Play(0.2f);
	other.GetComponent<CharacterComponent>().Move = { -1.0f, 0.0f, 0.0f };
	world.Go({ 1.0f, 0.0f, 0.0f }, 3.0f);
	EXPECT_NEAR(world.Place(other).x - world.At().x, 0.6f, 0.1f);
}

TEST(CharacterTests, CanBeThrown)
{
	Walk world;
	world.Play(0.2f);
	EXPECT_EQ(world.Physics.GetMass(world.Player), 75.0f);
	world.Physics.AddImpulse(world.Player, glm::vec3(0.0f, 75.0f * 5.0f, 75.0f * 4.0f));
	EXPECT_NEAR(world.Physics.GetLinearVelocity(world.Player).y, 5.0f, 0.01f);
	world.It().AirControl = 0.0f;
	world.Play(0.4f);
	EXPECT_GT(world.At().y, 1.0f);
	EXPECT_GT(world.At().z, 1.4f);
	world.Physics.SetLinearVelocity(world.Player, glm::vec3(0.0f));
	EXPECT_EQ(world.Physics.GetLinearVelocity(world.Player), glm::vec3(0.0f));

	// A steady wind that is stronger than its weight
	for (int i = 0; i < 60; ++i)
	{
		world.Physics.AddForce(world.Player, glm::vec3(0.0f, 75.0f * 9.81f + 150.0f, 0.0f));
		world.Physics.OnUpdate(PhysicsWorld::Frame);
	}
	EXPECT_NEAR(world.Physics.GetLinearVelocity(world.Player).y, 2.0f, 0.1f);
}

TEST(CharacterTests, TellsWhatItTouches)
{
	Walk world({ 0.0f, 1.0f, 0.0f });
	Entity wall = world.MakeBox({ 0.2f, 2.0f, 2.0f }, { 2.0f, 2.0f, 0.0f });
	auto& ears = world.Player.AddComponent<TouchComponent>();
	float landing = 0.0f;
	ears.OnBegin = [&](const Touch& touch) { landing = std::max(landing, touch.Speed); };
	Collider3DComponent zone = Collider3DComponent::Box(glm::vec3(0.5f));
	zone.IsSensor = true;
	Entity sensor = world.Make(zone, { 1.0f, 0.5f, 0.0f }, BodyType::Static);
	auto& alarm = sensor.AddComponent<TouchComponent>();
	int entered = 0;
	alarm.OnBegin = [&](const Touch& touch) { entered += touch.Other == static_cast<entt::entity>(world.Player); };
	world.Play(0.8f);
	EXPECT_NEAR(landing, std::sqrt(2.0f * 9.81f), 0.3f);
	EXPECT_EQ(world.Player.GetComponent<TouchComponent>().Touching.size(), 1u) << "the floor";
	world.Go({ 3.0f, 0.0f, 0.0f }, 1.0f);
	EXPECT_TRUE(world.Player.GetComponent<TouchComponent>().IsTouching(wall));
	EXPECT_EQ(entered, 1);
	world.Go({ -3.0f, 0.0f, 0.0f }, 1.0f);
	EXPECT_FALSE(world.Player.GetComponent<TouchComponent>().IsTouching(wall));
	EXPECT_EQ(world.Player.GetComponent<TouchComponent>().Touching.size(), 1u);
}

TEST(CharacterTests, RaysHitItAndMasksWork)
{
	Walk world;
	Collider3DComponent ghost = Collider3DComponent::Box({ 0.2f, 2.0f, 2.0f });
	ghost.CategoryBits = 0x0002;
	world.Make(ghost, { 1.5f, 2.0f, 0.0f }, BodyType::Static);
	world.Player.GetComponent<Collider3DComponent>().MaskBits = 0xFFFD;
	world.Play(0.2f);
	EXPECT_EQ(world.Physics.Raycast({ -5.0f, 1.0f, 0.0f }, { 5.0f, 1.0f, 0.0f }).Entity, static_cast<entt::entity>(world.Player));
	world.Go({ 3.0f, 0.0f, 0.0f }, 1.0f);
	EXPECT_GT(world.At().x, 2.5f) << "it goes through what it doesn't want to touch";
}

// ----------------------------------------------------------------------
// The game and its component

TEST(CharacterTests, CrouchesAndStandsUpWhenThereIsRoom)
{
	Walk world;
	world.MakeBox({ 1.0f, 0.5f, 2.0f }, { 2.5f, 1.8f, 0.0f }); // A tunnel, 1.3 m high
	world.Play(0.2f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 1.0f);
	EXPECT_LT(world.At().x, 1.25f) << "too tall";
	world.Player.GetComponent<Collider3DComponent>().SetHeight(1.1f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 0.7f);
	EXPECT_NEAR(world.At().y, 0.0f, 0.02f);
	EXPECT_NEAR(world.At().x, 2.5f, 0.4f);
	EXPECT_TRUE(world.It().HasRoom);

	world.Player.GetComponent<Collider3DComponent>().SetHeight(1.8f);
	world.Go(glm::vec3(0.0f), 0.3f);
	EXPECT_FALSE(world.It().HasRoom);
	EXPECT_NEAR(world.At().y, 0.0f, 0.03f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 1.5f);
	EXPECT_TRUE(world.It().HasRoom);
	EXPECT_GT(world.At().x, 3.8f);
	EXPECT_NEAR(world.Physics.Raycast({ world.At().x, 5.0f, 0.0f }, { world.At().x, 0.5f, 0.0f }).Point.y, 1.82f, 0.03f) << "tall again";
}

// A game turns its character in every frame. That must not cost any speed or smoothness.
TEST(CharacterTests, TurningDoesNotHoldItUp)
{
	Walk world;
	world.Play(0.2f);
	world.It().Move = { 3.0f, 0.0f, 0.0f };
	world.Play(0.3f);
	const float from = world.At().x;
	float last = from;
	for (int i = 0; i < 240; ++i) // More pictures than steps
	{
		world.Transform(world.Player).Rotation = glm::angleAxis(i * 0.05f, glm::vec3(0.0f, 1.0f, 0.0f));
		world.Physics.OnUpdate(1.0f / 240.0f);
		EXPECT_NEAR(world.At().x - last, 3.0f / 240.0f, 0.002f);
		last = world.At().x;
	}
	EXPECT_NEAR(last - from, 3.0f, 0.05f);
	EXPECT_NEAR(std::abs(glm::dot(world.Transform(world.Player).Rotation, glm::angleAxis(239 * 0.05f, glm::vec3(0.0f, 1.0f, 0.0f)))), 1.0f, 0.001f);
}

TEST(CharacterTests, TurnsWhereItGoes)
{
	Walk world;
	world.It().TurnSpeed = 6.0f;
	world.Play(0.2f);
	world.Go({ 1.0f, 0.0f, 0.0f }, 0.1f);
	const glm::vec3 soon = world.Transform(world.Player).Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
	EXPECT_GT(soon.x, 0.2f);
	EXPECT_LT(soon.x, 0.9f) << "not at once";
	world.Play(0.5f);
	EXPECT_NEAR((world.Transform(world.Player).Rotation * glm::vec3(0.0f, 0.0f, -1.0f)).x, 1.0f, 0.001f);
}

TEST(CharacterTests, CanBePutElsewhere)
{
	Walk world;
	world.Play(0.2f);
	world.Transform(world.Player).Position = { 20.0f, 0.0f, 5.0f };
	world.Play(0.1f);
	EXPECT_NEAR(glm::distance(world.At(), glm::vec3(20.0f, 0.0f, 5.0f)), 0.0f, 0.02f);
	EXPECT_TRUE(world.Physics.Raycast({ 20.0f, 5.0f, 5.0f }, { 20.0f, 0.5f, 5.0f }));
	EXPECT_FALSE(world.Physics.Raycast({ 0.0f, 5.0f, 0.0f }, { 0.0f, 0.5f, 0.0f }));
}

// Something else may move it while it is switched off, such as a cutscene, a car, or its own real body.
TEST(CharacterTests, GoesOnFromWhereItIsSwitchedOn)
{
	for (const bool isAlongside : { false, true })
	{
		Walk world;
		world.Physics.SetRunsAlongside(isAlongside);
		world.Go({ 2.0f, 0.0f, 0.0f }, 0.5f);
		world.It().IsEnabled = false;
		for (int i = 0; i < 30; ++i)
		{
			world.Transform(world.Player).Position += glm::vec3(0.0f, 0.0f, 0.1f);
			world.Play(PhysicsWorld::Frame);
		}
		const glm::vec3 then = world.At();
		EXPECT_NEAR(then.z, 3.0f, 0.01f) << "nothing holds it back";
		world.It().Velocity = { 0.0f, 0.0f, 6.0f };
		world.It().Move = glm::vec3(0.0f);
		world.It().Acceleration = 6.0f;
		world.It().IsEnabled = true;
		world.Play(PhysicsWorld::Frame * 3.0f);
		EXPECT_NEAR(world.At().x, then.x, 0.02f);
		EXPECT_NEAR(world.At().z, then.z + 0.2f, 0.15f); // What is drawn is a step or two behind.
		world.Play(2.0f);
		EXPECT_NEAR(world.At().z, then.z + 3.0f, 0.25f) << "it had to slow down first";
		EXPECT_TRUE(world.It().IsOnGround);
	}
}

TEST(CharacterTests, ComesAndGoesWithItsComponents)
{
	Walk world;
	world.Play(0.2f);
	const auto isThere = [&] { return static_cast<bool>(world.Physics.Raycast({ world.At().x - 3.0f, 1.0f, 0.0f }, { world.At().x + 3.0f, 1.0f, 0.0f })); };
	world.It().IsEnabled = false;
	world.Go({ 3.0f, 0.0f, 0.0f }, 0.5f);
	EXPECT_FALSE(isThere());
	EXPECT_NEAR(world.At().x, 0.0f, 0.001f);
	world.It().IsEnabled = true;
	world.Play(0.5f);
	EXPECT_TRUE(isThere());
	EXPECT_GT(world.At().x, 1.0f);

	// Without the component it is scenery, and with a body in its place it falls over.
	world.Player.RemoveComponent<CharacterComponent>();
	const float then = world.At().x;
	world.Play(0.3f);
	EXPECT_EQ(world.At().x, then);
	EXPECT_TRUE(isThere());
	world.Player.AddComponent<Rigidbody3DComponent>().Mass = 75.0f;
	world.Play(PhysicsWorld::Frame);
	world.Physics.AddImpulse(world.Player, glm::vec3(0.0f, 0.0f, 75.0f * 3.0f));
	world.Play(3.0f);
	EXPECT_LT(std::abs((world.Transform(world.Player).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y), 0.3f) << "a doll that lies on the floor";

	// And back on its feet
	world.Transform(world.Player).Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	world.Transform(world.Player).Position.y = 0.1f;
	world.Player.AddComponent<CharacterComponent>();
	world.Play(0.5f);
	EXPECT_TRUE(world.It().IsOnGround);
	EXPECT_NEAR(world.At().y, 0.0f, 0.02f);
}

// A hat and a sensor go along, and don't get in its way.
TEST(CharacterTests, CarriesWhatHangsBelowIt)
{
	Walk world;
	const auto hang = [&](const Collider3DComponent& collider, const glm::vec3& place)
	{
		Entity part = world.Level->CreateEntity("Part");
		world.Transform(part).Position = place;
		part.AddComponent<Collider3DComponent>(collider);
		part.SetParent(world.Player, false);
		return part;
	};
	Entity hat = hang(Collider3DComponent::Box(glm::vec3(0.2f)), { 0.0f, 2.0f, 0.0f });
	Entity shield = hang(Collider3DComponent::Box({ 0.05f, 0.3f, 0.3f }), { 0.35f, 1.0f, 0.0f });
	shield.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
	world.Play(0.2f);
	world.Go({ 3.0f, 0.0f, 0.0f }, 1.0f);
	EXPECT_NEAR(world.At().x, 3.0f, 0.2f);
	EXPECT_NEAR(world.Level->GetWorldPosition(shield).x, world.At().x + 0.35f, 0.001f);
	const RaycastHit hit = world.Physics.Raycast({ world.At().x, 5.0f, 0.0f }, { world.At().x, 1.0f, 0.0f });
	EXPECT_EQ(hit.Entity, static_cast<entt::entity>(world.Player));
	EXPECT_EQ(hit.Part, static_cast<entt::entity>(hat));
	EXPECT_NEAR(hit.Point.y, 2.22f, 0.02f);
}

TEST(CharacterTests, WalksInsideAGroup)
{
	Walk world;
	Entity group = world.Level->CreateEntity("Group");
	world.Transform(group).Position = { 5.0f, 0.0f, 0.0f };
	world.Transform(group).Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
	world.Player.SetParent(group, false);
	world.Play(0.2f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 1.0f); // In the world, whatever the group is like
	EXPECT_NEAR(world.Level->GetWorldPosition(world.Player).x, 7.0f, 0.15f);
	EXPECT_NEAR(world.Level->GetWorldPosition(world.Player).z, 0.0f, 0.02f);
}

TEST(CharacterTests, WalksWhenStepsRunAlongside)
{
	Walk world;
	world.MakeStairs(10, 0.18f, 0.28f);
	world.Physics.SetRunsAlongside(true);
	Entity crate = world.MakeCrate({ 0.0f, 0.5f, 3.0f }, 40.0f);
	(void)crate;
	world.Play(0.3f);
	world.Go({ 2.0f, 0.0f, 0.0f }, 3.0f);
	EXPECT_NEAR(world.At().y, 1.8f, 0.03f);
	world.It().Jump = true;
	world.Play(0.35f);
	EXPECT_GT(world.At().y, 2.5f);
	world.Physics.AddImpulse(world.Player, glm::vec3(0.0f, 0.0f, 300.0f));
	EXPECT_NEAR(world.Physics.GetLinearVelocity(world.Player).z, 4.0f, 0.1f);
	world.Play(0.2f);
	EXPECT_GT(world.At().z, 0.4f);
}

// Two dozen of them stumble about in a field of tilted boxes, rocks and meshes.
TEST(CharacterTests, GetsAlongInAMess)
{
	PhysicsWorld world;
	world.MakeFloor();
	std::mt19937 random(5);
	const auto pick = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(random); };
	const auto turn = [&] { return glm::normalize(glm::quat(pick(-1.0f, 1.0f), pick(-1.0f, 1.0f), pick(-1.0f, 1.0f), pick(-1.0f, 1.0f))); };
	for (int i = 0; i < 220; ++i)
	{
		const auto kind = i % 3 == 0 ? Collider3DComponent() : i % 3 == 1 ? Collider3DComponent::Mesh(BuiltinAssets::Cube) : Collider3DComponent::Hull(BuiltinAssets::Sphere);
		Entity rock = world.Make(kind, { pick(-14.0f, 14.0f), pick(-0.3f, 0.8f), pick(-14.0f, 14.0f) }, BodyType::Static);
		rock.GetComponent<TransformComponent>().Scale = { pick(0.3f, 3.0f), pick(0.2f, 1.5f), pick(0.3f, 3.0f) };
		rock.GetComponent<TransformComponent>().Rotation = i % 2 ? turn() : glm::angleAxis(pick(0.0f, 6.0f), glm::vec3(0.0f, 1.0f, 0.0f));
	}
	for (const glm::vec3 side : { glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, 0, -1) })
		world.Make(Collider3DComponent::Box(glm::vec3(0.5f, 20.0f, 0.5f) + glm::abs(glm::vec3(side.z, 0.0f, side.x)) * 16.0f), side * 16.0f, BodyType::Static);

	std::vector<Entity> people;
	std::vector<glm::vec3> goals(24), from(24);
	for (int i = 0; i < 24; ++i)
	{
		people.push_back(world.Level->CreateEntity("Somebody"));
		people.back().GetComponent<TransformComponent>().Position = { (i % 6 - 2.5f) * 4.0f, 6.0f, (i / 6 - 1.5f) * 6.0f };
		people.back().AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
		people.back().AddComponent<CharacterComponent>();
	}
	float walked = 0.0f;
	for (int frame = 0; frame < (IsFast ? 60 * 40 : 60 * 8); ++frame)
	{
		for (size_t i = 0; i < people.size(); ++i)
		{
			auto& it = people[i].GetComponent<CharacterComponent>();
			if (frame % 90 == static_cast<int>(i) * 3)
			{
				const float angle = pick(0.0f, 6.28f);
				goals[i] = glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * pick(1.0f, 6.0f);
			}
			it.Move = goals[i];
			it.Jump = pick(0.0f, 1.0f) < 0.02f;
			from[i] = world.Place(people[i]);
		}
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		for (size_t i = 0; i < people.size(); ++i)
		{
			const auto& it = people[i].GetComponent<CharacterComponent>();
			const glm::vec3 at = world.Place(people[i]);
			ASSERT_TRUE(std::isfinite(at.x + at.y + at.z + it.Velocity.x + it.Velocity.y + it.Velocity.z)) << i << " in frame " << frame;
			ASSERT_GT(at.y, -0.03f) << i << " fell through the floor in frame " << frame;
			ASSERT_LT(std::max(std::abs(at.x), std::abs(at.z)), 15.6f) << i << " went through the wall in frame " << frame;
			ASSERT_LT(it.AirTime, 3.0f) << i << " hangs in the air in frame " << frame;
			ASSERT_LT(glm::distance(at, from[i]), 0.5f) << i << " leapt in frame " << frame;
			walked += glm::distance(at, from[i]);
		}
	}
	EXPECT_GT(walked / people.size() / (IsFast ? 40.0f : 8.0f), 1.2f) << "metres per second, so nobody is stuck for long";
}

TEST(CharacterTests, SweptBallsNoticeWhatLinesMiss)
{
	Walk world;
	Entity post = world.MakeBox({ 0.05f, 2.0f, 0.05f }, { 4.0f, 2.0f, 0.3f });
	world.Play(0.1f);
	const glm::vec3 from(0.0f, 1.0f, 0.0f), to(8.0f, 1.0f, 0.0f);
	EXPECT_FALSE(world.Physics.Raycast(from, to, 0xFFFF, world.Player));
	const RaycastHit hit = world.Physics.SweepSphere(from, to, 0.5f, 0xFFFF, world.Player);
	ASSERT_TRUE(hit);
	EXPECT_EQ(hit.Entity, static_cast<entt::entity>(post));
	EXPECT_NEAR(hit.Point.x, 3.95f, 0.01f);
	EXPECT_NEAR(hit.Point.z, 0.25f, 0.01f);
	EXPECT_NEAR(hit.Distance, 3.95f - std::sqrt(0.25f - 0.0625f), 0.01f);
	EXPECT_LT(hit.Normal.x, -0.5f);
	EXPECT_LT(hit.Normal.z, -0.3f);
	EXPECT_EQ(world.Physics.SweepSphere(from, to, 0.5f).Entity, static_cast<entt::entity>(post)) << "it starts in the player";
	EXPECT_FALSE(world.Physics.SweepSphere(from, to, 0.2f, 0xFFFF, world.Player)) << "thin enough to get past";
	EXPECT_FALSE(world.Physics.SweepSphere(from, to, 0.5f, 0x8000, world.Player));
	EXPECT_FALSE(world.Physics.SweepSphere(from, from, 0.5f));
}

TEST(CharacterTests, SavedAndLoaded)
{
	Scene scene;
	Entity player = scene.CreateEntity("Player");
	player.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
	auto& settings = player.AddComponent<CharacterComponent>();
	settings.StepHeight = 0.5f;
	settings.MaxSlope = 0.6f;
	settings.Acceleration = 12.0f;
	settings.TurnSpeed = 3.0f;
	settings.JumpHeight = 2.0f;
	settings.AirControl = 0.7f;
	settings.GravityScale = 0.5f;
	settings.JumpGrace = 0.2f;
	settings.JumpMemory = 0.3f;
	settings.Mass = 60.0f;
	settings.Strength = 300.0f;
	settings.IsEnabled = false;
	settings.IsOnGround = true;
	const auto check = [](const CharacterComponent& c)
	{
		EXPECT_EQ(c.StepHeight, 0.5f);
		EXPECT_EQ(c.MaxSlope, 0.6f);
		EXPECT_EQ(c.Acceleration, 12.0f);
		EXPECT_EQ(c.TurnSpeed, 3.0f);
		EXPECT_EQ(c.JumpHeight, 2.0f);
		EXPECT_EQ(c.AirControl, 0.7f);
		EXPECT_EQ(c.GravityScale, 0.5f);
		EXPECT_EQ(c.JumpGrace, 0.2f);
		EXPECT_EQ(c.JumpMemory, 0.3f);
		EXPECT_EQ(c.Mass, 60.0f);
		EXPECT_EQ(c.Strength, 300.0f);
		EXPECT_FALSE(c.IsEnabled);
		EXPECT_FALSE(c.IsOnGround) << "that isn't a setting";
	};
	Scene loaded;
	ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(&scene).SerializeToString()));
	check(loaded.FindEntityByName("Player").GetComponent<CharacterComponent>());
	check(scene.DuplicateEntity(player).GetComponent<CharacterComponent>());
}

// The same game always plays out the same way.
TEST(CharacterTests, PlaysOutTheSameEveryTime)
{
	const auto play = []
	{
		Walk world;
		world.MakeStairs(5, 0.2f, 0.3f);
		for (int i = 0; i < 6; ++i)
			world.MakeCrate({ -2.0f - 0.3f * i, 0.5f + i, 0.2f * i }, 20.0f);
		for (int i = 0; i < 300; ++i)
		{
			world.It().Move = { std::sin(i * 0.02f) * 4.0f, 0.0f, std::cos(i * 0.031f) };
			world.It().Jump = i % 50 == 0;
			world.Physics.OnUpdate(PhysicsWorld::Frame);
		}
		return world.At();
	};
	EXPECT_EQ(play(), play());
}
