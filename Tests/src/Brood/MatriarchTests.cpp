#include "../Renderer/BackendFixture.h"
#include "BroodVoices.h"
#include "MotherMind.h"
#include "MotherWill.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Utils/AssetManager.h"
#include "Stage.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>

using namespace Pillar;

namespace {

	const std::filesystem::path Assets = std::filesystem::path(PILLAR_TEST_DATA) / "../../Sandbox/assets";

	// The Matriarch with all her limbs. Nothing is drawn.
	class MatriarchTests : public BackendTests::BackendTest
	{
	protected:
		static constexpr float Frame = 1.0f / 60.0f;

		void SetUp() override
		{
			BackendTest::SetUp();
			ASSERT_TRUE(AssetRegistry::Get().Open(Assets));
			AssetManager::SetAssetsDirectory(Assets.u8string());
			World = std::make_unique<Stage>();
			World->AddBlock({ 0.0f, -1.0f, 0.0f }, { 60.0f, 1.0f, 60.0f });
		}
		void TearDown() override
		{
			World.reset();
			AssetManager::SetAssetsDirectory(m_OldAssets);
			AssetRegistry::Get().Close();
			BackendTest::TearDown();
		}

		void AddHer(const glm::vec3& place, float yaw = 0.0f)
		{
			ASSERT_TRUE(Body.Load(World->Level, place, yaw));
			Body.Wake();
			Mind.Wake(*World, Body);
			Play(0.5f);
		}
		// After every picture, somebody can look. Ends as soon as it returns true, and then so does this.
		bool Play(float seconds, const std::function<bool()>& after = {})
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / Frame)); i < count; ++i)
			{
				Mind.Update(Frame);
				Body.Update(Frame);
				World->Update(Frame);
				if (after && after())
					return true;
			}
			return false;
		}
		// How far she leans, in radians
		float GetTilt() const
		{
			const glm::vec3 up = glm::normalize(glm::vec3(World->Level.ComputeWorldTransform(Body.Walker)[1]));
			return std::acos(std::clamp(up.y, -1.0f, 1.0f));
		}
		float GetGround() const // Below her middle
		{
			const auto hit = World->Physics.Raycast(Body.GetPlace(), Body.GetPlace() - glm::vec3(0.0f, 60.0f, 0.0f), Stage::GroundBit);
			return hit ? hit.Point.y : 0.0f;
		}
		static float Flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

		std::unique_ptr<Stage> World;
		MotherBody Body;
		MotherMind Mind;

	private:
		std::string m_OldAssets = AssetManager::GetAssetsDirectory();
	};

	INSTANTIATE_TEST_SUITE_P(Backends, MatriarchTests, ::testing::Values(RendererAPI::OpenGL), BackendTests::BackendName);

}

// Her body walks on, and her head stays in the air like a bird's.
TEST_P(MatriarchTests, HoldsHerHeadStillWhileSheWalks)
{
	AddHer({ 0.0f, 0.0f, 30.0f });
	Mind.GoTo({ 0.0f, 0.0f, -40.0f });
	Mind.LookAt({ 0.0f, 3.0f, -55.0f });
	Play(4.0f);
	glm::vec3 eyes = Body.GetEyes(), gaze = Body.GetGaze();
	const glm::vec3 from = Body.GetPlace();
	int still = 0, all = 0;
	float moved = 0.0f, turned = 0.0f;
	Play(20.0f, [&] {
		const glm::vec3 now = Body.GetEyes(), looks = Body.GetGaze();
		++all;
		if (!World->Bodies.GetNeck(Body.Head).IsGliding)
		{
			++still;
			moved = std::max(moved, glm::distance(now, eyes));
			turned = std::max(turned, glm::degrees(std::acos(std::clamp(glm::dot(looks, gaze), -1.0f, 1.0f))));
		}
		eyes = now, gaze = looks;
		return false;
	});
	std::printf("Walked %.1f m, her head was still in %d of %d pictures, and moved %.5f m and %.3f degrees at most then\n", Flat(Body.GetPlace(), from), still, all, moved, turned);
	EXPECT_GT(Flat(Body.GetPlace(), from), 20.0f);
	EXPECT_GT(still, all / 2);
	EXPECT_LT(moved, 0.004f);
	EXPECT_LT(turned, 0.2f);
}

