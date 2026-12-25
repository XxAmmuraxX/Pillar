#pragma once

#include "CreatureFixture.h"
#include <array>

// The legs of the game's Matriarch as numbers, so that tests can use her proportions without loading her model. Seen from
// the middle of her body, from the hip to the sole. The first two are her huge ones, and the last ankle belongs to a
// stiff foot.
struct MatriarchLegs
{
	static constexpr float Height = 12.4f; // Of her middle above the ground
	static constexpr float Belly = 4.6f;   // How far that hangs down below it while she rests

	static const std::vector<std::vector<glm::vec3>>& Get()
	{
		static const std::vector<std::vector<glm::vec3>> legs{
			{ { -2.60f, 1.60f, -3.95f }, { -2.95f, 1.15f, -4.35f }, { -4.20f, -3.65f, -6.85f }, { -4.59f, -8.05f, -8.42f }, { -4.70f, -11.12f, -9.12f }, { -5.25f, -Height, -10.30f } },
			{ { -0.70f, 1.50f, 3.70f }, { -1.35f, 2.05f, 4.60f }, { -2.95f, 2.65f, 6.55f }, { -3.70f, -4.70f, 6.10f }, { -4.18f, -10.35f, 5.52f }, { -4.33f, -Height, 5.32f } },
			{ { 1.75f, 0.20f, -4.70f }, { 1.88f, 0.34f, -4.97f }, { 3.60f, 2.30f, -8.60f }, { 4.35f, -3.50f, -10.20f }, { 4.75f, -11.15f, -11.10f }, { 4.75f, -Height, -11.10f } },
			{ { 2.35f, -0.50f, -3.30f }, { 2.60f, -0.34f, -3.45f }, { 5.40f, 1.50f, -5.15f }, { 6.75f, -4.30f, -6.00f }, { 7.35f, -11.15f, -6.45f }, { 7.35f, -Height, -6.45f } },
			{ { 2.55f, -0.95f, -0.85f }, { 2.83f, -0.77f, -0.85f }, { 5.95f, 1.30f, -0.85f }, { 7.45f, -4.60f, -0.80f }, { 8.05f, -11.15f, -0.85f }, { 8.05f, -Height, -0.85f } },
			{ { 2.45f, -0.85f, 1.35f }, { 2.70f, -0.67f, 1.46f }, { 5.55f, 1.40f, 2.65f }, { 6.95f, -4.40f, 3.55f }, { 7.50f, -11.15f, 3.95f }, { 7.50f, -Height, 3.95f } },
			{ { 1.75f, 0.00f, 4.00f }, { 1.89f, 0.16f, 4.25f }, { 3.75f, 2.20f, 7.50f }, { 4.65f, -3.90f, 9.20f }, { 5.00f, -11.15f, 10.05f }, { 5.00f, -Height, 10.05f } },
			{ { -0.85f, 0.30f, 5.35f }, { -0.97f, 0.43f, 5.63f }, { -2.55f, 2.10f, 9.30f }, { -3.60f, -4.00f, 10.90f }, { -4.00f, -11.15f, 11.65f }, { -4.00f, -Height, 11.65f } },
		};
		return legs;
	}

	// Her body with these legs, standing with its feet on this place. Everything as the game sets it up.
	static CreatureWorld::Walker Make(CreatureWorld& world, const glm::vec3& ground)
	{
		using namespace Pillar;
		Collider3DComponent trunk = Collider3DComponent::Capsule(2.2f, 10.5f);
		trunk.Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
		trunk.Offset = { 0.0f, 0.9f, -0.4f };
		trunk.CategoryBits = 0x0002;
		CreatureWorld::Walker her;
		her.Body = world.Make(trunk, ground + glm::vec3(0.0f, Height, 0.0f), BodyType::Dynamic, 20000.0f);
		auto& walk = her.Body.AddComponent<CreatureComponent>();
		walk.GroundMask = static_cast<uint16_t>(~0x0002);
		walk.Firmness = 0.9f;
		walk.Bounce = 0.3f;
		walk.StepHeight = 0.13f;
		walk.StepTime = 1.05f;
		walk.FollowsGround = 0.45f;
		walk.Clearance = Belly;
		for (const auto& places : Get())
		{
			world.AddLeg(her, places);
			auto& leg = her.Feet.back().GetComponent<LegComponent>();
			leg.FootParts = 1;
			leg.LiesFlat = true;
			leg.Thickness = 0.16f;
		}
		auto& hand = her.Feet[0].GetComponent<LegComponent>();
		hand.StepTime = 1.55f;
		hand.StepHeight = 0.10f;
		hand.Share = 3.5f;
		hand.LeastSpread = 0.7f; // These two stand right beside her belly.
		auto& foot = her.Feet[1].GetComponent<LegComponent>();
		foot.StepTime = 1.80f;
		foot.StepHeight = 0.09f;
		foot.Share = 4.5f;
		foot.LeastSpread = 0.93f;
		return her;
	}
};
