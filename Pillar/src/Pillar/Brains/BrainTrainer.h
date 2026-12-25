#pragma once

#include "Brain.h"
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace Pillar {

	struct TrainingSettings
	{
		std::vector<uint32_t> HiddenLayers{ 128, 128 };
		uint32_t TurnsPerLesson = 24; // How much of its life each pupil lives before everyone learns from it
		uint32_t Rounds = 5;          // How often a lesson is gone through
		uint32_t Portions = 4;        // Into how many parts it is split each time
		// With a mirror: learn from every experience twice each round, as it was and mirrored. Off: one of the
		// two, by chance. That is half the work, and better where new experiences are cheap.
		bool MirrorsAll = true;
		float Foresight = 0.97f;      // How much a reward counts that comes one turn later
		float Trust = 0.95f;          // How much what really happened counts, compared to what was expected
		float MostChange = 0.2f;      // A lesson may only make a move this much more or less likely.
		float Curiosity = 0.001f;     // Reward for trying different things. Too much, and it never calms down.
		float FirstNoise = 0.3f, LeastNoise = 0.08f; // How wild it tries things at first, and at the least
		float Rate = 0.001f;          // How big the steps are at first. They adjust themselves.
		float WantedShift = 0.03f;    // How much its behaviour should change per lesson
		// The trainer has a second brain that says how good things look. After StartFrom that one knows nothing yet, and
		// bad advice can ruin a good brain within a few lessons. So at first, for this many lessons, only it learns.
		uint32_t Settling = 10;
	};

	// How to turn what somebody sees and does into what their mirror image would see and do: each number comes
	// from the one with this place in the list, times 1 or -1.
	struct BrainMirror
	{
		std::vector<uint32_t> InputFrom, OutputFrom;
		std::vector<float> InputSign, OutputSign;
		bool IsEmpty() const { return InputFrom.empty(); }
	};

	// Teaches a brain by reward. The method is called PPO: try things, see what went better than expected,
	// and do a little more of that.
	//
	//   while (...)
	//   {
	//       trainer.Choose(seen, moves);           // For all pupils at once
	//       ... let them move ...
	//       trainer.Reward(rewards, ended, stopped);
	//       if (trainer.IsLessonFull())
	//           trainer.Learn(seen);               // What they see now
	//   }
	class PIL_API BrainTrainer
	{
	public:
		BrainTrainer(uint32_t inputs, uint32_t outputs, uint32_t pupils, const TrainingSettings& settings = {}, uint32_t seed = 1);

		// Goes on from what this brain knows already.
		bool StartFrom(const Brain& brain);

		// For bodies whose left side is like the right one. Every experience then counts twice, once as it was
		// and once mirrored, so it learns faster and doesn't limp to one side.
		void UseMirror(const BrainMirror& mirror) { m_Mirror = mirror; }

		void Choose(const float* seen, float* moves);
		// Ended: it failed, and nothing comes after that. Stopped: only the time was up, so it would have gone on.
		void Reward(const float* rewards, const uint8_t* ended, const uint8_t* stopped);
		bool IsLessonFull() const { return m_Turn == m_Settings.TurnsPerLesson; }
		void Learn(const float* seen);

		const Brain& GetBrain() const { return m_Actor; }

		struct Progress
		{
			uint32_t Lessons = 0;
			uint64_t Turns = 0;       // Of all pupils together
			float Reward = 0.0f;      // Per turn, in the last lesson
			float Noise = 0.0f;       // How wild it still tries things
			float Shift = 0.0f;       // How much its behaviour changed in the last lesson
			float Surprise = 0.0f;    // How far off its expectations were
			float Rate = 0.0f;
		};
		const Progress& GetProgress() const { return m_Progress; }

	private:
		friend struct BrainTrainerCheck; // In the tests

		// What each number in a brain should change by, and what Adam remembers about it
		struct Slopes
		{
			std::vector<Brain::Layer> Sums;
			explicit Slopes(const Brain& brain);
			void Clear();
			void Add(const Slopes& other);
			float GetSquare() const;
			void Scale(float factor);
		};
		struct Memory
		{
			Slopes First, Second;
			explicit Memory(const Brain& brain) : First(brain), Second(brain) {}
		};
		// All layers for some rows, with room for going back through them
		struct Scratch
		{
			std::vector<std::vector<float>> Values, Mistakes;
			void Prepare(const Brain& brain, size_t rows);
		};

		static const float* Forward(const Brain& brain, const float* in, size_t rows, Scratch& scratch);
		static void Backward(const Brain& brain, size_t rows, Scratch& scratch, Slopes& slopes); // The mistakes of the last layer are filled in.
		static void Step(Brain& brain, const Slopes& slopes, Memory& memory, uint64_t number, float rate);
		void Watch(const float* seen);
		void Normalise(const float* seen, size_t rows, float* out) const;

		TrainingSettings m_Settings;
		BrainMirror m_Mirror;
		uint32_t m_Inputs, m_Outputs, m_Pupils;
		std::mt19937 m_Random;
		Brain m_Actor, m_Critic; // One does things, the other says how good that will turn out.
		Memory m_ActorMemory, m_CriticMemory;
		std::vector<float> m_Noise, m_NoiseFirst, m_NoiseSecond; // As logarithms, one for each output
		uint64_t m_Steps = 0, m_CriticSteps = 0;
		uint32_t m_Settles = 0; // Lessons that are left until the brain itself learns
		float m_Rate;

		// What the inputs are like, over all turns so far
		std::vector<double> m_Mean, m_Variance;
		double m_Seen = 0.0;
		bool m_IsFixed = false;

		// The lesson. For every turn, all pupils one after the other
		uint32_t m_Turn = 0;
		std::vector<float> m_In, m_Moves, m_Middles, m_Rewards, m_Values, m_Chances;
		std::vector<uint8_t> m_Ended;
		Progress m_Progress;
	};

} // namespace Pillar
