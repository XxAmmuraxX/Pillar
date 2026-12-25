#include "PhysicsFixture.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/SceneSerializer.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace {

	constexpr float Degree = glm::radians(1.0f);

	class JointTests : public ::testing::TestWithParam<bool>, public PhysicsWorld
	{
	protected:
		// A post that doesn't move, and a bar that hangs from it at its left end. Flat or 3D.
		void MakeBar(const JointComponent& joint, float length = 1.0f)
		{
			const glm::vec3 half(length * 0.5f, 0.1f, 0.1f), place(length * 0.5f, 5.0f, 0.0f);
			if (GetParam())
			{
				Post = MakeFlat(ColliderComponent::Box({ 0.1f, 0.1f }), { 0.0f, 5.0f }, BodyType::Static);
				Bar = MakeFlat(ColliderComponent::Box({ half.x, half.y }), place, BodyType::Dynamic);
			}
			else
			{
				Post = Make(Collider3DComponent::Box(glm::vec3(0.1f)), { 0.0f, 5.0f, 0.0f }, BodyType::Static);
				Bar = Make(Collider3DComponent::Box(half), place);
			}
			auto& added = Bar.AddComponent<JointComponent>(joint);
			added.OtherUUID = Post.GetUUID();
			added.Anchor = { -length * 0.5f, 0.0f, 0.0f };
		}
		glm::vec3 GetEnd() { return Transform(Bar).TransformPoint(Bar.GetComponent<JointComponent>().Anchor); }

		Entity Post, Bar;
	};

	TEST_P(JointTests, AHingeHoldsOneEndAndLetsTheOtherSwing)
	{
		MakeBar(JointComponent::Hinge());
		float lowest = 10.0f;
		for (int i = 0; i < 180; ++i)
		{
			Physics.OnUpdate(Frame);
			lowest = std::min(lowest, Place(Bar).y);
			ASSERT_LT(glm::distance(GetEnd(), glm::vec3(0.0f, 5.0f, 0.0f)), 0.02f);
			ASSERT_NEAR(Place(Bar).z, 0.0f, 1e-3f);
		}
		EXPECT_NEAR(lowest, 4.5f, 0.02f);
	}

	// Made in three different poses, a joint with a rest has the same zero and the same limits each time.
	TEST_P(JointTests, ARestIsTheSameHoweverTheJointIsMade)
	{
		for (const float start : { 0.0f, 25.0f, -20.0f })
		{
			JointComponent joint = JointComponent::Hinge().Between(-30.0f * Degree, 60.0f * Degree);
			joint.HasRest = true;
			MakeBar(joint);
			Transform(Bar).Rotation = glm::angleAxis(start * Degree, glm::vec3(0.0f, 0.0f, 1.0f));
			Transform(Bar).Position = glm::vec3(0.0f, 5.0f, 0.0f) + Transform(Bar).Rotation * glm::vec3(0.5f, 0.0f, 0.0f);
			Physics.OnUpdate(Frame);
			EXPECT_NEAR(Physics.GetJointPosition(Bar), start * Degree, 1.0f * Degree);
			Play(3.0f);
			EXPECT_NEAR(Physics.GetJointPosition(Bar), -30.0f * Degree, 2.0f * Degree) << "started at " << start;
			EXPECT_LT(glm::distance(GetEnd(), glm::vec3(0.0f, 5.0f, 0.0f)), 0.02f);
			auto& moved = Bar.GetComponent<JointComponent>();
			moved.Hold(1000.0f).Target = 40.0f * Degree;
			moved.UpperLimit = 50.0f * Degree; // Makes the joint again, in the pose in which it is now.
			Play(3.0f);
			EXPECT_NEAR(Physics.GetJointPosition(Bar), 40.0f * Degree, 2.0f * Degree) << "started at " << start;
			Level->DestroyEntity(Bar);
			Level->DestroyEntity(Post);
		}
	}

	TEST_P(JointTests, LimitsStopAHinge)
	{
		MakeBar(JointComponent::Hinge().Between(-30.0f * Degree, 60.0f * Degree));
		Play(3.0f);
		EXPECT_NEAR(Physics.GetJointPosition(Bar), -30.0f * Degree, 2.0f * Degree);
		Physics.SetGravity(glm::vec3(0.0f, 9.81f, 0.0f));
		Play(3.0f);
		EXPECT_NEAR(Physics.GetJointPosition(Bar), 60.0f * Degree, 2.0f * Degree);
	}

	TEST_P(JointTests, AMotorHoldsItsTarget)
	{
		MakeBar(JointComponent::Hinge());
		const float weight = GetParam() ? 0.2f : 40.0f; // Kilograms
		auto& joint = Bar.GetComponent<JointComponent>().Hold(weight * 9.81f * 5.0f, 8.0f);
		joint.Target = 40.0f * Degree;
		Play(2.0f);
		EXPECT_NEAR(Physics.GetJointPosition(Bar), 40.0f * Degree, 3.0f * Degree);
		joint.Target = -20.0f * Degree;
		Play(2.0f);
		EXPECT_NEAR(Physics.GetJointPosition(Bar), -20.0f * Degree, 3.0f * Degree);
		joint.Strength = weight * 9.81f * 0.1f; // Far too weak to carry the bar
		joint.Target = 40.0f * Degree;
		Play(3.0f);
		EXPECT_LT(Physics.GetJointPosition(Bar), -60.0f * Degree);
	}

	// Firmness only looks at the bar. With stiffness, a load at its end hardly bends it.
	TEST_P(JointTests, AStiffMotorCarriesALoad)
	{
		MakeBar(JointComponent::Hinge());
		const float weight = GetParam() ? 0.2f : 40.0f, load = weight * 5.0f;
		Entity crate = GetParam() ? MakeFlat(ColliderComponent::Box({ 0.1f, 0.1f }), { 1.0f, 5.0f }, BodyType::Dynamic) : Make(Collider3DComponent::Box(glm::vec3(0.1f)), { 1.0f, 5.0f, 0.0f }, BodyType::Dynamic, load);
		if (GetParam())
			crate.GetComponent<ColliderComponent>().Density = load / 0.04f;
		auto& tie = crate.AddComponent<JointComponent>(JointComponent::Fixed());
		tie.OtherUUID = Bar.GetUUID();
		auto& joint = Bar.GetComponent<JointComponent>().Hold(load * 9.81f * 20.0f);
		joint.Stiffness = load * 9.81f * 40.0f;
		joint.Brake = joint.Stiffness * 0.05f;
		Play(3.0f);
		EXPECT_LT(std::abs(Physics.GetJointPosition(Bar)), 4.0f * Degree);
		EXPECT_LT(glm::length(Physics.GetLinearVelocity(crate)), 0.02f);
	}

	TEST_P(JointTests, AMotorRunsAtItsSpeed)
	{
		Physics.SetGravity(glm::vec3(0.0f));
		MakeBar(JointComponent::Hinge());
		auto& joint = Bar.GetComponent<JointComponent>();
		joint.Motor = JointMotor::Runs;
		joint.Strength = 1000.0f;
		joint.Target = -3.0f;
		Play(1.0f);
		EXPECT_NEAR(Physics.GetAngularVelocity(Bar).z, -3.0f, 0.05f);
	}

	TEST_P(JointTests, ASliderOnlyMovesAlongItsAxis)
	{
		MakeBar(JointComponent::Slider({ 0.0f, 1.0f, 0.0f }).Between(-1.0f, 2.0f));
		Play(2.0f);
		EXPECT_NEAR(Place(Bar).y, 4.0f, 0.03f);
		EXPECT_NEAR(Place(Bar).x, 0.5f, 0.01f);
		EXPECT_NEAR(Transform(Bar).GetRotationZ(), 0.0f, 0.01f);
		EXPECT_NEAR(Physics.GetJointPosition(Bar), -1.0f, 0.03f);
		auto& joint = Bar.GetComponent<JointComponent>().Hold(100000.0f, 4.0f);
		joint.Target = 1.5f;
		Play(3.0f);
		EXPECT_NEAR(Place(Bar).y, 6.5f, 0.1f);
	}

	TEST_P(JointTests, ARopeOnlyPulls)
	{
		MakeBar(JointComponent::Rope(3.0f));
		Bar.GetComponent<JointComponent>().Anchor = glm::vec3(0.0f);
		Transform(Bar).Position = { 0.0f, 5.5f, 0.0f };
		Play(0.5f);
		EXPECT_LT(Place(Bar).y, 4.6f); // It falls freely at first.
		Play(5.0f);
		EXPECT_NEAR(Place(Bar).y, 2.0f, 0.05f);
	}

	TEST_P(JointTests, AFixedJointKeepsThePose)
	{
		MakeBar(JointComponent::Fixed());
		Play(1.0f);
		EXPECT_LT(glm::distance(Place(Bar), glm::vec3(0.5f, 5.0f, 0.0f)), 0.02f);
		EXPECT_NEAR(Transform(Bar).GetRotationZ(), 0.0f, 0.03f);
	}

	TEST_P(JointTests, RemovingTheJointLetsGo)
	{
		MakeBar(JointComponent::Fixed());
		Play(0.5f);
		Bar.RemoveComponent<JointComponent>();
		Play(0.5f);
		EXPECT_LT(Place(Bar).y, 4.0f);
		EXPECT_EQ(Physics.GetJointPartner(Bar), entt::entity(entt::null));
	}

	TEST_P(JointTests, DeletingAnEndIsSafe)
	{
		MakeBar(JointComponent::Hinge());
		Play(0.2f);
		Level->DestroyEntity(Post);
		Play(1.0f);
		EXPECT_LT(Place(Bar).y, 2.0f); // Nothing holds it any more.
		Level->DestroyEntity(Bar);
		Play(0.1f);
		EXPECT_EQ(Physics.GetStats().Bodies, 0u);
	}

	TEST_P(JointTests, WorksTheSameAlongsideTheDrawing)
	{
		MakeBar(JointComponent::Hinge());
		Physics.SetRunsAlongside(true);
		auto& joint = Bar.GetComponent<JointComponent>().Hold(5000.0f, 8.0f);
		joint.Target = 30.0f * Degree;
		Play(2.0f);
		EXPECT_NEAR(Physics.GetJointPosition(Bar), 30.0f * Degree, 3.0f * Degree);
		Bar.RemoveComponent<JointComponent>();
		Play(1.0f);
		EXPECT_LT(Place(Bar).y, 2.0f);
	}

	INSTANTIATE_TEST_SUITE_P(Kinds, JointTests, ::testing::Bool(), [](const auto& info) { return info.param ? "Flat" : "Solid"; });

	// For whoever looks around and has parts of its own in the way
	TEST(RaycastTests, GoesThroughEverythingThatIsIgnored)
	{
		PhysicsWorld world;
		std::vector<entt::entity> crates;
		for (int i = 0; i < 5; ++i)
			crates.push_back(world.Make(Collider3DComponent::Box(glm::vec3(0.5f)), { i * 2.0f, 0.0f, 0.0f }, BodyType::Static));
		world.Play(world.Frame);
		const glm::vec3 from(-5.0f, 0.0f, 0.0f), to(20.0f, 0.0f, 0.0f);
		EXPECT_EQ(world.Physics.Raycast(from, to, 0xFFFF, std::vector<entt::entity>{}).Entity, crates[0]);
		EXPECT_EQ(world.Physics.Raycast(from, to, 0xFFFF, std::vector<entt::entity>{ crates[1], crates[0], crates[3] }).Entity, crates[2]);
		EXPECT_FALSE(world.Physics.Raycast(from, to, 0xFFFF, crates));
	}

	class JointHierarchyTests : public ::testing::Test, public PhysicsWorld
	{
	protected:
		// A block with an upper and a lower leg below it, each hanging from the one above
		void MakeLeg()
		{
			Torso = MakeCrate({ 0.0f, 5.0f, 0.0f }, 20.0f, 0.3f);
			Transform(Torso).Scale = glm::vec3(1.0f);
			Upper = MakeCrate({ 0.0f, 0.0f, 0.0f }, 2.0f, 0.1f);
			Lower = MakeCrate({ 0.0f, 0.0f, 0.0f }, 1.0f, 0.1f);
			for (Entity part : { Upper, Lower })
				part.GetComponent<Collider3DComponent>() = Collider3DComponent::Box({ 0.05f, 0.25f, 0.05f });
			Level->SetParent(Upper, Torso, false);
			Level->SetParent(Lower, Upper, false);
			Transform(Upper).Position = { 0.0f, -0.5f, 0.0f };
			Transform(Lower).Position = { 0.0f, -0.45f, 0.0f }; // They overlap a little.
			Upper.AddComponent<JointComponent>(JointComponent::Ball({ 0.0f, 1.0f, 0.0f }, 40.0f * Degree, 10.0f * Degree, { 0.0f, 0.25f, 0.0f }));
			Lower.AddComponent<JointComponent>(JointComponent::Hinge({ 1.0f, 0.0f, 0.0f }, { 0.0f, 0.225f, 0.0f }).Between(-100.0f * Degree, 0.0f));
		}

		Entity Torso, Upper, Lower;
	};

	TEST_F(JointHierarchyTests, PartsHangFromTheBodyAboveThem)
	{
		MakeLeg();
		Torso.GetComponent<Rigidbody3DComponent>().Type = BodyType::Kinematic;
		Play(1.0f);
		EXPECT_EQ(Physics.GetJointPartner(Upper), entt::entity(Torso));
		EXPECT_EQ(Physics.GetJointPartner(Lower), entt::entity(Upper));
		EXPECT_NEAR(Level->GetWorldPosition(Lower).y, 4.05f, 0.02f);
		EXPECT_LT(glm::length(Physics.GetLinearVelocity(Lower)), 0.05f); // Nothing pushes the overlapping parts apart.
	}

	TEST_F(JointHierarchyTests, ABallJointHoldsATargetAndStaysWithinItsLimits)
	{
		MakeLeg();
		Physics.SetGravity(glm::vec3(0.0f));
		Torso.GetComponent<Rigidbody3DComponent>().Type = BodyType::Kinematic;
		auto& joint = Upper.GetComponent<JointComponent>().Hold(500.0f, 8.0f);
		const glm::vec3 axis = glm::normalize(glm::vec3(1.0f, 0.0f, 0.6f));
		joint.TargetRotation = glm::angleAxis(25.0f * Degree, axis);
		Play(2.0f);
		glm::quat turn = Physics.GetJointRotation(Upper);
		EXPECT_NEAR(glm::angle(turn), 25.0f * Degree, 2.0f * Degree);
		EXPECT_GT(glm::dot(glm::axis(turn), axis), 0.98f);
		joint.TargetRotation = glm::angleAxis(90.0f * Degree, axis);
		Play(2.0f);
		turn = Physics.GetJointRotation(Upper);
		EXPECT_NEAR(glm::angle(turn), 40.0f * Degree, 3.0f * Degree);
	}

	TEST_F(JointHierarchyTests, SavingLoadingCopyingAndPrefabsKeepJoints)
	{
		MakeLeg();
		Lower.GetComponent<JointComponent>().OtherUUID = Upper.GetUUID();
		Lower.GetComponent<JointComponent>().Hold(12.0f, 3.0f).TargetRotation = glm::angleAxis(0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
		Upper.GetComponent<Collider3DComponent>().Rotation = glm::angleAxis(0.3f, glm::vec3(0.0f, 0.0f, 1.0f));

		Scene loaded;
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const JointComponent& before = Lower.GetComponent<JointComponent>();
		const JointComponent& after = loaded.FindEntityByUUID(Lower.GetUUID()).GetComponent<JointComponent>();
		EXPECT_TRUE(before.AsksForSameJoint(after));
		EXPECT_TRUE(before.HasSameMotor(after));
		EXPECT_EQ(loaded.FindEntityByUUID(Upper.GetUUID()).GetComponent<Collider3DComponent>(), Upper.GetComponent<Collider3DComponent>());

		const auto partnerOfLowest = [&](Entity root)
		{
			const auto family = Level->GetEntityAndDescendants(root);
			EXPECT_EQ(family.size(), 3u);
			Entity lowest = family.back();
			return std::make_pair(lowest.GetComponent<JointComponent>().OtherUUID, lowest.GetParent().GetUUID());
		};
		const auto [copied, copiedParent] = partnerOfLowest(Level->DuplicateEntity(Torso));
		EXPECT_EQ(copied, copiedParent);
		EXPECT_NE(copied, Upper.GetUUID());
		PrefabSerializer prefabs(Level.get());
		const auto [placed, placedParent] = partnerOfLowest(prefabs.DeserializeFromString(prefabs.SerializeToString(Torso)));
		EXPECT_EQ(placed, placedParent);
		EXPECT_NE(placed, Upper.GetUUID());
	}

	class StepWorkTests : public ::testing::TestWithParam<int> {};

	// Steering by forces gives the same result at any frame rate, because it happens once per step.
	TEST_P(StepWorkTests, HappensOncePerStepAtAnyFrameRate)
	{
		const auto heightAfterOneSecond = [](int framesPerSecond)
		{
			PhysicsWorld world;
			Entity crate = world.MakeCrate({ 0.0f, 3.0f, 0.0f });
			std::vector<float> heights;
			const int number = world.Physics.AddStepWork([&](float seconds)
			{
				EXPECT_FLOAT_EQ(seconds, 1.0f / 60.0f);
				const BodyPose pose = world.Physics.GetPose(crate);
				heights.push_back(pose.Position.y);
				// A spring that pulls it to a height of 5
				world.Physics.AddVelocity(crate, { 0.0f, (9.81f + (5.0f - pose.Position.y) * 40.0f - world.Physics.GetLinearVelocity(crate).y * 6.0f) * seconds, 0.0f });
			});
			world.Play(1.2f, 1.0f / framesPerSecond);
			EXPECT_NEAR(heights.size(), 72, 1);
			world.Physics.RemoveStepWork(number);
			const size_t count = heights.size();
			world.Play(0.5f);
			EXPECT_EQ(heights.size(), count);
			return heights.at(60);
		};
		const float height = heightAfterOneSecond(GetParam());
		EXPECT_NEAR(height, 5.0f, 0.3f);
		EXPECT_FLOAT_EQ(height, heightAfterOneSecond(60));
	}
	INSTANTIATE_TEST_SUITE_P(FrameRates, StepWorkTests, ::testing::Values(20, 45, 144));

}
