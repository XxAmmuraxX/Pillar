#pragma once

#include "ChildBody.h"
#include "Stage.h"
#include "Standing.h"

#include "Pillar/Ways/WayMap.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <vector>

// What a child does right now
enum class ChildMode
{
	Plays,   // Runs about in bursts, stops suddenly, and looks at things
	Stares,  // Has seen somebody, and only its head moves
	Creeps,  // Comes closer, slowly and low
	Flees,   // Away from something, as fast as it can
	Goes,    // Somewhere, because it wants something there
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
	// Where it can walk. Without a map it goes straight ahead, which is good enough for a street.
	void UseWays(const Pillar::WayMap* ways) { m_Ways = ways; }
	// For Goes: in metres per second. It looks where it goes.
	void GoTo(const glm::vec3& place, float speed);
	bool IsThere() const { return m_IsThere; }
	// The corner that it walks to next. Nothing: it doesn't follow a map.
	std::optional<glm::vec3> GetNextCorner() const { return m_Corner < m_Way.size() ? std::optional(m_Way[m_Corner]) : std::nullopt; }
	// All corners that are still to come
	std::vector<glm::vec3> GetWay() const { return { m_Way.begin() + std::min(m_Corner, m_Way.size()), m_Way.end() }; }
	const Standing& GetStanding() const { return m_Standing; }

	// While it stares, it holds its head as high above the ground as this, and tilted this far to its right (in
	// radians). So it can copy how somebody else holds theirs. Without it: as it likes
	struct Posture
	{
		float EyeHeight = 1.4f, Tilt = 0.0f;
	};
	void Hold(const std::optional<Posture>& posture) { m_Posture = posture; }
	bool OnlyHead = false; // While it stares, its body doesn't turn along.
	std::vector<const ChildBody*> Others; // It leaves some room between itself and them. They have to live as long as it.
	void Jerk(float strength) { m_Jerk = strength; } // Its body jumps, such as when it coughs.
	void Push(const glm::vec3& change); // Somebody pushes it, in metres per second. While it stands, that is hard to bear.

	float Energy = 1.0f; // How quickly everything happens

	// How it learns to stand. Every try is a few lessons for it.
	struct Tries
	{
		uint32_t Count = 0;
		float Longest = 0.0f, Now = 0.0f; // Seconds on its feet
	};
	const Tries& GetTries() const { return m_Tries; }
	const StandingSchool& GetSchool() const { return *m_School; }
	bool IsUpright() const { return m_Part == Part::Balances; }
	bool IsHeld = false; // Somebody holds its hand. That really holds it up.

private:
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }
	void Play(float dt);
	// Along the map, around corners. Returns whether it is there.
	bool Follow(const glm::vec3& target, float speed, float turnSpeed, float dt);
	bool IsHolding() const { return m_Mode == ChildMode::Stares && m_Posture && m_Watched; }
	void HoldHead(float dt);
	void MakeRoom();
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
	// Its way
	const Pillar::WayMap* m_Ways = nullptr;
	std::vector<glm::vec3> m_Way;
	size_t m_Corner = 0;
	glm::vec3 m_WayTo{ 0.0f }, m_GoesTo{ 0.0f }, m_StuckAt{ 0.0f };
	float m_WayAge = 0.0f, m_GoesAt = 1.0f, m_StuckFor = 0.0f;
	bool m_IsThere = true;
	std::optional<Posture> m_Posture;
	std::optional<glm::vec3> m_HeldAt; // Where its eyes are in the air
	bool m_Shifts = false;
	float m_Jerk = 0.0f;
	glm::vec2 m_Pushed{ 0.0f }; // To its right, and ahead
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
