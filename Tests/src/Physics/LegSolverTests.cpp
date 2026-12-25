#include "Pillar/Creatures/LegSolver.h"

#include <gtest/gtest.h>
#include <cmath>
#include <random>
#include <vector>

using namespace Pillar;

namespace {

	const glm::vec3 Up(0.0f, 1.0f, 0.0f);

	// Legs with one to seven parts. Each is built with a slight bend.
	class LegSolverTests : public ::testing::TestWithParam<int>
	{
	protected:
		std::vector<glm::vec3> Built;
		LegSolver Leg;

		void SetUp() override
		{
			const int parts = GetParam();
			for (int i = 0; i <= parts; ++i)
				Built.push_back({ 0.5f + 0.15f * std::sin(3.0f * i / parts), 1.0f - i / static_cast<float>(parts), 0.02f * i });
			Leg = LegSolver(Built.data(), static_cast<uint32_t>(Built.size()), Up, false);
		}
		// No part gets longer or shorter, and the turns fit the points.
		void CheckParts(const LegSolver::Pose& pose)
		{
			EXPECT_LT(glm::distance(pose.Points[0], Built[0]), 1e-4f);
			for (size_t i = 0; i + 1 < Built.size(); ++i)
			{
				const glm::vec3 before = Built[i + 1] - Built[i], now = pose.Points[i + 1] - pose.Points[i];
				EXPECT_NEAR(glm::length(now), glm::length(before), 1e-3f);
				EXPECT_LT(glm::distance(pose.Turns[i] * before, now), 2e-3f);
			}
		}
	};

	TEST_P(LegSolverTests, TheFootGetsToWhereItShould)
	{
		std::mt19937 random(4);
		std::uniform_real_distribution<float> some(-1.0f, 1.0f);
		for (int i = 0; i < 300; ++i)
		{
			const glm::vec3 way = glm::normalize(glm::vec3(some(random), some(random) - 0.8f, some(random)) + glm::vec3(1e-3f));
			const float distance = Leg.GetLength() * (GetParam() == 1 ? 1.0f : glm::mix(0.35f, 0.97f, some(random) * 0.5f + 0.5f));
			LegSolver::Pose pose;
			Leg.Solve(Built[0] + way * distance, pose);
			EXPECT_LT(glm::distance(pose.Points[Leg.GetPartCount()], Built[0] + way * distance), 0.01f * Leg.GetLength());
			CheckParts(pose);
		}
	}

	TEST_P(LegSolverTests, StretchesTowardsWhatIsTooFarAway)
	{
		const glm::vec3 way = glm::normalize(glm::vec3(1.0f, -1.0f, 0.5f));
		LegSolver::Pose pose;
		Leg.Solve(Built[0] + way * 100.0f, pose);
		CheckParts(pose);
		EXPECT_GT(glm::dot(pose.Points[Leg.GetPartCount()] - Built[0], way), 0.98f * Leg.GetLength());
	}

	TEST_P(LegSolverTests, StaysAsItWasBuiltIfTheFootDoes)
	{
		LegSolver::Pose pose;
		Leg.Solve(Built.back(), pose);
		for (size_t i = 0; i < Built.size(); ++i)
			EXPECT_LT(glm::distance(pose.Points[i], Built[i]), 0.01f);
	}

	TEST_P(LegSolverTests, SmallStepsOfTheFootAreSmallStepsOfTheKnee)
	{
		if (GetParam() == 1)
			return; // It has no knee.
		LegSolver::Pose before, now;
		const auto target = [&](int i) { return Built[0] + glm::vec3(0.5f * std::cos(i * 0.02f), -0.6f, 0.5f * std::sin(i * 0.02f)) * Leg.GetLength(); };
		Leg.Solve(target(0), before);
		for (int i = 1; i < 315; ++i)
		{
			Leg.Solve(target(i), now);
			for (uint32_t point = 1; point < Leg.GetPartCount(); ++point)
				EXPECT_LT(glm::distance(now.Points[point], before.Points[point]), 0.08f * Leg.GetLength()) << "at " << i;
			before = now;
		}
	}

	INSTANTIATE_TEST_SUITE_P(Parts, LegSolverTests, ::testing::Values(1, 2, 3, 5, 7));

	TEST(LegSolverFlatTests, AFlatLegStaysFlat)
	{
		const glm::vec3 built[] = { { 0, 0, 0 }, { -0.2f, -0.5f, 0 }, { 0, -1, 0 } };
		const LegSolver leg(built, 3, Up, true);
		for (const glm::vec3& target : { glm::vec3(0.4f, -0.6f, 0), glm::vec3(-0.5f, -0.5f, 0), glm::vec3(0.1f, -0.4f, 0) })
		{
			LegSolver::Pose pose;
			leg.Solve(target, pose);
			EXPECT_LT(glm::distance(pose.Points[2], target), 1e-3f);
			EXPECT_NEAR(pose.Points[1].z, 0.0f, 1e-5f);
			// The knee stays on the side on which it was built.
			EXPECT_LT(glm::cross(target, pose.Points[1]).z, 0.0f);
		}
	}

	TEST(LegSolverFlatTests, NothingIsNoProblem)
	{
		LegSolver::Pose pose;
		LegSolver().Solve({ 1, 2, 3 }, pose);
		const glm::vec3 point[] = { { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 } }; // All in one place
		const LegSolver leg(point, 3, Up, false);
		leg.Solve({ 2, 2, 2 }, pose);
		for (int i = 0; i < 3; ++i)
			EXPECT_FALSE(glm::any(glm::isnan(pose.Points[i])));
	}

}
