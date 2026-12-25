#include "BrainTrainer.h"
#include "BrainMath.h"
#include "Pillar/Assets/ParallelFor.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace Pillar {

	namespace {

		constexpr size_t RowsPerPiece = 256; // What one thread does at a time
		constexpr float HalfLogTwoPi = 0.91893853f;
		constexpr double LeastVariance = 1e-4; // So that an input that never changes doesn't blow up

		std::vector<uint32_t> LayersOf(uint32_t inputs, const std::vector<uint32_t>& hidden, uint32_t outputs)
		{
			std::vector<uint32_t> layers{ inputs };
			layers.insert(layers.end(), hidden.begin(), hidden.end());
			layers.push_back(outputs);
			return layers;
		}

	}

	// ------------------------------------------------------------------
	// Going through a brain forwards and backwards

	BrainTrainer::Slopes::Slopes(const Brain& brain)
	{
		for (const Brain::Layer& layer : brain.m_Weights)
			Sums.push_back({ std::vector<float>(layer.Weights.size()), std::vector<float>(layer.Biases.size()) });
	}

	void BrainTrainer::Slopes::Clear()
	{
		for (Brain::Layer& layer : Sums)
		{
			std::fill(layer.Weights.begin(), layer.Weights.end(), 0.0f);
			std::fill(layer.Biases.begin(), layer.Biases.end(), 0.0f);
		}
	}

	void BrainTrainer::Slopes::Add(const Slopes& other)
	{
		for (size_t i = 0; i < Sums.size(); ++i)
		{
			std::transform(Sums[i].Weights.begin(), Sums[i].Weights.end(), other.Sums[i].Weights.begin(), Sums[i].Weights.begin(), std::plus<float>());
			std::transform(Sums[i].Biases.begin(), Sums[i].Biases.end(), other.Sums[i].Biases.begin(), Sums[i].Biases.begin(), std::plus<float>());
		}
	}

	float BrainTrainer::Slopes::GetSquare() const
	{
		float square = 0.0f;
		for (const Brain::Layer& layer : Sums)
			for (const auto* values : { &layer.Weights, &layer.Biases })
				square += std::inner_product(values->begin(), values->end(), values->begin(), 0.0f);
		return square;
	}

	void BrainTrainer::Slopes::Scale(float factor)
	{
		for (Brain::Layer& layer : Sums)
			for (auto* values : { &layer.Weights, &layer.Biases })
				for (float& value : *values)
					value *= factor;
	}

	void BrainTrainer::Scratch::Prepare(const Brain& brain, size_t rows)
	{
		Values.resize(brain.m_Layers.size());
		Mistakes.resize(brain.m_Layers.size());
		for (size_t i = 0; i < brain.m_Layers.size(); ++i)
		{
			Values[i].resize(rows * brain.m_Layers[i]);
			Mistakes[i].resize(rows * brain.m_Layers[i]);
		}
	}

	const float* BrainTrainer::Forward(const Brain& brain, const float* in, size_t rows, Scratch& scratch)
	{
		const BrainMath::Functions& math = BrainMath::Get();
		scratch.Prepare(brain, rows);
		std::copy(in, in + rows * brain.m_Layers.front(), scratch.Values[0].begin());
		for (size_t i = 0; i < brain.m_Weights.size(); ++i)
		{
			math.Forward(scratch.Values[i].data(), rows, brain.m_Layers[i], brain.m_Weights[i].Weights.data(), brain.m_Weights[i].Biases.data(), brain.m_Layers[i + 1], scratch.Values[i + 1].data());
			if (i + 1 < brain.m_Weights.size())
				math.Squash(scratch.Values[i + 1].data(), rows * brain.m_Layers[i + 1]);
		}
		return scratch.Values.back().data();
	}

	void BrainTrainer::Backward(const Brain& brain, size_t rows, Scratch& scratch, Slopes& slopes)
	{
		const BrainMath::Functions& math = BrainMath::Get();
		for (size_t i = brain.m_Weights.size(); i-- > 0;)
		{
			std::vector<float>& mistakes = scratch.Mistakes[i + 1];
			if (i + 1 < brain.m_Weights.size())
			{
				// How steep the squashing curve is there: (1 - |y|) squared
				const std::vector<float>& values = scratch.Values[i + 1];
				for (size_t k = 0; k < mistakes.size(); ++k)
				{
					const float flat = 1.0f - std::fabs(values[k]);
					mistakes[k] *= flat * flat;
				}
			}
			math.Gather(scratch.Values[i].data(), mistakes.data(), rows, brain.m_Layers[i], brain.m_Layers[i + 1], slopes.Sums[i].Weights.data(), slopes.Sums[i].Biases.data());
			if (i > 0)
				math.Backward(mistakes.data(), rows, brain.m_Layers[i], brain.m_Weights[i].Weights.data(), brain.m_Layers[i + 1], scratch.Mistakes[i].data());
		}
	}

	void BrainTrainer::Step(Brain& brain, const Slopes& slopes, Memory& memory, uint64_t number, float rate)
	{
		const BrainMath::Functions& math = BrainMath::Get();
		const float first = 1.0f / (1.0f - std::pow(0.9f, static_cast<float>(number)));
		const float second = 1.0f / (1.0f - std::pow(0.999f, static_cast<float>(number)));
		for (size_t i = 0; i < brain.m_Weights.size(); ++i)
		{
			Brain::Layer& layer = brain.m_Weights[i];
			math.Step(layer.Weights.data(), slopes.Sums[i].Weights.data(), memory.First.Sums[i].Weights.data(), memory.Second.Sums[i].Weights.data(), layer.Weights.size(), rate, first, second);
			math.Step(layer.Biases.data(), slopes.Sums[i].Biases.data(), memory.First.Sums[i].Biases.data(), memory.Second.Sums[i].Biases.data(), layer.Biases.size(), rate, first, second);
		}
	}

	// ------------------------------------------------------------------
	// The trainer

	BrainTrainer::BrainTrainer(uint32_t inputs, uint32_t outputs, uint32_t pupils, const TrainingSettings& settings, uint32_t seed)
		: m_Settings(settings)
		, m_Inputs(inputs)
		, m_Outputs(outputs)
		, m_Pupils(pupils)
		, m_Random(seed)
		, m_Actor(LayersOf(inputs, settings.HiddenLayers, outputs), seed + 1)
		, m_Critic(LayersOf(inputs, settings.HiddenLayers, 1), seed + 2)
		, m_ActorMemory(m_Actor)
		, m_CriticMemory(m_Critic)
		, m_Noise(outputs, std::log(settings.FirstNoise))
		, m_NoiseFirst(outputs, 0.0f)
		, m_NoiseSecond(outputs, 0.0f)
		, m_Rate(settings.Rate)
		, m_Mean(inputs, 0.0)
		, m_Variance(inputs, 1.0)
	{
		const size_t rows = size_t(settings.TurnsPerLesson) * pupils;
		m_In.resize(rows * inputs);
		m_Moves.resize(rows * outputs);
		m_Middles.resize(rows * outputs);
		m_Rewards.resize(rows);
		m_Values.resize(rows + pupils);
		m_Chances.resize(rows);
		m_Ended.resize(rows);
	}

	bool BrainTrainer::StartFrom(const Brain& brain)
	{
		if (brain.m_Layers != m_Actor.m_Layers)
			return false;
		m_Actor = brain;
		// The inputs have to mean the same as before.
		for (uint32_t i = 0; i < m_Inputs; ++i)
		{
			m_Mean[i] = brain.m_Usual[i];
			m_Variance[i] = std::max(1.0 / std::max<double>(double(brain.m_Spread[i]) * brain.m_Spread[i], 1e-12) - LeastVariance, 0.0);
		}
		m_Critic.m_Usual = brain.m_Usual;
		m_Critic.m_Spread = brain.m_Spread;
		m_IsFixed = true;
		m_Settles = m_Settings.Settling;
		std::fill(m_Noise.begin(), m_Noise.end(), std::log(std::max(m_Settings.LeastNoise * 1.5f, m_Settings.FirstNoise * 0.4f)));
		return true;
	}

	// Learns what usually goes in: the average and the spread
	void BrainTrainer::Watch(const float* seen)
	{
		if (m_IsFixed)
			return;
		const double total = m_Seen + m_Pupils;
		ParallelForRanges(m_Inputs, 16, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				double sum = 0.0, squares = 0.0;
				for (uint32_t pupil = 0; pupil < m_Pupils; ++pupil)
				{
					const double value = seen[size_t(pupil) * m_Inputs + i];
					sum += value;
					squares += value * value;
				}
				const double mean = sum / m_Pupils, variance = std::max(squares / m_Pupils - mean * mean, 0.0), away = mean - m_Mean[i];
				m_Variance[i] = m_Seen > 0.0 ? (m_Variance[i] * m_Seen + variance * m_Pupils + away * away * m_Seen * m_Pupils / total) / total : variance;
				m_Mean[i] += away * m_Pupils / total;
			}
		});
		m_Seen = total;
	}

	void BrainTrainer::Normalise(const float* seen, size_t rows, float* out) const
	{
		for (size_t row = 0; row < rows; ++row)
			for (uint32_t i = 0; i < m_Inputs; ++i)
				out[row * m_Inputs + i] = std::clamp((seen[row * m_Inputs + i] - m_Actor.m_Usual[i]) * m_Actor.m_Spread[i], -5.0f, 5.0f);
	}

	void BrainTrainer::Choose(const float* seen, float* moves)
	{
		if (m_Turn == 0) // During a lesson, the inputs have to mean the same all the time.
		{
			Watch(seen);
			for (uint32_t i = 0; i < m_Inputs; ++i)
			{
				double mean = m_Mean[i], variance = m_Variance[i];
				if (!m_Mirror.IsEmpty()) // A number and its mirror image have to be measured alike.
				{
					const uint32_t other = m_Mirror.InputFrom[i];
					const double there = m_Mean[other] * m_Mirror.InputSign[i], apart = (mean - there) * 0.5;
					mean = (mean + there) * 0.5;
					variance = (variance + m_Variance[other]) * 0.5 + apart * apart;
				}
				m_Actor.m_Usual[i] = m_Critic.m_Usual[i] = static_cast<float>(mean);
				m_Actor.m_Spread[i] = m_Critic.m_Spread[i] = static_cast<float>(1.0 / std::sqrt(variance + LeastVariance));
			}
		}
		else
			Watch(seen);

		const size_t first = size_t(m_Turn) * m_Pupils;
		std::vector<uint32_t> seeds((m_Pupils + RowsPerPiece - 1) / RowsPerPiece);
		for (uint32_t& seed : seeds) // So that it doesn't matter which thread does what
			seed = m_Random();
		ParallelForRanges(m_Pupils, RowsPerPiece, [&](size_t begin, size_t end)
		{
			Scratch scratch;
			const size_t rows = end - begin;
			float* in = &m_In[(first + begin) * m_Inputs];
			Normalise(seen + begin * m_Inputs, rows, in);
			const float* middles = Forward(m_Actor, in, rows, scratch);
			std::copy(middles, middles + rows * m_Outputs, &m_Middles[(first + begin) * m_Outputs]);
			std::mt19937 random(seeds[begin / RowsPerPiece]);
			std::normal_distribution<float> noise(0.0f, 1.0f);
			for (size_t row = 0; row < rows; ++row)
			{
				float chance = 0.0f;
				for (uint32_t i = 0; i < m_Outputs; ++i)
				{
					const float off = noise(random);
					const float move = middles[row * m_Outputs + i] + off * std::exp(m_Noise[i]);
					m_Moves[(first + begin + row) * m_Outputs + i] = moves[(begin + row) * m_Outputs + i] = move;
					chance -= 0.5f * off * off + m_Noise[i] + HalfLogTwoPi;
				}
				m_Chances[first + begin + row] = chance;
			}
			const float* values = Forward(m_Critic, in, rows, scratch);
			std::copy(values, values + rows, &m_Values[first + begin]);
		});
	}

	void BrainTrainer::Reward(const float* rewards, const uint8_t* ended, const uint8_t* stopped)
	{
		const size_t first = size_t(m_Turn) * m_Pupils;
		for (uint32_t pupil = 0; pupil < m_Pupils; ++pupil)
		{
			// If only the time was up, what was still to come counts as well.
			m_Rewards[first + pupil] = rewards[pupil] + (stopped[pupil] && !ended[pupil] ? m_Settings.Foresight * m_Values[first + pupil] : 0.0f);
			m_Ended[first + pupil] = ended[pupil] || stopped[pupil];
		}
		m_Progress.Turns += m_Pupils;
		++m_Turn;
	}

	void BrainTrainer::Learn(const float* seen)
	{
		const size_t rows = size_t(m_Settings.TurnsPerLesson) * m_Pupils;
		ParallelForRanges(m_Pupils, RowsPerPiece, [&](size_t begin, size_t end)
		{
			Scratch scratch;
			std::vector<float> in((end - begin) * m_Inputs);
			Normalise(seen + begin * m_Inputs, end - begin, in.data());
			const float* values = Forward(m_Critic, in.data(), end - begin, scratch);
			std::copy(values, values + (end - begin), &m_Values[rows + begin]);
		});

		// How much better did things go than expected? What came later counts too, but less and less.
		std::vector<float> better(rows), worth(rows);
		for (uint32_t pupil = 0; pupil < m_Pupils; ++pupil)
		{
			float later = 0.0f;
			for (size_t turn = m_Settings.TurnsPerLesson; turn-- > 0;)
			{
				const size_t row = turn * m_Pupils + pupil;
				const float goesOn = m_Ended[row] ? 0.0f : 1.0f;
				const float surprise = m_Rewards[row] + m_Settings.Foresight * m_Values[row + m_Pupils] * goesOn - m_Values[row];
				later = surprise + m_Settings.Foresight * m_Settings.Trust * goesOn * later;
				better[row] = later;
				worth[row] = later + m_Values[row];
			}
		}
		double sum = 0.0, squares = 0.0;
		for (const float value : better)
		{
			sum += value;
			squares += double(value) * value;
		}
		const float mean = static_cast<float>(sum / rows), spread = static_cast<float>(std::sqrt(std::max(squares / rows - sum / rows * (sum / rows), 1e-12))) + 1e-6f;
		for (float& value : better)
			value = (value - mean) / spread;

		std::vector<uint32_t> order(rows);
		std::iota(order.begin(), order.end(), 0u);
		const std::vector<float> noiseBefore = m_Noise;
		const size_t portion = rows / m_Settings.Portions;
		Slopes actorSlopes(m_Actor), criticSlopes(m_Critic);
		std::vector<float> noiseSlopes(m_Outputs);
		double shiftSum = 0.0, surpriseSum = 0.0;
		uint32_t portions = 0;
		for (uint32_t round = 0; round < m_Settings.Rounds; ++round)
		{
			std::shuffle(order.begin(), order.end(), m_Random);
			const bool usesBoth = m_Settings.MirrorsAll && !m_Mirror.IsEmpty(), takesOne = !m_Settings.MirrorsAll && !m_Mirror.IsEmpty();
			const uint32_t chance = m_Random(); // Which half is mirrored in this round
			for (uint32_t number = 0; number < m_Settings.Portions; ++number)
			{
				const uint32_t* chosen = &order[number * portion];
				actorSlopes.Clear();
				criticSlopes.Clear();
				std::fill(noiseSlopes.begin(), noiseSlopes.end(), 0.0f);
				double shift = 0.0, surprise = 0.0;

				// The order in which threads finish must not matter, so each piece is kept until the end.
				const size_t pieces = (portion + RowsPerPiece - 1) / RowsPerPiece;
				struct Piece
				{
					std::unique_ptr<Slopes> Actor, Critic;
					std::vector<float> Noise;
					double Shift = 0.0, Surprise = 0.0;
				};
				std::vector<Piece> done(pieces);
				ParallelFor(pieces, [&](size_t which)
				{
					const size_t begin = which * RowsPerPiece, own = std::min(portion, begin + RowsPerPiece) - begin;
					const size_t count = usesBoth ? own * 2 : own; // The second half is mirrored.
					const auto isMirrored = [&](size_t k) { return k >= own || (takesOne && ((chosen[begin + k] * 2654435761u ^ chance) >> 16 & 1)); };
					const float weight = static_cast<float>(own) / count;
					Piece& piece = done[which];
					piece.Actor = std::make_unique<Slopes>(m_Actor);
					piece.Critic = std::make_unique<Slopes>(m_Critic);
					piece.Noise.assign(m_Outputs, 0.0f);
					std::vector<float> in(count * m_Inputs);
					for (size_t k = 0; k < count; ++k)
					{
						const float* from = &m_In[size_t(chosen[begin + k % own]) * m_Inputs];
						if (!isMirrored(k))
							std::copy_n(from, m_Inputs, &in[k * m_Inputs]);
						else
							for (uint32_t i = 0; i < m_Inputs; ++i)
								in[k * m_Inputs + i] = from[m_Mirror.InputFrom[i]] * m_Mirror.InputSign[i];
					}

					Scratch scratch;
					std::vector<float> mirrored(m_Outputs);
					const float* middles = Forward(m_Actor, in.data(), count, scratch);
					for (size_t k = 0; k < count; ++k)
					{
						const size_t row = chosen[begin + k % own];
						const float* move = &m_Moves[row * m_Outputs];
						const float* before = &m_Middles[row * m_Outputs];
						const bool isTurned = isMirrored(k);
						if (isTurned)
						{
							for (uint32_t i = 0; i < m_Outputs; ++i)
								mirrored[i] = move[m_Mirror.OutputFrom[i]] * m_Mirror.OutputSign[i];
							move = mirrored.data();
						}
						float chance = 0.0f;
						for (uint32_t i = 0; i < m_Outputs; ++i)
						{
							const float wide = std::exp(m_Noise[i]), wideBefore = std::exp(noiseBefore[i]);
							const float off = (move[i] - middles[k * m_Outputs + i]) / wide, moved = middles[k * m_Outputs + i] - before[i];
							chance -= 0.5f * off * off + m_Noise[i] + HalfLogTwoPi;
							if (!isTurned)
								piece.Shift += m_Noise[i] - noiseBefore[i] + (wideBefore * wideBefore + moved * moved) / (2.0f * wide * wide) - 0.5f;
						}
						const float ratio = std::exp(std::clamp(chance - m_Chances[row], -10.0f, 10.0f));
						// Once a move has become clearly more likely (or less, if it was a bad one), that's enough.
						const bool isEnough = better[row] > 0.0f ? ratio > 1.0f + m_Settings.MostChange : ratio < 1.0f - m_Settings.MostChange;
						const float pull = isEnough ? 0.0f : -better[row] * ratio * weight;
						for (uint32_t i = 0; i < m_Outputs; ++i)
						{
							const float wide = std::exp(m_Noise[i]), off = (move[i] - middles[k * m_Outputs + i]) / wide;
							scratch.Mistakes.back()[k * m_Outputs + i] = pull * off / wide;
							piece.Noise[i] += pull * (off * off - 1.0f) - m_Settings.Curiosity * weight;
						}
					}
					Backward(m_Actor, count, scratch, *piece.Actor);

					const float* values = Forward(m_Critic, in.data(), count, scratch);
					for (size_t k = 0; k < count; ++k)
					{
						const float off = values[k] - worth[chosen[begin + k % own]];
						scratch.Mistakes.back()[k] = off * weight;
						piece.Surprise += double(off) * off * weight;
					}
					Backward(m_Critic, count, scratch, *piece.Critic);
				});
				for (const Piece& piece : done)
				{
					actorSlopes.Add(*piece.Actor);
					criticSlopes.Add(*piece.Critic);
					std::transform(noiseSlopes.begin(), noiseSlopes.end(), piece.Noise.begin(), noiseSlopes.begin(), std::plus<float>());
					shift += piece.Shift;
					surprise += piece.Surprise;
				}

				const float share = 1.0f / portion;
				shift *= takesOne ? share * 2.0f : share; // Half of them were left out.
				shiftSum += shift;
				surpriseSum += surprise * share;
				++portions;
				// Too big a change makes it forget, too small a one wastes time.
				if (m_Settles > 0)
					; // It doesn't change at all yet.
				else if (shift > m_Settings.WantedShift * 2.0f)
					m_Rate = std::max(m_Rate / 1.5f, 1e-5f);
				else if (shift < m_Settings.WantedShift * 0.5f)
					m_Rate = std::min(m_Rate * 1.5f, 1e-2f);

				float square = 0.0f;
				for (float& slope : noiseSlopes)
				{
					slope *= share;
					square += slope * slope;
				}
				const auto limit = [&](Slopes& slopes, float extra)
				{
					const float length = std::sqrt(slopes.GetSquare() * share * share + extra);
					const float factor = std::min(1.0f / std::max(length, 1e-6f), 1.0f);
					slopes.Scale(share * factor);
					return factor;
				};
				const float factor = limit(actorSlopes, square);
				limit(criticSlopes, 0.0f);
				Step(m_Critic, criticSlopes, m_CriticMemory, ++m_CriticSteps, std::max(m_Rate, m_Settings.Rate * 0.3f));
				if (m_Settles > 0)
					continue;
				Step(m_Actor, actorSlopes, m_ActorMemory, ++m_Steps, m_Rate);
				const float first = 1.0f / (1.0f - std::pow(0.9f, static_cast<float>(m_Steps))), second = 1.0f / (1.0f - std::pow(0.999f, static_cast<float>(m_Steps)));
				for (float& slope : noiseSlopes)
					slope *= factor;
				BrainMath::Get().Step(m_Noise.data(), noiseSlopes.data(), m_NoiseFirst.data(), m_NoiseSecond.data(), m_Outputs, m_Rate, first, second);
				for (float& noise : m_Noise)
					noise = std::clamp(noise, std::log(m_Settings.LeastNoise), std::log(m_Settings.FirstNoise * 1.5f));
			}
		}

		m_Settles -= m_Settles > 0;
		m_Turn = 0;
		++m_Progress.Lessons;
		m_Progress.Reward = std::accumulate(m_Rewards.begin(), m_Rewards.end(), 0.0f) / rows;
		m_Progress.Noise = 0.0f;
		for (const float noise : m_Noise)
			m_Progress.Noise += std::exp(noise) / m_Outputs;
		m_Progress.Shift = static_cast<float>(shiftSum / portions);
		m_Progress.Surprise = static_cast<float>(std::sqrt(surpriseSum / portions));
		m_Progress.Rate = m_Rate;
	}

} // namespace Pillar
