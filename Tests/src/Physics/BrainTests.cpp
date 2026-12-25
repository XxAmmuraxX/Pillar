#include "Pillar/Brains/Brain.h"
#include "Pillar/Brains/BrainMath.h"
#include "Pillar/Brains/BrainTrainer.h"
#include "Pillar/Assets/AssetRegistry.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <random>

namespace Pillar {

	// Looks at the parts of the trainer that nobody else needs
	struct BrainTrainerCheck
	{
		// The slopes that the trainer works out, compared to nudging each weight a little and looking what happens
		static float GetWorstMistake()
		{
			constexpr size_t Rows = 5;
			Brain brain({ 6, 9, 7, 4 }, 3);
			std::mt19937 random(8);
			std::normal_distribution<float> some(0.0f, 1.0f);
			std::vector<float> in(Rows * 6), wanted(Rows * 4);
			for (auto* values : { &in, &wanted })
				for (float& value : *values)
					value = some(random);

			// Half the square of how far off it is
			BrainTrainer::Scratch scratch;
			const auto off = [&]
			{
				const float* out = BrainTrainer::Forward(brain, in.data(), Rows, scratch);
				double sum = 0.0;
				for (size_t i = 0; i < wanted.size(); ++i)
					sum += 0.5 * double(out[i] - wanted[i]) * (out[i] - wanted[i]);
				return sum;
			};
			off();
			for (size_t i = 0; i < wanted.size(); ++i)
				scratch.Mistakes.back()[i] = scratch.Values.back()[i] - wanted[i];
			BrainTrainer::Slopes slopes(brain);
			BrainTrainer::Backward(brain, Rows, scratch, slopes);

			float worst = 0.0f;
			for (size_t layer = 0; layer < brain.m_Weights.size(); ++layer)
				for (const bool isBias : { false, true })
				{
					auto& values = isBias ? brain.m_Weights[layer].Biases : brain.m_Weights[layer].Weights;
					const auto& worked = isBias ? slopes.Sums[layer].Biases : slopes.Sums[layer].Weights;
					for (size_t i = 0; i < values.size(); ++i)
					{
						const float before = values[i];
						values[i] = before + 0.01f;
						const double more = off();
						values[i] = before - 0.01f;
						const double less = off();
						values[i] = before;
						worst = std::max(worst, std::abs(static_cast<float>((more - less) / 0.02) - worked[i]));
					}
				}
			return worst;
		}
	};

}

using namespace Pillar;

namespace {

	std::vector<float> SomeNumbers(size_t count, uint32_t seed)
	{
		std::mt19937 random(seed);
		std::normal_distribution<float> some(0.0f, 1.0f);
		std::vector<float> numbers(count);
		for (float& number : numbers)
			number = some(random);
		return numbers;
	}

