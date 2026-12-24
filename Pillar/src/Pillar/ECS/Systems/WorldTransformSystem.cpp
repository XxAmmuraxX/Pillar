#include "WorldTransformSystem.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"

namespace Pillar {

	void WorldTransformSystem::OnUpdate(float /*deltaTime*/)
	{
		if (m_Scene)
			Update(*m_Scene);
	}

	void WorldTransformSystem::Update(Scene& scene)
	{
		auto& registry = scene.GetRegistry();
		for (const entt::entity entity : registry.view<TransformComponent>(entt::exclude<WorldTransformComponent>))
			registry.emplace<WorldTransformComponent>(entity);

		for (auto [entity, transform, world] : registry.view<const TransformComponent, WorldTransformComponent>(entt::exclude<HierarchyComponent>).each())
			world = WorldTransformComponent(transform.GetTransform());

		// Parents first, so each child can use the matrix its parent just got.
		scene.SortParentsFirst();
		auto children = registry.view<const HierarchyComponent, const TransformComponent, WorldTransformComponent>();
		children.use<const HierarchyComponent>();
		for (auto [entity, hierarchy, transform, world] : children.each())
		{
			if (hierarchy.Parent == entt::null)
				world = WorldTransformComponent(transform.GetTransform());
			else if (const auto* parent = registry.try_get<WorldTransformComponent>(hierarchy.Parent))
				world = WorldTransformComponent(parent->GetMatrix() * transform.GetTransform());
			else // The parent has no transform of its own, but something above it may.
				world = WorldTransformComponent(scene.ComputeWorldTransform(entity));
		}
	}

} // namespace Pillar
