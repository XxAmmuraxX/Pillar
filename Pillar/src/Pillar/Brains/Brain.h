#pragma once

#include "Pillar/Core.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Pillar {

	// A trained brain: numbers in, numbers out. In between are a few layers, and each number of a layer is
	// a sum of all numbers of the one before, each times a weight. Training finds the weights. After that
	// they never change, so a brain can be shared by any number of creatures.
	class PIL_API Brain
	{
	public:
		Brain() = default;
		// The sizes of all layers, from what goes in to what comes out. Starts out knowing nothing.
		Brain(const std::vector<uint32_t>& layers, uint32_t seed);

		// Can be called from several threads at once.
		void Think(const float* inputs, float* outputs) const;

		bool IsEmpty() const { return m_Layers.size() < 2; }
		uint32_t GetInputCount() const { return m_Layers.empty() ? 0 : m_Layers.front(); }
		uint32_t GetOutputCount() const { return m_Layers.empty() ? 0 : m_Layers.back(); }
		const std::vector<uint32_t>& GetLayers() const { return m_Layers; }
		size_t GetWeightCount() const;

		// Says what the brain was made for, such as which body. Whoever uses it can compare.
		std::string Purpose;

		std::vector<uint8_t> ToBytes() const;
		static std::shared_ptr<Brain> FromBytes(const std::vector<uint8_t>& bytes); // Null if that isn't a brain
		bool Save(const std::filesystem::path& file) const;
		static std::shared_ptr<Brain> Load(const std::filesystem::path& file); // Null if it can't be read

	private:
		friend class BrainTrainer;
		friend struct BrainTrainerCheck; // In the tests

		struct Layer
		{
			std::vector<float> Weights; // For each number that goes in, one for each that comes out
			std::vector<float> Biases;
		};

		std::vector<uint32_t> m_Layers;
		std::vector<Layer> m_Weights;
		// What usually goes in. Inputs are measured by that, so that metres and radians count the same.
		std::vector<float> m_Usual, m_Spread; // The spread is stored as 1 / spread.
	};

} // namespace Pillar
