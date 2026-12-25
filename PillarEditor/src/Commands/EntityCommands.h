#pragma once

#include "SceneCommand.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace PillarEditor {

    /**
     * @brief Command for creating an entity
     * 
     * Stores the serialized entity data to allow deletion/recreation.
     */
    class CreateEntityCommand : public Command
    {
    public:
        CreateEntityCommand(Pillar::Scene* scene, const std::string& name = "New Entity")
            : m_Scene(scene)
            , m_EntityName(name)
            , m_EntityID(entt::null)
        {
        }

        void Execute() override
        {
            if (!m_Scene)
                return;

            // Create the entity
            Pillar::Entity entity = m_Scene->CreateEntity(m_EntityName);
            m_EntityID = static_cast<entt::entity>(entity);

            // If we have serialized data (from redo), restore it
            if (!m_SerializedData.empty())
            {
                // TODO: Deserialize component data when needed
            }
        }

        void Undo() override
        {
            if (!m_Scene || m_EntityID == entt::null)
                return;

            auto& registry = m_Scene->GetRegistry();
            if (registry.valid(m_EntityID))
            {
                // Serialize entity before destroying (for redo)
                // TODO: Serialize component data when needed
                
                // Destroy the entity
                m_Scene->DestroyEntity(Pillar::Entity(m_EntityID, m_Scene));
            }
        }

        std::string GetName() const override
        {
            return "Create Entity";
        }

        bool IsValid() const override
        {
            return m_Scene != nullptr;
        }

        entt::entity GetEntityID() const { return m_EntityID; }

    private:
        Pillar::Scene* m_Scene;
        std::string m_EntityName;
        entt::entity m_EntityID;
        std::string m_SerializedData;  // JSON serialized entity data
    };

    /**
     * @brief Makes an entity that was just added, and everything below it, something that can be undone
     */
    class AddEntityCommand : public SceneCommand
    {
    public:
        AddEntityCommand(EditorLayer* editor, Pillar::Entity entity)
            : SceneCommand(editor)
            , m_EntityID(entity.GetUUID())
        {
        }

        // The first time there is nothing to do, because the entity exists already.
        void Execute() override
        {
            Pillar::PrefabOptions options;
            options.PreserveUUIDs = true;
            if (!m_Removed.empty())
                Pillar::PrefabSerializer(GetScene()).DeserializeFromBinary(m_Removed, options);
        }

        void Undo() override
        {
            Pillar::Entity entity = Find(m_EntityID);
            m_Removed = Pillar::PrefabSerializer(GetScene()).SerializeToBinary(entity);
            GetScene()->DestroyEntity(entity);
        }

        std::string GetName() const override { return "Add Entity"; }
        bool IsValid() const override { return GetScene() && (Find(m_EntityID) || !m_Removed.empty()); }

    private:
        uint64_t m_EntityID;
        std::vector<uint8_t> m_Removed;
    };

    /**
     * @brief Command for deleting an entity together with everything below it
     * 
     * Keeps a prefab of what was deleted, IDs included, so undoing it brings back the same
     * objects and earlier undo steps still find them.
     */
    class DeleteEntityCommand : public SceneCommand
    {
    public:
        DeleteEntityCommand(EditorLayer* editor, Pillar::Entity entity)
            : SceneCommand(editor)
            , m_EntityID(entity.GetUUID())
        {
        }

        void Execute() override
        {
            Pillar::Entity entity = Find(m_EntityID);
            if (!entity)
                return;

            m_Deleted = Pillar::PrefabSerializer(GetScene()).SerializeToBinary(entity);
            GetScene()->DestroyEntity(entity);
        }

        void Undo() override
        {
            Pillar::PrefabOptions options;
            options.PreserveUUIDs = true;
            Pillar::PrefabSerializer(GetScene()).DeserializeFromBinary(m_Deleted, options);
        }

        std::string GetName() const override { return "Delete Entity"; }

        // There is something to delete, or something to bring back.
        bool IsValid() const override { return GetScene() && (Find(m_EntityID) || !m_Deleted.empty()); }

    private:
        uint64_t m_EntityID;
        std::vector<uint8_t> m_Deleted;
    };

    /**
     * @brief Command for moving an entity under another one, or out of its parent
     *
     * The entity stays where it is in the world.
     */
    class ReparentCommand : public SceneCommand
    {
    public:
        // Pass 0 as the parent to detach.
        ReparentCommand(EditorLayer* editor, Pillar::Entity child, uint64_t newParentID)
            : SceneCommand(editor)
            , m_ChildID(child.GetUUID())
            , m_OldParentID(child.GetParent().GetUUID())
            , m_NewParentID(newParentID)
            , m_OldTransform(child.GetComponent<Pillar::TransformComponent>())
        {
        }

        void Execute() override { Find(m_ChildID).SetParent(Find(m_NewParentID)); }

        void Undo() override
        {
            // Put the old numbers back instead of working them out, so nothing drifts.
            Pillar::Entity child = Find(m_ChildID);
            child.SetParent(Find(m_OldParentID), false);
            child.GetComponent<Pillar::TransformComponent>() = m_OldTransform;
        }

        std::string GetName() const override { return m_NewParentID != 0 ? "Change Parent" : "Detach"; }

        bool IsValid() const override
        {
            return Find(m_ChildID)
                && (m_OldParentID == 0 || Find(m_OldParentID))
                && (m_NewParentID == 0 || Find(m_NewParentID));
        }

    private:
        uint64_t m_ChildID;
        uint64_t m_OldParentID;
        uint64_t m_NewParentID;
        Pillar::TransformComponent m_OldTransform;
    };

    /**
     * @brief Command for giving everything that an entity shows a collider that suits it
     *
     * Those that have a collider keep it.
     */
    class MakeSolidCommand : public SceneCommand
    {
    public:
        MakeSolidCommand(EditorLayer* editor, Pillar::Entity entity)
            : SceneCommand(editor)
            , m_EntityID(entity.GetUUID())
        {
        }

        void Execute() override
        {
            if (!m_Added.empty()) // Again, after an undo
            {
                for (const auto& [id, collider] : m_Added)
                    if (Pillar::Entity entity = Find(id); entity && !entity.HasComponent<Pillar::Collider3DComponent>())
                        entity.AddComponent<Pillar::Collider3DComponent>(collider);
                return;
            }
            std::vector<Pillar::Entity> without;
            for (Pillar::Entity entity : GetScene()->GetEntityAndDescendants(Find(m_EntityID)))
                if (!entity.HasComponent<Pillar::Collider3DComponent>())
                    without.push_back(entity);
            Pillar::MakeSolid(Find(m_EntityID));
            for (Pillar::Entity entity : without)
                if (const auto* collider = entity.TryGetComponent<Pillar::Collider3DComponent>())
                    m_Added.emplace_back(entity.GetUUID(), *collider);
        }

        void Undo() override
        {
            for (const auto& [id, collider] : m_Added)
                if (Pillar::Entity entity = Find(id); entity && entity.HasComponent<Pillar::Collider3DComponent>())
                    entity.RemoveComponent<Pillar::Collider3DComponent>();
        }

        std::string GetName() const override { return "Make Solid"; }
        bool IsValid() const override { return static_cast<bool>(Find(m_EntityID)); }

        size_t GetCount() const { return m_Added.size(); }

    private:
        uint64_t m_EntityID;
        std::vector<std::pair<uint64_t, Pillar::Collider3DComponent>> m_Added;
    };

} // namespace PillarEditor
