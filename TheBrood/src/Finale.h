#pragma once

#include "Birth.h"
#include "BroodVoices.h"
#include "ChildMind.h"
#include "MotherMind.h"

#include <optional>

// The birth, from the moment when she looks for a place until the child notices you. She doesn't hunt any more now, and she
// doesn't look at you. Nothing about it is meant to frighten anybody. That is what makes it hard to watch.
class Finale
{
public:
	enum class Part
	{
		Comes,    // To the place where she wants to have it
		Anchors,  // Her limbs find a hold. She becomes very quiet.
		Sings,    // Low, and always the same
		Presses,  // The bag comes out of her, bit by bit.
		Waits,    // It stands on the ground, and something in it moves.
		Born,     // The bag has torn. She comes down to it.
		Helps,    // Her small arms wake it and stroke it.
		Teaches,  // She holds its hand, and it stands up.
		Walks,    // Its first steps, hand in hand
		Notices,  // It looks at you.
		Turns,    // And then she does.
		Over
	};

	// Everything has to be loaded before. place: the middle of the road where it happens, and which way she looks there
	bool Load(Stage& stage, MotherBody& mother, MotherMind& mind, MotherVoice& voice, const glm::vec3& place, const glm::vec3& facing);
	void Begin();
	void Update(float dt, const glm::vec3& you); // Before her mind's. you: your eyes
	void Follow(float dt);                       // After the stage's

	Part GetPart() const { return m_Part; }
	const char* GetName() const;
	float GetTime() const { return m_Time; }
	bool IsRunning() const { return m_IsRunning; }
	Birth& GetBirth() { return m_Birth; }
	// What one should look at
	glm::vec3 GetFocus() const;

private:
	void Next(Part part);
	void LayHands(float dt);

	Stage* m_Stage = nullptr;
	MotherBody* m_Mother = nullptr;
	MotherMind* m_Mind = nullptr;
	MotherVoice* m_Voice = nullptr;
	Birth m_Birth;
	ChildMind m_ChildMind;
	ChildVoice m_ChildVoice;
	glm::vec3 m_Place{ 0.0f }, m_Facing{ 1.0f, 0.0f, 0.0f };
	Part m_Part = Part::Comes;
	float m_Time = 0.0f, m_Low = 0.0f;
	bool m_IsRunning = false, m_HasVoice = false;
	static constexpr float s_Aside = 1.2f; // Metres
};
