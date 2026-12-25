#include "Brain.h"
#include "BrainMath.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Logger.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

namespace Pillar {

	namespace {

		constexpr char Mark[8] = { 'P', 'I', 'L', 'B', 'R', 'A', 'I', 'N' };
		constexpr uint32_t Version = 1;
		constexpr uint32_t MostLayers = 16, WidestLayer = 8192;

		struct Reader
		{
			const std::vector<uint8_t>& Bytes;
			size_t At = 0;
			bool Fits = true;

			void Read(void* to, size_t size)
			{
				if (!Fits || size > Bytes.size() - At)
				{
					Fits = false;
					return;
				}
				std::memcpy(to, Bytes.data() + At, size);
				At += size;
			}
			uint32_t ReadNumber()
			{
				uint32_t number = 0;
				Read(&number, sizeof(number));
				return number;
			}
			void ReadFloats(std::vector<float>& to, size_t count)
			{
				if (count > (Bytes.size() - At) / sizeof(float))
				{
					Fits = false;
					return;
				}
				to.resize(count);
				Read(to.data(), count * sizeof(float));
				Fits = Fits && std::all_of(to.begin(), to.end(), [](float value) { return std::isfinite(value); });
			}
		};

	}

	Brain::Brain(const std::vector<uint32_t>& layers, uint32_t seed)
		: m_Layers(layers)
		, m_Usual(layers.front(), 0.0f)
		, m_Spread(layers.front(), 1.0f)
	{
		std::mt19937 random(seed);
		for (size_t i = 0; i + 1 < layers.size(); ++i)
		{
			Layer layer;
			// Weights that keep numbers at the same size from layer to layer. The last layer starts small:
			// first do nothing, then try things.
			std::normal_distribution<float> weight(0.0f, (i + 2 == layers.size() ? 0.05f : 1.4f) / std::sqrt(static_cast<float>(layers[i])));
			layer.Weights.resize(size_t(layers[i]) * layers[i + 1]);
			for (float& value : layer.Weights)
				value = weight(random);
			layer.Biases.assign(layers[i + 1], 0.0f);
			m_Weights.push_back(std::move(layer));
		}
	}

	size_t Brain::GetWeightCount() const
	{
		size_t count = 0;
		for (const Layer& layer : m_Weights)
			count += layer.Weights.size() + layer.Biases.size();
		return count;
	}

	void Brain::Think(const float* inputs, float* outputs) const
	{
		if (IsEmpty())
			return;
		const BrainMath::Functions& math = BrainMath::Get();
		thread_local std::vector<float> now, next;
		const size_t widest = *std::max_element(m_Layers.begin(), m_Layers.end());
		if (now.size() < widest)
		{
			now.resize(widest);
			next.resize(widest);
		}
		for (uint32_t i = 0; i < m_Layers.front(); ++i)
			now[i] = std::clamp((inputs[i] - m_Usual[i]) * m_Spread[i], -5.0f, 5.0f);
		for (size_t i = 0; i < m_Weights.size(); ++i)
		{
			math.Forward(now.data(), 1, m_Layers[i], m_Weights[i].Weights.data(), m_Weights[i].Biases.data(), m_Layers[i + 1], next.data());
			if (i + 1 < m_Weights.size())
				math.Squash(next.data(), m_Layers[i + 1]);
			now.swap(next);
		}
		std::memcpy(outputs, now.data(), m_Layers.back() * sizeof(float));
	}

	std::vector<uint8_t> Brain::ToBytes() const
	{
		std::vector<uint8_t> bytes(Mark, Mark + sizeof(Mark));
		const auto add = [&](const void* data, size_t size) { bytes.insert(bytes.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size); };
		const auto addNumber = [&](uint32_t number) { add(&number, sizeof(number)); };
		addNumber(Version);
		addNumber(static_cast<uint32_t>(m_Layers.size()));
		for (const uint32_t size : m_Layers)
			addNumber(size);
		addNumber(static_cast<uint32_t>(Purpose.size()));
		add(Purpose.data(), Purpose.size());
		add(m_Usual.data(), m_Usual.size() * sizeof(float));
		add(m_Spread.data(), m_Spread.size() * sizeof(float));
		for (const Layer& layer : m_Weights)
		{
			add(layer.Weights.data(), layer.Weights.size() * sizeof(float));
			add(layer.Biases.data(), layer.Biases.size() * sizeof(float));
		}
		return bytes;
	}

	std::shared_ptr<Brain> Brain::FromBytes(const std::vector<uint8_t>& bytes)
	{
		Reader reader{ bytes };
		char mark[sizeof(Mark)] = {};
		reader.Read(mark, sizeof(mark));
		if (!reader.Fits || std::memcmp(mark, Mark, sizeof(Mark)) != 0 || reader.ReadNumber() != Version)
			return nullptr;
		auto brain = std::make_shared<Brain>();
		const uint32_t count = reader.ReadNumber();
		if (count < 2 || count > MostLayers)
			return nullptr;
		for (uint32_t i = 0; i < count; ++i)
			brain->m_Layers.push_back(reader.ReadNumber());
		if (std::any_of(brain->m_Layers.begin(), brain->m_Layers.end(), [](uint32_t size) { return size == 0 || size > WidestLayer; }))
			return nullptr;
		const uint32_t length = reader.ReadNumber();
		if (length > bytes.size())
			return nullptr;
		brain->Purpose.resize(length);
		reader.Read(brain->Purpose.data(), length);
		reader.ReadFloats(brain->m_Usual, brain->m_Layers.front());
		reader.ReadFloats(brain->m_Spread, brain->m_Layers.front());
		for (uint32_t i = 0; reader.Fits && i + 1 < count; ++i)
		{
			Layer layer;
			reader.ReadFloats(layer.Weights, size_t(brain->m_Layers[i]) * brain->m_Layers[i + 1]);
			reader.ReadFloats(layer.Biases, brain->m_Layers[i + 1]);
			brain->m_Weights.push_back(std::move(layer));
		}
		return reader.Fits && reader.At == bytes.size() ? brain : nullptr;
	}

	bool Brain::Save(const std::filesystem::path& file) const
	{
		const std::vector<uint8_t> bytes = ToBytes();
		if (AssetFiles::WriteAtomic(file, bytes.data(), bytes.size()))
			return true;
		PIL_CORE_ERROR("Can't write the brain {}", AssetFiles::ToUtf8(file));
		return false;
	}

	std::shared_ptr<Brain> Brain::Load(const std::filesystem::path& file)
	{
		const auto bytes = AssetFiles::Read(file);
		std::shared_ptr<Brain> brain = bytes ? FromBytes(*bytes) : nullptr;
		if (!brain)
			PIL_CORE_ERROR(bytes ? "This is not a brain, or it is damaged: {}" : "Can't read the brain {}", AssetFiles::ToUtf8(file));
		return brain;
	}

} // namespace Pillar
