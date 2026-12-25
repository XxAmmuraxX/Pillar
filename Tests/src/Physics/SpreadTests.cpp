// Creatures that pull their feet in below them or stand wide, and how their legs fold for that
#include "../Assets/AssetTestFolder.h"
#include "BodyFixture.h"
#include "MatriarchLegs.h"
#include "Pillar/Creatures/LegSolver.h"
#include "Pillar/ECS/SceneSerializer.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace Pillar;

namespace {

	class SpreadTests : public ::testing::Test, public BodyWorld
	{
	protected:
		// Eight legs with three parts, like a spider
		Walker MakeEightLegs(const glm::vec3& ground)
		{
			Walker walker;
			walker.Body = Make(Collider3DComponent::Box({ 0.2f, 0.12f, 0.35f }), ground + glm::vec3(0.0f, 0.6f, 0.0f), BodyType::Dynamic, 12.0f);
			walker.Body.AddComponent<CreatureComponent>();
			for (const float side : { -1.0f, 1.0f })
				for (int i = 0; i < 4; ++i)
				{
					const float z = i / 3.0f - 0.5f;
					AddLeg(walker, { { side * 0.2f, 0.0f, z * 0.6f }, { side * 0.45f, 0.3f, z * 0.9f }, { side * 0.8f, 0.05f, z * 1.3f }, { side * 0.95f, -0.6f, z * 1.5f } });
				}
			return walker;
		}
		// Where a foot is, seen from the body and level, compared to where it was built. 1: in the same place
		static glm::vec2 Flat(const glm::vec3& v) { return { v.x, v.z }; }
		glm::vec2 FromBody(const Walker& walker, size_t foot)
		{
			const auto& body = Transform(walker.Body);
			const glm::vec3 ahead = body.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
			return Flat(glm::angleAxis(std::atan2(ahead.x, -ahead.z), glm::vec3(0.0f, 1.0f, 0.0f)) * (Creatures.GetFootPosition(walker.Feet[foot]) - body.Position));
		}

		// Plays, and watches what must never happen: feet that slide, knees below the ground, and knees that jump.
		struct Watched
		{
			int MostInTheAir = 0, Steps = 0;
			float Slid = 0.0f, LowestKnee = 1e9f, FastestKnee = 0.0f, LowestBody = 1e9f, HighestBody = -1e9f, MostTilt = 0.0f;
		};
		// Height: where to in this time. A game lowers a body calmly too.
		Watched Watch(Walker& walker, float seconds, float height = 0.0f, float perSecond = 0.0f)
		{
			Watched seen;
			std::vector<std::vector<Entity>> joints;
			for (Entity foot : walker.Feet)
			{
				joints.emplace_back();
				for (Entity part = foot.GetParent(); part != walker.Body; part = part.GetParent())
					joints.back().push_back(part);
			}
			std::vector<std::vector<glm::vec3>> last(joints.size());
			std::vector<glm::vec3> stood(joints.size());
			std::vector<int> stands(joints.size()); // For how many pictures. In the first one it may still be drawn on its way down.
			for (int i = 0; i < static_cast<int>(seconds / Frame); ++i)
			{
				if (perSecond > 0.0f)
					walker.Settings().Height += glm::clamp(height - walker.Settings().Height, -perSecond * Frame, perSecond * Frame);
				Advance();
				Drawn();
				int inTheAir = 0;
				for (size_t leg = 0; leg < joints.size(); ++leg)
				{
					const bool isPlanted = Creatures.IsPlanted(walker.Feet[leg]);
					const glm::vec3 foot = Seen(walker.Feet[leg]);
					seen.Steps += isPlanted && stands[leg] == 0 && i > 0; // It has just come down.
					inTheAir += !isPlanted;
					stands[leg] = isPlanted ? stands[leg] + 1 : 0;
					if (stands[leg] <= 2)
						stood[leg] = foot;
					seen.Slid = std::max(seen.Slid, glm::distance(foot, stood[leg]));
					for (size_t joint = 0; joint < joints[leg].size(); ++joint)
					{
						const glm::vec3 place = Seen(joints[leg][joint]);
						seen.LowestKnee = std::min(seen.LowestKnee, place.y);
						if (i > 0)
							seen.FastestKnee = std::max(seen.FastestKnee, glm::distance(place, last[leg][joint]) / Frame);
						last[leg].resize(joints[leg].size());
						last[leg][joint] = place;
					}
				}
				seen.MostInTheAir = std::max(seen.MostInTheAir, inTheAir);
				const auto& body = Transform(walker.Body);
				seen.LowestBody = std::min(seen.LowestBody, body.Position.y);
				seen.HighestBody = std::max(seen.HighestBody, body.Position.y);
				seen.MostTilt = std::max(seen.MostTilt, std::acos(glm::clamp((body.Rotation * glm::vec3(0.0f, 1.0f, 0.0f)).y, -1.0f, 1.0f)));
			}
			return seen;
		}
	};

