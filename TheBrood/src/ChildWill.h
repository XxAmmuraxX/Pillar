#pragma once

#include "BroodVoices.h"
#include "ChildMind.h"
#include "Copycat.h"
#include "HouseWays.h"
#include "Player.h"
#include "Senses.h"

#include <deque>
#include <functional>
#include <optional>
#include <random>
#include <string>

// What a child is up to
enum class ChildWish
{
	Plays,   // Nobody is there.
	Looks,   // Goes where it has heard something
	Mirrors, // Sits in front of you, as high as you are, and tilts its head when you do
	Follows, // Comes closer whenever you don't look at it
	Copies,  // Tries something that it has seen you do
	Flees    // You have frightened it, and it cries for its mother.
};
const char* GetName(ChildWish wish);

// Decides what a child does. It isn't dangerous, it is curious. It has never seen somebody so small who stands on two
// legs, and wants to be like that. But it is loud, and its mother is never far away.
class ChildWill
{
public:
	void Wake(Stage& stage, ChildBody& body, ChildMind& mind, ChildVoice& voice, uint32_t seed = 1);

	// All there is to know about you in this moment
	struct You
	{
		Senses::Sight Sight;
		glm::vec3 Gaze{ 0.0f, 0.0f, -1.0f }; // Which way you look
		float Lean = 0.0f;                   // -1 to the left, 1 to the right
		const std::vector<Player::Note>* Diary = nullptr;
	};
	void Update(float dt, const You& you); // Before its mind's

	// The doors of the house around it. It can only use them once it has seen how that works.
	struct Doors
	{
		std::function<int(const glm::vec3& place, float reach, std::optional<bool> isOpen)> Find; // The nearest one like that, or -1
		std::function<glm::vec3(int door)> GetHandle;
		std::function<glm::vec3(int door, const glm::vec3& from)> GetFront; // Where to stand on this side of it
		std::function<bool(int door)> IsOpen;
		std::function<void(int door, bool open, float seconds)> Move;
	};
	Doors House;
	// Where one can walk while some doors are shut, and where if there were no doors. The first is for those who don't
	// know how a door works. Whoever does, takes the second and opens what is in the way.
	const Pillar::WayMap* Ways = nullptr;
	const Pillar::WayMap* WaysThroughDoors = nullptr;
	void LiveIn(HouseBody& house, const HouseWays& ways); // Sets all of that.
	// It cries, or wants to show its mother what it has found.
	std::function<void(const glm::vec3& place)> OnCall;

	ChildWish GetWish() const { return m_Wish; }
	std::string Tell() const; // Such as "copies you: opens a door"
	const Copycat& GetMemory() const { return m_Memory; }
	const Senses& GetSenses() const { return m_Senses; }
	const std::optional<Copycat::Try>& GetTry() const { return m_Try; } // While it copies something
	bool KnowsDoors() const { return m_Memory.GetSkill(Deed::OpensDoor) > 0.45f; }

private:
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }
	void Want(ChildWish wish, float seconds);
	void ReadDiary(const You& you);
	void Copy(float dt, const You& you);
	void OpenWay(float dt);

	Stage* m_Stage = nullptr;
	ChildBody* m_Body = nullptr;
	ChildMind* m_Mind = nullptr;
	ChildVoice* m_Voice = nullptr;
	Senses m_Senses;
	Copycat m_Memory;
	std::mt19937 m_Luck;

	ChildWish m_Wish = ChildWish::Plays;
	float m_Time = 0.0f, m_Lasts = 0.0f, m_Clock = 0.0f; // Seconds: in this wish, until it is over, and altogether
	size_t m_Read = 0;            // How much of your diary it knows
	glm::vec3 m_Place{ 0.0f };    // Of a noise
	std::optional<Copycat::Try> m_Try;
	uint32_t m_Done = 0;          // How often it has coughed, jumped or rattled by now
	float m_Next = 0.0f, m_Dazzled = 0.0f, m_NextCall = 12.0f, m_Shy = 0.0f, m_AtDoor = 0.0f;
	glm::vec3 m_LastHead{ 0.0f };
	struct Seen { float Time, EyeHeight, Lean; };
	std::deque<Seen> m_Seen;      // How you held yourself in the last seconds. It is always a little late.
};
