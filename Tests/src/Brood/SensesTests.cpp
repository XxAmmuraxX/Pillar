#include "Copycat.h"
#include "Senses.h"

#include <gtest/gtest.h>

#include <set>

// The eyes and ears of those who hunt in The Brood, and the memory of a child that copies you

namespace
{
	const auto Nothing = [](const glm::vec3&, const glm::vec3&) { return true; };

	Senses::Sight Standing(const glm::vec3& feet)
	{
		Senses::Sight you;
		you.Feet = feet;
		you.Chest = feet + glm::vec3(0.0f, 1.2f, 0.0f);
		you.Head = feet + glm::vec3(0.0f, 1.65f, 0.0f);
		return you;
	}

	const glm::vec3 Eyes{ 0.0f, 2.0f, 0.0f }, Ahead{ 0.0f, 0.0f, -1.0f };

	// Seconds until it is sure, or 100
	float TimeUntilSure(const Senses::Sight& you, const Senses::IsFree& isFree = Nothing, Senses senses = {})
	{
		for (int step = 0; step < 1000; ++step)
		{
			senses.Look(0.1f, Eyes, Ahead, you, isFree);
			if (senses.IsSure())
				return (step + 1) * 0.1f;
		}
		return 100.0f;
	}
}

TEST(SensesTests, SomebodyInTheOpenIsRecognisedSoonerWhenCloser)
{
	const float near = TimeUntilSure(Standing({ 0.0f, 0.0f, -5.0f })), far = TimeUntilSure(Standing({ 0.0f, 0.0f, -30.0f }));
	EXPECT_LT(near, 2.0f);
	EXPECT_GT(far, near * 1.5f);
	EXPECT_LT(far, 10.0f);
}

TEST(SensesTests, NobodyIsSeenBehindItsBackOrTooFarAway)
{
	EXPECT_EQ(TimeUntilSure(Standing({ 0.0f, 0.0f, 12.0f })), 100.0f);
	EXPECT_EQ(TimeUntilSure(Standing({ 0.0f, 0.0f, -80.0f })), 100.0f);
	// But right behind it, it feels somebody.
	EXPECT_LT(TimeUntilSure(Standing({ 0.0f, 0.0f, 1.5f })), 5.0f);
}

TEST(SensesTests, WallsHideYouAndLowOnesHideHalfOfYou)
{
	const Senses::Sight you = Standing({ 0.0f, 0.0f, -8.0f });
	EXPECT_EQ(TimeUntilSure(you, [](const glm::vec3&, const glm::vec3&) { return false; }), 100.0f);
	const float half = TimeUntilSure(you, [](const glm::vec3&, const glm::vec3& to) { return to.y > 1.4f; }); // Behind a car
	EXPECT_GT(half, TimeUntilSure(you) * 1.5f);
	EXPECT_LT(half, 100.0f);
}

// The Matriarch once stood before a window and saw nobody, because its bar was exactly between her and them.
TEST(SensesTests, TwoEyesSeePastAThinBar)
{
	const Senses::Sight you = Standing({ 0.0f, 0.0f, -4.0f });
	const auto bar = [](const glm::vec3& from, const glm::vec3& to) { return std::abs(glm::mix(from.x, to.x, 0.5f)) > 0.03f; }; // Half way, 6 centimetres wide
	const auto look = [&](const glm::vec3& apart) {
		Senses senses;
		senses.Look(0.1f, Eyes, Ahead, you, bar, apart);
		return senses.GetSeen();
	};
	EXPECT_EQ(look(glm::vec3(0.0f)), 0.0f);
	EXPECT_GT(look({ 0.3f, 0.0f, 0.0f }), 0.3f);
}

TEST(SensesTests, LeavesAndDarknessHelpAndATorchGivesYouAway)
{
	Senses::Sight you = Standing({ 0.0f, 0.0f, -12.0f });
	const float open = TimeUntilSure(you);
	you.Cover = 0.9f;
	EXPECT_GT(TimeUntilSure(you), open * 3.0f);
	you.Cover = 0.0f;
	you.Darkness = 1.0f;
	const float dark = TimeUntilSure(you);
	EXPECT_GT(dark, open * 2.0f);
	you.HasLight = true;
	EXPECT_LT(TimeUntilSure(you), dark * 0.5f);
	// Completely behind leaves and still, from a few metres away: as good as gone
	you = Standing({ 0.0f, 0.0f, -12.0f });
	you.Cover = 1.0f;
	EXPECT_GT(TimeUntilSure(you), 12.0f);
}

TEST(SensesTests, ItForgetsSlowlyAndRemembersWhereYouWere)
{
	Senses senses;
	const Senses::Sight you = Standing({ 1.0f, 0.0f, -6.0f });
	for (int i = 0; i < 60; ++i)
		senses.Look(0.1f, Eyes, Ahead, you, Nothing);
	ASSERT_TRUE(senses.IsSure());
	const auto wall = [](const glm::vec3&, const glm::vec3&) { return false; };
	senses.Look(0.1f, Eyes, Ahead, Standing({ 40.0f, 0.0f, -6.0f }), wall);
	EXPECT_TRUE(senses.IsSure());
	ASSERT_TRUE(senses.GetLastPlace().has_value());
	EXPECT_NEAR(senses.GetLastPlace()->x, 1.0f, 1e-4f);
	for (int i = 0; i < 100; ++i)
		senses.Look(0.1f, Eyes, Ahead, you, wall);
	EXPECT_FALSE(senses.IsSure());
	EXPECT_GT(senses.GetTimeSince(), 9.0f);
	senses.Forget();
	EXPECT_FALSE(senses.GetLastPlace().has_value());
}

