// Bodies that move their weight over the feet that carry it
#include "BodyFixture.h"
#include "MatriarchLegs.h"
#include "Pillar/Creatures/WeightShift.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Pillar;

namespace {

	// How far inside of the area between these points it is. Below 0: outside
	float Inside(std::vector<glm::vec2> points, const glm::vec2& place)
	{
		std::sort(points.begin(), points.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
		std::vector<glm::vec2> hull;
		for (int side = 0; side < 2; ++side)
		{
			const size_t begin = hull.size();
			for (const glm::vec2& p : points)
			{
				while (hull.size() >= begin + 2)
				{
					const glm::vec2 a = hull[hull.size() - 2], b = hull.back();
					if ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) > 0.0f)
						break;
					hull.pop_back();
				}
				hull.push_back(p);
			}
			hull.pop_back();
			std::reverse(points.begin(), points.end());
		}
		if (hull.size() < 3)
			return -100.0f;
		float least = 100.0f;
		for (size_t i = 0; i < hull.size(); ++i)
		{
			const glm::vec2 a = hull[i], along = glm::normalize(hull[(i + 1) % hull.size()] - a), off = place - a;
			least = std::min(least, along.x * off.y - along.y * off.x);
		}
		return least;
	}

	class HeavyBodies : public ::testing::Test, protected BodyWorld
	{
	protected:
		struct Walked
		{
			float Speed = 0.0f, Slowest = 100.0f, Fastest = 0.0f; // Forwards
			float Sway = 0.0f, Bob = 0.0f; // From end to end
			float Jolt = 0.0f;    // The hardest change of its speed, in metres per second squared
			float Outside = 0.0f; // How far the place where the ground has to push it gets out of the area between its feet
			int Steps = 0, IsOutside = 0, All = 0;
		};
		// Straight on along -Z
		Walked Go(Walker& walker, float seconds)
		{
			std::vector<glm::vec3> places;
			std::vector<std::vector<glm::vec2>> feet;
			std::vector<bool> stood(walker.Feet.size(), true);
			Walked walked;
			for (int i = 0, count = static_cast<int>(std::lround(seconds / Frame)); i < count; ++i)
			{
				Advance();
				places.push_back(Place(walker.Body));
				feet.emplace_back();
				for (size_t n = 0; n < walker.Feet.size(); ++n)
				{
					const glm::vec3 foot = Creatures.GetFootPosition(walker.Feet[n]);
					const bool stands = Creatures.IsPlanted(walker.Feet[n]);
					if (stands)
						feet.back().push_back({ foot.x, foot.z });
					walked.Steps += stood[n] && !stands;
					stood[n] = stands;
				}
			}
			const int count = static_cast<int>(places.size());
			walked.Speed = (places.front().z - places.back().z) / ((count - 1) * Frame);
			const auto range = [&](int axis) {
				float least = 1e6f, most = -1e6f;
				for (const glm::vec3& place : places)
					least = std::min(least, place[axis]), most = std::max(most, place[axis]);
				return most - least;
			};
			walked.Sway = range(0);
			walked.Bob = range(1);
			constexpr int apart = 4; // Pictures
			for (int i = apart; i < count - apart; ++i)
			{
				const float time = apart * Frame, forwards = (places[i - apart].z - places[i + apart].z) / (2.0f * time);
				walked.Slowest = std::min(walked.Slowest, forwards);
				walked.Fastest = std::max(walked.Fastest, forwards);
				const glm::vec3 gains = (places[i - apart] + places[i + apart] - 2.0f * places[i]) / (time * time);
				walked.Jolt = std::max(walked.Jolt, glm::length(gains));
				const glm::vec2 presses = glm::vec2(places[i].x, places[i].z) - glm::vec2(gains.x, gains.z) * (places[i].y / 9.81f);
				const float inside = Inside(feet[i], presses);
				walked.Outside = std::max(walked.Outside, -inside);
				walked.IsOutside += inside < 0.0f;
				++walked.All;
			}
			return walked;
		}
		static void Tell(const char* who, const Walked& seen)
		{
			std::printf("%s: %.2f m/s (%.2f to %.2f), sways %.2f m, bobs %.2f m, jolts %.1f m/s2, %d steps, out of balance in %d of %d pictures by up to %.2f m\n", who, seen.Speed, seen.Slowest, seen.Fastest, seen.Sway, seen.Bob, seen.Jolt, seen.Steps, seen.IsOutside, seen.All, seen.Outside);
		}
		Walker MakeHer(float heft, float height = 0.88f, float spread = 1.0f)
		{
			Make(Collider3DComponent::Box({ 300.0f, 1.0f, 300.0f }), { 0.0f, -1.0f, 0.0f }, BodyType::Static);
			Walker her = MatriarchLegs::Make(*this, glm::vec3(0.0f));
			her.Settings().Heft = heft;
			her.Settings().Height = height;
			her.Settings().Spread = spread;
			her.Feet[0].GetComponent<LegComponent>().StepTime = 1.35f;
			her.Feet[1].GetComponent<LegComponent>().StepTime = 1.49f;
			return her;
		}
	};

	// Before, she glided. In a slow crawl her middle was above no feet at all in every fifth picture.
	TEST_F(HeavyBodies, WalkSoThatTheyCouldBeReal)
	{
		Walked walks[2];
		for (const bool isHeavy : { false, true })
		{
			Walker her = MakeHer(isHeavy ? 1.0f : 0.0f);
			her.Settings().Move = { 0.0f, 0.0f, -1.4f };
			Play(8.0f);
			walks[isHeavy] = Go(her, 21.0f);
			Tell(isHeavy ? "Heavy" : "Gliding", walks[isHeavy]);
			Level->DestroyEntity(her.Body);
		}
		const Walked &glides = walks[0], &heavy = walks[1];
		EXPECT_EQ(heavy.IsOutside, 0);
		EXPECT_NEAR(heavy.Speed, 1.4f, 0.1f); // It gets there just as quickly.
		EXPECT_NEAR(heavy.Speed, glides.Speed, 0.1f);
		EXPECT_GT(heavy.Fastest - heavy.Slowest, 4.0f * (glides.Fastest - glides.Slowest)); // Every step pushes it on,
		EXPECT_GT(heavy.Slowest, 0.4f);                                                     // and it never stops.
		EXPECT_GT(heavy.Sway, 0.25f);
		EXPECT_LT(heavy.Sway, 1.2f);
		EXPECT_GT(heavy.Bob, 1.3f * glides.Bob);
		EXPECT_LT(heavy.Bob, 0.9f);
		EXPECT_NEAR(heavy.Steps, glides.Steps, 6);
	}

	TEST_F(HeavyBodies, CrawlSoThatTheyCouldBeReal)
	{
		Walker her = MakeHer(1.0f, 0.5f, 1.12f);
		her.Settings().Move = { 0.0f, 0.0f, -1.3f };
		Play(8.0f);
		const Walked heavy = Go(her, 20.0f);
		Tell("Crawling", heavy);
		EXPECT_EQ(heavy.IsOutside, 0);
		EXPECT_NEAR(heavy.Speed, 1.3f, 0.1f);
		EXPECT_GT(heavy.Slowest, 0.3f);
	}

	TEST_F(HeavyBodies, StandStillAndSleep)
	{
		Walker her = MakeHer(1.0f);
		her.Settings().Move = { 0.0f, 0.0f, -1.4f };
		float most = 0.0f;
		for (int i = 0; i < 600; ++i)
		{
			Advance();
			most = std::max(most, glm::length(Creatures.GetState(her.Body).Shift));
		}
		EXPECT_GT(most, 0.2f);
		her.Settings().Move = glm::vec3(0.0f);
		Play(14.0f);
		const CreatureState state = Creatures.GetState(her.Body);
		EXPECT_TRUE(state.IsAsleep);
		EXPECT_EQ(state.Planted, 8u);
		EXPECT_LT(glm::length(state.Shift), 1e-3f);
		// It can be switched off and on again at any time.
		her.Settings().Move = { 0.0f, 0.0f, -1.4f };
		for (int i = 0; i < 40; ++i)
		{
			her.Settings().Heft = i % 2 == 0 ? 0.0f : 1.0f;
			Play(0.35f);
			EXPECT_LT(glm::length(Physics.GetLinearVelocity(her.Body)), 3.0f);
		}
		EXPECT_GT(Place(her.Body).y, 9.5f);
	}

	TEST_F(HeavyBodies, CatchThemselvesWhenTheyArePushed)
	{
		Walker her = MakeHer(1.0f);
		her.Settings().Move = { 0.0f, 0.0f, -1.4f };
		Play(6.0f);
		for (const float side : { -1.0f, 1.0f })
		{
			Physics.SetLinearVelocity(her.Body, Physics.GetLinearVelocity(her.Body) + glm::vec3(5.0f * side, 0.0f, 0.0f));
			Play(6.0f);
			EXPECT_LT(std::abs(Physics.GetLinearVelocity(her.Body).x), 1.0f);
			EXPECT_GT(Place(her.Body).y, 9.8f);
			EXPECT_GT((Transform(her.Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y, 0.98f);
		}
		const float from = Place(her.Body).z;
		Play(10.0f);
		EXPECT_NEAR(from - Place(her.Body).z, 14.0f, 1.5f);
	}

	TEST_F(HeavyBodies, FeetShareAllOfTheWeight)
	{
		for (const float heft : { 0.0f, 1.0f })
		{
			Walker her = MakeHer(heft);
			her.Settings().Move = { 0.0f, 0.0f, -1.4f };
			Play(4.0f);
			int early = 0;
			for (int i = 0; i < 400; ++i)
			{
				Advance();
				float all = 0.0f;
				for (Entity foot : her.Feet)
				{
					const float load = Creatures.GetLoad(foot);
					EXPECT_GE(load, 0.0f);
					early += !Creatures.IsPlanted(foot) && load > 0.02f;
					all += load;
				}
				EXPECT_NEAR(all, 1.0f, 0.02f);
			}
			EXPECT_LE(early, 1); // A foot gives its weight away before it lifts, unless it was left behind.
			Level->DestroyEntity(her.Body);
		}
		EXPECT_EQ(Creatures.GetLoad(entt::null), 0.0f);
	}

	// Small ones are quick and light, so nearly nothing is to be seen. But nothing may go wrong either.
	TEST_F(HeavyBodies, SmallOnesWalkAsBefore)
	{
		MakeFloor();
		std::vector<Walker> walkers{ MakeSpider({ -4.0f, 0.6f, 0.0f }), MakeDog({ 0.0f, 0.7f, 0.0f }), MakeSpider({ 4.0f, 0.6f, 0.0f }, 4), MakeSpider({ 8.0f, 0.6f, 0.0f }, 1) };
		Play(0.5f);
		std::vector<glm::vec3> from;
		std::vector<float> asked;
		for (Walker& walker : walkers)
		{
			walker.Settings().Heft = 1.0f;
			Advance();
			asked.push_back(0.8f * Creatures.GetState(walker.Body).TopSpeed);
			walker.Settings().Move = { 0.0f, 0.0f, -asked.back() };
		}
		Play(1.0f);
		for (Walker& walker : walkers)
			from.push_back(Place(walker.Body));
		Play(3.0f);
		for (size_t i = 0; i < walkers.size(); ++i)
		{
			const glm::vec3 speed = (Place(walkers[i].Body) - from[i]) / 3.0f;
			EXPECT_NEAR(-speed.z, asked[i], 0.15f * asked[i]) << i;
			EXPECT_NEAR(speed.x, 0.0f, 0.08f * asked[i]) << i;
			EXPECT_GT((Transform(walkers[i].Body).Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y, 0.9f) << i;
			walkers[i].Settings().Move = glm::vec3(0.0f);
		}
		Play(4.0f);
		for (Walker& walker : walkers)
			EXPECT_TRUE(Creatures.GetState(walker.Body).IsAsleep);
	}

	TEST_F(HeavyBodies, FlatOnesToo)
	{
		MakeFlat(ColliderComponent::Box({ 50.0f, 0.5f }), { 0.0f, -0.5f }, BodyType::Static);
		Walker bird = MakeFlatBird({ 0.0f, 0.85f });
		bird.Settings().Heft = 1.0f;
		Play(1.0f);
		bird.Settings().Move = { 1.0f, 0.0f, 0.0f };
		Play(6.0f);
		EXPECT_NEAR(Place(bird.Body).x, 6.0f, 1.0f);
		EXPECT_NEAR(Place(bird.Body).y, 0.78f, 0.08f);
		EXPECT_NEAR(Place(bird.Body).z, 0.0f, 1e-3f);
	}

	TEST_F(HeavyBodies, AreSavedAndCopied)
	{
		Walker spider = MakeSpider({ 0.0f, 0.6f, 0.0f });
		spider.Settings().Heft = 1.7f;
		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const auto copy = Scene::Copy(Level);
		for (Scene* scene : { &loaded, copy.get() })
		{
			Entity same = scene->FindEntityByUUID(spider.Body.GetUUID());
			ASSERT_TRUE(same);
			EXPECT_FLOAT_EQ(same.GetComponent<CreatureComponent>().Heft, 1.7f);
		}
	}

	// ------------------------------------------------------------------
	// Only the numbers

	// Four feet that step one after the other, as a cow does it. Seen from a body that glides along the second axis, backwards.
	std::vector<WeightShift::Foot> Cow(float time, const WeightShift::Walk& walk)
	{
		std::vector<WeightShift::Foot> feet;
		const glm::vec2 homes[] = { { -0.6f, 1.2f }, { -0.6f, -1.2f }, { 0.6f, 1.2f }, { 0.6f, -1.2f } };
		constexpr float air = 0.5f;
		for (int i = 0; i < 4; ++i)
		{
			const float beat = time / walk.Cycle + i * 0.25f, since = (beat - std::floor(beat)) * walk.Cycle, stance = walk.Cycle - air; // Since it lifted
			WeightShift::Foot foot;
			foot.Air = air;
			foot.Share = i % 2 == 0 ? 1.0f : 1.5f;
			const glm::vec2 front = homes[i] + walk.Velocity * (0.5f * stance);
			foot.Next = front;
			if (since < air)
			{
				foot.Stood = 0.0f;
				foot.Lands = air - since;
				foot.Lifts = foot.Lands + stance;
				foot.Place = front + walk.Velocity * foot.Lands;
			}
			else
			{
				foot.Stood = since - air;
				foot.Lifts = walk.Cycle - since;
				foot.Place = front - walk.Velocity * foot.Stood;
			}
			feet.push_back(foot);
		}
		return feet;
	}

	// A stick that is balanced on exactly these loads goes exactly where the body goes. So it is no trick: that is how it would fall.
	TEST(WeightShiftTests, MovesLikeAStickOnItsFeet)
	{
		WeightShift::Walk walk;
		walk.Velocity = { 0.0f, -0.8f };
		walk.Cycle = 2.4f;
		walk.IsGoing = true;
		walk.Height = 1.6f;
		walk.Size = 1.7f;
		walk.Amount = 2.0f;
		constexpr float dt = 1.0f / 240.0f;
		glm::vec2 body(0.0f), speed(0.0f), stick(0.0f), stickSpeed(0.0f);
		float most = 0.0f, sway = 0.0f;
		for (int i = 0; i < 240 * 12; ++i)
		{
			auto feet = Cow(i * dt, walk);
			const WeightShift::Result result = WeightShift::WorkOut(feet.data(), feet.size(), walk);
			speed = (result.Goal - body) * result.PerSecond;
			if (i % 120 == 0) // Such a stick falls over by itself sooner or later, so it gets a new start every half second.
				stick = body, stickSpeed = speed;
			glm::vec2 presses(0.0f);
			float all = 0.0f;
			for (const WeightShift::Foot& foot : feet)
			{
				EXPECT_GE(foot.Load, 0.0f);
				if (foot.Lands > 0.0f)
					EXPECT_EQ(foot.Load, 0.0f);
				all += foot.Load;
				presses += foot.Load * foot.Place;
			}
			EXPECT_NEAR(all, 1.0f, 1e-3f);
			stickSpeed += (stick - presses) * (result.PerSecond * result.PerSecond * dt);
			stick += stickSpeed * dt;
			body += speed * dt;
			if (i > 240 * 4)
			{
				most = std::max(most, glm::distance(stick, body));
				sway = std::max(sway, glm::length(body));
			}
		}
		std::printf("The body moves by up to %.3f m, and a stick on the same feet is never more than %.4f m away from it\n", sway, most);
		EXPECT_GT(sway, 0.02f);
		EXPECT_LT(most, 0.15f * sway);
	}

	TEST(WeightShiftTests, StandsStillOnFeetThatStay)
	{
		std::vector<WeightShift::Foot> feet(5);
		for (size_t i = 0; i < feet.size(); ++i)
			feet[i].Place = { std::cos(i * 1.2566f), 1.5f * std::sin(i * 1.2566f) };
		const WeightShift::Result result = WeightShift::WorkOut(feet.data(), feet.size(), {});
		EXPECT_LT(glm::length(result.Goal), 1e-3f);
		EXPECT_FLOAT_EQ(result.Carried, 1.0f);
		for (const WeightShift::Foot& foot : feet)
			EXPECT_NEAR(foot.Load, 0.2f, 0.02f);
	}

	TEST(WeightShiftTests, LeansAwayBeforeAFootLifts)
	{
		// The front right one of four is about to lift. Its weight has to be on the other three by then.
		std::vector<WeightShift::Foot> feet(4);
		const glm::vec2 places[] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { -1.0f, 1.0f }, { 1.0f, 1.0f } };
		for (size_t i = 0; i < feet.size(); ++i)
			feet[i].Place = feet[i].Next = places[i];
		feet[1].Lifts = 0.4f;
		feet[1].Air = 0.6f;
		WeightShift::Walk walk;
		walk.Cycle = 3.0f;
		walk.Size = 1.0f;
		walk.Height = 1.0f;
		const glm::vec2 goal = WeightShift::WorkOut(feet.data(), feet.size(), walk).Goal;
		EXPECT_LT(goal.x, -0.01f);
		EXPECT_GT(goal.y, 0.01f);
		feet[1].Lifts = 0.0f;
		EXPECT_LT(WeightShift::WorkOut(feet.data(), feet.size(), walk).Carried, 0.8f);
	}

	TEST(WeightShiftTests, NothingToStandOn)
	{
		EXPECT_EQ(WeightShift::WorkOut(nullptr, 0, {}).Goal, glm::vec2(0.0f));
		WeightShift::Foot foot;
		foot.Lands = 5.0f;
		const WeightShift::Result result = WeightShift::WorkOut(&foot, 1, {});
		EXPECT_EQ(result.Goal, glm::vec2(0.0f));
		EXPECT_EQ(result.Carried, 0.0f);
		foot.Lands = 0.0f; // One foot, and nothing else: it can only be above that.
		EXPECT_TRUE(std::isfinite(WeightShift::WorkOut(&foot, 1, {}).Goal.x));
	}

	TEST(WeightShiftTests, IsQuick)
	{
		std::vector<WeightShift::Foot> feet(8);
		for (size_t i = 0; i < feet.size(); ++i)
			feet[i].Place = feet[i].Next = { (i % 2 == 0 ? -4.0f : 4.0f), 3.0f * i - 10.0f }, feet[i].Lifts = 0.3f * i;
		WeightShift::Walk walk;
		walk.Velocity = { 0.0f, -1.5f };
		walk.Cycle = 3.4f;
		walk.IsGoing = true;
		walk.Height = 11.0f;
		walk.Size = 13.0f;
		const auto start = std::chrono::steady_clock::now();
		glm::vec2 sum(0.0f);
		for (int i = 0; i < 2000; ++i)
			sum += WeightShift::WorkOut(feet.data(), feet.size(), walk).Goal;
		const float each = std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - start).count() / 2000.0f;
		std::printf("One step for eight feet takes %.1f microseconds\n", each);
		EXPECT_TRUE(std::isfinite(sum.x));
	}
}
