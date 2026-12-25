#pragma once

#include "Pillar/Core.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Pillar {

	// Forward declarations
	class Entity;
	class PhysicsSystem;
	class AnimationSystem;
	class SceneSerializer;

	enum class SceneState
	{
		Edit = 0,
		Play,
		Paused
	};

	class PIL_API Scene
	{
	public:
		Scene(const std::string& name = "Untitled");
		~Scene();

		// Scene lifecycle
		void OnRuntimeStart();
		void OnRuntimeStop();
		void OnUpdate(float deltaTime);
		void OnRender();

		// Entity management
		Entity CreateEntity(const std::string& name = "Entity");
		Entity CreateEntityWithUUID(uint64_t uuid, const std::string& name = "Entity");
		void DestroyEntity(Entity entity); // Its children go with it.
		Entity DuplicateEntity(Entity entity); // Its children are copied too.

		// Entity queries
		Entity FindEntityByName(const std::string& name);
		Entity FindEntityByUUID(uint64_t uuid);
		std::vector<Entity> GetAllEntities();
		size_t GetEntityCount() const;

		// Parents and children. A child moves, turns and scales with its parent.
		//
		// Pass an empty Entity as the parent to detach. With keepWorldTransform the child stays
		// where it is in the world; without it, its transform is read as relative to the new parent.
		// Returns false, and changes nothing, if the child would end up inside itself.
		bool SetParent(Entity child, Entity parent, bool keepWorldTransform = true);
		Entity GetParent(Entity entity);
		std::vector<Entity> GetChildren(Entity entity);
		// Without bringing the links up to date first, so that several threads can ask at once.
		size_t GetChildCount(entt::entity entity) const
		{
			const auto children = m_Children.find(entity);
			return children == m_Children.end() ? 0 : children->second.size();
		}
		std::vector<Entity> GetEntityAndDescendants(Entity entity); // Parents before their children.

		// Where an object is in the world, through all its parents. Always up to date, at the cost
		// of one small matrix per parent. An object without a parent just gives its own transform.
		glm::mat4 ComputeWorldTransform(entt::entity entity);
		glm::mat4 ComputeParentTransform(entt::entity entity);
		glm::vec3 GetWorldPosition(entt::entity entity);
		float GetWorldRotationZ(entt::entity entity); // Radians.

		// Place an object in the world by changing its own transform. World depth stays the same.
		void SetWorldPosition(entt::entity entity, const glm::vec2& position);
		void SetWorldRotationZ(entt::entity entity, float radians);
		void TranslateInWorld(entt::entity entity, const glm::vec3& delta);
		void TranslateInWorld(entt::entity entity, const glm::vec2& delta) { TranslateInWorld(entity, glm::vec3(delta, 0.0f)); }

		// Orders the HierarchyComponents so that a loop over them meets every parent before its
		// children. Does nothing if they already are.
		void SortParentsFirst();
		// Changes whenever an object with a parent is added, removed or hung somewhere else. For
		// noticing cheaply that nothing has.
		uint64_t GetHierarchyVersion()
		{
			LinkParents();
			return m_HierarchyVersion;
		}

		// Entity iteration helpers
		template<typename... Components, typename Func>
		void ForEach(Func&& fn);

		template<typename Func>
		void EachEntity(Func&& fn);

		// Scene properties
		const std::string& GetName() const { return m_Name; }
		void SetName(const std::string& name) { m_Name = name; }
		const std::string& GetFilePath() const { return m_FilePath; }
		void SetFilePath(const std::string& path) { m_FilePath = path; }
		SceneState GetState() const { return m_State; }
		bool IsPlaying() const { return m_State == SceneState::Play; }
		bool IsPaused() const { return m_State == SceneState::Paused; }

		// Registry access
		entt::registry& GetRegistry() { return m_Registry; }
		const entt::registry& GetRegistry() const { return m_Registry; }

		// Physics system management
		void SetPhysicsSystem(PhysicsSystem* physicsSystem) { m_PhysicsSystem = physicsSystem; }
		PhysicsSystem* GetPhysicsSystem() const { return m_PhysicsSystem; }

		// Animation system management
		void SetAnimationSystem(AnimationSystem* animationSystem) { m_AnimationSystem = animationSystem; }
		AnimationSystem* GetAnimationSystem() const { return m_AnimationSystem; }

		// Scene copying for play/edit mode
		static std::shared_ptr<Scene> Copy(const std::shared_ptr<Scene>& other);

		// Component iteration helper
		template<typename... Components>
		auto GetEntitiesWith()
		{
			return m_Registry.view<Components...>();
		}

	private:
		void ConnectSignals();
		void DisconnectSignals();
		void OnUUIDConstructed(entt::registry& registry, entt::entity entity);
		void OnUUIDDestroyed(entt::registry& registry, entt::entity entity);
		void OnHierarchyConstructed(entt::registry& registry, entt::entity entity);
		void OnHierarchyDestroyed(entt::registry& registry, entt::entity entity);

		// Swaps everything that describes the entities. The name, state and systems stay.
		void SwapEntities(Scene& other);

		void LinkParents(); // Turns parent IDs into direct links, if any changed.
		entt::entity GetParentHandle(entt::entity entity);
		void AddToChildList(entt::entity parent, entt::entity child);
		void RemoveFromChildList(entt::entity parent, entt::entity child);
		void CopyComponents(Entity from, Entity to);

	private:
		entt::registry m_Registry;
		std::unordered_map<uint64_t, entt::entity> m_EntitiesByUUID;
		std::unordered_map<entt::entity, std::vector<entt::entity>> m_Children; // Only for objects that have some.
		bool m_LinksChanged = false; // Look every parent up again.
		std::vector<entt::entity> m_NewLinks; // Got their HierarchyComponent since the last time.
		bool m_OrderChanged = false;
		bool m_HasMissingParents = false;
		uint64_t m_HierarchyVersion = 1;
		std::string m_Name;
		std::string m_FilePath;
		SceneState m_State = SceneState::Edit;
		PhysicsSystem* m_PhysicsSystem = nullptr;
		AnimationSystem* m_AnimationSystem = nullptr;

		friend class Entity;
		friend class SceneSerializer;
	};

} // namespace Pillar

// Include Entity after Scene declaration so template definitions can use the complete type
#include "Entity.h"
