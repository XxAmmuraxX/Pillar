#pragma once

#include "BroodVoices.h"
#include "MotherMind.h"
#include "Senses.h"
#include "Stage.h"

#include <functional>
#include <optional>
#include <random>
#include <vector>

// What the Matriarch is up to
enum class MotherWish
{
	Strolls,  // Goes her round through the street
	LooksIn,  // Through a window on her way
	Listens,  // Has heard something, and doesn't move
	Searches, // Looks around where that was
	Notices,  // Has seen something. Only her head moves.
	Hunts,    // Has seen you
	Peers,    // You are in a house. She looks for you through its windows.
	Reaches,  // Breaks one of them, and feels for you with her long hand
	Takes,    // Holds you in front of her face. She thinks that you are one of hers.
	Soothes   // Hums to you. After that, she brings you home.
};
const char* GetName(MotherWish wish);

// Decides what she does: goes her round, is curious about noises, looks for you, and hunts you. She never wants to hurt
// you. She takes everything small that runs around in the evening for one of her children, and puts it to bed.
class MotherWill
{
public:
	// A place on her round
	struct Stop
	{
		glm::vec3 Place{ 0.0f };
		std::optional<MotherMind::Window> Window; // She looks in there.
		float Seconds = 0.0f;                     // How long she stays
		bool Rests = false;                       // Lies down, such as on a roof
	};
	void Wake(Stage& stage, MotherBody& body, MotherMind& mind, MotherVoice& voice, uint32_t seed = 1);
	void SetRound(std::vector<Stop> stops) { m_Round = std::move(stops), m_Stop = 0; }

	// All there is to know about you in this moment. What she finds out about it is up to her eyes and ears.
	struct You
	{
		Senses::Sight Sight;
		glm::vec3 Velocity{ 0.0f };
		bool IsInside = false;
	};
	void Update(float dt, const You& you); // Before her mind's

	// The best window for looking at a place inside a house. Without one she waits in front of it.
	std::function<std::optional<MotherMind::Window>(const glm::vec3& place)> FindWindow;
	// What can be looked through, such as glass, isn't one of these.
	uint16_t SightMask = Stage::GroundBit | Stage::LooseBit | HouseBody::DoorBit;

	// One of her children has called for her.
	void ComeTo(const glm::vec3& place);
	// Now she lets go of you, and forgets about you for a while.
	void LetGo(float peace = 25.0f);

	MotherWish GetWish() const { return m_Wish; }
	float GetTime() const { return m_Time; }   // Seconds since she began with that
	bool HasYou() const { return m_Wish == MotherWish::Takes || m_Wish == MotherWish::Soothes; }
	const glm::vec3& GetHold() const { return m_Hold; } // Where your eyes are while she has you
	float GetBlack() const; // How dark it is around you while she pulls you out of a house, from 0 to 1
	// How afraid you have to be: 0 is not at all, 1 is running for your life
	float GetFear() const { return m_Fear; }
	const Senses& GetSenses() const { return m_Senses; }

private:
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }
	void Want(MotherWish wish);
	void GoOn(); // To the next stop
	bool Hears(); // Whether she has heard something that she wants to look at
	void Search(const glm::vec3& place);
	void Reach(); // Through the window that she looks into

	Stage* m_Stage = nullptr;
	MotherBody* m_Body = nullptr;
	MotherMind* m_Mind = nullptr;
	MotherVoice* m_Voice = nullptr;
	Senses m_Senses;
	std::mt19937 m_Luck;

	std::vector<Stop> m_Round;
	size_t m_Stop = 0;
	MotherWish m_Wish = MotherWish::Strolls;
	float m_Time = 0.0f, m_Stays = 0.0f, m_Peace = 0.0f, m_Fear = 0.0f, m_Changed = 0.0f;
	glm::vec3 m_Place{ 0.0f };  // Of a noise, or where she saw you last
	glm::vec3 m_Hold{ 0.0f }, m_HoldFrom{ 0.0f };
	std::optional<MotherMind::Window> m_Window;
	float m_Watches = 0.0f; // Seconds that she has seen you through a window
	glm::vec3 m_Feels{ 0.0f }, m_HandAt{ 0.0f }; // Where her hand wants to go, and how far it has got
	bool m_IsPulled = false; // You were in a house when she got you.
};
