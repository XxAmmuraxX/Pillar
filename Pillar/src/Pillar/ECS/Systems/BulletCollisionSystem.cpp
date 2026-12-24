#include "BulletCollisionSystem.h"
#include "PhysicsSystem.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/SpecializedPools.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/VelocityComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Components/Gameplay/BulletComponent.h"
#include "Pillar/ECS/Components/Gameplay/HealthComponent.h"
#include "Pillar/Logger.h"
#include <box2d/box2d.h>
#include <vector>
#include <glm/gtx/norm.hpp>

namespace Pillar {

	// Raycast callback to find the closest hit
	class BulletRaycastCallback : public b2RayCastCallback
	{
	public:
		explicit BulletRaycastCallback(uintptr_t ignoredEntity)
			: m_Hit(false), m_Fraction(1.0f), m_IgnoredEntity(ignoredEntity) {}

		float ReportFixture(b2Fixture* fixture, const b2Vec2& point, const b2Vec2& normal, float fraction) override
		{
			b2Body* body = fixture->GetBody();
			if (fixture->IsSensor() || body->GetUserData().pointer == m_IgnoredEntity)
				return -1.0f;

			// Store the closest hit
			if (fraction < m_Fraction)
			{
				m_Hit = true;
				m_Fraction = fraction;
				m_Point = point;
				m_Normal = normal;
				m_Fixture = fixture;
			}

			// Return fraction to continue raycasting (find closest hit)
			return fraction;
		}

		bool m_Hit;
		float m_Fraction;
		uintptr_t m_IgnoredEntity;
		b2Vec2 m_Point;
		b2Vec2 m_Normal;
		b2Fixture* m_Fixture = nullptr;
	};

	BulletCollisionSystem::BulletCollisionSystem(PhysicsSystem* physicsSystem)
		: m_PhysicsSystem(physicsSystem), m_OnBulletHit(nullptr), m_LightEntityGrid(2.0f)
	{
	}

	void BulletCollisionSystem::OnUpdate(float deltaTime)
	{
		// Rebuild spatial hash grid for light entities each frame
		RebuildLightEntityGrid();
		
		// NOTE: Bullet lifetime/expiration is handled by BulletLifetimeSystem
		// This system ONLY handles collision detection
		ProcessBullets(deltaTime);
	}

	void BulletCollisionSystem::RebuildLightEntityGrid()
	{
		m_LightEntityGrid.Clear();
		
		// Insert all light entities (no RigidbodyComponent) with health into the grid
		auto view = m_Scene->GetRegistry().view<TransformComponent, HealthComponent>(entt::exclude<RigidbodyComponent>);
		for (auto entity : view)
		{
			m_LightEntityGrid.Insert(static_cast<uint32_t>(entity), glm::vec2(m_Scene->GetWorldPosition(entity)));
		}
	}

	void BulletCollisionSystem::ProcessBullets(float deltaTime)
	{
		auto view = m_Scene->GetRegistry().view<TransformComponent, VelocityComponent, BulletComponent>();

		for (auto entity : view)
		{
			auto& velocity = view.get<VelocityComponent>(entity);
			auto& bullet = view.get<BulletComponent>(entity);

			Entity bulletEntity(entity, m_Scene);

			// Calculate raycast start and end points
			glm::vec2 start(m_Scene->GetWorldPosition(entity));
			glm::vec2 end = start + velocity.Velocity * deltaTime;

			// Try raycast first (for heavy entities with Box2D bodies)
			Entity hitEntity;
			glm::vec2 hitPoint;
			bool hitDetected = false;

			if (RaycastBullet(bulletEntity, start, end, hitEntity, hitPoint))
			{
				hitDetected = true;
			}
			else
			{
				// Check circle collision against light entities (no Box2D body)
				if (CheckCircleCollision(bulletEntity, hitEntity, hitPoint))
				{
					hitDetected = true;
				}
			}

			if (hitDetected)
			{
				// Trigger callback
				if (m_OnBulletHit)
				{
					m_OnBulletHit(bulletEntity, hitEntity, bullet.Damage, hitPoint);
				}

				// Decrement hits remaining
				bullet.HitsRemaining--;

				// If out of hits, hide the bullet immediately for visual feedback
				// BulletLifetimeSystem will handle the actual pool return
				if (bullet.HitsRemaining <= 0)
				{
					if (auto* sprite = bulletEntity.TryGetComponent<SpriteComponent>())
					{
						sprite->Visible = false;
					}
					// Stop bullet movement
					velocity.Velocity = glm::vec2(0.0f);
				}
			}
		}

		// NOTE: Bullets are NOT destroyed here anymore.
		// BulletLifetimeSystem checks HitsRemaining == 0 and handles pool return.
	}

