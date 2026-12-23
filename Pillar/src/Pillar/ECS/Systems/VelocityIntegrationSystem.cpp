#include "VelocityIntegrationSystem.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/VelocityComponent.h"
#include <glm/glm.hpp>

namespace Pillar {

	void VelocityIntegrationSystem::OnUpdate(float deltaTime)
	{
		IntegrateVelocity(deltaTime);
	}

	void VelocityIntegrationSystem::IntegrateVelocity(float deltaTime)
	{
		auto view = m_Scene->GetRegistry().view<TransformComponent, VelocityComponent>();
		const auto& children = m_Scene->GetRegistry().storage<HierarchyComponent>();

		for (auto entity : view)
		{
			auto& velocity = view.get<VelocityComponent>(entity);

			// Apply acceleration (gravity, wind, etc.)
			velocity.Velocity += velocity.Acceleration * deltaTime;

			// Apply drag
			if (velocity.Drag > 0.0f)
			{
				float dragFactor = 1.0f - (velocity.Drag * deltaTime);
				if (dragFactor < 0.0f) dragFactor = 0.0f;
				velocity.Velocity *= dragFactor;
			}

			// Clamp to max speed
			float speedSq = glm::dot(velocity.Velocity, velocity.Velocity);
			if (speedSq > velocity.MaxSpeed * velocity.MaxSpeed)
			{
				velocity.Velocity = glm::normalize(velocity.Velocity) * velocity.MaxSpeed;
			}

			// Integrate position. Velocity is in world units, whatever the object hangs from. Most
			// moving objects, such as bullets, have no parent, and looking for one takes longer
			// than moving them.
			if (children.contains(entity))
				m_Scene->TranslateInWorld(entity, velocity.Velocity * deltaTime);
			else
				view.get<TransformComponent>(entity).Translate(velocity.Velocity * deltaTime);
		}
	}

} // namespace Pillar
