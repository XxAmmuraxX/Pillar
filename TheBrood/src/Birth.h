#pragma once

#include "ChildBody.h"
#include "MotherBody.h"
#include "Stage.h"

#include <glm/glm.hpp>

#include <array>
#include <vector>

// How a child is born. One of those that could be seen in her belly all the time comes out of it, in a bag of thin skin
// that hangs from a cord. The bag sinks to the ground, tears, and what falls out of it is a child like all the others.
class Birth
{
public:
	// The models have to be there before anything happens, or the picture would stop for a moment. False if one is missing.
	bool Load(Stage& stage, MotherBody& mother, float childSize = 0.55f);
	void Update(float dt); // After the stage's, because it hangs on her

	void Begin();
	void Tear();                        // Once it is on the ground
	bool HasBegun() const { return m_Part != Part::Waits; }
	bool IsDown() const { return m_Part == Part::Hangs && m_Time > 1.0f; }
	bool IsBorn() const { return m_Part == Part::Lies; }
	float GetTime() const { return m_Time; } // Seconds since the last of these
	glm::vec3 GetPlace() const { return m_Place; } // Of the middle of the bag, or of what is left of it
	// How hard she presses at the moment, from 0 to 1
	float GetEffort() const { return m_Effort; }
	const glm::vec3& GetGround() const { return m_Ground; } // Where the bag comes down
	float GetWidth() const { return 0.95f * m_Size; }       // Of the bag, from its middle to each side

	ChildBody Child; // It is limp when it falls out, and gets up when somebody helps it.

private:
	enum class Part { Waits, Comes, Hangs, Lies };
	void Next(Part part) { m_Part = part, m_Time = 0.0f; }
	void Show(const char* mesh, bool visible);
	void PlaceCord(const glm::vec3& low, const glm::vec3& high);
	glm::vec3 GetLip() const;

	Stage* m_Stage = nullptr;
	MotherBody* m_Mother = nullptr;
	Pillar::Entity m_Root, m_Middle, m_Top, m_Low, m_Rag, m_Pool, m_Light;
	std::array<Pillar::Entity, 8> m_Cord;
	std::vector<Pillar::Entity> m_Meshes;
	Part m_Part = Part::Waits;
	float m_Time = 0.0f, m_Effort = 0.0f, m_Out = 0.0f; // Out: 0 is in her belly, 1 on the ground
	glm::vec3 m_Place{ 0.0f }, m_Ground{ 0.0f }; // Ground: where it comes down, within reach of her small arms
	glm::vec2 m_Swing{ 0.0f }, m_SwingSpeed{ 0.0f }, m_LastLip{ 0.0f };
	float m_NextKick = 1.0f, m_Kick = 0.0f, m_Loose = 0.0f, m_Size = 0.3f;
};