	// What the game asks for when she lies down: her belly nearly on the ground, her knees high up beside her, and her
	// feet close in. Later she stands up again.
	TEST_F(SpreadTests, TheMatriarchFoldsHerLegsAroundHerself)
	{
		MakeFloor();
		Walker her = MatriarchLegs::Make(*this, glm::vec3(0.0f));
		auto& walk = her.Settings();
		walk.Height = 0.88f; // As she walks
		walk.Move = { 0.0f, 0.0f, -1.8f };
		const float usual = Watch(her, 10.0f).FastestKnee;
		walk.Move = glm::vec3(0.0f);
		Watch(her, 6.0f);
		std::vector<glm::vec2> built;
		for (size_t i = 0; i < her.Feet.size(); ++i)
			built.push_back(Flat(MatriarchLegs::Get()[i].back()));
		const float stood = Transform(her.Body).Position.y;

		walk.Spread = 0.55f;
		const Watched folds = Watch(her, 14.0f, 0.40f, 0.12f);
		std::printf("She folds up: %d steps, at most %d feet in the air, slid %.4f m, lowest knee %.2f m, fastest knee %.1f m/s (%.1f when she walks), body from %.2f to %.2f m, tilt %.1f degrees\n",
			folds.Steps, folds.MostInTheAir, folds.Slid, folds.LowestKnee, folds.FastestKnee, usual, folds.LowestBody, folds.HighestBody, glm::degrees(folds.MostTilt));
		EXPECT_LE(folds.MostInTheAir, 3); // One after the other
		EXPECT_GE(folds.Steps, 7);
		EXPECT_LE(folds.Steps, 14);
		EXPECT_LT(folds.Slid, 1e-3f);
		EXPECT_GT(folds.LowestKnee, 0.9f); // Of the ankles, which are 1.25 m up as built
		EXPECT_LT(folds.FastestKnee, 1.3f * usual);
		EXPECT_GT(folds.LowestBody, MatriarchLegs::Belly);
		EXPECT_LT(folds.MostTilt, glm::radians(6.0f));
		const Watched rests = Watch(her, 3.0f);
		EXPECT_EQ(rests.Steps, 0);
		EXPECT_LT(rests.HighestBody - rests.LowestBody, 0.05f);
		EXPECT_TRUE(Creatures.GetState(her.Body).IsAsleep);
		for (size_t i = 0; i < her.Feet.size(); ++i)
		{
			const float least = her.Feet[i].GetComponent<LegComponent>().LeastSpread;
			EXPECT_LT(glm::distance(FromBody(her, i), built[i] * std::max(least, 0.55f)), 0.7f) << "foot " << i;
		}
		// Her thin legs have their knees higher than her back, outside of her body.
		for (size_t i = 2; i < her.Feet.size(); ++i)
		{
			const glm::vec3 knee = Seen(her.Feet[i].GetParent().GetParent().GetParent()), body = Transform(her.Body).Position; // Below the thigh
			EXPECT_GT(knee.y, body.y + 1.0f) << "leg " << i;
			EXPECT_GT(std::max(std::abs(knee.x - body.x) - 2.2f, std::abs(knee.z - body.z) - 4.8f), 0.3f) << "leg " << i;
		}

		walk.Spread = 1.0f;
		const Watched rises = Watch(her, 14.0f, 0.88f, 0.12f);
		std::printf("She gets up: %d steps, at most %d feet in the air, slid %.4f m, lowest knee %.2f m, fastest knee %.1f m/s\n", rises.Steps, rises.MostInTheAir, rises.Slid, rises.LowestKnee, rises.FastestKnee);
		EXPECT_LE(rises.MostInTheAir, 3);
		EXPECT_LT(rises.Slid, 1e-3f);
		EXPECT_LT(rises.FastestKnee, 1.3f * usual);
		EXPECT_NEAR(Transform(her.Body).Position.y, stood, 0.12f);
		for (size_t i = 0; i < her.Feet.size(); ++i)
			EXPECT_LT(glm::distance(FromBody(her, i), built[i]), 0.9f) << "foot " << i;
		EXPECT_EQ(Watch(her, 2.0f).Steps, 0);
	}

