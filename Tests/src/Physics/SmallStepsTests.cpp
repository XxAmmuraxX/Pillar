#include <gtest/gtest.h>
// SmallStepsTests: Pillar's own change to Jolt, patches/jolt/0001-small-steps.patch.
#include "PhysicsFixture.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace Pillar;

namespace {

	class SmallStepsTests : public ::testing::Test
	{
	protected:
		// Has the same scene played with and without.
		template <typename Scenario>
		static auto Compare(Scenario play)
		{
			PhysicsWorld usual, small;
			small.Physics.SetSmallSteps(5);
			return std::make_pair(play(usual), play(small));
		}
	};

	std::vector<Entity> MakeTower(PhysicsWorld& world, int height, const glm::vec3& foot, float crooked)
	{
		std::vector<Entity> crates;
		for (int i = 0; i < height; ++i)
			crates.push_back(world.MakeCrate(foot + glm::vec3(std::sin(i * 2.4f) * crooked, i + 0.5f, std::cos(i * 3.7f) * crooked)));
		return crates;
	}

}

TEST_F(SmallStepsTests, AreOffUnlessAskedFor)
{
	PhysicsWorld world;
	EXPECT_EQ(world.Physics.GetSmallSteps(), 0u);
	world.Physics.SetSmallSteps(1000);
	EXPECT_LE(world.Physics.GetSmallSteps(), 20u);
}

TEST_F(SmallStepsTests, HoldAHeavyCrateOnLightOnes)
{
	const auto [usual, small] = Compare([](PhysicsWorld& world)
	{
		world.MakeFloor();
		for (int i = 0; i < 5; ++i)
			world.MakeCrate({ 0.0f, 0.5f + i, 0.0f }, 10.0f);
		Entity heavy = world.MakeCrate({ 0.0f, 5.5f, 0.0f }, 1000.0f);
		world.Play(20.0f);
		return world.Place(heavy).y;
	});
	EXPECT_LT(usual, 5.0f) << "Without small steps, the heavy one squashes the others. If not, small steps may no longer be needed.";
	EXPECT_NEAR(small, 5.5f, 0.1f);
}

TEST_F(SmallStepsTests, KeepTallTowersStanding)
{
	PhysicsWorld world;
	world.Physics.SetSmallSteps(5);
	world.MakeFloor();
	std::vector<std::vector<Entity>> towers;
	for (int i = 0; i < 6; ++i)
		towers.push_back(MakeTower(world, 20, { i * 6.0f - 15.0f, 0.0f, i * 0.37f }, 0.02f + i * 0.002f));
	world.Play(20.0f);
	int standing = 0;
	for (const auto& tower : towers)
		standing += world.Place(tower.back()).y > 19.0f;
	EXPECT_GE(standing, 5);
}

TEST_F(SmallStepsTests, BounceAsHigh)
{
	const auto [usual, small] = Compare([](PhysicsWorld& world)
	{
		world.MakeFloor();
		std::vector<float> tops;
		std::vector<Entity> things;
		for (const float bounce : { 0.0f, 0.4f, 0.8f })
		{
			Collider3DComponent ball = Collider3DComponent::Sphere(0.5f), box = Collider3DComponent::Box(glm::vec3(0.5f));
			ball.Restitution = box.Restitution = bounce;
			things.push_back(world.Make(ball, { bounce * 10.0f, 5.5f, 0.0f }));
			things.push_back(world.Make(box, { bounce * 10.0f, 5.5f, 5.0f }));
		}
		for (Entity thing : things)
			thing.GetComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
		world.Play(1.15f);
		tops.resize(things.size());
		for (int i = 0; i < 60; ++i)
		{
			world.Physics.OnUpdate(PhysicsWorld::Frame);
			for (size_t k = 0; k < things.size(); ++k)
				tops[k] = std::max(tops[k], world.Place(things[k]).y - 0.5f);
		}
		return tops;
	});
	const float right[] = { 0.0f, 0.8f, 3.2f }; // The square of the bounce, of 5 metres
	for (size_t i = 0; i < small.size(); ++i)
	{
		EXPECT_NEAR(usual[i], right[i / 2], 0.2f) << i;
		EXPECT_NEAR(small[i], right[i / 2], 0.2f) << i;
	}
}

