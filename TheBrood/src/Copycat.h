#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

// Things that you do and that others can copy
enum class Deed : uint8_t
{
	Crouches,
	Rises,
	Jumps,
	Coughs,
	Runs,
	OpensDoor,
	ShutsDoor,
	LightOn,
	LightOff,
	Count
};
const char* GetName(Deed deed);

// What a child has seen or heard you do, and wants to do as well. It takes a while until it tries, it isn't good at it,
// and it gets better every time. Now and then something comes back much later, when you have long forgotten it.
class Copycat
{
public:
	explicit Copycat(uint32_t seed = 1) : m_Luck(seed) {}

	// Something that you have just done, and how well it could see and hear that, each from 0 to 1. Returns whether it
	// wants to do that too.
	bool Notice(Deed what, float time, float seen, float heard, int thing = -1);

	struct Try
	{
		Deed What = Deed::Coughs;
		int Thing = -1;       // Which door
		uint32_t Times = 1;   // It coughs three times where you have coughed once.
		float Skill = 0.0f;   // 0 fails completely, 1 is as good as you
		bool IsMemory = false; // Nobody has just done it. It came back.
	};
	// What it tries now, if anything. Ask only when it has nothing better to do.
	std::optional<Try> Next(float time);

	float GetSkill(Deed what) const;
	size_t GetCount() const { return m_Wishes.size(); } // How many things it has in mind
	void Forget() { m_Wishes.clear(); }

	static constexpr size_t MostWishes = 4; // More don't fit into such a small head.

private:
	struct Wish
	{
		Deed What;
		int Thing;
		float When;
		bool IsMemory;
	};
	float Pick(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_Luck); }

	std::vector<Wish> m_Wishes;
	std::array<uint32_t, static_cast<size_t>(Deed::Count)> m_Tried{};
	std::mt19937 m_Luck;
};