// Not the top of her skull, and not her chin: her eyes are close to yours, and look into them.
TEST_P(MatriarchTests, LooksYouInTheEye)
{
	AddHer({ 0.0f, 0.0f, 0.0f });
	Mind.SetMode(MotherMode::Investigate);
	const glm::vec3 you(3.0f, 1.65f, -24.0f);
	const auto check = [&](const char* how) {
		const glm::vec3 eyes = Body.GetEyes(), way = you - eyes;
		const float off = glm::degrees(std::acos(std::clamp(glm::dot(Body.GetGaze(), glm::normalize(way)), -1.0f, 1.0f)));
		const float chin = 2.0f * (Body.GetFace().y - eyes.y) + eyes.y, top = World->Level.GetWorldPosition(Body.Head).y;
		std::printf("%s: %.2f m away, %.2f m high, looks %.2f degrees past you, chin %.2f m and skull %.2f m above the ground\n", how, glm::length(way), eyes.y, off, chin, top);
		EXPECT_LT(off, 2.0f) << how;
		EXPECT_NEAR(glm::length(way), 2.6f, 0.15f) << how;
		EXPECT_GT(std::min(chin, top), 0.2f) << how << ": her head is in the ground";
	};
	ASSERT_TRUE(Play(40.0f, [&] { Mind.LookClosely(you, 2.6f); return Mind.GetCloseTime() > 2.0f; })) << "she never got there";
	check("Upright");
	EXPECT_LT(std::abs(Body.GetEyes().y - you.y), 0.35f);
	ASSERT_TRUE(Play(30.0f, [&] { Mind.LookClosely(you, 2.6f); return Mind.GetCloseTime() > Mind.TurnsAfter + Mind.TurnTime + 1.0f; }));
	check("Upside down");
}

// You, the opening and her eyes are on one line. Then she turns her head upside down, and still looks at you.
TEST_P(MatriarchTests, LooksThroughAWindowWithHerEyes)
{
	const glm::vec3 window(0.0f, 4.9f, 0.0f), you(0.7f, 4.8f, -2.6f);
	const glm::vec2 half(0.55f, 0.75f);
	World->AddBlock({ -5.0f - half.x, 3.5f, 0.0f }, { 5.0f, 3.5f, 0.12f });
	World->AddBlock({ 5.0f + half.x, 3.5f, 0.0f }, { 5.0f, 3.5f, 0.12f });
	World->AddBlock({ 0.0f, (window.y - half.y) * 0.5f, 0.0f }, { half.x, (window.y - half.y) * 0.5f, 0.12f });
	World->AddBlock({ 0.0f, (window.y + half.y + 7.0f) * 0.5f, 0.0f }, { half.x, (7.0f - window.y - half.y) * 0.5f, 0.12f });
	AddHer({ 3.0f, 0.0f, 24.0f });
	Mind.SetMode(MotherMode::Investigate);
	MotherMind::Window at{ window, { 0.0f, 0.0f, 1.0f } };
	Mind.LookInto(at);
	ASSERT_TRUE(Play(40.0f, [&] { return Mind.GetCloseTime() > 0.0f; })) << "she never got there";
	Mind.Follow(you);

	const auto check = [&](const char* how) {
		const glm::vec3 eyes = Body.GetEyes(), way = you - eyes, through = eyes + way * (eyes.z / (eyes.z - you.z));
		const float off = glm::degrees(std::acos(std::clamp(glm::dot(Body.GetGaze(), glm::normalize(way)), -1.0f, 1.0f)));
		std::printf("%s: eyes (%.2f, %.2f, %.2f), through the pane at (%.2f, %.2f), looks %.1f degrees past you\n", how, eyes.x, eyes.y, eyes.z, through.x - window.x, through.y - window.y, off);
		EXPECT_GT(eyes.z, 0.5f) << how << ": her face is in the wall";
		EXPECT_LT(eyes.z, 3.0f) << how;
		EXPECT_LT(std::abs(through.x - window.x), half.x - 0.1f) << how << ": the wall is in her way";
		EXPECT_LT(std::abs(through.y - window.y), half.y - 0.1f) << how << ": the wall is in her way";
		EXPECT_LT(off, 2.0f) << how;
	};
	Play(3.0f);
	check("Upright");
	EXPECT_GT(World->Level.GetWorldPosition(Body.Head).y, Body.GetEyes().y + 0.9f);
	ASSERT_TRUE(Play(30.0f, [&] { return Mind.GetCloseTime() > Mind.TurnsAfter + Mind.TurnTime + 1.5f; }));
	check("Upside down");
	EXPECT_LT(World->Level.GetWorldPosition(Body.Head).y, Body.GetEyes().y - 0.9f);
}

