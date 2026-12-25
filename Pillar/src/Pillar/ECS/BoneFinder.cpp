#include "BoneFinder.h"
#include "Entity.h"
#include "Scene.h"
#include "Components/Core/HierarchyComponent.h"
#include "Components/Core/TagComponent.h"
#include "Components/Core/TransformComponent.h"
#include "Components/Core/WorldTransformComponent.h"
#include "Pillar/Renderer/Mesh.h"

#include <algorithm>
#include <functional>
#include <string_view>
#include <unordered_map>

namespace Pillar {

	BoneFinder::BoneFinder(Scene& scene)
		: m_Scene(scene), m_Links(scene.GetRegistry().storage<MeshBonesComponent>()) {}

	bool BoneFinder::IsUpToDate(MeshBonesComponent& link, const Mesh& mesh) const
	{
		if (link.MeshNumber != mesh.GetNumber())
			return false;
		const auto& registry = m_Scene.GetRegistry();
		if (link.HierarchyVersion != m_Scene.GetHierarchyVersion())
		{
			// Something in the scene hangs somewhere else now, most likely not this.
			if (link.Bones.empty())
			{
				// Bones that are missing could have come. Looking for them takes long, so don't do it all the time.
				if (++link.NextCheck % 30 == 0)
					return false;
				return true;
			}
			for (const auto [object, parent] : link.Family)
			{
				const auto* hierarchy = registry.valid(object) ? registry.try_get<HierarchyComponent>(object) : nullptr;
				if (!hierarchy || hierarchy->Parent != parent)
					return false;
			}
			link.HierarchyVersion = m_Scene.GetHierarchyVersion();
		}
		if (link.Bones.empty())
			return true;

		// Nobody tells when an object gets another name. So look at one bone each time.
		const uint32_t bone = link.NextCheck++ % static_cast<uint32_t>(link.Bones.size());
		const auto* tag = registry.try_get<TagComponent>(link.Bones[bone]);
		return tag && tag->Tag == mesh.GetSkin()->Bones[bone];
	}

	BoneFinder::Result BoneFinder::Get(entt::entity entity, const Mesh& mesh, std::vector<Renderer3D::Transform>& bones)
	{
		if (!m_Links.contains(entity))
			return Result::Unknown;
		MeshBonesComponent& link = m_Links.get(entity);
		if (!IsUpToDate(link, mesh))
			return Result::Unknown;
		if (link.Bones.empty())
			return Result::Missing;

		const auto& registry = m_Scene.GetRegistry();
		bones.resize(link.Bones.size());
		for (size_t i = 0; i < bones.size(); ++i)
		{
			const auto* world = registry.try_get<WorldTransformComponent>(link.Bones[i]);
			if (!world)
				return Result::Unknown;
			bones[i] = world->Rows;
		}
		return Result::Found;
	}

	void BoneFinder::Find(entt::entity entity, const Mesh& mesh)
	{
		auto& registry = m_Scene.GetRegistry();
		const std::vector<std::string>& names = mesh.GetSkin()->Bones;
		std::unordered_map<std::string_view, size_t> places;
		for (size_t i = 0; i < names.size(); ++i)
			places.emplace(names[i], i);

		MeshBonesComponent link;
		link.MeshNumber = mesh.GetNumber();
		Entity around(entity, &m_Scene);
		std::vector<uint32_t> before(names.size()), counts; // How many objects have each name, one step further in and now
		for (; around && link.Bones.empty(); around = m_Scene.GetParent(around))
		{
			std::vector<entt::entity> bones(names.size(), entt::entity(entt::null));
			size_t found = 0;
			counts.assign(names.size(), 0);
			for (Entity object : m_Scene.GetEntityAndDescendants(around))
			{
				const auto* tag = object.TryGetComponent<TagComponent>();
				const auto place = tag ? places.find(tag->Tag) : places.end();
				if (place == places.end() || !object.HasComponent<TransformComponent>() || counts[place->second]++)
					continue;
				bones[place->second] = object;
				++found;
			}
			// A second one of a bone that was there already belongs to somebody else, who has all theirs.
			const auto isMore = [](uint32_t old, uint32_t now) { return old && now > old; };
			if (!std::equal(before.begin(), before.end(), counts.begin(), std::not_fn(isMore)))
				break;
			before = counts;
			if (found < places.size())
				continue;
			// A name that is there twice means the same object.
			for (size_t i = 0; i < names.size(); ++i)
				bones[i] = bones[places[names[i]]];
			link.Bones = std::move(bones);

			// What has to stay the same for this to stay true
			std::vector<entt::entity> open = link.Bones;
			open.push_back(entity);
			for (entt::entity object : open)
				for (; object != static_cast<entt::entity>(around) && object != entt::null; object = registry.get<HierarchyComponent>(object).Parent)
				{
					const std::pair one(object, registry.get<HierarchyComponent>(object).Parent);
					if (std::find(link.Family.begin(), link.Family.end(), one) != link.Family.end())
						break;
					link.Family.push_back(one);
				}
		}
		link.HierarchyVersion = m_Scene.GetHierarchyVersion();
		registry.emplace_or_replace<MeshBonesComponent>(entity, std::move(link));
	}

} // namespace Pillar
