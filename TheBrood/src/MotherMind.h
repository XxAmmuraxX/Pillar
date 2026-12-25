#pragma once

#include "MotherBody.h"
#include "Stage.h"

#include <array>
#include <optional>
#include <utility>

// The ways she moves. They are all the same walk with other settings: nothing here is an animation.
enum class MotherMode
{
	Rest,        // Folds her limbs around herself, like something that grew there
	Walk,        // Slow and upright
	Crawl,       // Her belly nearly touches the ground
	Investigate, // Stands in front of something, lowers her head to it and feels it with her long hands
	Climb,       // Over houses
	Hunt,        // Low, and terribly fast
	Birth        // Hangs between what her limbs hold on to
};
const char* GetName(MotherMode mode);

// Moves the Matriarch: where she goes and how, what she looks at, and what her hands do. What she wants comes from
// whoever calls this: a chapter, or MotherSenses.
class MotherMind
{
public:
	// Somewhere she can look into or at
	struct Window
	{
		glm::vec3 Place{ 0.0f }, Normal{ 1.0f, 0.0f, 0.0f }; // The middle of the pane, and the way out of the house
		glm::vec3 Roof{ 0.0f }; // Where her other hand holds on. 0: nowhere
		float Aside = 0.0f;     // She stands this many metres to the right of it, so that her neck bends to the left.
	};

	void Wake(Stage& stage, MotherBody& body);
	void Update(float dt); // Before the stage's

	void SetMode(MotherMode mode)
	{
		if (mode != std::exchange(m_Mode, mode))
			m_ModeTime = 0.0f;
	}
	MotherMode GetMode() const { return m_Mode; }

	// Goes there on foot, and stays there looking this way (0: as she comes). Doesn't change what she looks at. It can be
	// called in every picture: the same place again changes nothing.
	void GoTo(const glm::vec3& place, const glm::vec3& facing = glm::vec3(0.0f));
	void Stand(); // Where she is
	bool IsThere() const { return m_IsThere; }

	// Her eyes. Only one of these counts, the last one.
	void LookAhead();                        // Looks around a little by herself
	void LookAt(const glm::vec3& place, float reach = 0.0f, float distance = 0.0f, float roll = 0.0f); // reach: 1 puts her head right in front of it
	// Puts her head in one place, and looks at another one from there.
	void PoseHead(const glm::vec3& head, const glm::vec3& target, float roll = 0.0f);
	// Walks there, lowers her head to it, looks in, and after a while turns her head upside down
	void LookInto(const Window& window);
	// Comes and brings her face this close to somebody. Call it in every picture with the place of their eyes. One of
	// her hands reaches for them. After a while she turns her head upside down here too.
	void LookClosely(const glm::vec3& eyes, float distance = 2.3f);
	float GetCloseTime() const { return m_CloseTime; } // Seconds since her face arrived there. 0: it hasn't yet
	bool IsUpsideDown() const { return m_CloseTime > TurnsAfter; }
	const std::optional<glm::vec3>& GetTap() const { return m_Tapped; } // Where her finger has just touched a window

	float SpeedShare = 1.0f; // Slows her down, or lets her hurry
	bool HoldsBelly = true; // If not, whoever changes it says what these two hands do.
	// While she gives birth: how hard she presses, and how far she has come down to what lies below her. Both 0 to 1
	float Strains = 0.0f, Lowers = 0.0f;
	float TurnsAfter = 5.0f; // Seconds of looking at something close until she turns her head

private:
	struct Gait
	{
		float Height, Speed, StepTime, StepHeight, Firmness, Turn, Breaths, Depth, Stillness;
	};
	static const Gait& GetGait(MotherMode mode);
	void UpdateGait(float dt);
	void UpdateWay(float dt);
	void UpdateEyes(float dt);
	void UpdateHands(float dt);

	Stage* m_Stage = nullptr;
	MotherBody* m_Body = nullptr;
	MotherMode m_Mode = MotherMode::Walk;
	float m_ModeTime = 0.0f; // Seconds since she began to move like that
	Gait m_Now{};
	float m_Speed = 0.0f;

	std::optional<glm::vec3> m_Goal;
	glm::vec3 m_Facing{ 0.0f };
	bool m_IsThere = true;

	enum class Eyes { Ahead, Place, Posed, Close } m_Eyes = Eyes::Ahead;
	glm::vec3 m_HeadPlace{ 0.0f };
	glm::vec3 m_Place{ 0.0f };
	float m_Reach = 0.0f, m_Distance = 0.0f, m_Roll = 0.0f;
	float m_GlanceTime = 3.0f;
	std::optional<glm::vec3> m_Glance;
	struct Closeup // Something that she looks at from close by
	{
		Window At;
		float Distance = 2.6f;
		bool IsSomebody = false;
	};
	void ComeClose();
	std::optional<Closeup> m_Close;
	float m_CloseTime = 0.0f, m_TapTime = 0.0f;
	glm::vec3 m_Tap{ 0.0f };
	std::optional<glm::vec3> m_Tapped;
};