TEST_P(MatriarchTests, WalksOverAHouse)
{
	ASSERT_TRUE(World->House.Load(World->Level, glm::vec3(0.0f)));
	AddHer({ 0.5f, 0.0f, 24.0f });
	Mind.SetMode(MotherMode::Climb);
	const glm::vec3 goal(0.5f, 0.0f, -24.0f);
	float highest = 0.0f, lowest = std::numeric_limits<float>::max(), tilt = 0.0f;
	uint32_t fewest = 100;
	const bool isThere = Play(80.0f, [&] {
		Mind.GoTo(goal);
		const float ground = GetGround();
		highest = std::max(highest, ground);
		lowest = std::min(lowest, Body.GetPlace().y - ground);
		tilt = std::max(tilt, GetTilt());
		fewest = std::min(fewest, World->Creatures.GetState(Body.Walker).Planted);
		return Flat(Body.GetPlace(), goal) < 2.0f;
	});
	std::printf("The roof is %.1f m high. Her middle was never closer than %.2f m to what is below, tilt %.0f degrees, at least %u feet down\n", highest, lowest, glm::degrees(tilt), fewest);
	EXPECT_TRUE(isThere) << "she is at " << Body.GetPlace().z;
	EXPECT_GT(highest, 5.0f) << "she went around it";
	EXPECT_GT(lowest, MotherBody::BellyDepth - 1.4f) << "her belly was in the roof";
	EXPECT_LT(tilt, glm::radians(30.0f));
	EXPECT_GE(fewest, 3u);
}

TEST_P(MatriarchTests, CurlsUpToSleepAndGetsUpAgain)
{
	AddHer({ 0.0f, 0.0f, 0.0f });
	const auto width = [&] { // Of all her feet, from her middle
		float sum = 0.0f;
		for (const Entity& sole : Body.Soles)
			sum += Flat(World->Level.GetWorldPosition(sole), Body.GetPlace());
		return sum / static_cast<float>(Body.Soles.size());
	};
	const float wide = width();
	Mind.SetMode(MotherMode::Rest);
	Mind.Stand();
	Play(18.0f);
	std::printf("Asleep: eyes %.2f open and %.2f m high, her middle %.2f m high, feet %.1f m away (%.1f before)\n", Body.EyesOpen, Body.GetEyes().y, Body.GetPlace().y, width(), wide);
	EXPECT_LT(Body.EyesOpen, 0.1f);
	EXPECT_LT(Body.GetEyes().y, 3.0f);
	EXPECT_GT(Body.GetEyes().y, 0.4f);
	EXPECT_LT(Body.GetPlace().y, 5.8f);
	EXPECT_LT(width(), wide * 0.8f);

	Mind.SetMode(MotherMode::Walk);
	Mind.GoTo({ 0.0f, 0.0f, -30.0f });
	Play(12.0f);
	EXPECT_GT(Body.EyesOpen, 0.9f);
	EXPECT_GT(Body.GetEyes().y, 7.0f);
	EXPECT_LT(Body.GetPlace().z, -6.0f);
}

