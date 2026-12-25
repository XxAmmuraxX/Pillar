#pragma once

#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <unordered_map>
#include <vector>

// The Matriarch as an object of a scene: her model, and the small things that never stop. She breathes, her eyes
// close now and then, and the young in her belly move. How she walks and what she wants is somewhere else.
class MotherBody
{
public:
	// Adds her to the scene. False if her model is missing, which is logged.
	bool Load(Pillar::Scene& scene, const glm::vec3& place = glm::vec3(0.0f), float yaw = 0.0f);
	void Update(float dt);

	explicit operator bool() const { return static_cast<bool>(Root); }
	// One of her bones, such as "Head" or "Cradle.A.Hand". Logs an error if there is none with this name.
	Pillar::Entity Bone(const std::string& name) const;

	Pillar::Entity Root; // Holds the meshes and the bones.
	Pillar::Entity Body; // The bone that all others hang on

	// What others may turn up and down
	float BreathsPerMinute = 9.0f;
	float BreathDepth = 1.0f;    // 1 is calm. 2 is after running.
	float MouthOpen = 0.0f;      // 0 to 1
	float EyesOpen = 1.0f;       // 0 to 1. She also blinks by herself.
	float YoungRestless = 1.0f;  // How much the young move

private:
	struct Rest
	{
		Pillar::Entity Entity;
		glm::vec3 Position{ 0.0f };
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
	};
	Rest Remember(const std::string& name) const;
	void ShowPores() const;

	std::unordered_map<std::string, Pillar::Entity> m_Bones;
	Rest m_BreathLeft, m_BreathRight, m_Belly, m_Jaw, m_Lids[4]; // Upper left, upper right, lower left, lower right
	struct Young
	{
		Rest Body, Head;
		std::vector<Rest> Limbs;
		float Twitch = 0.0f, NextTwitch = 1.0f, Phase = 0.0f;
	};
	std::vector<Young> m_Young;
	std::vector<Rest> m_Pushes;
	std::vector<glm::vec2> m_PushTimes; // How far in each one is, and how long until the next
	float m_Breath = 0.0f, m_Time = 0.0f, m_NextBlink = 4.0f, m_Blink = 0.0f;
};
