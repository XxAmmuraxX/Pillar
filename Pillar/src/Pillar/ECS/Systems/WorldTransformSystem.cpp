#include "WorldTransformSystem.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"

#include <atomic>

namespace Pillar {

	void WorldTransformSystem::OnUpdate(float /*deltaTime*/)
	{
		if (m_Scene)
			Update(*m_Scene);
	}

	void WorldTransformSystem::Update(Scene& scene)
	{
		auto& registry = scene.GetRegistry();
		const auto& transforms = registry.storage<TransformComponent>();
		const auto& relatives = registry.storage<HierarchyComponent>();
		auto& worlds = registry.storage<WorldTransformComponent>();
		std::atomic<bool> hasNew{ false };
		const auto update = [&](size_t begin, size_t end) {
			for (size_t i = begin; i < end; ++i)
			{
				const entt::entity entity = transforms.data()[i];
				if (!worlds.contains(entity))
					hasNew = true;
				else if (!relatives.contains(entity))
					worlds.get(entity) = WorldTransformComponent(transforms.rbegin()[i].GetTransform());
			}
		};
		ParallelForRanges(transforms.size(), 2048, update);
		if (hasNew)
		{
			// Only this thread may add components.
			for (const entt::entity entity : registry.view<TransformComponent>(entt::exclude<WorldTransformComponent>))
				registry.emplace<WorldTransformComponent>(entity, registry.get<TransformComponent>(entity).GetTransform());
		}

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