	TEST_F(SpreadTests, FoldsUpAndStandsAsBefore)
	{
		MakeFloor();
		Walker walker = MakeEightLegs(glm::vec3(0.0f));
		auto& walk = walker.Settings();
		Watch(walker, 2.0f);
		ASSERT_TRUE(Creatures.GetState(walker.Body).IsAsleep);
		std::vector<glm::vec2> before;
		std::vector<glm::quat> bones;
		for (size_t i = 0; i < walker.Feet.size(); ++i)
		{
			before.push_back(FromBody(walker, i));
			bones.push_back(Transform(walker.Hips[i]).Rotation);
		}
		const float height = Transform(walker.Body).Position.y;
		walk.Move = { 0.0f, 0.0f, -1.0f };
		const float usual = Watch(walker, 4.0f).FastestKnee;
		walk.Move = glm::vec3(0.0f);
		Watch(walker, 2.0f);
		for (const glm::vec2& wanted : { glm::vec2(0.5f, 0.4f), glm::vec2(1.25f, 0.7f), glm::vec2(1.0f, 1.0f) }) // Spread and height
		{
			walk.Spread = wanted.x;
			const Watched seen = Watch(walker, 6.0f, wanted.y, 0.5f);
			std::printf("Spread %.2f, height %.1f: %d steps, at most %d in the air, slid %.5f m, lowest knee %.3f m, fastest %.2f m/s (%.2f when it walks), tilt %.1f degrees\n",
				wanted.x, wanted.y, seen.Steps, seen.MostInTheAir, seen.Slid, seen.LowestKnee, seen.FastestKnee, usual, glm::degrees(seen.MostTilt));
			EXPECT_LE(seen.MostInTheAir, 3);
			EXPECT_GE(seen.Steps, 8);
			EXPECT_LE(seen.Steps, 16);
			EXPECT_LT(seen.Slid, 1e-4f);
			EXPECT_GT(seen.LowestKnee, 0.03f);
			EXPECT_LT(seen.FastestKnee, 2.0f * usual);
			EXPECT_LT(seen.MostTilt, glm::radians(6.0f));
			EXPECT_TRUE(Creatures.GetState(walker.Body).IsAsleep);
			for (size_t i = 0; i < walker.Feet.size(); ++i)
				EXPECT_LT(glm::distance(FromBody(walker, i), before[i] * wanted.x), 0.06f) << "foot " << i;
		}
		EXPECT_NEAR(Transform(walker.Body).Position.y, height, 0.01f);
		for (size_t i = 0; i < walker.Feet.size(); ++i)
			EXPECT_GT(std::abs(glm::dot(Transform(walker.Hips[i]).Rotation, bones[i])), 0.998f) << "leg " << i;
	}

	TEST_F(SpreadTests, ChangesWhileItWalks)
	{
		MakeFloor();
		Walker walker = MakeEightLegs(glm::vec3(0.0f));
		auto& walk = walker.Settings();
		walk.Move = { 0.0f, 0.0f, -0.7f };
		const Watched usual = Watch(walker, 4.0f);
		for (const float spread : { 0.45f, 1.3f, 0.7f, 1.0f })
		{
			walk.Spread = spread;
			const float from = Transform(walker.Body).Position.z;
			const Watched seen = Watch(walker, 4.0f, spread < 1.0f ? 0.75f : 0.9f, 0.5f);
			std::printf("Walks with spread %.2f: %.2f m/s, at most %d in the air, slid %.5f m, lowest knee %.3f m, fastest knee %.2f m/s (%.2f as built)\n",
				spread, (from - Transform(walker.Body).Position.z) / 4.0f, seen.MostInTheAir, seen.Slid, seen.LowestKnee, seen.FastestKnee, usual.FastestKnee);
			EXPECT_NEAR((from - Transform(walker.Body).Position.z) / 4.0f, 0.7f, 0.07f);
			EXPECT_LE(seen.MostInTheAir, 5);
			EXPECT_LT(seen.Slid, 1e-4f);
			EXPECT_GT(seen.LowestKnee, 0.03f);
			EXPECT_LT(seen.FastestKnee, usual.FastestKnee * 2.0f);
			// It has got there.
			float wide = 0.0f, as = 0.0f;
			for (int i = 0; i < 90; ++i)
			{
				Advance();
				for (size_t foot = 0; foot < walker.Feet.size(); ++foot)
				{
					wide += std::abs(FromBody(walker, foot).x);
					as += 0.95f;
				}
			}
			EXPECT_NEAR(wide / as, spread, 0.05f);
		}
	}

