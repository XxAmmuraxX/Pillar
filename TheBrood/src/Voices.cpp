#include "Voices.h"

#include "Pillar/Audio/AudioEngine.h"
#include "Pillar/Audio/WavLoader.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/AssetManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>

using namespace Pillar;

namespace
{
	// The start of a .wav file with two channels of 16 bits
	void WriteHeader(std::FILE* file, uint32_t rate, uint32_t samples)
	{
		const uint32_t bytes = samples * 4;
		uint8_t header[44];
		const auto text = [&](int at, const char* four) { std::memcpy(header + at, four, 4); };
		const auto number = [&](int at, uint32_t value, int size) {
			for (int i = 0; i < size; ++i)
				header[at + i] = static_cast<uint8_t>(value >> (8 * i));
		};
		text(0, "RIFF"), number(4, bytes + 36, 4), text(8, "WAVE"), text(12, "fmt "), number(16, 16, 4), number(20, 1, 2), number(22, 2, 2);
		number(24, rate, 4), number(28, rate * 4, 4), number(32, 4, 2), number(34, 16, 2), text(36, "data"), number(40, bytes, 4);
		std::fwrite(header, 1, sizeof(header), file);
	}
}

Voices::Voices()
{
	m_CanPlay = AudioEngine::IsInitialized();
	const std::filesystem::path folder = AssetManager::GetAssetPath("audio/brood");
	std::error_code error;
	for (const auto& file : std::filesystem::directory_iterator(folder, error))
	{
		if (file.path().extension() != ".wav")
			continue;
		std::string name = file.path().stem().string();
		// child_step_4 is one of the takes of child_step.
		if (const size_t cut = name.rfind('_'); cut != std::string::npos && cut + 1 < name.size() && std::all_of(name.begin() + cut + 1, name.end(), [](unsigned char c) { return std::isdigit(c); }))
			name.resize(cut);
		Take take;
		take.File = "brood/" + file.path().filename().string();
		if (m_CanPlay)
			take.Buffer = AudioEngine::CreateBuffer(take.File);
		m_Sounds[name].Takes.push_back(std::move(take));
	}
	if (m_Sounds.empty())
		PIL_WARN("There are no sounds in {}. See Art/Brood/README.md for how they are made.", folder.string());
}

Voices::~Voices()
{
	StopTrack();
}

Voices::Take* Voices::Choose(const std::string& name)
{
	const auto found = m_Sounds.find(name);
	if (found == m_Sounds.end())
		return nullptr;
	Sound& sound = found->second;
	const size_t count = sound.Takes.size();
	size_t next = std::uniform_int_distribution<size_t>(0, count - 1)(m_Luck);
	if (next == sound.Last && count > 1)
		next = (next + 1) % count;
	sound.Last = next;
	return &sound.Takes[next];
}

void Voices::Load(Take& take) const
{
	WavData data;
	if (!take.Samples.empty() || !WavLoader::Load(AssetManager::GetAudioPath(take.File), data) || data.BitsPerSample != 16)
		return;
	take.Rate = data.SampleRate;
	take.Channels = data.Channels;
	take.Samples.resize(data.Data.size() / 2);
	for (size_t i = 0; i < take.Samples.size(); ++i)
	{
		int16_t value;
		std::memcpy(&value, &data.Data[i * 2], 2);
		take.Samples[i] = value / 32768.0f;
	}
}

void Voices::Add(Voice voice)
{
	if (!voice.What)
		return;
	if (m_Track)
	{
		Load(*voice.What);
		if (voice.What->Samples.empty())
			return;
	}
	else
	{
		voice.Source = m_CanPlay && voice.What->Buffer ? AudioEngine::CreateSource() : nullptr;
		if (!voice.Source)
			return;
		voice.Source->SetBuffer(voice.What->Buffer);
		voice.Source->SetLooping(voice.Loops);
		voice.Source->SetRolloffFactor(0.0f); // How loud it is from far away is decided here, the same way for films.
	}
	m_Voices.push_back(std::move(voice));
}

