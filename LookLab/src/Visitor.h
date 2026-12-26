#pragma once

#include "Pillar/ECS/Entity.h"
#include "Pillar/Renderer/Renderer3D.h"

#include <glm/glm.hpp>

class Place;
class Stage;

// Your eyes in the lab. They fly, or walk on two legs like in a game, and carry a torch.
class Visitor
{
public:
	void Load(Stage& stage, Place& place);
	void Update(float dt); // Before the stage: what the keys and the mouse ask for
	void Follow(float dt); // After it: where walking has led
	void LetGo();          // Of the mouse pointer

	void PutAt(const glm::vec3& eye, const glm::vec3& target);
	void PutAt(const glm::vec3& eye, float yaw, float pitch);
	void SetFlying(bool flies);
	bool IsFlying() const { return m_Flies; }
	bool HasMouse() const { return m_HasMouse; } // The pointer is hidden, and the mouse turns the head.

	Pillar::SceneView GetView(float shape) const; // shape: width / height
	glm::vec3 GetAhead() const;
	const glm::vec3& GetEye() const { return m_Eye; }
	float GetYaw() const { return m_Yaw; }
	float GetPitch() const { return m_Pitch; }

	float FieldOfView = 60.0f;
	float Pace = 1.0f; // How fast it flies

private:
	void Turn();

	Stage* m_Stage = nullptr;
	Pillar::Entity m_Body, m_Torch;
	glm::vec3 m_Eye{ 0.0f, 1.62f, 0.0f }, m_Beam{ 0.0f, 0.0f, -1.0f };
	float m_Yaw = 0.0f, m_Pitch = 0.0f, m_Low = 0.0f, m_Walked = 0.0f, m_Swing = 0.0f;
	bool m_Flies = true, m_HasMouse = false, m_Holds = false;
	int m_Settles = 0; // The physics needs a picture until it knows about a jump to somewhere else.
};
