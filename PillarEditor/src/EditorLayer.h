#pragma once

#include "Pillar/Layer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneManager.h"
#include "Pillar/ECS/Systems/AnimationSystem.h"
#include "Pillar/ECS/Systems/VelocityIntegrationSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PersonSystem.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/ECS/Systems/AudioSystem.h"
#include "Pillar/ECS/Systems/ParticleSystem.h"
#include "Pillar/ECS/Systems/ParticleEmitterSystem.h"
#include "Pillar/ECS/Systems/BulletCollisionSystem.h"
#include "Pillar/ECS/Systems/XPCollectionSystem.h"
#include "Pillar/ECS/Systems/Lighting2DSystem.h"
#include "Pillar/Events/KeyEvent.h"
#include "SelectionContext.h"
#include "Commands/CommandHistory.h"
#include "Panels/SceneHierarchyPanel.h"
#include "Panels/InspectorPanel.h"
#include "Panels/ViewportPanel.h"
#include "Panels/ContentBrowserPanel.h"
#include "Panels/ConsolePanel.h"
#include "Panels/TemplateLibraryPanel.h"
#include "Panels/AnimationEditorPanel.h"
#include "Panels/SpriteSheetEditorPanel.h"
#include "Panels/LayerEditorPanel.h"
#include "Panels/CreaturePanel.h"
#include "TemplateManager.h"
#include "Utils/AnimationLibraryManager.h"
#include "Utils/ModelImport.h"
#include <memory>
#include <string>

namespace PillarEditor {

    enum class EditorState
    {
        ThesisMenu = 0,
        Edit,
        Play,
        Pause
    };

    class EditorLayer : public Pillar::Layer
    {
    public:
        EditorLayer();
        virtual ~EditorLayer() = default;

        virtual void OnAttach() override;
        virtual void OnDetach() override;
        virtual void OnUpdate(float deltaTime) override;
        virtual void OnImGuiRender() override;
        virtual void OnEvent(Pillar::Event& event) override;

    private:
        void NewScene();
        void OpenScene();
        void OpenScene(const std::string& filepath);
        void SaveScene();
        void SaveSceneAs();

        void CreateThesisMenuScene();
        void EnterEditorFromThesisMenu();
        void ExitApplicationFromMenu();
        void DrawThesisMenu();
        void SetActiveScene(const std::shared_ptr<Pillar::Scene>& scene, bool resetCamera);

        void OnPlay();
        void OnPause();
        void OnStop();

        void DrawMenuBar();
        void DrawToolbar();
        void DrawStatsPanel();
        void DrawPreferencesWindow();
        void DrawStatusBar();

        // Setup modern, sleek ImGui theme with enhanced colors, spacing, and typography
        void SetupImGuiStyle();
        void SetupDockspace();
        void ResetDockspaceLayout();
        void CreateDefaultEntities();
        void CreateDefault3DEntities();
        // Selects a new entity and makes adding it something that can be undone.
        Pillar::Entity CreateCharacterEntity();
        Pillar::Entity CreateCreatureEntity(Pillar::CreatureShape shape);
        void FinishAdding(Pillar::Entity entity);
        void PlacePrefab(const std::filesystem::path& prefab);
        void ImportModel();
        void OpenAsset(const std::filesystem::path& file);
        Pillar::Entity CreateMeshEntity(const std::string& name, Pillar::AssetID mesh);
        Pillar::Entity CreateSunEntity();
        Pillar::Entity CreateLampEntity(Pillar::LampShape shape);
        Pillar::Entity Create3DCameraEntity();

        bool OnKeyPressed(Pillar::KeyPressedEvent& e);
        void AddFileIDs();