	bool BulletCollisionSystem::RaycastBullet(Entity bulletEntity, const glm::vec2& start, const glm::vec2& end, Entity& hitEntity, glm::vec2& hitPoint)
	{
		if (!m_PhysicsSystem || !m_PhysicsSystem->GetWorld())
			return false;

		// Box2D asserts that raycast length > 0, so skip zero-length rays
		glm::vec2 ray = end - start;
		if (glm::dot(ray, ray) < 1e-8f)
		{
			return false;
		}

		const auto& bullet = bulletEntity.GetComponent<BulletComponent>();
		BulletRaycastCallback callback(static_cast<uint32_t>(bullet.Owner));

		b2Vec2 p1(start.x, start.y);
		b2Vec2 p2(end.x, end.y);

		m_PhysicsSystem->GetWorld()->RayCast(&callback, p1, p2);

		if (callback.m_Hit)
		{
			// Get entity from fixture user data
			b2Body* body = callback.m_Fixture->GetBody();
			uintptr_t entityPtr = body->GetUserData().pointer;
			uint32_t entityId = static_cast<uint32_t>(entityPtr);

			// Create Entity from handle
			entt::entity hitEntityHandle = static_cast<entt::entity>(entityId);
			hitEntity = Entity(hitEntityHandle, m_Scene);

			// Don't hit ourselves (bullet owner)
			auto& bullet = bulletEntity.GetComponent<BulletComponent>();
			if (hitEntity == bullet.Owner)
			{
				return false;
			}

			// Store hit point
			hitPoint = glm::vec2(callback.m_Point.x, callback.m_Point.y);

			return true;
		}

		return false;
	}

	bool BulletCollisionSystem::CheckCircleCollision(Entity bulletEntity, Entity& targetEntity, glm::vec2& hitPoint)
	{
		const glm::vec2 bulletPosition(m_Scene->GetWorldPosition(bulletEntity));
		auto& bulletComp = bulletEntity.GetComponent<BulletComponent>();

		const float bulletRadius = 0.25f;  // Larger collision radius to match visual size
		const float queryRadius = 1.5f;    // Max expected target radius + bullet radius

		// Use spatial hash for O(1) lookup instead of O(n) iteration
		auto nearbyEntities = m_LightEntityGrid.Query(bulletPosition, queryRadius);

		for (uint32_t entityId : nearbyEntities)
		{
			entt::entity entity = static_cast<entt::entity>(entityId);
			
			// Validate entity still exists
			if (!m_Scene->GetRegistry().valid(entity))
				continue;
				
			Entity target(entity, m_Scene);

			// Don't hit ourselves (bullet owner)
			if (target == bulletComp.Owner)
				continue;

			// Must exist since we queried from grid
			if (!target.HasComponent<TransformComponent>())
				continue;
			const glm::vec2 targetPosition(m_Scene->GetWorldPosition(target));

			// Determine target radius
			float targetRadius = 0.5f; // Default
			if (auto* sprite = target.TryGetComponent<SpriteComponent>())
			{
				targetRadius = sprite->Size.x * 0.4f;
			}

			// Circle-circle collision
			float distanceSquared = glm::distance2(bulletPosition, targetPosition);
			float radiusSum = bulletRadius + targetRadius;

			if (distanceSquared < radiusSum * radiusSum)
			{
				// Hit detected!
				targetEntity = target;
				hitPoint = targetPosition;
				return true;
			}
		}

		return false;
	}

} // namespace Pillar
