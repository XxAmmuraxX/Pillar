#include "PhysicsSystem.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Physics/Box2DBodyFactory.h"
#include "Pillar/Logger.h"
#include <cmath>

namespace Pillar {

	PhysicsSystem::PhysicsSystem(const glm::vec2& gravity)
		: m_World(std::make_unique<Box2DWorld>(gravity))
		, m_ContactListener(std::make_unique<Box2DContactListener>())
		, m_Gravity(gravity)
	{
	}

	PhysicsSystem::~PhysicsSystem()
	{
		if (m_Scene)
		{
			OnDetach();
		}
	}

	void PhysicsSystem::OnAttach(Scene* scene)
	{
		if (m_Scene)
		{
			OnDetach();
		}

		System::OnAttach(scene);
		scene->SetPhysicsSystem(this);

		// Recreate the Box2D world with a fresh state
		m_World = std::make_unique<Box2DWorld>(m_Gravity);

		// Set contact listener
		m_World->GetWorld()->SetContactListener(m_ContactListener.get());

		// Reset accumulator
		m_Accumulator = 0.0f;

		// Create physics bodies for existing entities
		CreatePhysicsBodies();
	}

	void PhysicsSystem::OnDetach()
	{
		// Clean up all physics bodies
		if (m_Scene)
		{
			auto view = m_Scene->GetRegistry().view<RigidbodyComponent>();
			for (auto entity : view)
			{
				auto& rigidbody = view.get<RigidbodyComponent>(entity);
				if (rigidbody.Body != nullptr)
				{
					m_World->GetWorld()->DestroyBody(rigidbody.Body);
					rigidbody.Body = nullptr;
				}
			}

			if (m_Scene->GetPhysicsSystem() == this)
			{
				m_Scene->SetPhysicsSystem(nullptr);
			}
		}

		// Reset contact listener
		if (m_World && m_World->GetWorld())
		{
			m_World->GetWorld()->SetContactListener(nullptr);
		}

		System::OnDetach();
	}

	void PhysicsSystem::OnUpdate(float deltaTime)
	{
		// Fixed timestep accumulator
		m_Accumulator += deltaTime;

		// Clamp accumulator to prevent spiral of death
		if (m_Accumulator > 0.25f)
		{
			m_Accumulator = 0.25f;
		}

		// Step physics at fixed rate
		while (m_Accumulator >= m_FixedTimeStep)
		{
			FixedUpdate(m_FixedTimeStep);
			m_Accumulator -= m_FixedTimeStep;
		}
	}

	void PhysicsSystem::FixedUpdate(float fixedDeltaTime)
	{
		// Create bodies for new entities
		CreatePhysicsBodies();

		// Sync kinematic body transforms from ECS
		SyncTransformsToBox2D(fixedDeltaTime);

		// Step the Box2D world
		m_World->Step(fixedDeltaTime, 8, 3);
	}

	void PhysicsSystem::CreatePhysicsBodies()
	{
		// Find entities with Rigidbody but no Body yet
		auto view = m_Scene->GetRegistry().view<TransformComponent, RigidbodyComponent>();

		for (auto entity : view)
		{
			auto& rigidbody = view.get<RigidbodyComponent>(entity);

			// Skip if body already exists
			if (rigidbody.Body != nullptr)
				continue;

			// Create Box2D body. Box2D knows nothing about parents, so it gets world values.
			rigidbody.Body = Box2DBodyFactory::CreateBody(
				m_World->GetWorld(),
				glm::vec2(m_Scene->GetWorldPosition(entity)),
				m_Scene->GetWorldRotationZ(entity),
				rigidbody.BodyType,
				rigidbody.FixedRotation,
				rigidbody.GravityScale,
				rigidbody.LinearDamping,
				rigidbody.AngularDamping,
				rigidbody.IsBullet,
				rigidbody.IsEnabled
			);

			// Store entity handle in user data for collision callbacks
			// Cast entt::entity to uint32_t first, then to uintptr_t
			uint32_t entityId = static_cast<uint32_t>(entity);
			rigidbody.Body->GetUserData().pointer = static_cast<uintptr_t>(entityId);

			// Create fixture if entity has ColliderComponent
			Entity e(entity, m_Scene);
			if (e.HasComponent<ColliderComponent>())
			{
				auto& collider = e.GetComponent<ColliderComponent>();
				Box2DBodyFactory::CreateFixture(rigidbody.Body, collider);
			}

			PIL_CORE_TRACE("Created Box2D body for entity");
		}
	}

	void PhysicsSystem::SyncTransformsToBox2D(float fixedDeltaTime)
	{
		auto view = m_Scene->GetRegistry().view<TransformComponent, RigidbodyComponent>();

		for (auto entity : view)
		{
			auto& rigidbody = view.get<RigidbodyComponent>(entity);

			if (rigidbody.Body && rigidbody.BodyType == b2_kinematicBody)
			{
				const glm::vec3 position = m_Scene->GetWorldPosition(entity);
				const b2Vec2& currentPosition = rigidbody.Body->GetPosition();
				const float currentRotation = rigidbody.Body->GetAngle();
				const float rotationDelta = std::remainder(
					m_Scene->GetWorldRotationZ(entity) - currentRotation,
					2.0f * 3.14159265358979323846f);

				rigidbody.Body->SetLinearVelocity(b2Vec2(
					(position.x - currentPosition.x) / fixedDeltaTime,
					(position.y - currentPosition.y) / fixedDeltaTime));
				rigidbody.Body->SetAngularVelocity(rotationDelta / fixedDeltaTime);
			}
		}
	}

} // namespace Pillar