// Every limb takes hold of a roof, and her body sinks between them. Then she lets go and walks on.
TEST_P(MatriarchTests, HangsBetweenHouses)
{
	for (const float side : { -1.0f, 1.0f })
		for (int i = -2; i <= 2; ++i)
			World->AddBlock({ side * 14.5f, 2.1f + 0.3f * static_cast<float>(i & 1), 9.0f * static_cast<float>(i) }, { 3.4f, 2.1f + 0.3f * static_cast<float>(i & 1), 3.6f });
	AddHer({ 0.0f, 0.0f, 0.0f });
	const auto holding = [&] { return std::count_if(Body.Soles.begin(), Body.Soles.end(), [&](const Entity& sole) { return World->Creatures.IsHolding(sole); }); };
	Mind.SetMode(MotherMode::Birth);
	Mind.Stand();
	float tilt = 0.0f;
	const bool hangs = Play(25.0f, [&] { tilt = std::max(tilt, GetTilt()); return holding() >= 7 && Body.GetPlace().y < 8.6f; });
	std::printf("%d feet hold on, her middle is %.1f m high, tilt %.0f degrees at most\n", static_cast<int>(holding()), Body.GetPlace().y, glm::degrees(tilt));
	EXPECT_TRUE(hangs);
	EXPECT_LT(tilt, glm::radians(20.0f));
	for (const Entity& sole : Body.Soles)
		if (World->Creatures.IsHolding(sole))
			EXPECT_GT(World->Level.GetWorldPosition(sole).y, 3.0f);

	Mind.SetMode(MotherMode::Walk);
	Mind.GoTo({ 0.0f, 0.0f, -40.0f });
	Play(16.0f, [&] { tilt = std::max(tilt, GetTilt()); return false; });
	EXPECT_EQ(holding(), 0);
	EXPECT_GT(Body.GetPlace().y, 10.0f);
	EXPECT_LT(Body.GetPlace().z, -12.0f);
	EXPECT_LT(tilt, glm::radians(20.0f));
}

// Where she is, there is nothing to hold on to. She goes to where there is, and first turns around if that is behind her.
TEST_P(MatriarchTests, LooksForAPlaceToHang)
{
	for (const float side : { -1.0f, 1.0f })
		for (int i = -2; i <= 2; ++i)
			World->AddBlock({ side * 14.5f, 2.1f, -28.0f + 9.0f * static_cast<float>(i) }, { 3.4f, 2.1f, 3.6f });
	const auto holding = [&] { return std::count_if(Body.Soles.begin(), Body.Soles.end(), [&](const Entity& sole) { return World->Creatures.IsHolding(sole); }); };
	for (const float yaw : { 0.0f, 180.0f })
	{
		if (Body)
			World->Level.DestroyEntity(Body.Root);
		Body = MotherBody();
		Mind = MotherMind();
		AddHer({ 0.0f, 0.0f, 4.0f }, glm::radians(yaw));
		float walked = 0.0f;
		const bool hangs = Play(60.0f, [&] {
			Mind.HangUp();
			walked += Frame;
			return holding() == 8 && Body.GetPlace().y < 8.8f;
		});
		std::printf("From %.0f degrees: after %.0f s %d feet hold on at %.1f, and her middle is %.1f m high\n", yaw, walked, static_cast<int>(holding()), Body.GetPlace().z, Body.GetPlace().y);
		EXPECT_TRUE(hangs);
		EXPECT_LT(Body.GetPlace().z, -8.0f) << "there are no houses before that";
		EXPECT_NEAR(Body.GetPlace().x, 0.0f, 1.0f);
	}
}

