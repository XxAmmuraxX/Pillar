#pragma once

#include "Stage.h"

#include "Pillar/Renderer/Renderer3D.h"

#include <glm/glm.hpp>

#include <vector>

// Things that you do and that others can copy
enum class Deed
{
	Crouches,
	Rises,
	Jumps,
	Coughs,
	Runs,
	OpensDoor,
	ShutsDoor,
	LightOn,
	LightOff
};

// You. A person who walks, runs, crouches, leans around corners, carries a torch, and is heard. Everything you do is
// also written down, because somebody may be watching and want to do the same.
class Player
{
public:
	void Load(Stage& stage, const glm::vec3& feet, float yaw);
	void Update(float dt); // Before the stage: what the keys and the mouse ask for
	void Follow(float dt); // After it: where the eyes and the torch are now

	Pillar::SceneView GetView() const;
	glm::vec3 GetFeet() const;
	glm::vec3 GetEyes() const { return m_Eyes; }
	glm::vec3 GetAhead() const;
	float GetSpeed() const { return m_Speed; }   // Metres per second
	float GetCrouch() const { return m_Crouch; } // 0 stands, 1 crouches
	float GetLean() const { return m_Lean; }     // -1 to the left, 1 to the right
	bool HasLight() const { return m_HasLight; }

	// The diary. It only grows.
	struct Note
	{
		Deed What;
		glm::vec3 Place{ 0.0f };
		float Time = 0.0f;
		int Thing = -1; // Which door
	};
	const std::vector<Note>& GetDiary() const { return m_Diary; }
	void Write(Deed what, int thing = -1) { m_Diary.push_back({ what, m_Eyes, m_Time, thing }); }
	float GetTime() const { return m_Time; }

	void PutAt(const glm::vec3& feet, float yaw);
	void Shake(float strength) { m_Shake = glm::min(m_Shake + strength, 1.0f); } // When something heavy steps near you
	void Cough();

	float Fear = 0.0f;     // 0 to 1. Is heard in the breath and the heart, and seen in the hands
	bool IsFree = true;    // If not, only the head moves.
	bool HasHands = true;  // If not, somebody else moves you, and nothing is asked of the keys.
	glm::vec3 Carried{ 0.0f }; // Where your eyes are then

private:
	void Step(); // One foot comes down.

	Stage* m_Stage = nullptr;
	Pillar::Entity m_Body, m_Torch;
	glm::vec3 m_Eyes{ 0.0f };
	float m_Yaw = 0.0f, m_Pitch = 0.0f;
	float m_Speed = 0.0f, m_Crouch = 0.0f, m_Lean = 0.0f, m_EyeHeight = s_Standing;
	bool m_WantsLow = false, m_HasLight = false, m_WasRunning = false;
	float m_Breath = 0.0f; // 0 is rested, 1 can't run any more
	float m_Walked = 0.0f, m_Swing = 0.0f, m_Shake = 0.0f, m_Time = 0.0f, m_Quiet = 0.0f;
	glm::vec3 m_Beam{ 0.0f, 0.0f, -1.0f }; // The torch follows the eyes a little late.
	std::vector<Note> m_Diary;

	static constexpr float s_Standing = 1.62f, s_Crouching = 0.88f;
};
