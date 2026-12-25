#pragma once

#include "Pillar/Audio/AudioBuffer.h"
#include "Pillar/Audio/AudioSource.h"

#include <glm/glm.hpp>

#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

// All sounds of the game. They lie in assets/audio/brood, and Art/Brood/Sounds.py makes them. Many have variations that
// end in _1, _2 and so on. Ask for them without the number: the same one never comes twice in a row.
class Voices
{
public:
	Voices();
	~Voices();
	Voices(const Voices&) = delete;
	Voices& operator=(const Voices&) = delete;

	struct Way
	{
		float Volume = 1.0f, Pitch = 1.0f;
		float Reach = 20.0f; // So far away it can just not be heard any more, in metres.
	};
	// Once, at a place in the world. From far away it arrives a little later, as sounds do.
	void Play(const std::string& name, const glm::vec3& place, const Way& way);
	// Once, in the head of whoever plays
	void PlayInside(const std::string& name, float volume = 1.0f, float pitch = 1.0f);
	// Something that goes on. Call it in every picture for as long as it should be heard; it fades in and out by itself.
	// Two things with the same sound need different numbers.
	void Keep(const std::string& name, const glm::vec3& place, const Way& way, uint32_t number = 0);
	void KeepInside(const std::string& name, float volume, float pitch = 1.0f);

	// Says how much there is between the ears and a place: 0 is nothing, 1 a thick wall.
	std::function<float(const glm::vec3& place)> Between;

	void Update(float seconds, const glm::vec3& ears, const glm::vec3& ahead);

	// For films: from now on nothing is heard. Everything goes into a file instead, exactly in step with the pictures.
	bool StartTrack(const std::string& file);
	void StopTrack();

	bool Has(const std::string& name) const { return m_Sounds.count(name) > 0; }

private:
	struct Take
	{
		std::string File;
		std::shared_ptr<Pillar::AudioBuffer> Buffer;
		std::vector<float> Samples; // Only for films. Left and right in turns if there are two channels
		int Rate = 0, Channels = 0;
	};
	struct Sound
	{
		std::vector<Take> Takes;
		size_t Last = ~size_t(0);
	};
	struct Voice
	{
		Take* What = nullptr;
		std::shared_ptr<Pillar::AudioSource> Source;
		glm::vec3 Place{ 0.0f };
		Way How;
		bool IsInside = false, Loops = false, IsKept = false; // Kept: somebody still wants to hear it.
		float Wait = 0.0f, Fade = 1.0f, Muffled = 0.0f;
		uint64_t Key = 0;
		// Where a film is in it, and what its filter remembers
		double Position = 0.0;
		glm::vec2 Gain{ -1.0f }, Low{ 0.0f }; // Left and right
	};
	Take* Choose(const std::string& name);
	void Load(Take& take) const;
	void Add(Voice voice);
	void KeepVoice(const std::string& name, const glm::vec3& place, const Way& way, bool isInside, uint32_t number);
	void Mix(float seconds, const glm::vec3& ears, const glm::vec3& right);
	float GetLoudness(const Voice& voice, const glm::vec3& ears) const;

	std::unordered_map<std::string, Sound> m_Sounds;
	std::vector<Voice> m_Voices;
	std::mt19937 m_Luck{ 11 };
	glm::vec3 m_Ears{ 0.0f };
	bool m_CanPlay = false;

	std::FILE* m_Track = nullptr;
	double m_TrackTime = 0.0;
	uint64_t m_TrackLength = 0; // In samples
	std::vector<glm::vec2> m_Mixed;
	static constexpr int s_TrackRate = 44100;
};