TEST_F(SmallStepsTests, SlideAndRollAsFar)
{
	const auto [usual, small] = Compare([](PhysicsWorld& world)
	{
		world.MakeFloor();
		Entity box = world.MakeCrate({ 0.0f, 0.5f, 0.0f });
		Entity ball = world.Make(Collider3DComponent::Sphere(0.5f), { 0.0f, 0.5f, 5.0f });
		box.GetComponent<Rigidbody3DComponent>().LinearDamping = 0.0f;
		world.Physics.SetLinearVelocity(box, glm::vec3(8.0f, 0.0f, 0.0f));
		world.Physics.SetLinearVelocity(ball, glm::vec3(4.0f, 0.0f, 0.0f));
		world.Play(3.0f);
		return glm::vec2(world.Place(box).x, world.Place(ball).x);
	});
	EXPECT_NEAR(small.x, 64.0f / (2.0f * 0.5f * 9.81f), 0.2f); // Speed squared / (2 x friction x gravity)
	EXPECT_NEAR(small.x, usual.x, 0.2f);
	EXPECT_NEAR(small.y, usual.y, 0.2f);
}

TEST_F(SmallStepsTests, RideOnALift)
{
	PhysicsWorld world;
	world.Physics.SetSmallSteps(5);
	Entity lift = world.Make(Collider3DComponent::Box({ 2.0f, 0.2f, 2.0f }), { 0.0f, 0.0f, 0.0f }, BodyType::Kinematic);
	Entity rider = world.MakeCrate({ 0.5f, 0.7f, 0.0f });
	world.Physics.SetLinearVelocity(lift, glm::vec3(2.0f, 3.0f, 0.0f));
	world.Physics.SetLinearVelocity(rider, glm::vec3(2.0f, 3.0f, 0.0f));
	for (int i = 0; i < 120; ++i)
	{
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		const glm::vec3 apart = world.Place(rider) - world.Place(lift);
		ASSERT_NEAR(apart.y, 0.7f, 0.02f) << i;
		ASSERT_NEAR(apart.x, 0.5f, 0.02f) << i;
	}
	world.Physics.SetLinearVelocity(lift, glm::vec3(2.0f, -1.0f, 0.0f)); // The rider flies on for a moment, and lands.
	world.Play(1.0f);
	EXPECT_NEAR(world.Place(rider).y - world.Place(lift).y, 0.7f, 0.02f);
}

TEST_F(SmallStepsTests, StopFastThingsAtThinWalls)
{
	PhysicsWorld world;
	world.Physics.SetSmallSteps(5);
	world.Physics.SetGravity(glm::vec3(0.0f));
	world.Make(Collider3DComponent::Box({ 0.05f, 3.0f, 30.0f }), { 5.0f, 0.0f, 0.0f }, BodyType::Static);
	std::vector<Entity> balls;
	for (int i = 0; i < 10; ++i)
	{
		balls.push_back(world.Make(Collider3DComponent::Sphere(0.1f), { 0.0f, 0.0f, i * 2.0f - 10.0f }));
		world.Physics.SetLinearVelocity(balls.back(), glm::vec3(20.0f + i * 50.0f, 0.0f, 0.0f));
	}
	world.Play(1.0f);
	for (const Entity ball : balls)
		EXPECT_LT(world.Place(ball).x, 5.0f);
}

TEST_F(SmallStepsTests, ComeToRestAndSleep)
{
	PhysicsWorld world;
	world.Physics.SetSmallSteps(5);
	world.MakeFloor();
	const std::vector<Entity> tower = MakeTower(world, 8, glm::vec3(0.0f), 0.02f);
	Entity ball = world.Make(Collider3DComponent::Sphere(0.5f), { 5.0f, 2.0f, 0.0f });
	world.Play(10.0f);
	for (size_t i = 0; i < tower.size(); ++i)
	{
		EXPECT_FALSE(world.Physics.IsAwake(tower[i])) << i;
		EXPECT_NEAR(world.Place(tower[i]).y, i + 0.5f, 0.1f) << i;
	}
	EXPECT_NEAR(world.Place(ball).y, 0.5f, 0.02f);
}

