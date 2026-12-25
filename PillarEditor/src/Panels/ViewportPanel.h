#pragma once

#include "EditorPanel.h"
#include "../EditorCamera.h"
#include "../EditorGrid.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Lighting2D.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Application.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct ImVec2;  // Forward declaration

namespace PillarEditor {

    class EditorLayer;  // Forward declaration

    enum class GizmoMode
    {
        None = -1,
        Translate = 0,
        Rotate = 1,
        Scale = 2
    };

    class ViewportPanel : public EditorPanel
    {
    public:
        ViewportPanel(EditorLayer* editorLayer = nullptr);

        virtual void OnImGuiRender() override;
        virtual void OnUpdate(float deltaTime) override;
        virtual void OnEvent(Pillar::Event& e) override;

        void RenderScene();  // Called before OnImGuiRender to render to framebuffer
        void ResetCamera();  // Reset camera to origin
        void Set3D(bool enabled);
        void FocusOn(Pillar::Entity entity);

        EditorCamera& GetCamera() { return m_EditorCamera; }
        const EditorCamera& GetCamera() const { return m_EditorCamera; }

        bool IsViewportFocused() const { return m_ViewportFocused; }
        bool IsViewportHovered() const { return m_ViewportHovered; }

        glm::vec2 GetViewportSize() const { return m_ViewportSize; }
        const glm::vec2* GetViewportBounds() const { return m_ViewportBounds; }

        std::uintptr_t GetFramebufferImGuiTextureID() const { return m_Framebuffer ? m_Framebuffer->GetColorAttachmentImGuiTextureID() : 0; }

        void SetLitPreviewEnabled(bool enabled) { m_EnableLitPreview = enabled; }
        bool IsLitPreviewEnabled() const { return m_EnableLitPreview; }

        // Gizmo controls
        void SetGizmoMode(GizmoMode mode) { m_GizmoMode = mode; }
        GizmoMode GetGizmoMode() const { return m_GizmoMode; }

    private:
        void RenderSceneLit();
        void RenderSceneUnlit();
        void RenderFlatOverlays();

        void DrawGrid();
        void DrawPlaceholders();
        bool HasPicture(entt::entity entity) const;
        void DrawSelectionOutlines();
        void DrawGizmos();
        void ManipulateIn2D(Pillar::Entity entity, Pillar::TransformComponent& transform);
        void ManipulateIn3D(Pillar::Entity entity, Pillar::TransformComponent& transform);
        void DrawInfo();

        // Boxes, cameras and suns, drawn as thin lines over the picture
        void DrawOverlay3D();
        void DrawWorldLine(const glm::vec3& from, const glm::vec3& to, uint32_t color, float thickness = 1.5f);
        void DrawBoxOutline(const glm::mat4& world, const glm::vec3& min, const glm::vec3& max, uint32_t color);
        void DrawCameraShape(entt::entity entity, uint32_t color);
        void DrawWorldCircle(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, uint32_t color, float turn = 6.2831853f);
        void DrawLampShape(entt::entity entity, uint32_t color);
        void DrawCollider3DShape(entt::entity entity, uint32_t color);
        const std::vector<glm::vec3>& GetColliderOutline(Pillar::AssetID mesh, Pillar::Collider3DType type);
        void DrawSkeletons();
        // A character that is selected plays its motions while it is drawn, if the user wants that.
        void StartMotionPreview();
        // Notes where the bones are in the picture, then puts everything back as it was.
        void FinishMotionPreview();
        // The object with the AnimatorComponent that this one belongs to, or none
        Pillar::Entity GetCharacter(Pillar::Entity entity) const;
        // Bones look like nothing, and there are many. Only the selected character shows them.
        bool IsQuietBone(entt::entity entity) const;
        void DrawGizmoToolbar();
        void DrawEntityLabels();
        void DrawEntityNameLabel(entt::entity entity, const std::string& name);
        void DrawColliderGizmos();
        void DrawRigidbodyGizmos();

        void DrawLightingSettingsPanel();

