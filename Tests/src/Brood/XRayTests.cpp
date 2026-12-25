#include "XRay.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <random>

TEST(XRayTests, FeetMakeAnArea)
{
	// Four corners, and two feet in between. Those don't make it any larger.
	const std::vector<glm::vec2> area = XRay::Hull({ { 1.0f, 1.0f }, { 0.2f, 0.1f }, { -1.0f, -1.0f }, { 1.0f, -1.0f }, { -0.5f, 0.3f }, { -1.0f, 1.0f } });
	ASSERT_EQ(area.size(), 4u);
	EXPECT_TRUE(XRay::IsWithin(area, { 0.0f, 0.0f }));
	EXPECT_TRUE(XRay::IsWithin(area, { 0.95f, -0.95f }));
	EXPECT_FALSE(XRay::IsWithin(area, { 1.05f, 0.0f }));
	EXPECT_FALSE(XRay::IsWithin(area, { 0.0f, -3.0f }));

	// Nobody stands safely on one foot, on two, or on a line.
	for (const std::vector<glm::vec2>& feet : { std::vector<glm::vec2>{}, { { 0.0f, 0.0f } }, { { 0.0f, 0.0f }, { 1.0f, 0.0f } }, { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 2.0f, 0.0f } } })
		EXPECT_FALSE(XRay::IsWithin(XRay::Hull(feet), { 0.5f, 0.0f }));
	EXPECT_EQ(XRay::Hull({ { 3.0f, 2.0f }, { 3.0f, 2.0f } }).size(), 1u);
}

TEST(XRayTests, EveryFootIsInItsArea)
{
	std::mt19937 luck(5);
	std::uniform_real_distribution<float> place(-9.0f, 9.0f);
	for (int round = 0; round < 50; ++round)
	{
		std::vector<glm::vec2> feet(3 + round % 14);
		for (glm::vec2& foot : feet)
			foot = { place(luck), place(luck) };
		const std::vector<glm::vec2> area = XRay::Hull(feet);
		ASSERT_GE(area.size(), 3u);
		glm::vec2 middle(0.0f);
		for (const glm::vec2& foot : feet)
		{
			middle += foot / static_cast<float>(feet.size());
			// A hair towards the middle, because the corners themselves are on its edge
			glm::vec2 inside(0.0f);
			for (const glm::vec2& corner : area)
				inside += corner / static_cast<float>(area.size());
			EXPECT_TRUE(XRay::IsWithin(area, glm::mix(foot, inside, 0.001f)));
		}
		EXPECT_TRUE(XRay::IsWithin(area, middle));
		for (const glm::vec2& corner : area)
			EXPECT_NE(std::find(feet.begin(), feet.end(), corner), feet.end());
	}
}