// Her huge hand lies on the wall beside the window while she looks in.
TEST_P(MatriarchTests, LeansOnAHouseWhileSheLooksIn)
{
	ASSERT_TRUE(World->House.Load(World->Level, glm::vec3(0.0f)));
	AddHer({ 24.0f, 0.0f, -2.0f }, glm::radians(90.0f));
	const auto& windows = World->House.GetWindows();
	int number = -1;
	for (int i = 0; i < static_cast<int>(windows.size()); ++i)
		if (windows[i].Floor == 1 && windows[i].Normal.x > 0.5f && std::abs(windows[i].Middle.z + 2.0f) < 1.0f)
			number = i;
	ASSERT_GE(number, 0);
	MotherMind::Window at{ windows[number].Middle, windows[number].Normal };
	at.Number = number;
	Mind.SetMode(MotherMode::Investigate);
	Mind.LookInto(at);
	EXPECT_TRUE(Play(40.0f, [&] { return Mind.GetCloseTime() > 3.0f && World->Creatures.IsHolding(Body.Soles[0]); }));
	const glm::vec3 hand = World->Level.GetWorldPosition(Body.Soles[0]);
	std::printf("Her hand is at (%.2f, %.2f, %.2f), and the window at (%.2f, %.2f, %.2f)\n", hand.x, hand.y, hand.z, at.Place.x, at.Place.y, at.Place.z);
	EXPECT_NEAR(hand.x, at.Place.x, 0.8f);
	EXPECT_GT(hand.y, 2.0f);
	EXPECT_GT(std::abs(hand.z - at.Place.z), 2.0f) << "it would cover the window";
	Mind.LookAhead();
	Mind.SetMode(MotherMode::Walk);
	Mind.GoTo({ 40.0f, 0.0f, 0.0f });
	Play(8.0f);
	EXPECT_FALSE(World->Creatures.IsHolding(Body.Soles[0]));
}

TEST_P(MatriarchTests, CatchesHerselfWhenSheIsPushed)
{
	AddHer({ 0.0f, 0.0f, 30.0f });
	Mind.GoTo({ 0.0f, 0.0f, -40.0f });
	Play(4.0f);
	World->Push(Body.Walker, { 7.0f, -1.5f, 0.0f });
	float tilt = 0.0f, lowest = std::numeric_limits<float>::max(), aside = 0.0f;
	Play(4.0f, [&] {
		tilt = std::max(tilt, GetTilt());
		lowest = std::min(lowest, Body.GetPlace().y);
		aside = std::max(aside, std::abs(Body.GetPlace().x));
		return false;
	});
	const float before = Body.GetPlace().z;
	Play(3.0f);
	std::printf("Pushed %.1f m aside, tilt %.0f degrees, her middle at least %.1f m high, then %.1f m on\n", aside, glm::degrees(tilt), lowest, before - Body.GetPlace().z);
	EXPECT_GT(aside, 1.0f) << "she didn't feel it at all";
	EXPECT_LT(tilt, glm::radians(30.0f));
	EXPECT_GT(lowest, 6.0f);
	EXPECT_GT(before - Body.GetPlace().z, 2.5f) << "she doesn't walk on";
}

