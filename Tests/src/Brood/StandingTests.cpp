// How the Matriarch's children learn to stand upright
#include <gtest/gtest.h>

#include "Standing.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace
{
	// How long somebody with this brain stands on average, in seconds, and at most a minute
	float StandsFor(const std::shared_ptr<const Pillar::Brain>& brain, float push, int tries = 24)
	{
		std::mt19937 luck(5);
		std::uniform_real_distribution<float> any(-1.0f, 1.0f);
		float all = 0.0f;
		for (int i = 0; i < tries; ++i)
		{
			Standing body;
			body.Lean = glm::vec2(any(luck), any(luck)) * 0.05f;
			StandingMind mind;
			mind.Use(brain);
			float time = 0.0f, next = 1.5f;
			while (!body.HasFallen() && time < 60.0f)
			{
				glm::vec2 pushed(0.0f);
				if ((next -= 1.0f / 60.0f) < 0.0f)
				{
					pushed = glm::vec2(any(luck), any(luck)) * push;
					next = 1.5f + std::abs(any(luck));
				}
				mind.Update(body, pushed, 1.0f / 60.0f);
				time += 1.0f / 60.0f;
			}
			all += time;
		}
		return all / tries;
	}
}

TEST(StandingTests, SomebodyWhoDoesNothingFalls)
{
	const float seconds = StandsFor(nullptr, 0.0f);
	EXPECT_GT(seconds, 0.4f);
	EXPECT_LT(seconds, 3.0f);
}

TEST(StandingTests, GetsBetterWithEveryFewLessons)
{
	StandingSchool school(3);
	const float before = StandsFor(school.GetReport().Brain, 0.3f);
	const auto start = std::chrono::steady_clock::now();
#ifdef NDEBUG
	constexpr int usual = 100;
	constexpr float better = 2.5f;
#else
	constexpr int usual = 25; // A lesson takes much longer here.
	constexpr float better = 1.1f;
#endif
	const int lessons = std::getenv("STANDING_LESSONS") ? std::atoi(std::getenv("STANDING_LESSONS")) : usual;
	for (int i = 1; i <= lessons; ++i)
	{
		school.TeachLesson();
		if (std::getenv("STANDING_LESSONS") && i % 10 == 0)
			std::cout << i << " lessons: " << school.GetReport().SecondsUp << " s in class, " << StandsFor(school.GetReport().Brain, 0.3f) << " s alone, "
			          << std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() / i << " ms each\n";
	}
	EXPECT_GT(StandsFor(school.GetReport().Brain, 0.3f), before * better);
}

TEST(StandingTests, PractisesInTheBackground)
{
	StandingSchool school(4), other(4);
	school.Practise(3);
	for (int i = 0; i < 2000 && school.GetReport().Lessons < 3; ++i)
	{
		school.Update();
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
	ASSERT_EQ(school.GetReport().Lessons, 3u);
	// The same lessons as if it had waited for them
	for (int i = 0; i < 3; ++i)
		other.TeachLesson();
	EXPECT_EQ(school.GetReport().Brain->ToBytes(), other.GetReport().Brain->ToBytes());
}