void Voices::Play(const std::string& name, const glm::vec3& place, const Way& way)
{
	const float distance = glm::distance(place, m_Ears);
	if (distance > way.Reach)
		return;
	Voice voice;
	voice.What = Choose(name);
	voice.Place = place;
	voice.How = way;
	voice.Wait = distance / 343.0f;
	Add(std::move(voice));
}

void Voices::PlayInside(const std::string& name, float volume, float pitch)
{
	Voice voice;
	voice.What = Choose(name);
	voice.How = { volume, pitch, 1.0f };
	voice.IsInside = true;
	Add(std::move(voice));
}

void Voices::KeepVoice(const std::string& name, const glm::vec3& place, const Way& way, bool isInside, uint32_t number)
{
	const uint64_t key = std::hash<std::string>()(name) * 31u + number + 1u;
	auto known = std::find_if(m_Voices.begin(), m_Voices.end(), [&](const Voice& voice) { return voice.Key == key; });
	if (known == m_Voices.end())
	{
		if (!isInside && glm::distance(place, m_Ears) > way.Reach)
			return;
		Voice voice;
		voice.What = Choose(name);
		voice.Key = key;
		voice.Loops = true;
		voice.Fade = 0.0f;
		voice.IsInside = isInside;
		const size_t before = m_Voices.size();
		Add(std::move(voice));
		if (m_Voices.size() == before)
			return;
		known = std::prev(m_Voices.end());
	}
	known->Place = place;
	known->How = way;
	known->IsKept = true;
}

void Voices::Keep(const std::string& name, const glm::vec3& place, const Way& way, uint32_t number)
{
	KeepVoice(name, place, way, false, number);
}

void Voices::KeepInside(const std::string& name, float volume, float pitch)
{
	KeepVoice(name, glm::vec3(0.0f), { volume, pitch, 1.0f }, true, 0);
}

float Voices::GetLoudness(const Voice& voice, const glm::vec3& ears) const
{
	const float near = voice.IsInside ? 1.0f : std::max(1.0f - glm::distance(voice.Place, ears) / voice.How.Reach, 0.0f);
	return voice.How.Volume * voice.Fade * near * near;
}

void Voices::Update(float seconds, const glm::vec3& ears, const glm::vec3& ahead)
{
	m_Ears = ears;
	for (Voice& voice : m_Voices)
	{
		if (voice.Key != 0)
			voice.Fade = std::clamp(voice.Fade + (voice.IsKept ? seconds : -seconds) / 0.6f, 0.0f, 1.0f);
		voice.IsKept = false;
		const float between = voice.IsInside || !Between ? 0.0f : Between(voice.Place);
		voice.Muffled += (between - voice.Muffled) * (voice.Gain.x < 0.0f ? 1.0f : 1.0f - std::exp(-seconds * 6.0f));
	}
	if (m_Track)
	{
		Mix(seconds, ears, glm::normalize(glm::cross(ahead, glm::vec3(0.0f, 1.0f, 0.0f))));
		return;
	}

	AudioEngine::SetListenerPosition(ears);
	AudioEngine::SetListenerOrientation(ahead, glm::vec3(0.0f, 1.0f, 0.0f));
	for (Voice& voice : m_Voices)
	{
		const bool isNew = voice.Gain.x < 0.0f;
		if (isNew && (voice.Wait -= seconds) > 0.0f)
			continue;
		voice.Gain = glm::vec2(1.0f);
		voice.Source->SetVolume(GetLoudness(voice, ears));
		voice.Source->SetPitch(voice.How.Pitch);
		voice.Source->SetMuffled(voice.Muffled);
		// A sound in the head is right where the ears are.
		voice.Source->SetPosition(voice.IsInside ? ears : voice.Place);
		if (isNew)
			voice.Source->Play();
	}
	m_Voices.erase(std::remove_if(m_Voices.begin(), m_Voices.end(), [](const Voice& voice) {
		return voice.Gain.x >= 0.0f && (voice.Key != 0 ? voice.Fade <= 0.0f : voice.Source->IsStopped());
	}), m_Voices.end());
}

