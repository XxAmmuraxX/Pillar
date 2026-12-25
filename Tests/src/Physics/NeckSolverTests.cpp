// The curve of a neck between a trunk and a head
#include "Pillar/Creatures/NeckSolver.h"
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace Pillar;

namespace {

	const glm::quat Still(1.0f, 0.0f, 0.0f, 0.0f);

	// A neck of a few metres that goes up, forward and down again, like that of a heron
	std::vector<glm::vec3> Heron(uint32_t bones)
	{
		std::vector<glm::vec3> points{ glm::vec3(0.0f, 1.0f, 0.5f) };
		for (uint32_t i = 0; i < bones; ++i)
		{
			const float t = (i + 0.5f) / bones, angle = glm::mix(1.4f, -0.8f, t);
			points.push_back(points.back() + glm::vec3(0.0f, std::sin(angle), -std::cos(angle)) * (4.0f / bones));
		}
		return points;
	}

	float LongestBone(const NeckSolver::Pose& pose, uint32_t count)
	{
		float longest = 0.0f;
		for (uint32_t i = 0; i < count; ++i)
			longest = std::max(longest, glm::distance(pose.Points[i], pose.Points[i + 1]));
		return longest;
	}

	float AngleOf(const glm::quat& turn) { return glm::length(NeckSolver::ToVector(turn)); }

}

class NeckSolverTests : public ::testing::TestWithParam<uint32_t> {};

TEST_P(NeckSolverTests, IsAsItWasBuiltWhereItWasBuilt)
{
	const uint32_t bones = GetParam();
	const auto points = Heron(bones);
	const NeckSolver neck(points.data(), bones + 1);
	const glm::quat turned = glm::angleAxis(0.8f, glm::normalize(glm::vec3(0.3f, 1.0f, -0.2f)));
	NeckSolver::Pose pose;
	neck.Start(turned, turned, pose);
	EXPECT_LT(neck.Solve(turned, turned, turned * neck.GetEnd() * 2.0f, 2.0f, pose), 1e-4f);
	for (uint32_t i = 0; i < bones; ++i)
	{
		EXPECT_LT(AngleOf(pose.Turns[i] * glm::conjugate(turned)), 1e-3f);
		EXPECT_LT(glm::distance(pose.Points[i], turned * (points[i] - points[0]) * 2.0f), 1e-3f);
	}
	EXPECT_LT(pose.Strain, 1e-3f);
}

TEST_P(NeckSolverTests, GetsAnywhereWithoutKinks)
{
	const uint32_t bones = GetParam();
	const auto points = Heron(bones);
	const NeckSolver neck(points.data(), bones + 1);
	std::mt19937 random(5);
	std::uniform_real_distribution<float> some(-1.0f, 1.0f);
	float worst = 0.0f, usual = 0.0f;
	for (int i = 0; i < 500; ++i)
	{
		const glm::vec3 way = glm::normalize(glm::vec3(some(random), some(random) * 0.7f + 0.2f, some(random) - 0.8f));
		const glm::vec3 end = way * neck.GetLength() * glm::mix(0.35f, 0.9f, 0.5f + 0.5f * some(random)); // Also where it hardly gets
		const glm::quat head = NeckSolver::FromVector(glm::vec3(some(random), some(random), some(random)) * 0.8f);
		NeckSolver::Pose pose;
		neck.Start(Still, head, pose);
		const float off = neck.Solve(Still, head, end, 1.0f, pose, nullptr, 0, 25);
		worst = std::max(worst, off);
		usual += pose.Strain / 500.0f;
		EXPECT_NEAR(LongestBone(pose, bones), 4.0f / bones, 1e-3f);
	}
	EXPECT_LT(worst, 0.002f);
	EXPECT_LT(usual, bones < 5 ? 1.3f : 7.5f / bones); // Every bone does its part.
}

TEST_P(NeckSolverTests, SpreadsATwist)
{
	const uint32_t bones = GetParam();
	const auto points = Heron(bones);
	const NeckSolver neck(points.data(), bones + 1);
	const glm::vec3 looks(0.0f, 0.0f, -1.0f);
	NeckSolver::Pose pose;
	neck.Start(Still, Still, pose);
	for (int step = 0; step <= 200; ++step) // Slowly, until the head is upside down
	{
		const glm::quat head = glm::angleAxis(glm::pi<float>() * step / 200.0f, looks);
		neck.Solve(Still, head, neck.GetEnd(), 1.0f, pose);
	}
	EXPECT_LT(neck.Solve(Still, glm::angleAxis(glm::pi<float>(), looks), neck.GetEnd(), 1.0f, pose), 0.002f);
	EXPECT_NEAR(glm::length(pose.Winding), glm::pi<float>(), 0.35f);
	EXPECT_LT(pose.Strain, 2.4f * glm::pi<float>() / (bones + 1));
	// Half of the way up the neck is about half of the twist.
	const float half = AngleOf(pose.Turns[bones / 2]);
	EXPECT_GT(half, 0.8f);
	EXPECT_LT(half, 2.3f);
}

TEST_P(NeckSolverTests, AStraightOneGivesWay)
{
	const uint32_t bones = GetParam();
	std::vector<glm::vec3> points;
	for (uint32_t i = 0; i <= bones; ++i)
		points.emplace_back(0.0f, 0.0f, -4.0f * i / bones);
	const NeckSolver neck(points.data(), bones + 1);
	NeckSolver::Pose pose;
	neck.Start(Still, Still, pose);
	EXPECT_LT(neck.Solve(Still, Still, { 0.0f, 0.0f, -3.0f }, 1.0f, pose, nullptr, 0, 30), 0.002f);
	float highest = 0.0f;
	for (uint32_t i = 0; i <= bones; ++i)
		highest = std::max(highest, std::abs(pose.Points[i].y));
	EXPECT_GT(highest, 0.4f);
}

TEST_P(NeckSolverTests, GoesAroundWalls)
{
	const uint32_t bones = GetParam(), joint = (bones + 1) / 2;
	const auto points = Heron(bones);
	const NeckSolver neck(points.data(), bones + 1);
	const glm::vec3 end(0.0f, -0.6f, -1.7f);
	for (const glm::vec3& normal : { glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f) })
	{
		NeckSolver::Pose pose;
		neck.Start(Still, Still, pose);
		neck.Solve(Still, Still, end, 1.0f, pose, nullptr, 0, 20);
		const float before = glm::dot(pose.Points[joint], normal);
		// The second one is on the side where the joint is anyway, and doesn't matter.
		const NeckSolver::Wall walls[] = { { joint, normal, before + 0.3f }, { joint, -normal, -before - 5.0f } };
		EXPECT_LT(neck.Solve(Still, Still, end, 1.0f, pose, walls, 2, 8), 0.002f);
		EXPECT_NEAR(glm::dot(pose.Points[joint], normal), before + 0.3f, 0.005f);
	}
}

TEST(NeckSolverSpeed, DISABLED_OneRound)
{
	const auto points = Heron(12);
	const NeckSolver neck(points.data(), 13);
	NeckSolver::Pose pose;
	neck.Start(Still, Still, pose);
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < 20000; ++i)
		neck.Solve(Still, Still, neck.GetEnd() + glm::vec3(std::sin(i * 0.01f), 0.0f, 0.0f), 1.0f, pose, nullptr, 0, 2);
	std::printf("two rounds with 12 bones: %.2f us\n", std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - start).count() / 20000.0f);
}

INSTANTIATE_TEST_SUITE_P(Bones, NeckSolverTests, ::testing::Values(3u, 7u, 12u, 16u));
