#pragma once

#include "Chapter.h"
#include "ChildWill.h"
#include "Finale.h"
#include "MotherWill.h"
#include "Player.h"

#include "Pillar/Ways/WayMap.h"

#include <memory>
#include <string>
#include <vector>

// The game itself. You wake up in a street where everybody has left but her. The way out is at its other end, where the
// sun goes down. She walks up and down, listens, and looks into windows. Her children play, and want to know what you are.
// She never kills you. She takes you for one of hers, and puts you to bed.
class ChapterGame final : public Chapter
{
public:
	ChapterGame();
	~ChapterGame() override;
	void OnUpdate(float dt) override;
	void OnGui() override;
	void DrawOver() override;
	Pillar::SceneView GetView() const override { return m_You.GetView(); }
	glm::vec3 GetSunlight() const override { return { 0.74f, -0.44f, -0.50f }; }
	float GetFear() const override { return m_Finale.IsRunning() ? (m_Finale.HasNoticed() ? 0.8f : 0.0f) : m_Will.GetFear(); }
	int GetNext() const override { return m_IsOver ? 0 : -1; }
	bool NeedsLetters() const override { return true; }
	const char* GetHint() const override { return "W A S D walk, SHIFT run, CTRL crouch, Q and E lean, SPACE jump, F use, T torch, G cough.  Mouse: look around (click into the picture)"; }

private:
	struct Child
	{
		ChildBody Body;
		ChildMind Mind;
		ChildVoice Voice;
		ChildWill Will;
	};
	void AddChild(const glm::vec3& place, float yaw, float size, float radius);
	void MakeRound();
	void Say(const std::string& text, float seconds);
	void PutToBed();
	void End(float dt);
	Senses::Sight GetSight() const; // What there is to see of you

	Player m_You;
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	MotherWill m_Will;
	Finale m_Finale;
	std::vector<std::unique_ptr<Child>> m_Children; // Their voices know where they are, so they mustn't move.
	Pillar::WayMap m_Ways;
	bool m_HasWays = false;

	enum class Part { Wakes, Free, Taken, Birth, Seen, Gone } m_Part = Part::Wakes; // Seen and Gone are the two ends.
	void Next(Part part) { m_Part = part, m_Time = 0.0f; }
	float m_Time = 0.0f, m_Dark = 1.0f; // 1 is completely dark.
	uint32_t m_Beds = 0;                // How often she has put you to bed
	std::string m_Text;
	float m_TextTime = 0.0f, m_TextFor = 0.0f;
	std::string m_Title;
	glm::vec3 m_Bed{ 0.0f }; // Of a child, in the house. On the floor below its pillow
	bool m_IsLocked = false; // The mouse looks around.
	bool m_IsOver = false;
	static constexpr glm::vec3 s_Bed{ 6.4f, 0.05f, 9.0f };
	static constexpr float s_Birth = -88.0f, s_Goal = -141.0f; // Z: from here on she looks for her place, and behind this you are out.
};
