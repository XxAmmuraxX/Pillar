#pragma once

#include "ChildBody.h"
#include "ChildMind.h"
#include "MotherBody.h"
#include "MotherMind.h"
#include "Stage.h"

#include <random>
#include <string>

// Everything that can be heard of the Matriarch: her steps, her breath, her joints, her belly, and what she says
class MotherVoice
{
public:
	// From now on every step and every touch is heard. Call it once she is awake.
	void Wake(Stage& stage, MotherBody& body);
	void Update(float dt, const MotherMind& mind); // After the stage's

	// With her mouth. She says one thing at a time: this waits for the last one, or is forgotten if that takes too long.
	void Say(const std::string& name, float volume = 1.0f, float reach = 150.0f);
	void Hush(float seconds) { m_Quiet = seconds; } // Nothing but steps for this long. That is worse than any sound.

	float Hum = 0.6f; // How loud she hums to herself while she is calm
	bool GivesBirth = false; // Her other song

private:
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }

	Stage* m_Stage = nullptr;
	MotherBody* m_Body = nullptr;
	std::mt19937 m_Luck{ 5 };
	MotherMode m_Mode = MotherMode::Rest;
	float m_Breath = 0.0f, m_Talks = 0.0f, m_Quiet = 0.0f, m_NextTouch = 0.0f;
	float m_NextCreak = 2.0f, m_NextBelly = 4.0f, m_NextCall = 18.0f, m_NextRoar = 0.0f;
};

// And of a child: quick little hands, a breath that is never calm, and babbling
class ChildVoice
{
public:
	void Wake(Stage& stage, ChildBody& body, uint32_t number = 0);
	void Update(float dt, const ChildMind& mind); // After the stage's
	void Say(const std::string& name, float volume = 0.8f, float reach = 40.0f);

private:
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }

	Stage* m_Stage = nullptr;
	ChildBody* m_Body = nullptr;
	std::mt19937 m_Luck{ 9 };
	uint32_t m_Number = 0;
	ChildMode m_Mode = ChildMode::Plays;
	bool m_WasUpright = false;
	float m_Talks = 0.0f, m_NextWord = 2.0f, m_Pitch = 1.0f;
};

// The evening itself, and what your own head makes of it
class Ambience
{
public:
	// fear: 0 is calm, 1 is running for your life
	void Update(float dt, Stage& stage, const glm::vec3& ears, float fear);

private:
	float m_Fear = 0.0f, m_Inside = 0.0f, m_NextGroan = 20.0f;
	std::mt19937 m_Luck{ 3 };
};
