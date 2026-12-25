#pragma once

#include "BroodBody.h"

// The Matriarch as an object of a scene: her model, and the small things that never stop. She breathes, her eyes
// close now and then, and the young in her belly move. What she wants is somewhere else (MotherMind).
class MotherBody : public BroodBody
{
public:
	// Adds her to the scene, standing here and looking along -Z, turned to the left by yaw. False if her model
	// is missing, which is logged.
	bool Load(Pillar::Scene& scene, const glm::vec3& place = glm::vec3(0.0f), float yaw = 0.0f);
	// Gives her legs that walk, a neck, hands that feel, and everything soft. Until then she is a statue. The scene
	// needs the systems of a Stage for this. Call it once, right after Load.
	void Wake();
	void Update(float dt); // Before the stage's

	// Lays the two hands on her belly that belong there, or lets go of it.
	void HoldBelly(bool holds) const;
	// How long her two huge limbs are in the air, in seconds, and how high. They are slower than the thin ones.
	void SetGiantSteps(float seconds, float height) const;
	static const std::vector<std::string>& GetArmNames();

	static constexpr float BellyDepth = 5.2f;   // How far her belly hangs below her middle
	static constexpr float BuiltHeight = 12.4f; // Of her middle, when CreatureComponent::Height is 1

	float YoungRestless = 1.0f;  // How much the young move
	// Takes one of the unborn out of her belly: to a place in the world, as far as share says (0 leaves it where it was)
	void CarryYoung(size_t number, const glm::vec3& place, const glm::quat& turn, float share, float size) const;
	void HideYoung(size_t number);

private:
	Rest m_Belly;
	struct Young
	{
		Rest Body, Head;
		std::vector<Rest> Limbs;
		float Twitch = 0.0f, NextTwitch = 1.0f, Phase = 0.0f;
		bool IsGone = false;
	};
	std::vector<Young> m_Young;
	std::vector<Rest> m_Pushes;
	std::vector<glm::vec2> m_PushTimes; // How far in each one is, and how long until the next
	float m_Time = 0.0f;

	// Legs are only bones, and push nothing. These go along with her feet, and do.
	struct Pusher
	{
		Pillar::Entity Object, Bone;
		glm::mat4 FromBone{ 1.0f };
	};
	std::vector<Pusher> m_Pushers;
	void AddPusher(const std::string& bone, const Pillar::Collider3DComponent& shape, const glm::vec3& along, const glm::quat& turned = glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
	void MovePushers();
};