	// The quick sums have to give what the simple ones do, with and without AVX2 and for sizes that don't divide evenly.
	TEST(BrainMathTests, QuickSumsAreRight)
	{
		for (const BrainMath::Functions* math : { &BrainMath::GetForEveryProcessor(), BrainMath::GetAvx2() })
		{
			if (!math)
				continue;
			SCOPED_TRACE(math->Name);
			constexpr size_t Rows = 7, Inputs = 13, Outputs = 21;
			const auto in = SomeNumbers(Rows * Inputs, 1), weights = SomeNumbers(Inputs * Outputs, 2), biases = SomeNumbers(Outputs, 3), mistakes = SomeNumbers(Rows * Outputs, 4);
			std::vector<float> out(Rows * Outputs), before(Rows * Inputs), weightSums(Inputs * Outputs, 1.0f), biasSums(Outputs, 1.0f);
			math->Forward(in.data(), Rows, Inputs, weights.data(), biases.data(), Outputs, out.data());
			math->Backward(mistakes.data(), Rows, Inputs, weights.data(), Outputs, before.data());
			math->Gather(in.data(), mistakes.data(), Rows, Inputs, Outputs, weightSums.data(), biasSums.data());
			for (size_t row = 0; row < Rows; ++row)
			{
				for (size_t j = 0; j < Outputs; ++j)
				{
					double sum = biases[j];
					for (size_t i = 0; i < Inputs; ++i)
						sum += double(in[row * Inputs + i]) * weights[i * Outputs + j];
					EXPECT_NEAR(out[row * Outputs + j], sum, 1e-4);
				}
				for (size_t i = 0; i < Inputs; ++i)
				{
					double sum = 0.0;
					for (size_t j = 0; j < Outputs; ++j)
						sum += double(mistakes[row * Outputs + j]) * weights[i * Outputs + j];
					EXPECT_NEAR(before[row * Inputs + i], sum, 1e-4);
				}
			}
			for (size_t j = 0; j < Outputs; ++j)
			{
				double biasSum = 1.0;
				for (size_t row = 0; row < Rows; ++row)
					biasSum += mistakes[row * Outputs + j];
				EXPECT_NEAR(biasSums[j], biasSum, 1e-4);
				for (size_t i = 0; i < Inputs; ++i)
				{
					double sum = 1.0;
					for (size_t row = 0; row < Rows; ++row)
						sum += double(in[row * Inputs + i]) * mistakes[row * Outputs + j];
					EXPECT_NEAR(weightSums[i * Outputs + j], sum, 1e-4);
				}
			}
			std::vector<float> squashed{ -3.0f, -1.0f, 0.0f, 1.0f, 3.0f };
			math->Squash(squashed.data(), squashed.size());
			EXPECT_EQ(squashed, (std::vector<float>{ -0.75f, -0.5f, 0.0f, 0.5f, 0.75f }));

			// The first step of Adam always has the same length, however steep it is.
			std::vector<float> values(9, 1.0f), slopes(9, 0.02f), first(9), second(9);
			slopes[4] = -50.0f;
			math->Step(values.data(), slopes.data(), first.data(), second.data(), values.size(), 0.1f, 10.0f, 1000.0f);
			for (size_t i = 0; i < values.size(); ++i)
				EXPECT_NEAR(values[i], i == 4 ? 1.1f : 0.9f, 1e-3f);
		}
	}

	TEST(BrainTests, KnowsWhichWayEachWeightShouldGo)
	{
		EXPECT_LT(BrainTrainerCheck::GetWorstMistake(), 0.01f);
	}

	TEST(BrainTests, SurvivesSavingAndLoading)
	{
		Brain brain({ 5, 32, 16, 3 }, 7);
		brain.Purpose = "spider, 6 legs";
		EXPECT_EQ(brain.GetWeightCount(), 5 * 32 + 32 + 32 * 16 + 16 + 16 * 3 + 3);
		const auto file = std::filesystem::temp_directory_path() / "pillar_test.brain";
		ASSERT_TRUE(brain.Save(file));
		const auto loaded = Brain::Load(file);
		std::filesystem::remove(file);
		ASSERT_NE(loaded, nullptr);
		EXPECT_EQ(loaded->Purpose, brain.Purpose);
		EXPECT_EQ(loaded->GetLayers(), brain.GetLayers());
		const auto in = SomeNumbers(5, 4);
		float a[3], b[3];
		brain.Think(in.data(), a);
		loaded->Think(in.data(), b);
		for (int i = 0; i < 3; ++i)
			EXPECT_FLOAT_EQ(a[i], b[i]);
	}

	// A file from the internet or a half-written one must not crash anything.
	TEST(BrainTests, RefusesDamagedFiles)
	{
		const std::vector<uint8_t> good = Brain({ 3, 4, 2 }, 1).ToBytes();
		ASSERT_NE(Brain::FromBytes(good), nullptr);
		for (size_t size = 0; size < good.size(); ++size)
			EXPECT_EQ(Brain::FromBytes({ good.begin(), good.begin() + size }), nullptr);
		auto longer = good;
		longer.push_back(0);
		EXPECT_EQ(Brain::FromBytes(longer), nullptr);
		for (size_t i = 0; i < 40; ++i) // The marks and the sizes at the beginning
			for (const uint8_t wrong : { uint8_t(0xFF), uint8_t(0x7F), uint8_t(good[i] + 1) })
			{
				auto damaged = good;
				damaged[i] = wrong;
				Brain::FromBytes(damaged);
			}
		auto endless = good;
		const float infinite = INFINITY;
		std::memcpy(endless.data() + endless.size() - sizeof(float), &infinite, sizeof(float));
		EXPECT_EQ(Brain::FromBytes(endless), nullptr);
		EXPECT_EQ(Brain::Load("does not exist.brain"), nullptr);
	}