// Everything together: she hears something in a house, looks in through a window, sees you, breaks the glass, feels for
// you with her long hand, and lifts you out to her face. Nobody tells her to.
TEST_P(MatriarchTests, GetsYouOutOfAHouse)
{
	ASSERT_TRUE(World->House.Load(World->Level, glm::vec3(0.0f)));
	AddHer({ 26.0f, 0.0f, 16.0f });
	MotherVoice voice;
	voice.Wake(*World, Body);
	MotherWill will;
	will.Wake(*World, Body, Mind, voice, 3);

	// At one end of the hallway upstairs, 2.3 metres from its window
	MotherWill::You you;
	you.Sight.Head = { 1.9f, 5.1f, -2.0f };
	you.Sight.Chest = { 1.9f, 4.6f, -2.0f };
	you.Sight.Feet = { 1.9f, 3.65f, -2.0f };
	you.Sight.Darkness = 0.7f;
	you.IsInside = World->IsInside(you.Sight.Head);
	ASSERT_TRUE(you.IsInside);
	int number = -1;
	const auto& windows = World->House.GetWindows();
	for (int i = 0; i < static_cast<int>(windows.size()); ++i)
		if (windows[i].Floor == 1 && windows[i].Normal.x > 0.5f && (number < 0 || glm::distance(windows[i].Middle, you.Sight.Head) < glm::distance(windows[number].Middle, you.Sight.Head)))
			number = i;
	ASSERT_GE(number, 0);
	will.FindWindow = [&](const glm::vec3&) {
		MotherMind::Window at{ windows[number].Middle, windows[number].Normal };
		at.Number = number;
		return std::optional(at);
	};
	will.ComeTo(you.Sight.Feet);

	std::vector<MotherWish> story;
	float time = 0.0f;
	const auto live = [&] {
		time += Frame;
		if (will.HasYou())
		{
			you.Sight.Head = will.GetHold();
			you.IsInside = World->IsInside(you.Sight.Head);
		}
		will.Update(Frame, you);
		if (story.empty() || story.back() != will.GetWish())
		{
			story.push_back(will.GetWish());
			std::printf("%5.1f s: she %s\n", time, GetName(will.GetWish()));
		}
		return will.GetWish() == MotherWish::Soothes;
	};
	EXPECT_TRUE(Play(120.0f, live));
	EXPECT_TRUE(windows[number].IsBroken);
	const auto comes = [&](MotherWish wish) { return std::find(story.begin(), story.end(), wish) - story.begin(); };
	EXPECT_LT(comes(MotherWish::Peers), comes(MotherWish::Reaches));
	EXPECT_LT(comes(MotherWish::Reaches), comes(MotherWish::Takes));
	Play(2.0f, live);
	const glm::vec3 held = will.GetHold(), way = held - Body.GetEyes();
	std::printf("She holds you %.1f m high, %.1f m from her eyes, and looks %.0f degrees past you\n", held.y, glm::length(way), glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(way), Body.GetGaze()), -1.0f, 1.0f))));
	EXPECT_GT(held.y, 6.0f);
	EXPECT_LT(glm::length(way), 4.0f);
	EXPECT_GT(glm::dot(glm::normalize(way), Body.GetGaze()), 0.99f);
}

// With shut eyes she sees nothing. But she has good ears.
TEST_P(MatriarchTests, HerTwinOnlyHasHerMuscles)
{
	ASSERT_TRUE(Body.Load(World->Level, { 0.0f, 0.0f, 30.0f }));
	Body.WakeWithMuscles();
	ASSERT_TRUE(Body.HasMuscles());
	Mind.Wake(*World, Body);
	Mind.Stand();
	Play(3.0f);
	EXPECT_EQ(World->Creatures.GetState(Body.Walker).Planted, 8u);
	EXPECT_TRUE(World->Creatures.GetState(Body.Walker).HasBrain); // The demo finds it, and it fits.
	Mind.SpeedShare = 1.4f / 1.8f;
	Mind.GoTo({ 0.0f, 0.0f, -50.0f });
	Play(6.0f); // Until she is on her way
	const glm::vec3 from = Body.GetPlace();
	float tilt = 0.0f, low = from.y, high = from.y;
	Play(15.0f, [&] {
		tilt = std::max(tilt, GetTilt());
		low = std::min(low, Body.GetPlace().y);
		high = std::max(high, Body.GetPlace().y);
		return false;
	});
	const glm::vec3 way = Body.GetPlace() - from;
	std::printf("Her twin walks %.2f m/s, leans by up to %.1f degrees, %.2f to %.2f m high\n", -way.z / 15.0f, glm::degrees(tilt), low, high);
	EXPECT_NEAR(-way.z / 15.0f, 1.4f, 0.2f);
	EXPECT_LT(std::abs(way.x), 1.0f);
	EXPECT_LT(tilt, glm::radians(6.0f));
	EXPECT_LT(high - low, 0.6f);
}