	// Legs that are nearly straight can't get any further out, and it doesn't go on trying. Lower down they can.
	TEST_F(SpreadTests, StandsAsWideAsItsLegsReach)
	{
		MakeFloor();
		Walker her = MatriarchLegs::Make(*this, glm::vec3(0.0f));
		auto& walk = her.Settings();
		walk.Clearance = 0.0f;
		Watch(her, 3.0f);
		const auto farOut = [&] { float sum = 0.0f; for (size_t i = 0; i < her.Feet.size(); ++i) sum += glm::length(FromBody(her, i)) / glm::length(Flat(MatriarchLegs::Get()[i].back())) / her.Feet.size(); return sum; };
		walk.Spread = 1.4f;
		Watch(her, 12.0f);
		const float high = farOut();
		EXPECT_EQ(Watch(her, 4.0f).Steps, 0);
		EXPECT_GT(high, 1.02f);
		walk.Height = 0.6f;
		Watch(her, 12.0f);
		const Watched seen = Watch(her, 4.0f);
		std::printf("She stands %.2f times as wide as built, and %.2f times when she is lower\n", high, farOut());
		EXPECT_EQ(seen.Steps, 0);
		EXPECT_GT(farOut(), high + 0.05f);
		EXPECT_LT(seen.HighestBody - seen.LowestBody, 0.05f);
	}