        void DrawLightGizmos();
        void DrawShadowCasterGizmos();
        void DrawArc(const glm::vec3& center, float radius, float startAngleRadians, float endAngleRadians, const glm::vec4& color, int segments, float thickness);

        void DrawWireBox(const glm::vec2& position, const glm::vec2& size, float rotation, const glm::vec4& color);
        bool WorldToScreenImGui(const glm::vec3& worldPos, ImVec2& screenPos) const;
        glm::vec4 GetEntityColor(const std::string& tag);
        glm::vec2 GetEntitySize(const std::string& tag, const glm::vec2& scale);
        glm::vec2 GetDrawnSize(entt::entity entity);
        glm::mat4 GetUnscaledWorldTransform(entt::entity entity);
        
        void ApplyNudge(const glm::vec2& nudge);
        
        // Entity picking
        bool OnMouseButtonPressed(Pillar::MouseButtonPressedEvent& e);
        glm::vec2 ScreenToWorld(const glm::vec2& screenPos);
        Pillar::Entity GetEntityAtWorldPosition(const glm::vec2& worldPos);
        void SelectClicked(Pillar::Entity entity, bool addOrRemove);
        void PickAt(const glm::vec2& position, bool addOrRemove);
        void RenderPick();
        void FinishPick();

    private:
        std::shared_ptr<Pillar::Framebuffer> m_Framebuffer;
        EditorCamera m_EditorCamera;
        Pillar::SceneView m_View;  // What the picture on screen was drawn with
        bool m_ShowsGame = false;  // True if that is the game's own camera
        EditorGrid m_Grid;

        glm::vec2 m_ViewportSize = { 1280.0f, 720.0f };
        glm::vec2 m_ViewportBounds[2] = {};

        bool m_ViewportFocused = false;
        bool m_ViewportHovered = false;
        
        // Display options
        bool m_ShowEntityLabels = true;
        bool m_ShowColliderGizmos = true;
        struct ColliderOutline
        {
            std::weak_ptr<Pillar::Mesh> Mesh; // It was made from this one.
            std::vector<glm::vec3> Lines;
        };
        std::map<std::pair<uint64_t, Pillar::Collider3DType>, ColliderOutline> m_ColliderOutlines;
        bool m_ShowRigidbodyGizmos = true;
        bool m_ShowStats = true;

        // The bones of the selected character, where they are in the picture
        struct BoneLine
        {
            entt::entity Bone;
            glm::vec3 From, To; // The same for one that hangs from no other bone
        };
        std::vector<BoneLine> m_BoneLines;
        struct BentBox
        {
            entt::entity Mesh;
            glm::vec3 Min, Max;
        };
        std::vector<BentBox> m_BentBoxes; // Around meshes that are bent, in the world
        Pillar::MotionSystem::Transforms m_BeforePreview;
        Pillar::Entity m_SelectedCharacter;
        bool m_IsPreviewing = false;

        // A click that waits for the GPU to say which object is under it
        struct Pick
        {
            glm::vec2 Position{ 0.0f };
            bool AddOrRemove = false;
            entt::entity Sprite = entt::null; // In 2D, what is there if no mesh covers it
            std::weak_ptr<Pillar::Scene> Scene;
            std::shared_ptr<const Pillar::PixelReadback> Answer;
        };
        std::optional<Pick> m_Pick;
        std::shared_ptr<Pillar::Framebuffer> m_PickTarget;
        std::shared_ptr<Pillar::Material> m_SpritePickMaterial;

        // Lighting preview options
        bool m_EnableLitPreview = false;
        bool m_ShowLightGizmos = true;
        bool m_ShowLightingSettings = false;
        Pillar::Lighting2DSettings m_LightingSettings{};
        
        // Gizmo state
        GizmoMode m_GizmoMode = GizmoMode::Translate;
        bool m_GizmoInUse = false;
        bool m_GizmoWorldAxes = true;
        Pillar::TransformComponent m_GizmoStartTransform;
        
        EditorLayer* m_EditorLayer = nullptr;
    };

}