// Twenty tons get up slowly. The springs in her feet used to throw her 30 m into the air, because her muscles took over on the way up.
TEST_P(MatriarchTests, HerTwinGetsUpAgain)
{
	ASSERT_TRUE(Body.Load(World->Level, { 0.0f, 0.0f, 12.0f }));
	Body.WakeWithMuscles();
	Body.Walker.GetComponent<MuscleComponent>().BrainID = AssetID(); // Or she wouldn't fall.
	Mind.Wake(*World, Body);
	Mind.SpeedShare = 1.4f / 1.8f;
	const auto walk = [&] { Mind.GoTo({ 0.0f, 0.0f, Body.GetPlace().z - 25.0f }); return false; };
	Play(6.0f, walk);
	World->Push(Body.Walker, { -8.0f, 0.0f, 0.0f });
	float tilt = 0.0f, low = 99.0f, high = 0.0f;
	Play(25.0f, [&] {
		walk();
		tilt = std::max(tilt, GetTilt());
		low = std::min(low, Body.GetPlace().y);
		high = std::max(high, Body.GetPlace().y);
		return false;
	});
	const float z = Body.GetPlace().z;
	Play(4.0f, walk);
	std::printf("She fell to %.1f m, was never higher than %.1f m, and walks on with %.2f m/s, %.1f m high\n", low, high, (z - Body.GetPlace().z) / 4.0f, Body.GetPlace().y);
	EXPECT_GT(tilt, glm::radians(80.0f)); // Otherwise this says nothing.
	EXPECT_LT(low, 4.0f);
	EXPECT_LT(high, 15.0f);
	EXPECT_LT(GetTilt(), glm::radians(6.0f));
	EXPECT_NEAR(Body.GetPlace().y, 10.9f, 0.5f);
	EXPECT_NEAR((z - Body.GetPlace().z) / 4.0f, 1.4f, 0.3f);
}

