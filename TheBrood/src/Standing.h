#pragma once

#include "Pillar/Brains/BrainTrainer.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <future>
#include <memory>
#include <random>
#include <vector>

// Somebody who stands upright and isn't good at it: a tall body on one thick leg, with a heavy head on a loose neck.
// Left alone, it falls over within a second. What it can do about that: press with its toes, bend at the hips, and row
// with its arms. This is what happens to a child in the game, and also the small world in which it practises.
struct Standing
{
	// All of these are to its right (x) and ahead (y), in radians and radians per second.
	glm::vec2 Lean{ 0.0f }, LeanSpeed{ 0.0f }; // Of the whole body
	glm::vec2 Hips{ 0.0f }, HipsSpeed{ 0.0f }; // The upper body, seen from the leg
	glm::vec2 Arms{ 0.0f }, ArmsSpeed{ 0.0f };
	glm::vec2 Head{ 0.0f }, HeadSpeed{ 0.0f }; // It swings below the bent neck.
	glm::vec2 Toes{ 0.0f };

	// What a brain decides, each from -1 to 1
	struct Moves
	{
		glm::vec2 Toes{ 0.0f }, Hips{ 0.0f }, Arms{ 0.0f };
	};
	// The push is a sudden change of its speed, such as from a gust of wind or its own steps.
	void Step(const Moves& moves, const glm::vec2& push, float seconds);
	bool HasFallen() const { return glm::length(Lean) > MostLean; }

	static constexpr float MostLean = 0.42f;
	static constexpr float TurnTime = 0.05f; // It thinks 20 times a second.
	static constexpr uint32_t Sees = 18, Does = 6;
	void See(const Moves& last, float* out) const;
};

// A brain that keeps somebody standing, and what it did last
class StandingMind
{
public:
	void Use(std::shared_ptr<const Pillar::Brain> brain) { m_Brain = std::move(brain); }
	// Lets this body live on for a moment.
	void Update(Standing& body, const glm::vec2& push, float seconds);
	void Reset();

private:
	std::shared_ptr<const Pillar::Brain> m_Brain;
	Standing::Moves m_Moves, m_Before; // It feels everything a moment late, like toddlers do.
	Standing m_Felt;
	float m_Wait = 0.0f;
};

// Where a child learns to stand. In its sleep, so to speak: a hundred copies of it try at the same time, in a world
// that takes no time. The game decides how much of that it gets, so it can be watched getting better.
class StandingSchool
{
public:
	explicit StandingSchool(uint32_t seed = 1);
	~StandingSchool();

	void TeachLesson(); // Takes a few milliseconds.
	struct Report
	{
		uint32_t Lessons = 0;
		float SecondsUp = 0.0f; // How long its copies stood in the last lessons before they fell
		std::shared_ptr<const Pillar::Brain> Brain;
	};
	const Report& GetReport() const { return m_Report; }

	// The same in the background. A new request while the last one is running is added to it.
	void Practise(uint32_t lessons);
	void Update(); // Looks if it is done. Call it now and then.
	bool IsPractising() const { return m_Work.valid(); }

private:
	struct Pupil
	{
		Standing Body;
		StandingMind Mind;
		Standing::Moves Last;
		Standing Felt;
		float Time = 0.0f, NextPush = 0.0f;
	};
	void Begin(Pupil& pupil);
	Report Teach(Report before); // What it knows after one more lesson

	static constexpr uint32_t s_Pupils = 96;
	Pillar::BrainTrainer m_Trainer;
	std::mt19937 m_Luck;
	std::vector<Pupil> m_Class;
	std::vector<float> m_Seen, m_Moves, m_Rewards;
	std::vector<uint8_t> m_Ended, m_Stopped;
	Report m_Report;
	uint32_t m_Wanted = 0;
	std::future<Report> m_Work;
};
