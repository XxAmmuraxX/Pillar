#pragma once

#include "MotherBody.h"
#include "Stage.h"

#include <array>
#include <optional>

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
	};

	void Wake(Stage& stage, MotherBody& body);
	void Update(float dt); // Before the stage's

	void SetMode(MotherMode mode) { m_Mode = mode; }
	MotherMode GetMode() const { return m_Mode; }

	// Goes there on foot, and stays there looking this way (0: as she comes). Doesn't change what she looks at.
	void GoTo(const glm::vec3& place, const glm::vec3& facing = glm::vec3(0.0f));
	void Stand(); // Where she is
	bool IsThere() const { return m_IsThere; }

	// Her eyes. Only one of these counts, the last one.
	void LookAhead();                        // Looks around a little by herself
	void LookAt(const glm::vec3& place, float reach = 0.0f, float distance = 0.0f, float roll = 0.0f); // reach: 1 puts her head right in front of it
	// Walks there, lowers her head to it, looks in, and after a while turns her head upside down
	void LookInto(const Window& window);
	bool IsLookingInto() const { return m_Window.has_value() && m_WindowTime > 0.0f; }
	float GetWindowTime() const { return m_WindowTime; } // Seconds since her face arrived there
	bool IsUpsideDown() const { return m_WindowTime > s_TurnsAfter; }

	float SpeedShare = 1.0f; // Slows her down, or lets her hurry
	bool HoldsBelly = true;

	static constexpr float s_WindowDistance = 11.8f; // From the window to the middle of her body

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
	Gait m_Now{};
	float m_Speed = 0.0f;

	std::optional<glm::vec3> m_Goal;
	glm::vec3 m_Facing{ 0.0f };
	bool m_IsThere = true;

	enum class Eyes { Ahead, Place, Window } m_Eyes = Eyes::Ahead;
	glm::vec3 m_Place{ 0.0f };
	float m_Reach = 0.0f, m_Distance = 0.0f, m_Roll = 0.0f;
	float m_GlanceTime = 3.0f;
	std::optional<glm::vec3> m_Glance;
	std::optional<Window> m_Window;
	float m_WindowTime = 0.0f, m_TapTime = 0.0f;
	glm::vec3 m_Tap{ 0.0f };
	static constexpr float s_TurnsAfter = 5.0f;
};
