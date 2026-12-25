#pragma once

#include "ChildBody.h"
#include "Stage.h"
#include "Standing.h"

#include <cstdint>
#include <optional>
#include <random>

// What a child does right now
enum class ChildMode
{
	Plays,   // Runs about in bursts, stops suddenly, and looks at things
	Stares,  // Has seen somebody, and only its head moves
	Creeps,  // Comes closer, slowly and low
	Flees,   // Away from something, as fast as it can
	Stands   // Tries to stand upright like you do. It is terrible at it, and learns.
};
const char* GetName(ChildMode mode);

// Moves one of the children. They are quick and never calm for long: a burst of steps, a sudden stop, the head turned
// to something else. While they run, the head dangles as if nobody held it. When they look at you, it is dead still.
class ChildMind
{
public:
	void Wake(Stage& stage, ChildBody& body, uint32_t seed = 1);
	void Update(float dt); // Before the body and the stage

	void SetMode(ChildMode mode);
	ChildMode GetMode() const { return m_Mode; }
	// Where it plays: it never goes further than this from there.
	void PlayAround(const glm::vec3& middle, float radius) { m_Home = middle, m_Radius = radius; }
	// Somebody's eyes, for staring and creeping
	void Watch(const std::optional<glm::vec3>& eyes) { m_Watched = eyes; }

	float Energy = 1.0f; // How quickly everything happens

	// How it learns to stand. Every try is a few lessons for it.
	struct Tries
	{
		uint32_t Count = 0;
		float Longest = 0.0f, Now = 0.0f; // Seconds on its feet
	};
	const Tries& GetTries() const { return m_Tries; }
	StandingSchool& GetSchool() { return *m_School; }
	bool IsUpright() const { return m_Part == Part::Balances; }

private:
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }
	void Play(float dt);
	void UpdateHead(float dt);
	void TryToStand(float dt);
	void Row(float share); // Its arms, for balance

	Stage* m_Stage = nullptr;
	ChildBody* m_Body = nullptr;
	std::mt19937 m_Luck;
	ChildMode m_Mode = ChildMode::Plays;
	glm::vec3 m_Home{ 0.0f };
	float m_Radius = 6.0f;
	std::optional<glm::vec3> m_Watched;

	// Playing: it either runs to a goal or has stopped.
	glm::vec3 m_Goal{ 0.0f };
	float m_Runs = 0.0f, m_Waits = 0.5f, m_Speed = 0.0f; // Seconds that are left, and metres per second
	// Its head
	glm::vec3 m_LooksAt{ 0.0f };
	float m_NextLook = 0.0f, m_Tilt = 0.0f, m_Loose = 0.0f;
	glm::vec2 m_Swing{ 0.0f }, m_SwingSpeed{ 0.0f }; // A pendulum: to its right, and ahead
	glm::vec3 m_LastMove{ 0.0f };
	// Standing up
	enum class Part { OnAllFours, Rises, Balances, Falls, Sits };
	void Next(Part part) { m_Part = part, m_PartTime = 0.0f; }
	Part m_Part = Part::OnAllFours;
	float m_PartTime = 0.0f, m_Upright = 0.0f;
	Tries m_Tries;
	Standing m_Standing;
	StandingMind m_Balance;
	std::unique_ptr<StandingSchool> m_School;
};
