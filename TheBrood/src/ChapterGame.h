#pragma once

#include "Chapter.h"
#include "ChildWill.h"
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
	glm::vec3 GetSunlight() const override { return { 0.62f, -0.34f, 0.52f }; }
	float GetFear() const override { return m_Will.GetFear(); }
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
	Senses::Sight GetSight() const; // What there is to see of you

	Player m_You;
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	MotherWill m_Will;
	std::vector<std::unique_ptr<Child>> m_Children; // Their voices know where they are, so they mustn't move.
	Pillar::WayMap m_Ways;
	bool m_HasWays = false;

	enum class Part { Wakes, Free, Taken, Ends } m_Part = Part::Wakes;
	void Next(Part part) { m_Part = part, m_Time = 0.0f; }
	float m_Time = 0.0f, m_Dark = 1.0f; // 1 is completely dark.
	uint32_t m_Beds = 0;                // How often she has put you to bed
	std::string m_Text;
	float m_TextTime = 0.0f, m_TextFor = 0.0f;
	bool m_IsLocked = false; // The mouse looks around.
	static constexpr glm::vec3 s_Bed{ 9.6f, 0.05f, 6.0f };
	static constexpr float s_Goal = -128.0f; // Behind this Z you have made it.
};
