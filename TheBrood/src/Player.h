#pragma once

#include "Copycat.h"
#include "Stage.h"

#include "Pillar/Renderer/Renderer3D.h"

#include <glm/glm.hpp>

#include <vector>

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
	glm::vec3 GetVelocity() const;
	float GetCrouch() const { return m_Crouch; } // 0 stands, 1 crouches
	float GetLean() const { return m_Lean; }     // -1 to the left, 1 to the right
	bool HasLight() const { return m_HasLight; }
	void SetLight(bool on) { m_HasLight = on; }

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

	// eyeHeight: how high your eyes are at first, for somebody who gets up. 0: as before
	void PutAt(const glm::vec3& feet, float yaw, float eyeHeight = 0.0f);
	void PutBody(const glm::vec3& feet); // Only that. Your eyes are somewhere else for now.
	// Turns the head by this share of the way until it looks there.
	void LookTo(const glm::vec3& place, float share);
	void Cough();

	float Fear = 0.0f;     // 0 to 1. Is heard in the breath and the heart, and seen in the hands
	bool IsFree = true;    // If not, only the head moves.
	bool HasHands = true;  // If not, somebody else moves you, and nothing is asked of the keys.
	glm::vec3 Carried{ 0.0f }; // Where your eyes are then
	// How far you can turn your head from this way meanwhile, in radians. 0: as far as you like
	float Turns = 0.0f;
	glm::vec3 Toward{ 0.0f, 0.0f, -1.0f };
	bool HasTorch = true;

private:
	void Step(); // One foot comes down.

	Stage* m_Stage = nullptr;
	Pillar::Entity m_Body, m_Torch, m_SideLight, m_Bounce; // The last two only matter in small rooms.
	glm::vec3 m_Eyes{ 0.0f };
	float m_Yaw = 0.0f, m_Pitch = 0.0f;
	float m_Speed = 0.0f, m_Crouch = 0.0f, m_Lean = 0.0f, m_EyeHeight = s_Standing;
	bool m_WantsLow = false, m_HasLight = false, m_WasRunning = false;
	float m_Breath = 0.0f; // 0 is rested, 1 can't run any more
	float m_Walked = 0.0f, m_Swing = 0.0f, m_Time = 0.0f, m_Quiet = 0.0f;
	float m_Blinded = 1.0f; // How strong the torch is, for eyes that look at something pale
	glm::vec3 m_Beam{ 0.0f, 0.0f, -1.0f }; // The torch follows the eyes a little late.
	std::vector<Note> m_Diary;

	static constexpr float s_Standing = 1.62f, s_Crouching = 0.88f;
};
