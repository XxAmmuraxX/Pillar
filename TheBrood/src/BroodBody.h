#pragma once

#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <unordered_map>
#include <vector>

// What the Matriarch and her children have in common: a model with bones, a carrier that walks, a neck, arms, and a
// face that breathes, blinks and opens its mouth.
class BroodBody
{
public:
	explicit operator bool() const { return static_cast<bool>(Root); }
	void Show(bool visible) const;
	// Moves all of it to a place on the ground, as long as it isn't awake.
	void PutAt(const glm::vec3& place, float yaw) const;
	// One of the bones, such as "Head" or "Cradle.A.Hand". Logs an error if there is none with this name.
	Pillar::Entity Bone(const std::string& name) const;

	// How to move it, once it is awake
	Pillar::CreatureComponent& Walk() const { return Pillar::Entity(Walker).GetComponent<Pillar::CreatureComponent>(); }
	Pillar::NeckComponent& Neck() const { return Pillar::Entity(Head).GetComponent<Pillar::NeckComponent>(); }
	Pillar::ArmComponent& Arm(const std::string& name) const { return Bone(name + ".Hand").GetComponent<Pillar::ArmComponent>(); }
	// A neck only knows where the head begins: at the top of the skull. What counts is where the eyes are, and they are well
	// below that. These two aim the eyes, turned by roll around the way they look. Whoever calls them sets the rest of the
	// neck, such as its Reach. PlaceEyes also puts them there, exactly when Reach is 1.
	void AimEyes(const glm::vec3& target, float roll) const;
	void PlaceEyes(const glm::vec3& eyes, const glm::vec3& target, float roll) const;
	// Walks this way and turns to look there. Metres per second, and radians per second
	void Steer(glm::vec3 way, float speed, float turnSpeed) const;
	// Turns on the spot.
	void TurnTo(const glm::vec3& way, float turnSpeed) const;

	glm::vec3 GetForward() const;
	glm::vec3 GetPlace() const; // Of the middle of the body
	glm::vec3 GetEyes() const;  // The place between them
	glm::vec3 GetEyesApart() const; // From there to one of them. The other one is on the other side.
	glm::vec3 GetFace() const;  // Its middle, between the eyes and the mouth
	glm::vec3 GetGaze() const;  // Which way the face looks

	Pillar::Entity Root; // Holds the meshes and the bones.
	Pillar::Entity Body; // The bone that all others hang on
	Pillar::Entity Head;
	// Carries the Body. Bones point along Y, but whoever walks has to stand along Y and look along -Z.
	Pillar::Entity Walker;
	std::vector<Pillar::Entity> Soles; // Below each foot, on the ground

	// What others may turn up and down
	float BreathsPerMinute = 9.0f;
	float BreathDepth = 1.0f;    // 1 is calm. 2 is after running.
	float GetBreath() const { return m_Breath; } // 0 begins to breathe in, 0.38 to breathe out, and so on until 1.
	float MouthOpen = 0.0f;      // 0 to 1
	float EyesOpen = 1.0f;       // 0 to 1. It also blinks by itself.

protected:
	// How a bone was built, to move it from there
	struct Rest
	{
		Pillar::Entity Entity;
		glm::vec3 Position{ 0.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };

		void Move(const glm::vec3& along) const;
		void Turn(float angle, const glm::vec3& axis) const;
	};
	Rest Remember(const std::string& name) const;
	bool Has(const std::string& name) const { return m_Bones.count(name) > 0; }

	bool LoadModel(Pillar::Scene& scene, const std::string& name, const glm::vec3& place, float yaw, float scale);
	// Pores for skin that is seen from close by. scale: how often the small picture repeats across the large one
	void ShowPores(float scale, float strength) const;
	void AddWalker(const Pillar::Collider3DComponent& collider, float mass);
	// The place where a foot stands: on the ground below the bone, and this far along it
	Pillar::Entity AddSole(const std::string& foot, float ahead);
	Pillar::LegComponent& AddLeg(const std::string& foot, float ahead, uint32_t parts, float thickness);
	void AddSoft(const std::string& bone, float firmness, float bounce, float limit, float down);

	// Breathing in and out, from 0 to about 1. Moves the sides, the lids and the jaw.
	float UpdateFace(float dt, float sides);

	float m_LidUp = -0.95f, m_LidDown = 0.42f;         // How far they turn until the eye is shut
	float m_JawShut = 0.070f, m_JawOpen = 0.64f;
	float m_BlinkSeconds = 0.55f;
	float m_EyesDown = 0.0f, m_EyesAhead = 0.0f; // Where they are, seen from the top of the skull, in metres

private:
	std::unordered_map<std::string, Pillar::Entity> m_Bones;
	Rest m_BreathLeft, m_BreathRight, m_Jaw, m_Lids[4]; // Upper left, upper right, lower left, lower right
	float m_Breath = 0.0f, m_NextBlink = 4.0f, m_Blink = 0.0f;
};

// From 0 to 1 and back, slower in and out
float Bump(float t);
// From 0 to 1, slower in and out
float Smooth(float t);
