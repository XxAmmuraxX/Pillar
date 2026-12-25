// Everything that a giant has, at the same time: legs on a bending back, a still head, hands that feel around, one
// that holds her own belly, and everything soft
#include "BodyFixture.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	struct Whole
	{
		BigBody Bones;
		static constexpr size_t Holder = 5; // The hand that lies on the belly
		static constexpr glm::vec3 OnBelly{ 1.0f, 0.8f, 1.2f };

		explicit Whole(BodyWorld& world, const glm::vec3& ground)
			: Bones(BigBody::Make(*world.Level, ground))
		{
			Bones.Head.AddComponent<NeckComponent>().Parts = 12;
			for (size_t hand = 0; hand < Bones.Hands.size(); ++hand)
			{
				auto& arm = Bones.Hands[hand].AddComponent<ArmComponent>();
				arm.Parts = Bones.ArmParts[hand];
				arm.Mode = ArmMode::Feels;
			}
			auto& arm = Bones.Hands[Holder].GetComponent<ArmComponent>();
			arm.Mode = ArmMode::Holds;
			arm.TargetUUID = Bones.Belly[1].GetUUID();
			arm.Target = OnBelly;
			arm.TargetNormal = { 0.64f, 0.0f, 0.77f };
			for (Entity bone : Bones.Belly)
				bone.AddComponent<SoftComponent>(SoftComponent{ 0.7f, 0.7f, 0.5f });
			for (Entity bone : Bones.Folds)
				bone.AddComponent<SoftComponent>(SoftComponent{ 1.5f, 0.7f, 0.3f, { 0.0f, 0.6f, 0.0f } });
		}
	};

	// Also while the physics runs in the background and what is drawn is one step behind
	class WholeBodyTests : public ::testing::TestWithParam<bool>, public BodyWorld
	{
	};

	TEST_P(WholeBodyTests, AGiantUsesAllItHas)
	{
		Physics.SetRunsAlongside(GetParam());
		MakeFloor();
		for (int i = 0; i < 20; ++i) // Houses that she can touch, with room for her legs below their upper floors
		{
			Make(Collider3DComponent::Box({ 2.0f, 3.5f, 2.4f }), { -7.0f, 11.5f, 20.0f - i * 5.0f }, BodyType::Static);
			Make(Collider3DComponent::Box({ 2.0f, 3.5f, 2.4f }), { 9.0f, 11.5f, 20.0f - i * 5.0f }, BodyType::Static);
		}
		Whole giant(*this, glm::vec3(0.0f));
		BigBody& bones = giant.Bones;
		Bending back(bones);
		bones.Body.GetComponent<CreatureComponent>().Move = { 0.0f, 0.0f, -0.8f };
		std::array<int, 6> touches{};
		std::array<bool, 6> was{};
		glm::mat4 before(1.0f);
		bool wasStill = false;
		int still = 0, moved = 0;
		float holds = 0.0f, feet = 0.0f, slips = 0.0f;
		glm::vec3 low(100.0f), high(-100.0f); // How far the belly swings
		std::array<glm::vec3, 6> hands{};
		std::array<int, 8> stood{};
		for (int i = 0; i < 1800; ++i)
		{
			back.Bend(i / 60.0f, 0.03f);
			Advance();
			Drawn();
			const glm::mat4 head = Matrix(bones.Head);
			const bool isStill = !Bodies.GetNeck(bones.Head).IsGliding;
			if (isStill && wasStill)
			{
				++still;
				moved += head[3] != before[3];
			}
			wasStill = isStill;
			before = head;
			for (size_t hand = 0; hand < 6; ++hand)
			{
				const ArmState state = Bodies.GetArm(bones.Hands[hand]);
				const glm::vec3 now = Seen(bones.Hands[hand]);
				ASSERT_TRUE(std::isfinite(now.x + now.y + now.z)) << i << " " << hand;
				touches[hand] += state.IsTouching && !was[hand];
				if (state.IsTouching && was[hand])
					slips = std::max(slips, glm::distance(now, hands[hand]));
				was[hand] = state.IsTouching;
				hands[hand] = now;
			}
			const ArmState holder = Bodies.GetArm(bones.Hands[Whole::Holder]);
			if (i > 120)
			{
				EXPECT_TRUE(holder.HasArrived) << i;
				holds = std::max(holds, glm::distance(holder.Position, glm::vec3(Matrix(bones.Belly[1]) * glm::vec4(Whole::OnBelly, 1.0f))));
			}
			low = glm::min(low, Transform(bones.Belly[1]).Position);
			high = glm::max(high, Transform(bones.Belly[1]).Position);
			for (size_t leg = 0; leg < 8; ++leg)
			{
				stood[leg] = Creatures.IsPlanted(bones.Feet[leg]) ? stood[leg] + 1 : 0;
				if (stood[leg] > 3) // What is drawn is a little behind the physics.
					feet = std::max(feet, glm::distance(Seen(bones.Feet[leg]), Creatures.GetFootPosition(bones.Feet[leg])));
			}
		}
		int all = 0;
		for (const int hand : touches)
			all += hand;
		std::printf("whole giant: walked %.1f m, head still in %d of 1800 pictures and moved in %d of them, hands touched %d times (%d %d %d %d %d) and slipped by %.6f, holds its belly to %.6f, which swings by %.2f m, feet to %.4f\n",
			-Place(bones.Body).z, still, moved, all, touches[0], touches[1], touches[2], touches[3], touches[4], slips, holds, glm::distance(low, high), feet);
		EXPECT_LT(Place(bones.Body).z, -18.0f);
		EXPECT_EQ(moved, 0);
		EXPECT_GT(still, 1000);
		EXPECT_GT(all, 15);
		EXPECT_LT(slips, 2e-5f);
		EXPECT_LT(holds, 2e-5f);
		EXPECT_LT(feet, 0.03f);
		EXPECT_GT(glm::distance(low, high), 0.05f);
	}

	INSTANTIATE_TEST_SUITE_P(Physics, WholeBodyTests, ::testing::Values(false, true), [](const auto& info) { return std::string(info.param ? "Alongside" : "InTheUpdate"); });

}
