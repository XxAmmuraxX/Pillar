#pragma once

#include "BigBody.h"
#include "CreatureFixture.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/WorldTransformSystem.h"
#include <algorithm>
#include <cmath>
#include <vector>

// A world with bodies that have necks, arms and soft parts
struct BodyWorld : CreatureWorld
{
	BodyWorld() { Bodies.OnAttach(Level.get()); }
	~BodyWorld() { Bodies.OnDetach(); }

	void Advance(float frame = Frame)
	{
		Physics.OnUpdate(frame);
		Creatures.OnUpdate(frame);
		Bodies.OnUpdate(frame);
	}
	void Play(float seconds, float frame = Frame)
	{
		for (int i = 0, count = static_cast<int>(std::lround(seconds / frame)); i < count; ++i)
			Advance(frame);
	}

	// Exactly what the renderer draws. Drawn() works it out for all objects.
	void Drawn() { Pillar::WorldTransformSystem::Update(*Level); }
	glm::mat4 Matrix(Pillar::Entity entity) { return entity.GetComponent<Pillar::WorldTransformComponent>().GetMatrix(); }
	glm::vec3 Seen(Pillar::Entity entity) { return Matrix(entity)[3]; }
	// The largest difference between two matrices without their places
	static float Turned(const glm::mat4& a, const glm::mat4& b)
	{
		float most = 0.0f;
		for (int column = 0; column < 3; ++column)
			for (int row = 0; row < 3; ++row)
				most = std::max(most, std::abs(a[column][row] - b[column][row]));
		return most;
	}

	Pillar::BodySystem Bodies{ &Physics };
};

// What a game does with the bones of a back: it sways and breathes, and the physics knows nothing about it.
class Bending
{
public:
	explicit Bending(const BigBody& big)
	{
		m_Bones = big.Back;
		m_Bones.push_back(big.Hips);
		for (Pillar::Entity bone : m_Bones)
			m_Built.push_back(bone.GetComponent<Pillar::TransformComponent>());
	}
	void Bend(float time, float most)
	{
		for (size_t i = 0; i < m_Bones.size(); ++i)
		{
			const glm::vec3 turn(std::sin(time * 1.3f + i), 0.7f * std::sin(time * 0.9f + 2.0f * i), 0.5f * std::sin(time * 1.7f + 3.0f * i));
			auto& transform = m_Bones[i].GetComponent<Pillar::TransformComponent>();
			transform.Rotation = glm::normalize(m_Built[i].Rotation * glm::quat(turn * most));
			transform.Position = m_Built[i].Position + glm::vec3(0.0f, 0.1f * std::sin(time * 1.1f), 0.0f);
		}
	}

private:
	std::vector<Pillar::Entity> m_Bones;
	std::vector<Pillar::TransformComponent> m_Built;
};