// So many touches are shared out to several threads, which is another way through the code.
TEST_F(SmallStepsTests, WorkInALargeHeapTheSameEveryTime)
{
	const auto play = [](uint32_t smallSteps)
	{
		PhysicsWorld world;
		world.Physics.SetSmallSteps(smallSteps);
		world.MakeFloor();
		for (int side = 0; side < 4; ++side)
		{
			const glm::vec3 way(side == 0 ? 1.0f : side == 1 ? -1.0f : 0.0f, 0.0f, side == 2 ? 1.0f : side == 3 ? -1.0f : 0.0f);
			world.Make(Collider3DComponent::Box(way.x != 0.0f ? glm::vec3(0.5f, 20.0f, 6.0f) : glm::vec3(6.0f, 20.0f, 0.5f)), way * 5.5f + glm::vec3(0.0f, 20.0f, 0.0f), BodyType::Static);
		}
		std::vector<Entity> things;
		for (int i = 0; i < 1000; ++i)
		{
			const glm::vec3 place(i % 8 * 1.15f - 4.0f, 1.0f + i / 64 * 1.2f, i / 8 % 8 * 1.15f - 4.0f + i % 3 * 0.01f);
			things.push_back(i % 2 ? world.MakeCrate(place, 0.0f, 0.45f) : world.Make(Collider3DComponent::Sphere(0.45f), place));
		}
#ifdef NDEBUG
		world.Play(5.0f);
#else
		world.Play(2.0f); // Without optimisation this takes a while.
#endif
		std::vector<glm::vec3> places;
		for (const Entity thing : things)
			places.push_back(world.Place(thing));
		return places;
	};
	const std::vector<glm::vec3> small = play(5), usual = play(0);
	const auto middle = [](const std::vector<glm::vec3>& places)
	{
		glm::vec3 sum(0.0f);
		for (const glm::vec3& place : places)
			sum += place;
		return sum / static_cast<float>(places.size());
	};
	for (const glm::vec3& place : small)
	{
		EXPECT_GT(place.y, 0.35f);
		EXPECT_LT(std::max(std::abs(place.x), std::abs(place.z)), 4.7f);
	}
	EXPECT_NEAR(middle(small).y, middle(usual).y, 0.6f);
	EXPECT_EQ(small, play(5));
}

TEST_F(SmallStepsTests, CanBeSwitchedWhileThingsStand)
{
	PhysicsWorld world;
	world.MakeFloor();
	const std::vector<Entity> tower = MakeTower(world, 6, glm::vec3(0.0f), 0.01f);
	for (const uint32_t count : { 0u, 5u, 0u, 2u, 8u, 0u })
	{
		world.Physics.SetSmallSteps(count);
		world.Physics.WakeUp(tower[0]);
		for (int i = 0; i < 60; ++i)
		{
			world.Physics.OnUpdate(PhysicsWorld::Frame);
			ASSERT_NEAR(world.Place(tower.back()).y, 5.5f, 0.1f) << count;
			ASSERT_LT(glm::length(world.Physics.GetLinearVelocity(tower.back())), 0.5f) << count;
		}
	}
}

TEST_F(SmallStepsTests, WorkForFlatThings)
{
	PhysicsWorld world;
	world.Physics.SetSmallSteps(5);
	world.MakeFlat(ColliderComponent::Box({ 30.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static);
	std::vector<Entity> tower;
	for (int i = 0; i < 12; ++i)
		tower.push_back(world.MakeFlat(ColliderComponent::Box({ 0.5f, 0.5f }), { i % 2 * 0.05f, i + 0.5f }));
	ColliderComponent bouncy = ColliderComponent::Circle(0.5f);
	bouncy.Restitution = 0.8f;
	Entity ball = world.MakeFlat(bouncy, { 8.0f, 5.5f });
	world.Play(1.15f);
	float top = 0.0f;
	for (int i = 0; i < 500; ++i)
	{
		world.Physics.OnUpdate(PhysicsWorld::Frame);
		if (i < 60)
			top = std::max(top, world.Place(ball).y - 0.5f);
	}
	EXPECT_NEAR(top, 3.2f, 0.2f);
	EXPECT_NEAR(world.Place(tower.back()).y, 11.5f, 0.15f);
	EXPECT_EQ(world.Place(tower.back()).z, 0.0f);
}
