#pragma once

#include "Chapter.h"
#include "ChildWill.h"
#include "Grip.h"
#include "MotherWill.h"
#include "Player.h"

#include <array>
#include <memory>
#include <optional>
#include <vector>

// You are in the street with them. She goes her round, listens, looks into windows, and hunts you. Inside of the first
// house she can only look for you through its windows, and reach in. When she has you, she lifts you to her face, hums,
// and puts you down again. Her children are curious about you, and copy what you do.
class ChapterStreet final : public Chapter
{
public:
	ChapterStreet();
	~ChapterStreet() override;
	void OnUpdate(float dt) override;
	void OnGui() override;
	void AddToXRay(XRay& xray) const override;
	Pillar::SceneView GetView() const override { return m_You.GetView(); }
	glm::vec3 GetSunlight() const override { return { 0.74f, -0.44f, -0.50f }; }
	float GetFear() const override { return m_Will.GetFear(); }
	bool NeedsLetters() const override { return true; }
	const char* GetHint() const override
	{
		return "W A S D walk, SHIFT run, CTRL crouch, Q and E lean, SPACE jump, F use, T torch, G cough.\n"
		       "Mouse: look around (click into the picture, TAB lets go of it).\n"
		       "1 the street, 2 a room on the upper floor, 3 the hallway: puts you there.";
	}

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
	std::optional<MotherMind::Window> FindWindow(const glm::vec3& place) const;
	void PutYou(size_t spot);
	Senses::Sight GetSight() const; // What there is to see of you

	Player m_You;
	Grip m_Hands;
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	MotherWill m_Will;
	std::vector<std::unique_ptr<Child>> m_Children; // Their voices know where they are, so they mustn't move.
	HouseWays m_Ways;

	struct Spot
	{
		glm::vec3 Place{ 0.0f };
		float Yaw = 0.0f;
	};
	std::array<Spot, 3> m_Spots;
	size_t m_Spot = 0;
	float m_Time = 0.0f;
	float m_Dark = 0.0f; // While she puts you down
	bool m_IsLocked = false; // The mouse looks around.
};