bool Voices::StartTrack(const std::string& file)
{
	StopTrack();
	m_Voices.clear();
	m_Track = std::fopen(file.c_str(), "wb");
	if (!m_Track)
		return false;
	WriteHeader(m_Track, s_TrackRate, 0); // Its length is written when it is finished.
	m_TrackTime = 0.0;
	m_TrackLength = 0;
	return true;
}

void Voices::StopTrack()
{
	if (!m_Track)
		return;
	std::fseek(m_Track, 0, SEEK_SET);
	WriteHeader(m_Track, s_TrackRate, static_cast<uint32_t>(m_TrackLength));
	std::fclose(m_Track);
	m_Track = nullptr;
	m_Voices.clear();
}

void Voices::Mix(float seconds, const glm::vec3& ears, const glm::vec3& right)
{
	m_TrackTime += seconds;
	const size_t count = static_cast<size_t>(m_TrackTime * s_TrackRate) - m_TrackLength;
	m_Mixed.assign(count, glm::vec2(0.0f));
	for (Voice& voice : m_Voices)
	{
		const float loudness = GetLoudness(voice, ears) * (1.0f - 0.35f * voice.Muffled);
		glm::vec2 gain(loudness);
		if (!voice.IsInside)
		{
			const glm::vec3 way = voice.Place - ears;
			const float side = 0.8f * glm::dot(way, right) / std::max(glm::length(way), 1.0f);
			gain = loudness * glm::vec2(std::sqrt(0.5f * (1.0f - side)), std::sqrt(0.5f * (1.0f + side))) * 1.2f;
		}
		size_t from = 0;
		if (voice.Wait > 0.0f)
		{
			from = std::min(static_cast<size_t>(voice.Wait * s_TrackRate), count);
			voice.Wait -= seconds;
		}
		const glm::vec2 before = voice.Gain.x < 0.0f ? gain : voice.Gain;
		const Take& take = *voice.What;
		const size_t length = take.Samples.size() / take.Channels;
		const double step = voice.How.Pitch * take.Rate / static_cast<double>(s_TrackRate);
		// One simple filter: what changes quickly gets lost in the wall.
		const float open = std::pow(0.045f, voice.Muffled);
		for (size_t i = from; i < count && voice.Position < length; ++i)
		{
			const size_t a = static_cast<size_t>(voice.Position), b = a + 1 < length ? a + 1 : voice.Loops ? 0 : a;
			const float share = static_cast<float>(voice.Position - a);
			const auto at = [&](int channel) { return take.Samples[a * take.Channels + channel] * (1.0f - share) + take.Samples[b * take.Channels + channel] * share; };
			const glm::vec2 value = take.Channels == 2 ? glm::vec2(at(0), at(1)) : glm::vec2(at(0));
			voice.Low += (value - voice.Low) * open;
			m_Mixed[i] += voice.Low * glm::mix(before, gain, (i + 1.0f) / count);
			voice.Position += step;
			if (voice.Loops && voice.Position >= length)
				voice.Position -= length;
		}
		voice.Gain = gain;
	}
	m_Voices.erase(std::remove_if(m_Voices.begin(), m_Voices.end(), [](const Voice& voice) {
		return voice.Key != 0 ? voice.Fade <= 0.0f : voice.Position >= voice.What->Samples.size() / voice.What->Channels;
	}), m_Voices.end());

	std::vector<int16_t> samples;
	samples.reserve(count * 2);
	for (const glm::vec2& both : m_Mixed)
		for (const float value : { both.x, both.y }) // Where many sounds come together, it gets softer instead of cracking.
			samples.push_back(static_cast<int16_t>(std::tanh(value * 0.9f) * 32000.0f));
	std::fwrite(samples.data(), 2, samples.size(), m_Track);
	m_TrackLength += count;
}