	// Many small carts with a pole on top that has to be kept upright by pushing the cart. Whoever only looks at
	// the reward of the next turn can't do it.
	struct Poles
	{
		static constexpr uint32_t Count = 256;
		float At[Count][4]{};
		uint32_t Age[Count]{};
		std::mt19937 Random{ 5 };

		void Restart(uint32_t i)
		{
			std::uniform_real_distribution<float> start(-0.05f, 0.05f);
			for (float& value : At[i])
				value = start(Random);
			Age[i] = 0;
		}
		// Returns whether it fell
		bool Move(uint32_t i, float push)
		{
			auto& [x, speed, angle, turning] = At[i];
			const float force = std::clamp(push, -1.0f, 1.0f) * 10.0f, c = std::cos(angle), s = std::sin(angle);
			const float part = (force + 0.05f * turning * turning * s) / 1.1f;
			const float faster = (9.8f * s - c * part) / (0.5f * (4.0f / 3.0f - 0.1f * c * c / 1.1f));
			speed += 0.02f * (part - 0.05f * faster * c / 1.1f);
			x += 0.02f * speed;
			turning += 0.02f * faster;
			angle += 0.02f * turning;
			++Age[i];
			return std::abs(x) > 2.4f || std::abs(angle) > 0.21f;
		}
	};

	std::vector<uint8_t> LearnToBalance(uint32_t lessons, const Brain* from = nullptr)
	{
		Poles poles;
		for (uint32_t i = 0; i < Poles::Count; ++i)
			poles.Restart(i);
		TrainingSettings settings;
		settings.HiddenLayers = { 32, 32 };
		settings.Foresight = 0.99f; // Falling takes a while.
		settings.FirstNoise = 0.6f;
		settings.LeastNoise = 0.12f;
		BrainTrainer trainer(4, 1, Poles::Count, settings, 11);
		if (from)
			EXPECT_TRUE(trainer.StartFrom(*from));
		std::vector<float> moves(Poles::Count), rewards(Poles::Count, 1.0f);
		std::vector<uint8_t> ended(Poles::Count), stopped(Poles::Count);
		while (trainer.GetProgress().Lessons < lessons)
		{
			trainer.Choose(&poles.At[0][0], moves.data());
			for (uint32_t i = 0; i < Poles::Count; ++i)
			{
				ended[i] = poles.Move(i, moves[i]);
				stopped[i] = poles.Age[i] >= 500;
				if (ended[i] || stopped[i])
					poles.Restart(i);
			}
			trainer.Reward(rewards.data(), ended.data(), stopped.data());
			if (trainer.IsLessonFull())
				trainer.Learn(&poles.At[0][0]);
		}
		return trainer.GetBrain().ToBytes();
	}

	uint32_t TurnsUntilItFalls(const std::vector<uint8_t>& bytes)
	{
		const auto brain = Brain::FromBytes(bytes);
		Poles poles;
		uint32_t turns = 0;
		for (uint32_t i = 0; i < 20; ++i)
		{
			poles.Restart(i);
			float push;
			do
				brain->Think(poles.At[i], &push);
			while (!poles.Move(i, push) && poles.Age[i] < 1000);
			turns += poles.Age[i];
		}
		return turns / 20;
	}

	TEST(BrainTests, LearnsToBalanceAPole)
	{
		EXPECT_LT(TurnsUntilItFalls(LearnToBalance(0)), 200u);
		EXPECT_GT(TurnsUntilItFalls(LearnToBalance(40)), 900u);
	}

	// Whatever the trainer still has to find out must not cost a brain what it knows.
	TEST(BrainTests, ForgetsNothingWhenItGoesOn)
	{
		const std::vector<uint8_t> older = LearnToBalance(40);
		const auto brain = Brain::FromBytes(older);
		const uint32_t settling = TrainingSettings().Settling;
		ASSERT_GT(settling, 0u);
		EXPECT_EQ(LearnToBalance(settling, brain.get()), older) << "it only looks on at first";
		for (const uint32_t more : { 1u, 5u, 20u })
		{
			const std::vector<uint8_t> newer = LearnToBalance(settling + more, brain.get());
			EXPECT_NE(newer, older);
			EXPECT_GT(TurnsUntilItFalls(newer), 900u) << more;
		}
	}