    public:
        // Command system access for panels
        CommandHistory& GetCommandHistory() { return m_CommandHistory; }
        void DeleteEntity(Pillar::Entity entity); // Can be undone. Its children go with it.
        std::shared_ptr<Pillar::Scene> GetActiveScene() { return m_ActiveScene; }
        EditorState GetEditorState() const { return m_EditorState; }
        TemplateManager& GetTemplateManager() { return m_TemplateManager; }
        AnimationLibraryManager& GetAnimationLibraryManager() { return m_AnimationLibraryManager; }
        AnimationEditorPanel& GetAnimationEditorPanel() { return *m_AnimationEditorPanel; }
        Pillar::AnimationSystem* GetAnimationSystem() { return m_AnimationSystem.get(); }
        const Pillar::BodySystem* GetBodySystem() const { return m_BodySystem.get(); }
        float GetLastFrameTime() const { return m_LastFrameTime; }
        void OpenCreaturePanel() { m_CreaturePanel->Open(); }
        // While playing: a push against the chest, from where the camera looks
        void PushPerson(Pillar::Entity person);
        // Whether the selected character moves in the viewport while the scene is being edited
        bool PreviewsMotions() const { return m_PreviewsMotions; }
        void PreviewMotions(bool previews) { m_PreviewsMotions = previews; }

    private:
        // Scene management
        std::shared_ptr<Pillar::Scene> m_ActiveScene;
        std::shared_ptr<Pillar::Scene> m_EditorScene;    // Backup for edit mode
        std::string m_CurrentScenePath;

        // Thesis start menu
        std::shared_ptr<Pillar::Scene> m_ThesisMenuScene;
        std::shared_ptr<Pillar::Scene> m_StartupEditorScene;
        std::string m_StartupEditorScenePath;
        float m_ThesisMenuTime = 0.0f;
        bool m_ThesisMenuAppliedInitialVelocities = false;

        // Editor state
        EditorState m_EditorState = EditorState::ThesisMenu;
        SelectionContext m_SelectionContext;

        // Command history for undo/redo
        CommandHistory m_CommandHistory;

        // Panels
        std::unique_ptr<SceneHierarchyPanel> m_HierarchyPanel;
        std::unique_ptr<InspectorPanel> m_InspectorPanel;
        std::unique_ptr<ViewportPanel> m_ViewportPanel;
        std::unique_ptr<ContentBrowserPanel> m_ContentBrowserPanel;
        ModelImport m_ModelImport;
        std::unique_ptr<ConsolePanel> m_ConsolePanel;
        std::unique_ptr<TemplateLibraryPanel> m_TemplateLibraryPanel;
        std::unique_ptr<AnimationEditorPanel> m_AnimationEditorPanel;
        std::unique_ptr<SpriteSheetEditorPanel> m_SpriteSheetEditorPanel;
        std::unique_ptr<LayerEditorPanel> m_LayerEditorPanel;
        std::unique_ptr<CreaturePanel> m_CreaturePanel;

        // Template system
        TemplateManager m_TemplateManager;

        // Animation library manager
        AnimationLibraryManager m_AnimationLibraryManager;

        // Game systems (updated during play mode)
        std::unique_ptr<Pillar::AnimationSystem> m_AnimationSystem;
        std::unique_ptr<Pillar::VelocityIntegrationSystem> m_VelocitySystem;
        std::unique_ptr<Pillar::PhysicsSystem> m_PhysicsSystem;
        std::unique_ptr<Pillar::CreatureSystem> m_CreatureSystem;
        std::unique_ptr<Pillar::BodySystem> m_BodySystem;
        std::unique_ptr<Pillar::MotionSystem> m_MotionSystem;
        std::unique_ptr<Pillar::PersonSystem> m_PersonSystem;
        std::unique_ptr<Pillar::AudioSystem> m_AudioSystem;
        std::unique_ptr<Pillar::ParticleSystem> m_ParticleSystem;
        std::unique_ptr<Pillar::ParticleEmitterSystem> m_ParticleEmitterSystem;
        std::unique_ptr<Pillar::BulletCollisionSystem> m_BulletCollisionSystem;
        std::unique_ptr<Pillar::XPCollectionSystem> m_XPCollectionSystem;
        std::unique_ptr<Pillar::Lighting2DSystem> m_Lighting2DSystem;

        // Stats
        float m_LastFrameTime = 0.0f;

        // UI state
        bool m_ShowPreferences = false;
        bool m_PreviewsMotions = false;
        bool m_LayoutInitialized = false;

        // Auto-save state
        float m_AutoSaveTimer = 0.0f;
        bool m_SceneModified = false;
        void SetSceneModified(bool modified = true) { m_SceneModified = modified; }
        void PerformAutoSave();
    };

}
