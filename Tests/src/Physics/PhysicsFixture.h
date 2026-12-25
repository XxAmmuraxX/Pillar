#pragma once

#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/TouchComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include <cmath>
#include <memory>

// A scene with physics, and short ways to put things in it
struct PhysicsWorld
{
	static constexpr float Frame = 1.0f / 60.0f;

	PhysicsWorld() { Physics.OnAttach(Level.get()); }
	~PhysicsWorld() { Physics.OnDetach(); }
	PhysicsWorld(const PhysicsWorld&) = delete;
	PhysicsWorld& operator=(const PhysicsWorld&) = delete;

	Pillar::Entity Make(const Pillar::Collider3DComponent& collider, const glm::vec3& position, Pillar::BodyType type = Pillar::BodyType::Dynamic, float mass = 0.0f)
	{
		Pillar::Entity entity = Level->CreateEntity("Thing");
		entity.GetComponent<Pillar::TransformComponent>().Position = position;
		entity.AddComponent<Pillar::Collider3DComponent>(collider);
		entity.AddComponent<Pillar::Rigidbody3DComponent>(type).Mass = mass;
		return entity;
	}
	Pillar::Entity MakeCrate(const glm::vec3& position, float mass = 0.0f, float half = 0.5f) { return Make(Pillar::Collider3DComponent::Box(glm::vec3(half)), position, Pillar::BodyType::Dynamic, mass); }
	// The top is at a height of 0.
	Pillar::Entity MakeFloor() { return Make(Pillar::Collider3DComponent::Box({ 50.0f, 0.5f, 50.0f }), { 0.0f, -0.5f, 0.0f }, Pillar::BodyType::Static); }
	Pillar::Entity MakeSensor(const glm::vec3& position, const glm::vec3& halfExtents)
	{
		Pillar::Collider3DComponent collider = Pillar::Collider3DComponent::Box(halfExtents);
		collider.IsSensor = true;
		return Make(collider, position, Pillar::BodyType::Static);
	}
	Pillar::Entity MakeFlat(const Pillar::ColliderComponent& collider, const glm::vec2& position, Pillar::BodyType type = Pillar::BodyType::Dynamic)
	{
		Pillar::Entity entity = Level->CreateEntity("Flat");
		entity.GetComponent<Pillar::TransformComponent>().SetPosition(position);
		entity.AddComponent<Pillar::ColliderComponent>(collider);
		entity.AddComponent<Pillar::RigidbodyComponent>(type);
		return entity;
	}

	void Play(float seconds, float frame = Frame)
	{
		for (int i = 0, count = static_cast<int>(std::lround(seconds / frame)); i < count; ++i)
			Physics.OnUpdate(frame);
	}

	static Pillar::TransformComponent& Transform(Pillar::Entity entity) { return entity.GetComponent<Pillar::TransformComponent>(); }
	static glm::vec3 Place(Pillar::Entity entity) { return Transform(entity).Position; }

	std::shared_ptr<Pillar::Scene> Level = std::make_shared<Pillar::Scene>("Physics");
	Pillar::PhysicsSystem Physics;
};
