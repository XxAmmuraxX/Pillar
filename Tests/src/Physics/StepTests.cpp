// Feet in the air: they never jump, whatever they find on their way, and leave the ground without a jerk.
#include "BodyFixture.h"
#include "MatriarchLegs.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	class StepTests : public ::testing::Test, public BodyWorld
	{
	protected:
		void Build(const glm::vec3& middle, const glm::vec3& half) { Make(Collider3DComponent::Box(half), middle, BodyType::Static); }

		struct Watched
		{
			float Jolt = 0.0f;   // The most that the speed of a foot in the air changed from one picture to the next, in metres per second
			float LiftOff = 0.0f; // The most that a foot had right after it left the ground
			float Fastest = 0.0f;
			int Steps = 0, Taps = 0; // Taps: how often a foot was up again at once
		};
		// While somebody says what it does
		template<typename Before>
		Watched Watch(Walker& walker, float seconds, const Before& before)
		{
			struct Past
			{
				glm::vec3 Place{ 0.0f }, Speed{ 0.0f };
				bool Stood = true;
				int Pictures = 0, StoodFor = 100;
			};
			std::vector<Past> pasts(walker.Feet.size());
			Watched seen;
			for (int i = 0, count = static_cast<int>(std::lround(seconds / Frame)); i < count; ++i)
			{
				before(i * Frame);
				Advance();
				for (size_t n = 0; n < pasts.size(); ++n)
				{
					Past& past = pasts[n];
					const glm::vec3 place = Level->GetWorldPosition(walker.Feet[n]), speed = (place - past.Place) / Frame;
					const bool stands = Creatures.IsPlanted(walker.Feet[n]);
					if (past.Pictures++ > 2 && !stands) // How hard a foot comes down is its own business.
					{
						seen.Jolt = std::max(seen.Jolt, glm::distance(speed, past.Speed));
						seen.Fastest = std::max(seen.Fastest, glm::length(speed));
						if (past.Stood)
						{
							seen.LiftOff = std::max(seen.LiftOff, glm::length(speed));
							++seen.Steps;
							seen.Taps += past.StoodFor < 8;
						}
					}
					past.Place = place;
					past.Speed = stands ? glm::vec3(0.0f) : speed;
					past.Stood = stands;
					past.StoodFor = stands ? past.StoodFor + 1 : 0;
				}
			}
			return seen;
		}
		static void Tell(const char* who, const Watched& seen)
		{
			std::printf("%s: %d steps, %d of them after a mere tap, at most %.1f m/s, %.2f right after leaving the ground, never changed by more than %.2f from one picture to the next\n", who, seen.Steps, seen.Taps, seen.Fastest, seen.LiftOff, seen.Jolt);
		}
	};

	// She turns and is pushed, so she often thinks again about where a foot goes, between houses that are as high as a third
	// of her legs. A foot once was nearly five metres higher in the next picture. Once she glides, and once she is heavy.
	class GiantSteps : public StepTests, public ::testing::WithParamInterface<float> {};
	INSTANTIATE_TEST_SUITE_P(Heft, GiantSteps, ::testing::Values(0.0f, 1.0f), [](const auto& info) { return std::string(info.param > 0.0f ? "Heavy" : "Gliding"); });
	TEST_P(GiantSteps, NoFootOfAGiantJumps)
	{
		Build({ 0.0f, -1.0f, 0.0f }, { 200.0f, 1.0f, 200.0f });
		for (int i = 0; i < 12; ++i)
			for (const float side : { -1.0f, 1.0f })
				Build({ side * (9.0f + 1.7f * (i % 3)), 1.5f + 0.6f * (i % 4), 8.0f - 9.0f * i }, { 3.0f, 1.5f + 0.6f * (i % 4), 2.8f });
		Walker her = MatriarchLegs::Make(*this, { 0.0f, 0.0f, 20.0f });
		her.Settings().Heft = GetParam();
		Play(1.0f);
		const Watched seen = Watch(her, 60.0f, [&](float time) {
			auto& walk = her.Settings();
			const glm::vec3 ahead = Transform(her.Body).Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
			walk.Move = ahead * 2.2f;
			walk.Turn = 0.22f * std::sin(time * 0.8f);
			if (std::fmod(time, 5.0f) < Frame)
				Physics.SetLinearVelocity(her.Body, Physics.GetLinearVelocity(her.Body) + glm::vec3(std::fmod(time, 10.0f) < 1.0f ? 3.0f : -3.0f, 0.0f, 0.0f));
		});
		Tell("The giant", seen);
		EXPECT_GT(seen.Steps, 100);
		EXPECT_LT(seen.Taps, 3);
		EXPECT_LT(seen.Fastest, 24.0f);
		EXPECT_LT(seen.Jolt, 5.0f);
		EXPECT_LT(seen.LiftOff, 1.5f);
	}

	TEST_F(StepTests, NoFootOfASmallOneJumps)
	{
		Build({ 0.0f, -1.0f, 0.0f }, { 60.0f, 1.0f, 60.0f });
		for (int i = 0; i < 60; ++i) // Rubble
			Build({ -1.2f + 0.6f * (i % 5), 0.03f + 0.02f * (i % 4), -1.0f - 0.45f * i }, { 0.22f, 0.03f + 0.02f * (i % 4), 0.16f });
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f }, 4);
		Play(0.5f);
		const Watched seen = Watch(spider, 20.0f, [&](float time) {
			spider.Settings().Move = { 0.3f * std::sin(time * 1.3f), 0.0f, -0.9f };
			spider.Settings().Turn = 0.8f * std::sin(time * 0.9f);
		});
		Tell("The spider", seen);
		EXPECT_GT(seen.Steps, 100);
		EXPECT_LT(seen.Taps, 3);
		EXPECT_LT(seen.LiftOff, 0.35f * seen.Fastest);
	}

}