	TEST_F(SpreadTests, IsSavedAndCopied)
	{
		Walker walker = MakeSpider({ 0.0f, 0.5f, 0.0f });
		walker.Settings().Spread = 0.6f;
		walker.Feet[1].GetComponent<LegComponent>().LeastSpread = 0.8f;
		Scene loaded("Loaded");
		ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(Level.get()).SerializeToString()));
		const auto copy = Scene::Copy(Level);
		for (Scene* scene : { &loaded, copy.get() })
		{
			EXPECT_FLOAT_EQ(scene->FindEntityByUUID(walker.Body.GetUUID()).GetComponent<CreatureComponent>().Spread, 0.6f);
			EXPECT_FLOAT_EQ(scene->FindEntityByUUID(walker.Feet[1].GetUUID()).GetComponent<LegComponent>().LeastSpread, 0.8f);
			EXPECT_FLOAT_EQ(scene->FindEntityByUUID(walker.Feet[0].GetUUID()).GetComponent<LegComponent>().LeastSpread, 0.0f);
		}
	}

	// ------------------------------------------------------------------
	// How legs fold

	struct FoldedLeg
	{
		const char* Name;
		std::vector<glm::vec3> Points;
	};
	class FoldingTests : public ::testing::TestWithParam<FoldedLeg>
	{
	protected:
		void SetUp() override { Leg = LegSolver(GetParam().Points.data(), static_cast<uint32_t>(GetParam().Points.size()), { 0.0f, 1.0f, 0.0f }, false); }
		// Where the foot is, seen from the hip, if the body stands this high and the feet this wide
		glm::vec3 Place(float height, float spread) const
		{
			const glm::vec3 across = Leg.GetFoot() - Leg.GetHip();
			return Leg.GetHip() + across * glm::vec3(spread, height, spread);
		}
		LegSolver Leg;
	};

	// The foot wanders around for a while. Whatever it does, the knees go along without jumping, stay above the ground, and
	// no part gets longer.
	TEST_P(FoldingTests, KneesNeverJumpOrGoThroughTheGround)
	{
		std::mt19937 random(3);
		std::uniform_real_distribution<float> some(-1.0f, 1.0f);
		const auto& built = GetParam().Points;
		const float length = Leg.GetLength(), step = 0.001f * length;
		float fastest = 0.0f, lowest = 1e9f;
		for (const glm::vec2& stands : { glm::vec2(0.88f, 1.0f), glm::vec2(0.7f, 0.7f), glm::vec2(0.42f, 0.6f), glm::vec2(0.42f, 0.4f), glm::vec2(0.42f, 1.1f) })
			for (int way = 0; way < 60; ++way)
			{
				const auto pick = [&] { return Place(stands.x, stands.y) + glm::vec3(some(random), 0.5f + 0.5f * some(random), some(random)) * 0.12f * length; };
				const glm::vec3 from = pick(), to = pick();
				const int count = static_cast<int>(glm::distance(from, to) / step) + 1;
				LegSolver::Pose now, before;
				for (int i = 0; i <= count; ++i)
				{
					const glm::vec3 foot = glm::mix(from, to, static_cast<float>(i) / count);
					Leg.Solve(foot, now, 1.0f);
					ASSERT_LT(glm::distance(now.Points[Leg.GetPartCount()], foot), 0.002f * length);
					for (uint32_t part = 0; part < Leg.GetPartCount(); ++part)
					{
						const glm::vec3 was = built[part + 1] - built[part], is = now.Points[part + 1] - now.Points[part];
						ASSERT_NEAR(glm::length(is), glm::length(was), 0.002f * length);
						ASSERT_LT(glm::distance(now.Turns[part] * was, is), 0.004f * length);
						if (part > 0)
							lowest = std::min(lowest, now.Points[part].y - foot.y);
						if (part > 0 && i > 0)
							fastest = std::max(fastest, glm::distance(now.Points[part], before.Points[part]) / (glm::distance(from, to) / count));
					}
					before = now;
				}
			}
		std::printf("%-14s fastest knee %.1f times as fast as the foot, lowest one %.2f leg lengths above it\n", GetParam().Name, fastest, lowest / length);
		EXPECT_LT(fastest, 5.0f);
		EXPECT_GT(lowest, 0.0f);
	}

	// It is the same leg as before until the foot comes closer than it was built, and it begins to fold without a jerk.
	TEST_P(FoldingTests, BeginsWhereItWasBuilt)
	{
		LegSolver::Pose folded, usual;
		const glm::vec3 across = Leg.GetFoot() - Leg.GetHip();
		Leg.Solve(Leg.GetHip() + across * 1.004f, folded, 1.0f);
		Leg.Solve(Leg.GetHip() + across * 1.004f, usual);
		for (uint32_t i = 0; i <= Leg.GetPartCount(); ++i)
			EXPECT_EQ(folded.Points[i], usual.Points[i]);
		Leg.Solve(Leg.GetHip() + across * 0.9995f, folded, 1.0f);
		for (uint32_t i = 0; i <= Leg.GetPartCount(); ++i)
			EXPECT_LT(glm::distance(folded.Points[i], GetParam().Points[i]), 0.03f * Leg.GetLength()) << "joint " << i;
	}

	// Its knee stays on the outside, also when the foot is right below the hip or beyond it.
	TEST_P(FoldingTests, KneesStayOutside)
	{
		const glm::vec3 across = Leg.GetFoot() - Leg.GetHip(), out = glm::normalize(across * glm::vec3(1.0f, 0.0f, 1.0f));
		if (glm::length(across * glm::vec3(1.0f, 0.0f, 1.0f)) < 0.3f * glm::length(across))
			return; // It was built below its hip.
		LegSolver::Pose pose;
		for (float spread = 1.0f; spread > -0.15f; spread -= 0.02f)
		{
			Leg.Solve(Place(0.45f, spread), pose, 1.0f);
			float furthest = -1e9f;
			for (uint32_t i = 1; i < Leg.GetPartCount(); ++i)
				furthest = std::max(furthest, glm::dot(pose.Points[i] - Leg.GetHip(), out));
			EXPECT_GT(furthest, 0.15f * Leg.GetLength()) << "at " << spread;
		}
	}

	std::vector<FoldedLeg> LegsToFold()
	{
		std::vector<FoldedLeg> legs{
			{ "Spider", { { 0.0f, 1.0f, 0.0f }, { 0.35f, 1.35f, 0.0f }, { 0.9f, 0.7f, 0.0f }, { 1.1f, 0.0f, 0.0f } } },
			{ "Crab", { { 0.0f, 0.4f, 0.0f }, { 0.3f, 0.55f, 0.0f }, { 0.6f, 0.3f, 0.0f }, { 0.8f, 0.0f, 0.0f } } },
			{ "Dog", { { 0.0f, 0.6f, 0.0f }, { 0.0f, 0.35f, -0.12f }, { 0.0f, 0.14f, 0.08f }, { 0.0f, 0.0f, 0.0f } } },
		};
		static const char* names[] = { "Giant_hand", "Giant_foot", "Stilt_1", "Stilt_2", "Stilt_3", "Stilt_4", "Stilt_5", "Stilt_6" };
		for (size_t i = 0; i < MatriarchLegs::Get().size(); ++i) // Down to their ankles
			legs.push_back({ names[i], std::vector<glm::vec3>(MatriarchLegs::Get()[i].begin(), MatriarchLegs::Get()[i].end() - 1) });
		return legs;
	}
	INSTANTIATE_TEST_SUITE_P(Legs, FoldingTests, ::testing::ValuesIn(LegsToFold()), [](const auto& leg) { return std::string(leg.param.Name); });
}