TEST(SensesTests, ItHearsTheLoudestNoiseOnceAndNotItsOwnFamily)
{
	Senses senses;
	const std::vector<Noise> noises{ { { 0.0f, 0.0f, -10.0f }, 12.0f, Noise::Kind::Step }, { { 5.0f, 0.0f, 0.0f }, 25.0f, Noise::Kind::Voice },
		                             { { 1.0f, 0.0f, 0.0f }, 200.0f, Noise::Kind::Voice, Noise::By::Child }, { { 90.0f, 0.0f, 0.0f }, 25.0f, Noise::Kind::Thing } };
	senses.Listen(Eyes, noises);
	const auto heard = senses.TakeNoise();
	ASSERT_TRUE(heard.has_value());
	EXPECT_EQ(heard->What, Noise::Kind::Voice);
	EXPECT_NEAR(heard->Place.x, 5.0f, 1e-4f);
	EXPECT_FALSE(senses.TakeNoise().has_value());
	// A wall lets it hear half as far.
	senses.Listen(Eyes, { { { 0.0f, 2.0f, -10.0f }, 12.0f, Noise::Kind::Step } }, [](const glm::vec3&) { return 1.0f; });
	EXPECT_FALSE(senses.TakeNoise().has_value());
}

TEST(CopycatTests, ItOnlyCopiesWhatItHasNoticed)
{
	Copycat child(3);
	EXPECT_FALSE(child.Notice(Deed::Coughs, 0.0f, 0.0f, 0.0f));
	EXPECT_FALSE(child.Notice(Deed::Crouches, 0.0f, 0.0f, 1.0f)); // Nobody hears that.
	EXPECT_TRUE(child.Notice(Deed::Coughs, 0.0f, 0.0f, 0.5f));
	EXPECT_TRUE(child.Notice(Deed::Crouches, 0.0f, 0.6f, 0.0f));
	EXPECT_EQ(child.GetCount(), 2u);
}

TEST(CopycatTests, ItTriesAFewSecondsLaterAndNotAtOnce)
{
	for (uint32_t seed = 0; seed < 40; ++seed)
	{
		Copycat child(seed);
		child.Notice(Deed::OpensDoor, 10.0f, 1.0f, 1.0f, 4);
		EXPECT_FALSE(child.Next(11.0f).has_value());
		const auto now = child.Next(19.0f);
		ASSERT_TRUE(now.has_value());
		EXPECT_EQ(now->What, Deed::OpensDoor);
		EXPECT_EQ(now->Thing, 4);
		EXPECT_FALSE(child.Next(500.0f).has_value()); // Doors don't come back.
	}
}

TEST(CopycatTests, ItGetsBetterEveryTime)
{
	Copycat child(5);
	const float first = child.GetSkill(Deed::OpensDoor);
	EXPECT_LT(first, 0.4f);
	float time = 0.0f;
	for (int i = 0; i < 8; ++i, time += 20.0f)
	{
		child.Notice(Deed::OpensDoor, time, 1.0f, 1.0f, 1);
		ASSERT_TRUE(child.Next(time + 15.0f).has_value());
	}
	EXPECT_GT(child.GetSkill(Deed::OpensDoor), 0.9f);
	EXPECT_LT(child.GetSkill(Deed::Coughs), 0.4f); // It has to learn everything on its own.
}

TEST(CopycatTests, ACoughSometimesComesBackMuchLater)
{
	uint32_t later = 0;
	for (uint32_t seed = 0; seed < 60; ++seed)
	{
		Copycat child(seed);
		child.Notice(Deed::Coughs, 0.0f, 0.0f, 1.0f);
		const auto first = child.Next(10.0f);
		ASSERT_TRUE(first.has_value());
		EXPECT_FALSE(first->IsMemory);
		EXPECT_GE(first->Times, 1u);
		EXPECT_LE(first->Times, 3u);
		EXPECT_FALSE(child.Next(20.0f).has_value());
		if (const auto again = child.Next(200.0f))
		{
			EXPECT_TRUE(again->IsMemory);
			++later;
		}
	}
	EXPECT_GT(later, 20u);
	EXPECT_LT(later, 52u);
}

TEST(CopycatTests, OnlyAFewThingsFitIntoItsHead)
{
	Copycat child(8);
	for (const Deed deed : { Deed::Crouches, Deed::Rises, Deed::Jumps, Deed::Coughs, Deed::Runs, Deed::LightOn, Deed::LightOff })
		child.Notice(deed, 0.0f, 1.0f, 1.0f);
	EXPECT_EQ(child.GetCount(), Copycat::MostWishes);
}
