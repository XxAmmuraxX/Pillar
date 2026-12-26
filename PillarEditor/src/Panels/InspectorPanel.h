#pragma once

#include "EditorPanel.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Entity.h"
#include <glm/glm.hpp>
#include <optional>

namespace PillarEditor {

    class EditorLayer;

    class InspectorPanel : public EditorPanel
    {
    public:
        InspectorPanel(EditorLayer* editorLayer = nullptr);

        virtual void OnImGuiRender() override;

    private:
        void DrawComponents(Pillar::Entity entity);
        void DrawAddComponentButton(Pillar::Entity entity);
        void FinishTransformEdit();

        // Component-specific UI drawers
        void DrawTagComponent(Pillar::Entity entity);
        void DrawTransformComponent(Pillar::Entity entity);
        void DrawSpriteComponent(Pillar::Entity entity);
        void DrawCameraComponent(Pillar::Entity entity);
        void DrawMeshRendererComponent(Pillar::Entity entity);
        void DrawDirectionalLightComponent(Pillar::Entity entity);
        void DrawLampComponent(Pillar::Entity entity);
        void DrawSkyComponent(Pillar::Entity entity);
        void DrawFogComponent(Pillar::Entity entity);
        void DrawWetnessComponent(Pillar::Entity entity);
        void DrawAnimationComponent(Pillar::Entity entity);
        void DrawLight2DComponent(Pillar::Entity entity);
        void DrawShadowCaster2DComponent(Pillar::Entity entity);
        void DrawVelocityComponent(Pillar::Entity entity);
        void DrawRigidbodyComponent(Pillar::Entity entity);
        void DrawColliderComponent(Pillar::Entity entity);
        void DrawRigidbody3DComponent(Pillar::Entity entity);
        void DrawCollider3DComponent(Pillar::Entity entity);
        void DrawCharacterComponent(Pillar::Entity entity);
        void DrawJointComponent(Pillar::Entity entity);
        void DrawCreatureComponent(Pillar::Entity entity);
        void DrawLegComponent(Pillar::Entity entity);
        void DrawMuscleComponent(Pillar::Entity entity);
        void DrawNeckComponent(Pillar::Entity entity);
        void DrawArmComponent(Pillar::Entity entity);
        void DrawSoftComponent(Pillar::Entity entity);
        void DrawPersonComponent(Pillar::Entity entity);
        void DrawAddCreatureParts(Pillar::Entity entity);
        void DrawAnimatorComponent(Pillar::Entity entity);
        void DrawFeetComponent(Pillar::Entity entity);
        void DrawAddMotionParts(Pillar::Entity entity);
        // A collider that fits the object's mesh.
        static Pillar::Collider3DComponent MakeFittingCollider(Pillar::Entity entity, std::optional<Pillar::Collider3DType> type = std::nullopt);
        void DrawBulletComponent(Pillar::Entity entity);
        void DrawXPGemComponent(Pillar::Entity entity);
        void DrawHierarchyComponent(Pillar::Entity entity);

        // Helper for drawing component headers with removal option
        template<typename T>
        bool DrawComponentHeader(const char* label, Pillar::Entity entity, bool canRemove = true);

    private:
        EditorLayer* m_EditorLayer = nullptr;
        
        // Track property edits for undo/redo
        entt::entity m_EditedEntity = entt::null; // Set while a transform edit is in progress.
        std::weak_ptr<Pillar::Scene> m_EditedScene;
        Pillar::TransformComponent m_TransformBeforeEdit;

        bool m_SteersCharacter = true; // While the game runs, the arrow keys move the selected character.

        // The rotation as the user typed it, in degrees, and the rotation it stands for.
        glm::vec3 m_Angles{ 0.0f };
        glm::quat m_AnglesRotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

}
