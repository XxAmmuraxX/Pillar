#pragma once

#include <glm/glm.hpp>

#include <functional>
#include <optional>
#include <vector>

// Something that can be heard by those who live here
struct Noise
{
	enum class Kind { Step, Voice, Thing };
	enum class By { You, Mother, Child, Nobody };
	glm::vec3 Place{ 0.0f };
	float Reach = 6.0f; // So many metres away it can just be heard.
	Kind What = Kind::Thing;
	By Who = By::You;
};

// Eyes and ears of somebody who lives here. A glimpse isn't enough to be sure: what is far away, low, in the dark or
// behind leaves takes longer until it is recognised as you.
class Senses
{
public:
	struct Settings
	{
		float Sight = 45.0f;  // So far away it can still recognise somebody who stands in the open, in metres
		float Angle = 1.0f;   // To each side of where it looks, in radians
		float Feels = 3.0f;   // So close it needs no eyes. Walls are in the way of this as well.
		float Certain = 1.0f; // Seconds until it is sure about somebody who stands right in front of it
		float Forgets = 9.0f; // Seconds until it is no longer sure at all
		float Hearing = 1.0f; // Multiplies how far away it hears something
	};
	Settings Ability;

	// What there is to see of you
	struct Sight
	{
		glm::vec3 Head{ 0.0f }, Chest{ 0.0f }, Feet{ 0.0f };
		float Speed = 0.0f;    // Metres per second. What moves is seen sooner.
		float Cover = 0.0f;    // Leaves around you: 0 none, 1 completely
		float Darkness = 0.0f; // 0 is in the evening sun, 1 is in a dark room
		bool HasLight = false; // A torch is seen from far away.
	};
	// Whether nothing is between two places
	using IsFree = std::function<bool(const glm::vec3& from, const glm::vec3& to)>;

	// eyes is the place between both of them, and apart is how far each one is from there. Two eyes see past a thin bar of
	// a window, which would hide you completely from a single one.
	void Look(float dt, const glm::vec3& eyes, const glm::vec3& gaze, const Sight& you, const IsFree& isFree, const glm::vec3& apart = glm::vec3(0.0f));
	// Says how much there is between its ears and a place: 0 is nothing, 1 a thick wall. That lets it hear half as far.
	using Between = std::function<float(const glm::vec3& place)>;
	void Listen(const glm::vec3& ears, const std::vector<Noise>& noises, const Between& between = {});

	// How much of you it sees right now, from 0 to 1, and how sure it is that you are there
	float GetSeen() const { return m_Seen; }
	float GetCertainty() const { return m_Certainty; }
	bool IsSure() const { return m_IsSure; }
	const std::optional<glm::vec3>& GetLastPlace() const { return m_LastPlace; } // Of your head, when it last saw you
	float GetTimeSince() const { return m_Since; }                                // In seconds

	struct Heard
	{
		glm::vec3 Place{ 0.0f };
		float Loudness = 0.0f; // From 0 to 1
		Noise::Kind What = Noise::Kind::Thing;
	};
	// The loudest that you have done since the last call
	std::optional<Heard> TakeNoise();

	void Forget();

private:
	float m_Seen = 0.0f, m_Certainty = 0.0f, m_Since = 1e6f;
	bool m_IsSure = false; // Once it is sure, it stays so until it has forgotten nearly everything.
	std::optional<glm::vec3> m_LastPlace;
	std::optional<Heard> m_Noise;
};
