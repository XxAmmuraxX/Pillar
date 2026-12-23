#include "PhysicsSyncSystem.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"

namespace Pillar {

	void PhysicsSyncSystem::OnUpdate(float deltaTime)
	{
		SyncTransformsFromBox2D();
	}

	void PhysicsSyncSystem::SyncTransformsFromBox2D()
	{
		// Box2D is flat: depth and tilt are not its to change.
		auto sync = [this](entt::entity entity, const RigidbodyComponent& rigidbody)
		{
			if (rigidbody.Body && rigidbody.BodyType == b2_dynamicBody)
			{
				const b2Vec2& position = rigidbody.Body->GetPosition();
				m_Scene->SetWorldPosition(entity, { position.x, position.y });
				m_Scene->SetWorldRotationZ(entity, rigidbody.Body->GetAngle());
			}
		};

		auto& registry = m_Scene->GetRegistry();
		auto roots = registry.view<RigidbodyComponent, TransformComponent>(entt::exclude<HierarchyComponent>);
		for (auto entity : roots)
			sync(entity, roots.get<RigidbodyComponent>(entity));

		// A child is stored relative to its parent, so the parent has to be in its new place first.
		m_Scene->SortParentsFirst();
		auto children = registry.view<HierarchyComponent, RigidbodyComponent, TransformComponent>();
		children.use<HierarchyComponent>();
		for (auto entity : children)
			sync(entity, children.get<RigidbodyComponent>(entity));
	}

} // namespace Pillar
