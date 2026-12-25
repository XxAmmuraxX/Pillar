#include "WorldTransformSystem.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"

#include <algorithm>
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
		const auto links = relatives.begin();
		const auto entities = static_cast<const entt::sparse_set&>(relatives).begin();
		const auto updateChildren = [&](size_t begin, size_t end) {
			for (size_t i = begin; i < end; ++i)
			{
				const entt::entity entity = entities[i];
				if (!transforms.contains(entity))
					continue;
				const glm::mat4 local = transforms.get(entity).GetTransform();
				const entt::entity parent = links[i].Parent;
				if (parent == entt::null)
					worlds.get(entity) = WorldTransformComponent(local);
				else if (worlds.contains(parent))
					worlds.get(entity) = WorldTransformComponent(worlds.get(parent).GetMatrix() * local);
				else // The parent has no transform of its own, but something above it may.
					worlds.get(entity) = WorldTransformComponent(scene.ComputeWorldTransform(entity));
			}
		};
		// Those with equally many parents above them don't need each other.
		for (size_t begin = 0, end; begin < relatives.size(); begin = end)
		{
			const uint32_t level = links[begin].Level;
			end = std::partition_point(links + begin, links + relatives.size(),
				[level](const HierarchyComponent& link) { return link.Level <= level; }) - links;
			ParallelForRanges(end - begin, 512, [&](size_t first, size_t last) { updateChildren(begin + first, begin + last); });
		}
	}

} // namespace Pillar