// Her twin's brain practises with a skeleton in a file of its own. If the model or her settings change, that has to be written
// again (BROOD_SAVE_LEGS), and she has to practise again.
TEST_P(MatriarchTests, TheSkeletonForSchoolIsHers)
{
	ASSERT_TRUE(Body.Load(World->Level, glm::vec3(0.0f)));
	Body.WakeWithMuscles();
	const auto file = std::filesystem::temp_directory_path() / "pillar_mother_legs.prefab.json";
	ASSERT_TRUE(Body.SaveLegs(file.string()));
	Scene hers("Hers"), learned("In school");
	const Entity now = PrefabSerializer(&hers).DeserializeFromFile(file.string());
	const Entity then = PrefabSerializer(&learned).DeserializeFromFile((Assets / "models/Mother/MotherLegs.prefab.json").string());
	std::filesystem::remove(file);
	ASSERT_TRUE(now && then);
	const auto &walks = now.GetComponent<CreatureComponent>(), &walked = then.GetComponent<CreatureComponent>();
	EXPECT_FLOAT_EQ(walks.Height, walked.Height);
	EXPECT_FLOAT_EQ(walks.StepTime, walked.StepTime);
	EXPECT_FLOAT_EQ(walks.StepHeight, walked.StepHeight);
	EXPECT_FLOAT_EQ(walks.MaxSpeed, walked.MaxSpeed);
	EXPECT_FLOAT_EQ(walks.Heft, walked.Heft);
	EXPECT_TRUE(now.GetComponent<Rigidbody3DComponent>() == then.GetComponent<Rigidbody3DComponent>());
	EXPECT_TRUE(now.GetComponent<Collider3DComponent>() == then.GetComponent<Collider3DComponent>());
	int parts = 0, feet = 0;
	const std::function<void(Entity, Entity)> compare = [&](Entity a, Entity b) {
		const auto as = a.GetChildren(), bs = b.GetChildren();
		ASSERT_EQ(as.size(), bs.size()) << a.GetComponent<TagComponent>().Tag;
		for (size_t i = 0; i < as.size(); ++i)
		{
			Entity part = as[i], same = bs[i];
			ASSERT_EQ(part.GetComponent<TagComponent>().Tag, same.GetComponent<TagComponent>().Tag);
			const auto &here = part.GetComponent<TransformComponent>(), &there = same.GetComponent<TransformComponent>();
			EXPECT_LT(glm::distance(here.Position, there.Position), 0.01f) << part.GetComponent<TagComponent>().Tag;
			EXPECT_GT(std::abs(glm::dot(here.Rotation, there.Rotation)), 0.99999f) << part.GetComponent<TagComponent>().Tag;
			++parts;
			if (part.HasComponent<LegComponent>())
			{
				ASSERT_TRUE(same.HasComponent<LegComponent>());
				const auto &leg = part.GetComponent<LegComponent>(), &older = same.GetComponent<LegComponent>();
				EXPECT_EQ(leg.Parts, older.Parts);
				EXPECT_EQ(leg.FootParts, older.FootParts);
				EXPECT_FLOAT_EQ(leg.Share, older.Share);
				EXPECT_FLOAT_EQ(leg.Thickness, older.Thickness);
				EXPECT_FLOAT_EQ(leg.StepTime, older.StepTime);
				EXPECT_FLOAT_EQ(leg.StepHeight, older.StepHeight);
				++feet;
			}
			compare(part, same);
		}
	};
	compare(now, then);
	EXPECT_EQ(feet, 8);
	EXPECT_GT(parts, 30);
}

TEST_P(MatriarchTests, OnlyHearsWhileSheSleeps)
{
	AddHer({ 0.0f, 0.0f, 0.0f });
	MotherVoice voice;
	voice.Wake(*World, Body);
	MotherWill will;
	will.Wake(*World, Body, Mind, voice, 3);
	MotherWill::Stop roof;
	roof.Place = Body.GetPlace();
	roof.Seconds = 1000.0f;
	roof.Rests = true;
	will.SetRound({ roof });

	MotherWill::You you;
	const auto stand = [&](const glm::vec3& place) {
		you.Sight.Feet = place;
		you.Sight.Chest = place + glm::vec3(0.0f, 1.1f, 0.0f);
		you.Sight.Head = place + glm::vec3(0.0f, 1.65f, 0.0f);
	};
	stand({ 0.0f, 0.0f, 58.0f }); // Behind her
	Play(20.0f, [&] { will.Update(Frame, you); return false; });
	ASSERT_LT(Body.EyesOpen, 0.1f);
	const glm::vec3 gaze = Body.GetGaze(), ahead = glm::normalize(glm::vec3(gaze.x, 0.0f, gaze.z));
	stand(glm::vec3(Body.GetEyes().x, 0.0f, Body.GetEyes().z) + ahead * 12.0f);
	Play(6.0f, [&] { will.Update(Frame, you); return false; });
	EXPECT_EQ(will.GetWish(), MotherWish::Strolls) << "she " << GetName(will.GetWish());
	EXPECT_LT(will.GetSenses().GetCertainty(), 0.05f);

	World->MakeNoise(you.Sight.Feet, 40.0f, Noise::Kind::Thing);
	EXPECT_TRUE(Play(12.0f, [&] { will.Update(Frame, you); return will.GetWish() == MotherWish::Hunts || will.GetWish() == MotherWish::Notices; })) << "she " << GetName(will.GetWish());
	Play(3.0f, [&] { will.Update(Frame, you); return false; });
	EXPECT_GT(Body.EyesOpen, 0.8f);
}
