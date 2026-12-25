#pragma once

#include "Player.h"
#include "Stage.h"

#include <glm/glm.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

// What you do with your hands: open doors, switch lamps, pick small things up and throw them, and get into a hiding
// place. One key is enough for all of that. What it does depends on what you look at.
class Grip
{
public:
	void Wake(Stage& stage, Player& you);
	// Before yours. While isFree is false, somebody else decides what your hands do.
	void Update(float dt, bool isFree);
	void Follow(float dt); // After yours: what you hold goes along.

	const std::string& GetHint() const { return m_Hint; } // What the key does now, such as "open the door". Empty: nothing
	const std::optional<glm::vec3>& GetTouch() const { return m_Touch; } // What your left hand reaches for
	bool HoldsThing() const { return static_cast<bool>(m_Held); }

	// In a hiding place only your head moves.
	bool IsHiding() const { return m_Place >= 0; }
	const HouseBody::HidingPlace* GetPlace() const { return IsHiding() ? &m_Stage->House.GetHidingPlaces()[m_Place] : nullptr; }
	float GetCover() const; // How much coats and curtains hide of you, from 0 to 1
	void LetGo();           // Of everything. Somebody pulls you out of there.

private:
	enum class Kind { Nothing, Door, Lamp, Thing, Place, Car };
	struct Target
	{
		Kind What = Kind::Nothing;
		int Number = -1;
		glm::vec3 Point{ 0.0f };
	};
	Target Look() const;
	void Use(const Target& target);
	void Touch(const glm::vec3& point, float seconds) { m_Touch = point, m_TouchTime = seconds; }
	void Throw();
	void Hide(float dt, bool uses);

	Stage* m_Stage = nullptr;
	Player* m_You = nullptr;
	std::string m_Hint;
	std::optional<glm::vec3> m_Touch;
	float m_TouchTime = 0.0f, m_Time = 0.0f;

	Pillar::Entity m_Held, m_Thrown;
	glm::vec3 m_Throw{ 0.0f }; // How fast it leaves your hand
	int m_ThrowSteps = 0;
	float m_Flies = 0.0f;      // For so many more seconds, what it hits is your doing.
	float m_NextThud = 0.0f;

	int m_Place = -1;
	float m_PlaceTime = 0.0f;
	bool m_IsLeaving = false, m_HasShut = false;
	glm::vec3 m_From{ 0.0f };
};
