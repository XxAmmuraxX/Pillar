#include "Scene.h"
#include "Entity.h"
#include "ComponentRegistry.h"
#include "Components/Core/HierarchyComponent.h"
#include "Components/Core/TagComponent.h"
#include "Components/Core/TransformComponent.h"
#include "Components/Core/UUIDComponent.h"
#include "Components/Creatures/BodyPartComponents.h"
#include "Components/Physics/JointComponent.h"
#include "Systems/PhysicsSystem.h"
#include "Pillar/Logger.h"
#include <glm/gtc/matrix_inverse.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Pillar {

	namespace {
		// Keeps brothers and sisters in the same order whichever way they were linked.
		bool ComesFirst(entt::entity a, entt::entity b)
		{
			return entt::to_entity(a) < entt::to_entity(b);
		}

		// A parent squashed to nothing has no way back from world to parent space.
		bool CanInvert(const glm::mat4& matrix)
		{
			return std::abs(glm::determinant(glm::mat3(matrix))) > std::numeric_limits<float>::min();
		}
	}

	Scene::Scene(const std::string& name)
		: m_Name(name)
	{
		ConnectSignals();
		PIL_CORE_TRACE("Scene '{}' created", m_Name);
	}

	Scene::~Scene()
	{
		if (m_PhysicsSystem)
			m_PhysicsSystem->OnDetach();
		PIL_CORE_TRACE("Scene '{}' destroyed", m_Name);
	}

	void Scene::OnRuntimeStart()
	{
		m_State = SceneState::Play;
		PIL_CORE_INFO("Scene '{}' started runtime", m_Name);
	}

	void Scene::OnRuntimeStop()
	{
		m_State = SceneState::Edit;
		PIL_CORE_INFO("Scene '{}' stopped runtime", m_Name);
	}

	void Scene::OnUpdate(float deltaTime)
	{
		if (m_State != SceneState::Play)
			return;

		// Systems would be updated here if managed by scene
	}

	void Scene::OnRender()
	{
		// Rendering logic - can be delegated to a render system
	}

	Entity Scene::CreateEntity(const std::string& name)
	{
		Entity entity = { m_Registry.create(), this };
		entity.AddComponent<TagComponent>(name);
		entity.AddComponent<TransformComponent>();
		entity.AddComponent<UUIDComponent>();
		return entity;
	}

	Entity Scene::CreateEntityWithUUID(uint64_t uuid, const std::string& name)
	{
		Entity entity = { m_Registry.create(), this };
		entity.AddComponent<TagComponent>(name);
		entity.AddComponent<TransformComponent>();
		entity.AddComponent<UUIDComponent>(uuid);
		return entity;
	}

	void Scene::DestroyEntity(Entity entity)
	{
		LinkParents();
		if (m_Children.find(entity) == m_Children.end())
		{
			m_Registry.destroy(entity);
			return;
		}

		// Bottom up, so nothing is ever left hanging from a destroyed parent.
		const std::vector<Entity> family = GetEntityAndDescendants(entity);
		for (auto it = family.rbegin(); it != family.rend(); ++it)
			m_Registry.destroy(*it);
	}

	Entity Scene::DuplicateEntity(Entity entity)
	{
		if (!entity)
			return Entity();

		// Ensure components are registered
		ComponentRegistry::Get().EnsureBuiltinsRegistered();

		std::string name = entity.GetComponent<TagComponent>().Tag;
		Entity newEntity = CreateEntity(name + " (Copy)");
		CopyComponents(entity, newEntity);

		// Copy the children too, and hang each copy from the copy of its parent.
		const std::vector<Entity> family = GetEntityAndDescendants(entity);
		std::unordered_map<uint64_t, uint64_t> copiedIDs{ { entity.GetUUID(), newEntity.GetUUID() } };
		for (size_t i = 1; i < family.size(); ++i)
		{
			Entity child = family[i];
			const auto* tag = child.TryGetComponent<TagComponent>();
			Entity childCopy = CreateEntity(tag ? tag->Tag : "Entity");
			CopyComponents(child, childCopy);
			copiedIDs[child.GetUUID()] = childCopy.GetUUID();
			childCopy.AddOrReplaceComponent<HierarchyComponent>(copiedIDs[child.GetComponent<HierarchyComponent>().ParentUUID]);
		}
		// Joints between two of the copied objects connect their copies. A hand holds the copy of what it held.
		const auto follow = [&](uint64_t& other)
		{
			if (const auto partner = copiedIDs.find(other); partner != copiedIDs.end())
				other = partner->second;
		};
		for (const auto& [original, copy] : copiedIDs)
		{
			const entt::entity one = m_EntitiesByUUID.at(copy);
			if (auto* joint = m_Registry.try_get<JointComponent>(one))
				follow(joint->OtherUUID);
			if (auto* neck = m_Registry.try_get<NeckComponent>(one))
				follow(neck->LookAtUUID);
			if (auto* arm = m_Registry.try_get<ArmComponent>(one))
				follow(arm->TargetUUID);
		}

		return newEntity;
	}

	void Scene::CopyComponents(Entity from, Entity to)
	{
		for (const auto& [key, registration] : ComponentRegistry::Get().GetRegistrations())
		{
			if (registration.Copy)
				registration.Copy(from, to);
		}
	}

	Entity Scene::FindEntityByName(const std::string& name)
	{
		auto view = m_Registry.view<TagComponent>();
		for (auto entity : view)
		{
			const auto& tag = view.get<TagComponent>(entity);
			if (tag.Tag == name)
				return Entity(entity, this);
		}
		return Entity();
	}

	Entity Scene::FindEntityByUUID(uint64_t uuid)
	{
		const auto it = m_EntitiesByUUID.find(uuid);
		return it != m_EntitiesByUUID.end() ? Entity(it->second, this) : Entity();
	}

	std::vector<Entity> Scene::GetAllEntities()
	{
		std::vector<Entity> entities;
		auto view = m_Registry.view<entt::entity>();
		for (auto entityHandle : view)
		{
			entities.emplace_back(entityHandle, this);
		}
		return entities;
	}

	size_t Scene::GetEntityCount() const
	{
		// Count alive entities by iterating
		size_t count = 0;
		auto view = m_Registry.view<entt::entity>();
		for (auto entity : view)
		{
			if (m_Registry.valid(entity))
				count++;
		}
		return count;
	}

	std::shared_ptr<Scene> Scene::Copy(const std::shared_ptr<Scene>& other)
	{
		// Ensure components are registered
		ComponentRegistry::Get().EnsureBuiltinsRegistered();

		auto newScene = std::make_shared<Scene>(other->m_Name);

		// Oldest first, so the copy keeps the order. The registry lists the newest first.
		std::vector<Entity> entities = other->GetAllEntities();
		std::reverse(entities.begin(), entities.end());
		for (Entity entity : entities)
		{
			if (!entity.HasComponent<UUIDComponent>() || !entity.HasComponent<TagComponent>())
				continue;

			newScene->CopyComponents(entity, newScene->CreateEntityWithUUID(entity.GetUUID(), entity.Name()));
		}

		return newScene;
	}

	bool Scene::SetParent(Entity child, Entity parent, bool keepWorldTransform)
	{
		if (!child || child.GetScene() != this)
			return false;
		if (parent && (parent.GetScene() != this || !parent.HasComponent<UUIDComponent>()))
			return false;

		LinkParents();

		const entt::entity childHandle = child;
		const entt::entity parentHandle = parent ? static_cast<entt::entity>(parent) : entt::null;
		if (GetParentHandle(childHandle) == parentHandle)
			return true;
		for (entt::entity above = parentHandle; above != entt::null; above = GetParentHandle(above))
		{
			if (above == childHandle)
			{
				PIL_CORE_WARN("An object can't be moved inside itself or one of its children");
				return false;
			}
		}

		const glm::mat4 oldParentTransform = ComputeParentTransform(childHandle);

		if (parentHandle == entt::null)
		{
			m_Registry.remove<HierarchyComponent>(childHandle);
		}
		else
		{
			// Only this link changes, so make it here instead of looking every parent up again.
			if (auto* hierarchy = m_Registry.try_get<HierarchyComponent>(childHandle))
				RemoveFromChildList(hierarchy->Parent, childHandle);
			else
				m_Registry.emplace<HierarchyComponent>(childHandle);
			m_NewLinks.clear();

			auto& hierarchy = m_Registry.get<HierarchyComponent>(childHandle);
			hierarchy.ParentUUID = parent.GetUUID();
			hierarchy.Parent = parentHandle;
			AddToChildList(parentHandle, childHandle);
			++m_HierarchyVersion;

			for (Entity entity : GetEntityAndDescendants(child))
			{
				auto& link = entity.GetComponent<HierarchyComponent>();
				const auto* above = m_Registry.try_get<HierarchyComponent>(link.Parent);
				link.Level = above ? above->Level + 1 : 1;
			}
			m_OrderChanged = true;
		}

		auto* transform = m_Registry.try_get<TransformComponent>(childHandle);
		if (keepWorldTransform && transform)
		{
			// If the parents are in the same place, leave the numbers exactly as they are.
			const glm::mat4 newParentTransform = ComputeParentTransform(childHandle);
			if (newParentTransform != oldParentTransform && CanInvert(newParentTransform))
				transform->SetFromMatrix(glm::affineInverse(newParentTransform) * oldParentTransform * transform->GetTransform());
		}
		return true;
	}

	Entity Scene::GetParent(Entity entity)
	{
		LinkParents();
		const entt::entity parent = GetParentHandle(entity);
		return parent != entt::null ? Entity(parent, this) : Entity();
	}

	std::vector<Entity> Scene::GetChildren(Entity entity)
	{
		LinkParents();
		std::vector<Entity> children;
		if (const auto it = m_Children.find(entity); it != m_Children.end())
		{
			children.reserve(it->second.size());
			for (entt::entity child : it->second)
				children.emplace_back(child, this);
		}
		return children;
	}

	std::vector<Entity> Scene::GetEntityAndDescendants(Entity entity)
	{
		LinkParents();
		std::vector<Entity> family{ entity };
		for (size_t i = 0; i < family.size(); ++i)
		{
			if (const auto it = m_Children.find(family[i]); it != m_Children.end())
			{
				for (entt::entity child : it->second)
					family.emplace_back(child, this);
			}
		}
		return family;
	}

	glm::mat4 Scene::ComputeWorldTransform(entt::entity entity)
	{
		const auto* transform = m_Registry.try_get<TransformComponent>(entity);
		const glm::mat4 parent = ComputeParentTransform(entity);
		return transform ? parent * transform->GetTransform() : parent;
	}

	glm::mat4 Scene::ComputeParentTransform(entt::entity entity)
	{
		LinkParents();

		glm::mat4 world(1.0f);
		for (entt::entity above = GetParentHandle(entity); above != entt::null; above = GetParentHandle(above))
		{
			if (const auto* transform = m_Registry.try_get<TransformComponent>(above))
				world = transform->GetTransform() * world;
		}
		return world;
	}

	glm::vec3 Scene::GetWorldPosition(entt::entity entity)
	{
		LinkParents();
		const auto& transform = m_Registry.get<TransformComponent>(entity);
		if (GetParentHandle(entity) == entt::null)
			return transform.Position;
		return ComputeParentTransform(entity) * glm::vec4(transform.Position, 1.0f);
	}

	float Scene::GetWorldRotationZ(entt::entity entity)
	{
		LinkParents();
		const float radians = m_Registry.get<TransformComponent>(entity).GetRotationZ();
		if (GetParentHandle(entity) == entt::null)
			return radians;

		// See where the parents turn the direction this object faces.
		const glm::vec4 facing = ComputeParentTransform(entity) * glm::vec4(std::cos(radians), std::sin(radians), 0.0f, 0.0f);
		return std::atan2(facing.y, facing.x);
	}

	void Scene::SetWorldPosition(entt::entity entity, const glm::vec2& position)
	{
		LinkParents();
		auto& transform = m_Registry.get<TransformComponent>(entity);
		if (GetParentHandle(entity) == entt::null)
		{
			transform.SetPosition(position);
			return;
		}

		const glm::mat4 parent = ComputeParentTransform(entity);
		if (!CanInvert(parent))
			return;

		const float depth = (parent * glm::vec4(transform.Position, 1.0f)).z;
		transform.Position = glm::affineInverse(parent) * glm::vec4(position, depth, 1.0f);
	}

	void Scene::SetWorldRotationZ(entt::entity entity, float radians)
	{
		LinkParents();
		auto& transform = m_Registry.get<TransformComponent>(entity);
		if (GetParentHandle(entity) == entt::null)
		{
			transform.SetRotationZ(radians);
			return;
		}

		const glm::mat4 parent = ComputeParentTransform(entity);
		if (!CanInvert(parent))
			return;

		const glm::vec4 facing = glm::affineInverse(parent) * glm::vec4(std::cos(radians), std::sin(radians), 0.0f, 0.0f);
		transform.SetRotationZ(std::atan2(facing.y, facing.x));
	}

	void Scene::TranslateInWorld(entt::entity entity, const glm::vec3& delta)
	{
		LinkParents();
		auto& transform = m_Registry.get<TransformComponent>(entity);
		if (GetParentHandle(entity) == entt::null)
		{
			transform.Translate(delta);
			return;
		}

		const glm::mat4 parent = ComputeParentTransform(entity);
		if (CanInvert(parent))
			transform.Translate(glm::vec3(glm::affineInverse(parent) * glm::vec4(delta, 0.0f)));
	}

	void Scene::SortParentsFirst()
	{
		LinkParents();
		if (!m_OrderChanged)
			return;

		m_OrderChanged = false;
		m_Registry.sort<HierarchyComponent>([](const HierarchyComponent& a, const HierarchyComponent& b)
		{
			return a.Level < b.Level;
		});
	}

	void Scene::LinkParents()
	{
		if (!m_LinksChanged && m_NewLinks.empty())
			return;

		// Mostly there are a few new objects, such as another character with its bones, and nothing
		// changes for the rest. Unless something already hangs from a new one, and moves down a level.
		auto& links = m_Registry.storage<HierarchyComponent>();
		std::vector<entt::entity> entities;
		if (!m_LinksChanged && m_NewLinks.size() < links.size() / 2)
		{
			entities.swap(m_NewLinks);
			std::sort(entities.begin(), entities.end());
			entities.erase(std::unique(entities.begin(), entities.end()), entities.end());
			entities.erase(std::remove_if(entities.begin(), entities.end(), [&](entt::entity entity) { return !links.contains(entity); }), entities.end());
			m_LinksChanged = std::any_of(entities.begin(), entities.end(), [&](entt::entity entity) { return m_Children.find(entity) != m_Children.end(); });
		}
		else
			m_LinksChanged = true;
		const bool all = m_LinksChanged;
		if (all)
		{
			const entt::sparse_set& everything = links;
			entities.assign(everything.begin(), everything.end());
			m_HasMissingParents = false;
			m_Children.clear();
		}
		m_NewLinks.clear();
		m_LinksChanged = false;
		m_OrderChanged = true;
		++m_HierarchyVersion;

		constexpr uint32_t unknown = std::numeric_limits<uint32_t>::max();
		constexpr uint32_t climbing = unknown - 1;

		for (const entt::entity entity : entities)
		{
			auto& hierarchy = links.get(entity);
			hierarchy.Level = unknown;
			hierarchy.Parent = entt::null;
			if (hierarchy.ParentUUID == 0)
				continue;

			if (const auto it = m_EntitiesByUUID.find(hierarchy.ParentUUID); it != m_EntitiesByUUID.end())
				hierarchy.Parent = it->second;
			else
				m_HasMissingParents = true; // Acts as if it had no parent until one with this ID appears.
		}

		std::vector<entt::entity> path;
		for (const entt::entity entity : entities)
		{
			// Climb to the first ancestor whose level is known, then number the way back down.
			path.clear();
			uint32_t level = 0;
			for (entt::entity current = entity; current != entt::null;)
			{
				auto* link = m_Registry.try_get<HierarchyComponent>(current);
				if (!link)
				{
					level = 1;
					break;
				}
				if (link->Level == climbing)
				{
					// Only a damaged file gets here. Cut the loop where it closes.
					PIL_CORE_WARN("An object was its own ancestor; one of the links was removed");
					auto& last = m_Registry.get<HierarchyComponent>(path.back());
					last.ParentUUID = 0;
					last.Parent = entt::null;
					break;
				}
				if (link->Level != unknown)
				{
					level = link->Level + 1;
					break;
				}
				link->Level = climbing;
				path.push_back(current);
				current = link->Parent;
			}
			for (auto it = path.rbegin(); it != path.rend(); ++it)
				m_Registry.get<HierarchyComponent>(*it).Level = level++;
		}

		for (const entt::entity entity : entities)
		{
			const entt::entity parent = links.get(entity).Parent;
			if (parent == entt::null)
				continue;
			if (all)
				m_Children[parent].push_back(entity);
			else
				AddToChildList(parent, entity);
		}
		if (all)
			for (auto& [parent, children] : m_Children)
				std::sort(children.begin(), children.end(), ComesFirst);
	}

	entt::entity Scene::GetParentHandle(entt::entity entity)
	{
		const auto* hierarchy = m_Registry.try_get<HierarchyComponent>(entity);
		return hierarchy ? hierarchy->Parent : entt::null;
	}

	void Scene::AddToChildList(entt::entity parent, entt::entity child)
	{
		auto& children = m_Children[parent];
		children.insert(std::lower_bound(children.begin(), children.end(), child, ComesFirst), child);
	}

	void Scene::RemoveFromChildList(entt::entity parent, entt::entity child)
	{
		const auto it = m_Children.find(parent);
		if (it == m_Children.end())
			return;

		auto& children = it->second;
		const auto place = std::lower_bound(children.begin(), children.end(), child, ComesFirst);
		if (place != children.end() && *place == child)
			children.erase(place);
		if (children.empty())
			m_Children.erase(it);
	}

	void Scene::ConnectSignals()
	{
		m_Registry.on_construct<UUIDComponent>().connect<&Scene::OnUUIDConstructed>(this);
		m_Registry.on_destroy<UUIDComponent>().connect<&Scene::OnUUIDDestroyed>(this);
		m_Registry.on_construct<HierarchyComponent>().connect<&Scene::OnHierarchyConstructed>(this);
		m_Registry.on_destroy<HierarchyComponent>().connect<&Scene::OnHierarchyDestroyed>(this);
	}

	void Scene::DisconnectSignals()
	{
		m_Registry.on_construct<UUIDComponent>().disconnect<&Scene::OnUUIDConstructed>(this);
		m_Registry.on_destroy<UUIDComponent>().disconnect<&Scene::OnUUIDDestroyed>(this);
		m_Registry.on_construct<HierarchyComponent>().disconnect<&Scene::OnHierarchyConstructed>(this);
		m_Registry.on_destroy<HierarchyComponent>().disconnect<&Scene::OnHierarchyDestroyed>(this);
	}

	void Scene::SwapEntities(Scene& other)
	{
		// The signals live inside the registry, so they would arrive at the wrong scene.
		DisconnectSignals();
		other.DisconnectSignals();
		m_Registry.swap(other.m_Registry);
		std::swap(m_EntitiesByUUID, other.m_EntitiesByUUID);
		std::swap(m_Children, other.m_Children);
		std::swap(m_LinksChanged, other.m_LinksChanged);
		std::swap(m_NewLinks, other.m_NewLinks);
		std::swap(m_OrderChanged, other.m_OrderChanged);
		std::swap(m_HasMissingParents, other.m_HasMissingParents);
		m_HierarchyVersion = other.m_HierarchyVersion = std::max(m_HierarchyVersion, other.m_HierarchyVersion) + 1;
		ConnectSignals();
		other.ConnectSignals();
	}

	void Scene::OnUUIDConstructed(entt::registry& registry, entt::entity entity)
	{
		const uint64_t uuid = registry.get<UUIDComponent>(entity).UUID;
		if (!m_EntitiesByUUID.insert_or_assign(uuid, entity).second)
			PIL_CORE_WARN("Two objects share the ID {}; searches find the newer one", uuid);
		if (m_HasMissingParents)
			m_LinksChanged = true;
	}

	void Scene::OnUUIDDestroyed(entt::registry& registry, entt::entity entity)
	{
		const auto it = m_EntitiesByUUID.find(registry.get<UUIDComponent>(entity).UUID);
		if (it != m_EntitiesByUUID.end() && it->second == entity)
			m_EntitiesByUUID.erase(it);
		if (m_Children.find(entity) != m_Children.end())
			m_LinksChanged = true; // Destroyed without DestroyEntity: its children lose their parent.
	}

	void Scene::OnHierarchyConstructed(entt::registry& /*registry*/, entt::entity entity)
	{
		m_NewLinks.push_back(entity);
	}

	void Scene::OnHierarchyDestroyed(entt::registry& registry, entt::entity entity)
	{
		RemoveFromChildList(registry.get<HierarchyComponent>(entity).Parent, entity);
		++m_HierarchyVersion;
		m_OrderChanged = true; // Removing one moves the last one into its place.
		if (m_Children.find(entity) != m_Children.end())
			m_LinksChanged = true; // Everything below it moves up a level.
	}

} // namespace Pillar