	// So that a training that went well can be repeated. Threads finish in any order.
	TEST(BrainTests, LearnsTheSameEveryTime)
	{
		EXPECT_EQ(LearnToBalance(3), LearnToBalance(3));
	}

	// It only ever sees one side of the task. Its mirror image tells it about the other one, whether it learns from
	// both of them each time, or from one of the two by chance.
	class BrainMirrorTests : public ::testing::TestWithParam<bool> {};
	INSTANTIATE_TEST_SUITE_P(Ways, BrainMirrorTests, ::testing::Bool());

	TEST_P(BrainMirrorTests, LearnsTheOtherSideFromItsMirrorImage)
	{
		TrainingSettings settings;
		settings.HiddenLayers = { 32 };
		settings.MirrorsAll = GetParam();
		BrainTrainer trainer(2, 1, 64, settings, 3);
		trainer.UseMirror({ { 0, 1 }, { 0 }, { -1.0f, 1.0f }, { -1.0f } }); // Left becomes right, and the second number stays.
		std::mt19937 random(5);
		std::uniform_real_distribution<float> some(0.2f, 1.0f);
		std::vector<float> seen(128), moves(64), rewards(64);
		const std::vector<uint8_t> ended(64, 1), stopped(64, 0);
		const auto look = [&] { for (float& number : seen) number = some(random); };
		look();
		while (trainer.GetProgress().Lessons < 150)
		{
			trainer.Choose(seen.data(), moves.data());
			for (int i = 0; i < 64; ++i)
				rewards[i] = 1.0f - std::pow(moves[i] - seen[i * 2], 2.0f);
			look();
			trainer.Reward(rewards.data(), ended.data(), stopped.data());
			if (trainer.IsLessonFull())
				trainer.Learn(seen.data());
		}
		for (const float side : { -1.0f, 1.0f })
			for (const float place : { 0.3f, 0.6f, 0.9f })
			{
				const float in[] = { side * place, 0.5f };
				float out = 0.0f;
				trainer.GetBrain().Think(in, &out);
				EXPECT_NEAR(out, side * place, 0.2f);
			}
	}

	// A brain in the project folder, as games and the editor use it
	TEST(BrainTests, IsAnAssetLikeAnyOther)
	{
		const auto folder = std::filesystem::temp_directory_path() / "pillar_brain_assets";
		std::filesystem::remove_all(folder);
		std::filesystem::create_directories(folder / "brains");
		Brain brain({ 3, 8, 2 }, 9);
		brain.Purpose = "a test";
		ASSERT_TRUE(brain.Save(folder / "brains" / "Boss.brain"));
		AssetRegistry& assets = AssetRegistry::Get();
		assets.Close();
		ASSERT_TRUE(assets.Open(folder));
		assets.AssignMissingIDs();
		const AssetID id = assets.FindByPath(folder / "brains" / "Boss.brain");
		EXPECT_EQ(assets.GetType(id), AssetType::Brain);
		const auto loaded = assets.GetBrain(id);
		EXPECT_TRUE(loaded && loaded->Purpose == "a test");
		EXPECT_EQ(assets.GetBrain(id), loaded); // Read once
		EXPECT_EQ(assets.GetBrain(AssetID()), nullptr);
		assets.Close();
		std::filesystem::remove_all(folder);
	}

	TEST(BrainTests, GoesOnFromAnOlderBrain)
	{
		TrainingSettings settings;
		settings.HiddenLayers = { 8 };
		BrainTrainer trainer(3, 2, 4, settings);
		const Brain older({ 3, 8, 2 }, 99);
		ASSERT_TRUE(trainer.StartFrom(older));
		EXPECT_EQ(trainer.GetBrain().ToBytes(), older.ToBytes());
		EXPECT_FALSE(trainer.StartFrom(Brain({ 3, 9, 2 }, 1)));
	}

}
