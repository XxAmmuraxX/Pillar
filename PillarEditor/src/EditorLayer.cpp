#include "EditorLayer.h"
#include "Commands/EntityCommands.h"
#include "EditorSettings.h"
#include "Panels/ConsolePanel.h"
#include "Panels/SpriteSheetEditorPanel.h"
#include "Utils/FileDialog.h"
#include "Pillar/Application.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Components/Rendering/Light2DComponent.h"
#include "Pillar/ECS/Components/Rendering/ShadowCaster2DComponent.h"
#include "Pillar/Input.h"
#include "Pillar/KeyCodes.h"
#include <imgui.h>
#include <imgui_internal.h>
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/MaterialFile.h"
#include <ImGuizmo.h>
#include <filesystem>
#include <random>
#include <cmath>

namespace PillarEditor {

    EditorLayer::EditorLayer()
        : Layer("EditorLayer")
    {
    }

    void EditorLayer::OnAttach()
    {
        PIL_CORE_INFO("EditorLayer attached");

        // Load editor settings
        EditorSettings::Get().Load();

        // Setup custom editor style
        SetupImGuiStyle();

        // Create panels
        m_HierarchyPanel = std::make_unique<SceneHierarchyPanel>(this);
        m_HierarchyPanel->SetTemplateManager(&m_TemplateManager);
        
        m_InspectorPanel = std::make_unique<InspectorPanel>(this);
        m_ViewportPanel = std::make_unique<ViewportPanel>(this);
        m_ContentBrowserPanel = std::make_unique<ContentBrowserPanel>();
        m_ContentBrowserPanel->SetOnOpen([this](const std::filesystem::path& file) { OpenAsset(file); });
        m_ConsolePanel = std::make_unique<ConsolePanel>();
        m_TemplateLibraryPanel = std::make_unique<TemplateLibraryPanel>();
        m_SpriteSheetEditorPanel = std::make_unique<SpriteSheetEditorPanel>();
        m_LayerEditorPanel = std::make_unique<LayerEditorPanel>();
        m_AnimationEditorPanel = std::make_unique<AnimationEditorPanel>();
        m_CreaturePanel = std::make_unique<CreaturePanel>(this);

        // Initialize all game systems (order matters - some systems depend on others)
        m_AnimationSystem = std::make_unique<Pillar::AnimationSystem>();
        m_VelocitySystem = std::make_unique<Pillar::VelocityIntegrationSystem>();
        m_PhysicsSystem = std::make_unique<Pillar::PhysicsSystem>();
        m_CreatureSystem = std::make_unique<Pillar::CreatureSystem>(m_PhysicsSystem.get());
        m_BodySystem = std::make_unique<Pillar::BodySystem>(m_PhysicsSystem.get());
        m_MotionSystem = std::make_unique<Pillar::MotionSystem>();
        m_PersonSystem = std::make_unique<Pillar::PersonSystem>(m_PhysicsSystem.get());
        m_BulletCollisionSystem = std::make_unique<Pillar::BulletCollisionSystem>(m_PhysicsSystem.get()); // Needs PhysicsSystem
        m_XPCollectionSystem = std::make_unique<Pillar::XPCollectionSystem>(2.0f); // Cell size
        m_AudioSystem = std::make_unique<Pillar::AudioSystem>();
        m_ParticleSystem = std::make_unique<Pillar::ParticleSystem>();
        m_ParticleEmitterSystem = std::make_unique<Pillar::ParticleEmitterSystem>();
        m_Lighting2DSystem = std::make_unique<Pillar::Lighting2DSystem>();

        // Initialize template panel
        m_TemplateLibraryPanel->SetTemplateManager(&m_TemplateManager);

        // Set up command history callback to track scene modifications
        m_CommandHistory.SetOnCommandExecuted([this]() {
            SetSceneModified(true);
            m_SelectionContext.ValidateSelection(); // Undo and redo can remove objects.
        });

        // Initialize animation library manager
        m_AnimationLibraryManager.Initialize(m_AnimationSystem.get());

        // Initialize animation editor panel
        m_AnimationEditorPanel->Initialize(m_AnimationSystem.get(), &m_AnimationLibraryManager);

        // Create a default scene with some entities for demonstration
        NewScene();
        CreateDefaultEntities();


        // Preserve the initial editor scene, then switch into thesis start menu.
        m_StartupEditorScene = m_ActiveScene;
        m_StartupEditorScenePath = m_CurrentScenePath;

        CreateThesisMenuScene();
        m_EditorState = EditorState::ThesisMenu;
      
        ConsolePanel::Log("========================================", LogLevel::Info);
        ConsolePanel::Log("Pillar Engine - 2D Game Engine", LogLevel::Info);
        ConsolePanel::Log("========================================", LogLevel::Info);
        ConsolePanel::Log("Thesis: Design and implementation of a 2D game engine for shooter games", LogLevel::Info);
        ConsolePanel::Log("Authors: Chika Libuku, Omar Akkawi, Ayse Sila Solak", LogLevel::Info);
        ConsolePanel::Log("Supervisor: Dr hab. inz. Jerzy Balicki, prof. PW", LogLevel::Info);
        ConsolePanel::Log("========================================", LogLevel::Info);

        ConsolePanel::Log("Pillar Editor initialized", LogLevel::Info);
        ConsolePanel::Log("Controls:", LogLevel::Info);
        ConsolePanel::Log("  - Middle Mouse: Pan viewport", LogLevel::Trace);
        ConsolePanel::Log("  - Scroll Wheel: Zoom in/out", LogLevel::Trace);
        ConsolePanel::Log("  - F: Focus on selected entity", LogLevel::Trace);
        ConsolePanel::Log("  - H: Reset camera to origin", LogLevel::Trace);
    }

    void EditorLayer::OnDetach()
    {
        PIL_CORE_INFO("EditorLayer detached");
        
        // Save editor settings
        EditorSettings::Get().Save();
    }

    void EditorLayer::OnUpdate(float deltaTime)
    {
        m_LastFrameTime = deltaTime;

        if (m_EditorState == EditorState::ThesisMenu)
            m_ThesisMenuTime += deltaTime;

        // Validate selection to remove any invalid/deleted entities
        m_SelectionContext.ValidateSelection();

        // Update animation library manager for file watching (hot-reload)
        m_AnimationLibraryManager.Update();

        // Always update viewport panel - it handles its own hover checks internally
        m_ViewportPanel->OnUpdate(deltaTime);

        m_CreaturePanel->OnUpdate(deltaTime);

        // Update animation editor panel preview
        if (m_AnimationEditorPanel)
            m_AnimationEditorPanel->Update(deltaTime);

        // Update scene in play mode
        if (m_EditorState == EditorState::Play)
        {
            // Update all game systems in order
            auto& registry = m_ActiveScene->GetRegistry();
            
            // 1. Input & AI (future)
            
            // 2. Physics & Movement
            if (m_VelocitySystem)
                m_VelocitySystem->OnUpdate(deltaTime);
            
            if (m_PersonSystem) // Before the physics, to notice what is about to hit somebody
                m_PersonSystem->OnUpdate(deltaTime);
            if (m_PhysicsSystem)
                m_PhysicsSystem->OnUpdate(deltaTime);
            if (m_CreatureSystem)
                m_CreatureSystem->OnUpdate(deltaTime);
            if (m_BodySystem) // After the creatures, because necks and arms hang from bodies that walk
                m_BodySystem->OnUpdate(deltaTime);
            if (m_MotionSystem) // After the physics, so that feet find the ground where the character is now
                m_MotionSystem->OnUpdate(deltaTime);

            // 3. Collision & Gameplay
            if (m_BulletCollisionSystem)
                m_BulletCollisionSystem->OnUpdate(deltaTime);
            
            if (m_XPCollectionSystem)
                m_XPCollectionSystem->OnUpdate(deltaTime);
            
            // 4. Particles & Effects
            if (m_ParticleEmitterSystem)
                m_ParticleEmitterSystem->OnUpdate(deltaTime);
            
            if (m_ParticleSystem)
                m_ParticleSystem->OnUpdate(deltaTime);
            
            // 5. Animation
            if (m_AnimationSystem)
                m_AnimationSystem->OnUpdate(deltaTime);
            
            // 6. Audio
            if (m_AudioSystem)
                m_AudioSystem->OnUpdate(deltaTime);
            
            // 7. Scene lifecycle
            m_ActiveScene->OnUpdate(deltaTime);
        }

        // Update thesis menu background simulation (physics + simple light motion)
        if (m_EditorState == EditorState::ThesisMenu && m_ActiveScene)
        {
            if (m_PhysicsSystem)
                m_PhysicsSystem->OnUpdate(deltaTime);

            // Push the objects off once
            if (m_PhysicsSystem && !m_ThesisMenuAppliedInitialVelocities)
            {
                m_ThesisMenuAppliedInitialVelocities = true;
                auto view = m_ActiveScene->GetRegistry().view<Pillar::TagComponent, Pillar::RigidbodyComponent>();
                for (auto entity : view)
                {
                    const std::string& tag = view.get<Pillar::TagComponent>(entity).Tag;
                    if (tag.find("ThesisDynamic") == std::string::npos)
                        continue;
                    const bool isBox = (tag.back() - '0') % 2 == 0; // See CreateThesisMenuScene
                    m_PhysicsSystem->SetLinearVelocity(entity, isBox ? glm::vec2(10.0f, 4.0f) : glm::vec2(-7.0f, 2.5f));
                    m_PhysicsSystem->SetAngularVelocity(entity, isBox ? 4.0f : -2.5f);
                }
            }
        }

        // Auto-save logic (only in edit mode)
        if (m_EditorState == EditorState::Edit && !m_CurrentScenePath.empty())
        {
            auto& settings = EditorSettings::Get();
            if (settings.AutoSaveEnabled && m_SceneModified)
            {
                m_AutoSaveTimer += deltaTime;
                if (m_AutoSaveTimer >= settings.AutoSaveInterval)
                {
                    PerformAutoSave();
                    m_AutoSaveTimer = 0.0f;
                }
            }
        }

        // Render scene to viewport framebuffer
        m_ViewportPanel->RenderScene();
    }

    void EditorLayer::SetupImGuiStyle()
    {
        ImGuiIO& io = ImGui::GetIO();
        
        // ========================================================================
        // FONT CONFIGURATION - Modern, Crisp Typography
        // ========================================================================
        
        // Try to load custom fonts for better readability
        // If fonts aren't available, ImGui will fall back to its built-in ProggyClean font
        ImFontConfig fontConfig;
        fontConfig.OversampleH = 2;
        fontConfig.OversampleV = 1;
        fontConfig.PixelSnapH = true;

        // Include Latin Extended-A so Polish/Turkish diacritics render correctly.
        // ImGui's default ranges don't include many of these glyphs.
        ImVector<ImWchar> glyphRanges;
        {
            ImFontGlyphRangesBuilder builder;
            builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
            builder.AddText(
                u8"ĄąĆćĘęŁłŃńÓóŚśŹźŻż"  // Polish
                u8"ŞşĞğİıÖöÜü"        // Turkish
			);
            builder.BuildRanges(&glyphRanges);
        }
        
        // Attempt to load common system fonts (Windows paths)
        // Try Segoe UI (Windows 10/11 default) - clean, modern, professional
        ImFont* mainFont = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 16.0f, &fontConfig, glyphRanges.Data);
        
        // If Segoe UI isn't found, try Consolas for a monospace alternative
        if (!mainFont)
            mainFont = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/consola.ttf", 15.0f, &fontConfig, glyphRanges.Data);
        
        // If no custom fonts loaded, ensure default font is built
        if (io.Fonts->Fonts.empty())
            io.Fonts->AddFontDefault();

        if (mainFont)
            io.FontDefault = mainFont;
        
        io.FontGlobalScale = 1.0f;

        // ========================================================================
        // STYLE CONFIGURATION - Sleek, Modern, Polished
        // ========================================================================
        
        ImGuiStyle& style = ImGui::GetStyle();
        
        // --- SPACING & SIZING ---
        // More generous spacing for better visual breathing room
        style.WindowPadding = ImVec2(10.0f, 10.0f);
        style.FramePadding = ImVec2(8.0f, 5.0f);
        style.CellPadding = ImVec2(6.0f, 3.0f);
        style.ItemSpacing = ImVec2(10.0f, 6.0f);
        style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
        style.IndentSpacing = 22.0f;
        style.ScrollbarSize = 16.0f;
        style.GrabMinSize = 14.0f;
        
        // Align text to padding
        style.WindowTitleAlign = ImVec2(0.5f, 0.5f);  // Center window titles
        style.ButtonTextAlign = ImVec2(0.5f, 0.5f);   // Center button text
        
        // --- BORDERS ---
        // Subtle borders for definition without harshness
        style.WindowBorderSize = 1.0f;
        style.ChildBorderSize = 1.0f;
        style.PopupBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;  // Frameless inputs for cleaner look
        style.TabBorderSize = 0.0f;
        
        // --- ROUNDING ---
        // Smooth, modern rounded corners throughout
        style.WindowRounding = 6.0f;
        style.ChildRounding = 5.0f;
        style.FrameRounding = 4.0f;
        style.PopupRounding = 5.0f;
        style.ScrollbarRounding = 9.0f;
        style.GrabRounding = 4.0f;
        style.TabRounding = 5.0f;
        
        // --- SHADOWS & ANTI-ALIASING ---
        style.AntiAliasedLines = true;
        style.AntiAliasedLinesUseTex = true;
        style.AntiAliasedFill = true;
        
        // ========================================================================
        // COLOR SCHEME - Sophisticated Dark Theme
        // ========================================================================
        // Inspired by JetBrains IDEs, VS Code, and modern design systems
        // Carefully balanced for extended coding sessions
        
        ImVec4* colors = style.Colors;
        
        // --- BACKGROUNDS ---
        // Deep, rich background with subtle variations for depth
        colors[ImGuiCol_WindowBg] = ImVec4(0.13f, 0.14f, 0.15f, 1.00f);      // Main window background
        colors[ImGuiCol_ChildBg] = ImVec4(0.13f, 0.14f, 0.15f, 1.00f);       // Child window background
        colors[ImGuiCol_PopupBg] = ImVec4(0.16f, 0.17f, 0.18f, 0.98f);       // Popup background (slightly lighter)
        colors[ImGuiCol_MenuBarBg] = ImVec4(0.16f, 0.17f, 0.18f, 1.00f);     // Menu bar background
        colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.11f, 0.12f, 0.13f, 1.00f); // Empty docking area
        
        // --- TITLE BARS ---
        // Darker title bars for visual hierarchy
        colors[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.11f, 0.12f, 1.00f);
        colors[ImGuiCol_TitleBgActive] = ImVec4(0.13f, 0.14f, 0.15f, 1.00f);
        colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.10f, 0.11f, 0.12f, 0.75f);
        
        // --- BORDERS & SEPARATORS ---
        // Subtle but visible separation
        colors[ImGuiCol_Border] = ImVec4(0.28f, 0.29f, 0.31f, 0.60f);
        colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_Separator] = ImVec4(0.28f, 0.29f, 0.31f, 0.60f);
        colors[ImGuiCol_SeparatorHovered] = ImVec4(0.40f, 0.62f, 0.85f, 0.78f);
        colors[ImGuiCol_SeparatorActive] = ImVec4(0.40f, 0.62f, 0.85f, 1.00f);
        
        // --- INPUT FIELDS & FRAMES ---
        // Slightly elevated from background
        colors[ImGuiCol_FrameBg] = ImVec4(0.19f, 0.20f, 0.22f, 1.00f);
        colors[ImGuiCol_FrameBgHovered] = ImVec4(0.23f, 0.24f, 0.26f, 1.00f);
        colors[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.28f, 0.30f, 1.00f);
        
        // --- TEXT ---
        // High contrast for readability with pleasant warmth
        colors[ImGuiCol_Text] = ImVec4(0.90f, 0.90f, 0.91f, 1.00f);
        colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.51f, 0.52f, 1.00f);
        colors[ImGuiCol_TextSelectedBg] = ImVec4(0.40f, 0.62f, 0.85f, 0.35f);
        
        // --- BUTTONS ---
        // Professional, modern button styling with smooth interactions
        colors[ImGuiCol_Button] = ImVec4(0.24f, 0.26f, 0.28f, 1.00f);
        colors[ImGuiCol_ButtonHovered] = ImVec4(0.32f, 0.34f, 0.37f, 1.00f);
        colors[ImGuiCol_ButtonActive] = ImVec4(0.40f, 0.62f, 0.85f, 1.00f);
        
        // --- HEADERS & COLLAPSIBLES ---
        // Tree nodes, collapsing headers, etc.
        colors[ImGuiCol_Header] = ImVec4(0.24f, 0.26f, 0.28f, 0.80f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(0.32f, 0.34f, 0.37f, 0.90f);
        colors[ImGuiCol_HeaderActive] = ImVec4(0.40f, 0.62f, 0.85f, 1.00f);
        
        // --- TABS ---
        // Clean, modern tab bar
        colors[ImGuiCol_Tab] = ImVec4(0.16f, 0.17f, 0.18f, 1.00f);
        colors[ImGuiCol_TabHovered] = ImVec4(0.40f, 0.62f, 0.85f, 0.90f);
        colors[ImGuiCol_TabSelected] = ImVec4(0.20f, 0.22f, 0.24f, 1.00f);
        colors[ImGuiCol_TabDimmed] = ImVec4(0.14f, 0.15f, 0.16f, 1.00f);
        colors[ImGuiCol_TabDimmedSelected] = ImVec4(0.18f, 0.19f, 0.20f, 1.00f);
        
        // --- DOCKING ---
        // Visual feedback for docking operations
        colors[ImGuiCol_DockingPreview] = ImVec4(0.40f, 0.62f, 0.85f, 0.70f);
        
        // --- SCROLLBARS ---
        // Smooth, unobtrusive scrollbars
        colors[ImGuiCol_ScrollbarBg] = ImVec4(0.11f, 0.12f, 0.13f, 1.00f);
        colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.32f, 0.34f, 0.36f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.42f, 0.44f, 0.46f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.52f, 0.54f, 0.56f, 1.00f);
        
        // --- SLIDERS & CHECKBOXES ---
        // Accent color for interactive elements
        colors[ImGuiCol_CheckMark] = ImVec4(0.45f, 0.70f, 0.95f, 1.00f);
        colors[ImGuiCol_SliderGrab] = ImVec4(0.40f, 0.62f, 0.85f, 1.00f);
        colors[ImGuiCol_SliderGrabActive] = ImVec4(0.50f, 0.72f, 0.95f, 1.00f);
        
        // --- RESIZE GRIPS ---
        // Subtle resize handles
        colors[ImGuiCol_ResizeGrip] = ImVec4(0.28f, 0.29f, 0.31f, 0.40f);
        colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.40f, 0.62f, 0.85f, 0.67f);
        colors[ImGuiCol_ResizeGripActive] = ImVec4(0.40f, 0.62f, 0.85f, 0.95f);
        
        // --- TABLE COLORS ---
        // For future table widgets
        colors[ImGuiCol_TableHeaderBg] = ImVec4(0.19f, 0.20f, 0.22f, 1.00f);
        colors[ImGuiCol_TableBorderStrong] = ImVec4(0.28f, 0.29f, 0.31f, 1.00f);
        colors[ImGuiCol_TableBorderLight] = ImVec4(0.23f, 0.24f, 0.25f, 1.00f);
        colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.04f);
        
        // --- DRAG & DROP ---
        colors[ImGuiCol_DragDropTarget] = ImVec4(0.45f, 0.70f, 0.95f, 0.90f);
        
        // --- NAVIGATION ---
        // Keyboard/gamepad navigation highlight
        colors[ImGuiCol_NavHighlight] = ImVec4(0.45f, 0.70f, 0.95f, 1.00f);
        colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
        colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
        
        // --- MODALS ---
        colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.20f, 0.20f, 0.20f, 0.50f);
        
        PIL_CORE_INFO("✨ Modern sleek theme applied successfully!");
    }

    void EditorLayer::SetupDockspace()
    {
        ImGuiID dockspace_id = ImGui::GetID("EditorDockSpace");
        
        // Always reset the layout to ensure it's properly configured
        // This ensures panels are docked even on first launch
        ImGui::DockBuilderRemoveNode(dockspace_id); // Clear existing layout
        ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
        
        // Get main viewport size
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);

        // Build the default layout
        // Goal: Large central viewport with panels around it
        // Layout:
        //   [Hierarchy - 18%] [Viewport - ~54%] [Inspector - 28%]
        //                     [Content/Console - 30%]
        
        ImGuiID dock_main_id = dockspace_id;
        
        // 1. Split off LEFT side (Scene Hierarchy) - 18% of total width
        ImGuiID dock_left_id = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Left, 0.18f, nullptr, &dock_main_id);
        
        // 2. Split off RIGHT side (Inspector) - 28% of remaining width (~23% of total)
        ImGuiID dock_right_id = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Right, 0.28f, nullptr, &dock_main_id);
        
        // 3. Split off BOTTOM (Content Browser + Console) - 30% of remaining height
        ImGuiID dock_bottom_id = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Down, 0.30f, nullptr, &dock_main_id);
        
        // 4. Create tabs in bottom area for Content Browser and Console
        ImGuiID dock_bottom_left_id = dock_bottom_id;
        ImGuiID dock_bottom_right_id = ImGui::DockBuilderSplitNode(dock_bottom_id, ImGuiDir_Right, 0.50f, nullptr, &dock_bottom_left_id);

        // Dock windows to their respective areas
        ImGui::DockBuilderDockWindow("Scene Hierarchy", dock_left_id);
        
        ImGui::DockBuilderDockWindow("Inspector", dock_right_id);
        ImGui::DockBuilderDockWindow("Stats", dock_right_id); // Tab with Inspector
        
        ImGui::DockBuilderDockWindow("Viewport", dock_main_id); // CENTER - largest area
        
        ImGui::DockBuilderDockWindow("Content Browser", dock_bottom_left_id);
        ImGui::DockBuilderDockWindow("Console", dock_bottom_right_id);
        
        // Tool panels (docked at top)
        // Just high enough for a tab and a row of buttons, whatever the size of the window
        const float toolHeight = ImGui::GetFrameHeight() + 32.0f + ImGui::GetStyle().WindowPadding.y * 2.0f;
        const float mainHeight = std::max(ImGui::DockBuilderGetNode(dock_main_id)->Size.y, 1.0f);
        ImGuiID dock_top_left_id = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Up, std::clamp(toolHeight / mainHeight, 0.05f, 0.4f), nullptr, &dock_main_id);
        ImGuiID dock_top_right_id = ImGui::DockBuilderSplitNode(dock_top_left_id, ImGuiDir_Right, 0.70f, nullptr, &dock_top_left_id);
        
        ImGui::DockBuilderDockWindow("Playback Controls", dock_top_left_id);
        ImGui::DockBuilderDockWindow("Transform Tools", dock_top_right_id);
        
        // Animation Editor (docked at bottom with Console)
        ImGui::DockBuilderDockWindow("Animation Editor", dock_bottom_right_id);
        
        // Optional panels (will float if opened)
        ImGui::DockBuilderDockWindow("Template Library", dock_right_id);
        ImGui::DockBuilderDockWindow("Sprite Sheet Editor", dock_main_id);
        ImGui::DockBuilderDockWindow("Layer Editor", dock_bottom_left_id);

        ImGui::DockBuilderFinish(dockspace_id);
        
        PIL_CORE_INFO("Default editor layout configured");
    }

    void EditorLayer::ResetDockspaceLayout()
    {
        // Clear the layout initialization flag to force re-setup
        m_LayoutInitialized = false;
        
        // Remove the existing dockspace node
        ImGuiID dockspace_id = ImGui::GetID("EditorDockSpace");
        ImGui::DockBuilderRemoveNode(dockspace_id);
        
        ConsolePanel::Log("Editor layout reset - will be reconfigured on next frame", LogLevel::Info);
    }

    void EditorLayer::CreateDefaultEntities()
    {
        // Create some default entities so the editor isn't empty
        auto player = m_ActiveScene->CreateEntity("Player");
        auto& playerTransform = player.GetComponent<Pillar::TransformComponent>();
        playerTransform.SetPosition(0.0f, 0.0f);
        playerTransform.SetScale(1.0f, 1.0f);

        auto ground = m_ActiveScene->CreateEntity("Ground");
        auto& groundTransform = ground.GetComponent<Pillar::TransformComponent>();
        groundTransform.SetPosition(0.0f, -3.0f);
        groundTransform.SetScale(10.0f, 1.0f);

        auto enemy1 = m_ActiveScene->CreateEntity("Enemy");
        auto& enemy1Transform = enemy1.GetComponent<Pillar::TransformComponent>();
        enemy1Transform.SetPosition(3.0f, 0.0f);
        enemy1Transform.SetScale(0.8f, 0.8f);

        auto enemy2 = m_ActiveScene->CreateEntity("Enemy");
        auto& enemy2Transform = enemy2.GetComponent<Pillar::TransformComponent>();
        enemy2Transform.SetPosition(-3.0f, 1.0f);
        enemy2Transform.SetScale(0.8f, 0.8f);

        auto camera = m_ActiveScene->CreateEntity("Camera");
        auto& cameraTransform = camera.GetComponent<Pillar::TransformComponent>();
        cameraTransform.SetPosition(0.0f, 0.0f);
    }

    Pillar::Entity EditorLayer::CreateMeshEntity(const std::string& name, Pillar::AssetID mesh)
    {
        auto entity = m_ActiveScene->CreateEntity(name);
        entity.AddComponent<Pillar::MeshRendererComponent>(mesh);
        FinishAdding(entity);
        m_ViewportPanel->Set3D(true);
        return entity;
    }

    Pillar::Entity EditorLayer::CreateSunEntity()
    {
        auto sun = m_ActiveScene->CreateEntity("Sun");
        auto& transform = sun.GetComponent<Pillar::TransformComponent>();
        transform.Position = { -3.0f, 5.0f, 3.0f };
        transform.Rotation = glm::quat(glm::radians(glm::vec3(-50.0f, -35.0f, 0.0f)));
        sun.AddComponent<Pillar::DirectionalLightComponent>();
        FinishAdding(sun);
        return sun;
    }

    Pillar::Entity EditorLayer::CreateLampEntity(Pillar::LampShape shape)
    {
        const bool spot = shape == Pillar::LampShape::Spot;
        auto lamp = m_ActiveScene->CreateEntity(spot ? "Spotlight" : "Lamp");
        auto& transform = lamp.GetComponent<Pillar::TransformComponent>();
        transform.Position = { 0.0f, 3.0f, 0.0f };
        transform.Rotation = glm::quat(glm::radians(glm::vec3(-90.0f, 0.0f, 0.0f))); // Down
        lamp.AddComponent<Pillar::LampComponent>().Shape = shape;
        FinishAdding(lamp);
        m_ViewportPanel->Set3D(true);
        return lamp;
    }

    Pillar::Entity EditorLayer::Create3DCameraEntity()
    {
        auto entity = m_ActiveScene->CreateEntity("Camera");
        auto& transform = entity.GetComponent<Pillar::TransformComponent>();
        transform.Position = { 0.0f, 2.5f, 7.0f };
        transform.Rotation = glm::quat(glm::radians(glm::vec3(-15.0f, 0.0f, 0.0f)));
        auto& camera = entity.AddComponent<Pillar::CameraComponent>();
        camera.Projection = Pillar::CameraProjection::Perspective;
        // Only one camera is the game's. Another one stays that if there already is one.
        for (auto [other, existing] : m_ActiveScene->GetRegistry().view<Pillar::CameraComponent>().each())
            if (&existing != &camera && existing.Primary)
                camera.Primary = false;
        FinishAdding(entity);
        return entity;
    }

    void EditorLayer::CreateDefault3DEntities()
    {
        auto floor = CreateMeshEntity("Floor", Pillar::BuiltinAssets::Plane);
        floor.GetComponent<Pillar::TransformComponent>().Scale = { 10.0f, 1.0f, 10.0f };
        auto cube = CreateMeshEntity("Cube", Pillar::BuiltinAssets::Cube);
        cube.GetComponent<Pillar::TransformComponent>().Position.y = 0.5f;
        CreateSunEntity();
        Create3DCameraEntity();
        m_SelectionContext.ClearSelection();
        m_CommandHistory.Clear();
        SetSceneModified(false);
    }

    // Somebody who can walk about: a capsule to look at, until it gets a model
    Pillar::Entity EditorLayer::CreateCharacterEntity()
    {
        Pillar::Entity character = m_ActiveScene->CreateEntity("Character");
        character.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Standing(0.3f, 1.8f));
        character.AddComponent<Pillar::CharacterComponent>().TurnSpeed = 10.0f;
        const auto add = [&](const char* name, Pillar::AssetID mesh, const glm::vec3& place, const glm::vec3& scale) {
            Pillar::Entity part = m_ActiveScene->CreateEntity(name);
            m_ActiveScene->SetParent(part, character, false);
            auto& transform = part.GetComponent<Pillar::TransformComponent>();
            transform.Position = place;
            transform.Scale = scale;
            part.AddComponent<Pillar::MeshRendererComponent>(mesh, Pillar::BuiltinAssets::DefaultMaterial);
        };
        add("Body", Pillar::BuiltinAssets::Capsule, { 0.0f, 0.9f, 0.0f }, { 0.6f, 0.9f, 0.6f });
        add("Face", Pillar::BuiltinAssets::Cube, { 0.0f, 1.5f, -0.25f }, { 0.35f, 0.12f, 0.2f }); // It looks along -Z.
        FinishAdding(character);
        m_ViewportPanel->Set3D(true);
        m_ViewportPanel->FocusOn(character);
        return character;
    }

    void EditorLayer::PushPerson(Pillar::Entity person)
    {
        if (m_EditorState != EditorState::Play || !m_PersonSystem)
            return;
        const glm::mat4 view = m_ViewportPanel->GetCamera().GetView().View;
        glm::vec3 way(-view[0][2], 0.0f, -view[2][2]); // Where the camera looks, but level
        way = glm::length(way) > 0.01f ? glm::normalize(way) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 chest = m_ActiveScene->GetWorldPosition(person) + glm::vec3(0.0f, 1.35f, 0.0f);
        m_PersonSystem->Hit(person, way * 90.0f, chest - way * 0.12f);
    }

    // Its materials are files, so that they can be changed like any others. All creatures share them.
    Pillar::Entity EditorLayer::CreateCreatureEntity(Pillar::CreatureShape shape)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        const auto getMaterial = [&](const char* name, const glm::vec3& color, float roughness, float glow) {
            const auto file = registry.GetRoot() / "materials" / (std::string(name) + ".material.json");
            if (const Pillar::AssetID known = registry.FindByPath(file))
                return known;
            Pillar::MaterialData data;
            data.BaseColor = glm::vec4(color, 1.0f);
            data.Roughness = roughness;
            data.Emissive = color;
            data.EmissiveStrength = glow;
            std::error_code error;
            std::filesystem::create_directories(file.parent_path(), error);
            if (!Pillar::SaveMaterial(file, data))
                return Pillar::AssetID();
            registry.Scan();
            registry.AssignMissingIDs();
            return registry.FindByPath(file);
        };
        Pillar::CreatureLook look;
        look.Body = getMaterial("Creature body", { 0.86f, 0.36f, 0.27f }, 0.6f, 0.0f);
        look.Bones = getMaterial("Creature legs", { 0.12f, 0.13f, 0.15f }, 0.4f, 0.0f);
        look.Eyes = getMaterial("Creature eyes", { 0.2f, 0.85f, 0.3f }, 0.5f, 0.6f);
        const Pillar::Entity creature = Pillar::MakeCreature(*m_ActiveScene, shape, glm::vec3(0.0f), look);
        FinishAdding(creature);
        m_ViewportPanel->Set3D(true);
        m_ViewportPanel->FocusOn(creature);
        return creature;
    }

    void EditorLayer::FinishAdding(Pillar::Entity entity)
    {
        m_CommandHistory.ExecuteCommand(std::make_unique<AddEntityCommand>(this, entity));
        m_SelectionContext.Select(entity);
    }

    void EditorLayer::PlacePrefab(const std::filesystem::path& prefab)
    {
        const std::string name = prefab.filename().u8string();
        if (m_EditorState != EditorState::Edit)
        {
            ConsolePanel::Log("Stop the game first. What is added while it runs is lost.", LogLevel::Warn);
            return;
        }
        const Pillar::Entity entity = Pillar::PrefabSerializer(m_ActiveScene.get()).DeserializeFromFile(prefab.u8string());
        if (!entity)
        {
            ConsolePanel::Log("Can't read " + name, LogLevel::Error);
            return;
        }
        FinishAdding(entity);
        ConsolePanel::Log("Added " + name, LogLevel::Info);

        for (const Pillar::Entity part : m_ActiveScene->GetEntityAndDescendants(entity))
        {
            if (part.HasComponent<Pillar::MeshRendererComponent>())
            {
                m_ViewportPanel->Set3D(true);
                m_ViewportPanel->FocusOn(entity);
                break;
            }
        }
    }

    void EditorLayer::ImportModel()
    {
        if (const auto file = FileDialog::OpenFile(L"3D model (*.glb;*.gltf)\0*.glb;*.gltf\0"))
            OpenAsset(std::filesystem::u8path(*file));
    }

    void EditorLayer::OpenAsset(const std::filesystem::path& file)
    {
        const std::string name = file.filename().u8string();
        if (ContentBrowserPanel::IsModel(file))
            m_ModelImport.Start(file);
        else if (Pillar::GetAssetTypeFromName(file) == Pillar::AssetType::Prefab)
            PlacePrefab(file);
        else if (name.find(".scene.json") != std::string::npos)
        {
            if (m_SceneModified || m_EditorState != EditorState::Edit)
                ConsolePanel::Log("Save this scene before opening " + name, LogLevel::Warn);
            else
                OpenScene(file.u8string());
        }
    }

    void EditorLayer::OnImGuiRender()
    {
        if (m_EditorState == EditorState::ThesisMenu)
        {
            DrawThesisMenu();
            return;
        }

        // ImGuizmo needs this to be called every frame
        ImGuizmo::BeginFrame();

        // Enable dockspace
        static bool dockspaceOpen = true;
        static bool opt_fullscreen = true;
        static ImGuiDockNodeFlags dockspace_flags = ImGuiDockNodeFlags_None;

        ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
        if (opt_fullscreen)
        {
            ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->Pos);
            ImGui::SetNextWindowSize(viewport->Size);
            ImGui::SetNextWindowViewport(viewport->ID);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse;
            window_flags |= ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
            window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
        }

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("DockSpace", &dockspaceOpen, window_flags);
        ImGui::PopStyleVar();

        if (opt_fullscreen)
            ImGui::PopStyleVar(2);

        // DockSpace
        ImGuiIO& io = ImGui::GetIO();
        ImGuiStyle& style = ImGui::GetStyle();
        float minWinSizeX = style.WindowMinSize.x;
        style.WindowMinSize.x = 250.0f;

        if (io.ConfigFlags & ImGuiConfigFlags_DockingEnable)
        {
            ImGuiID dockspace_id = ImGui::GetID("EditorDockSpace");
            ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), dockspace_flags);
            
            // Setup default layout only once (or when explicitly reset via View menu)
            if (!m_LayoutInitialized)
            {
                // Check if we have a valid dockspace node with proper configuration
                ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockspace_id);
                bool needsSetup = (node == nullptr) || !node->IsSplitNode();
                
                if (needsSetup)
                {
                    SetupDockspace();
                }
                
                m_LayoutInitialized = true;
                PIL_CORE_INFO("Editor layout initialized");
            }
        }

        style.WindowMinSize.x = minWinSizeX;

        // Draw menu bar
        DrawMenuBar();

        ImGui::End();

        // Draw toolbar
        DrawToolbar();

        if (const auto prefab = m_ModelImport.Update())
            PlacePrefab(*prefab);

        // Draw panels (only if visible)
        if (m_HierarchyPanel->IsVisible())
            m_HierarchyPanel->OnImGuiRender();
        
        if (m_InspectorPanel->IsVisible())
            m_InspectorPanel->OnImGuiRender();
        
        if (m_ViewportPanel->IsVisible())
            m_ViewportPanel->OnImGuiRender();
        
        if (m_ContentBrowserPanel->IsVisible())
            m_ContentBrowserPanel->OnImGuiRender();
        
        if (m_ConsolePanel->IsVisible())
            m_ConsolePanel->OnImGuiRender();

        if (m_TemplateLibraryPanel)
            m_TemplateLibraryPanel->OnImGuiRender();

        if (m_SpriteSheetEditorPanel->IsVisible())
            m_SpriteSheetEditorPanel->OnImGuiRender();

        if (m_AnimationEditorPanel)
            m_AnimationEditorPanel->OnImGuiRender();

        if (m_LayerEditorPanel)
            m_LayerEditorPanel->OnImGuiRender();

        if (m_CreaturePanel->IsVisible())
            m_CreaturePanel->OnImGuiRender();

        // Draw stats panel
        DrawStatsPanel();

        // Draw preferences window if visible
        if (m_ShowPreferences)
            DrawPreferencesWindow();

        // Draw status bar (always visible)
        DrawStatusBar();
    }

    void EditorLayer::AddFileIDs()
    {
        const auto& registry = Pillar::AssetRegistry::Get();
        int files = 0, paths = 0;
        std::error_code error;
        for (std::filesystem::recursive_directory_iterator entry(registry.GetRoot(), error), end; entry != end; entry.increment(error))
        {
            const int added = entry->path().extension() == ".json" ? registry.AddIDsToFile(entry->path()) : 0;
            files += added > 0;
            paths += added;
        }
        ConsolePanel::Log(paths == 0 ? "Every file already has its IDs"
                                     : "Added " + std::to_string(paths) + " IDs to " + std::to_string(files) + " files", LogLevel::Info);
    }

    void EditorLayer::OnEvent(Pillar::Event& event)
    {
        // In thesis menu we still want the viewport to keep its camera state stable,
        // but we don't rely on hover checks so this is effectively a no-op.
        if (m_ViewportPanel)
            m_ViewportPanel->OnEvent(event);

        Pillar::EventDispatcher dispatcher(event);
        // Files may have been added or changed while another program was in front.
        dispatcher.Dispatch<Pillar::WindowFocusEvent>([](Pillar::WindowFocusEvent&) {
            Pillar::AssetRegistry::Get().Scan();
            Pillar::AssetRegistry::Get().AssignMissingIDs();
            return false;
        });

        // Handle keyboard shortcuts
        dispatcher.Dispatch<Pillar::KeyPressedEvent>(
            [this](Pillar::KeyPressedEvent& e) { return OnKeyPressed(e); }
        );
    }

    bool EditorLayer::OnKeyPressed(Pillar::KeyPressedEvent& e)
    {
        // Shortcuts - only process if not typing in a text field
        if (e.GetRepeatCount() > 0)
            return false;

        // Don't handle shortcuts if ImGui wants keyboard input (text fields)
        ImGuiIO& io = ImGui::GetIO();
        if (io.WantTextInput)
            return false;

        bool control = Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_CONTROL) || 
                       Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_CONTROL);
        bool shift = Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_SHIFT) || 
                     Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_SHIFT);

        if (m_EditorState == EditorState::ThesisMenu)
        {
            switch (e.GetKeyCode())
            {
                case PIL_KEY_ENTER:
                case PIL_KEY_SPACE:
                    EnterEditorFromThesisMenu();
                    return true;
                case PIL_KEY_ESCAPE:
                    ExitApplicationFromMenu();
                    return true;
            }
            return false;
        }

        if (m_ViewportPanel->GetCamera().IsFlying())
            return false; // The letters steer the camera

        switch (e.GetKeyCode())
        {
            case PIL_KEY_3:
                m_ViewportPanel->Set3D(!m_ViewportPanel->GetCamera().Is3D());
                break;
            case PIL_KEY_Z:
                if (control)
                {
                    // Undo
                    if (m_CommandHistory.CanUndo())
                    {
                        std::string actionName = m_CommandHistory.GetUndoName();
                        m_CommandHistory.Undo();
                        ConsolePanel::Log("Undo: " + actionName, LogLevel::Info);
                    }
                    else
                    {
                        ConsolePanel::Log("Nothing to undo", LogLevel::Trace);
                    }
                    return true;
                }
                break;
            case PIL_KEY_Y:
                if (control)
                {
                    // Redo
                    if (m_CommandHistory.CanRedo())
                    {
                        std::string actionName = m_CommandHistory.GetRedoName();
                        m_CommandHistory.Redo();
                        ConsolePanel::Log("Redo: " + actionName, LogLevel::Info);
                    }
                    else
                    {
                        ConsolePanel::Log("Nothing to redo", LogLevel::Trace);
                    }
                    return true;
                }
                break;
            case PIL_KEY_N:
                if (control)
                {
                    NewScene();
                    CreateDefaultEntities();
                }
                break;
            case PIL_KEY_O:
                if (control)
                    OpenScene();
                break;
            case PIL_KEY_S:
                if (control && shift)
                    SaveSceneAs();
                else if (control)
                    SaveScene();
                break;
            case PIL_KEY_D:
                if (control)
                {
                    // Duplicate selected entity
                    if (m_SelectionContext.HasSelection())
                    {
                        auto selected = m_SelectionContext.GetPrimarySelection();
                        if (selected)
                        {
                            auto duplicated = m_ActiveScene->DuplicateEntity(selected);
                            m_SelectionContext.Select(duplicated);
                            ConsolePanel::Log("Entity duplicated", LogLevel::Info);
                        }
                    }
                }
                break;
            case PIL_KEY_A:
                if (control)
                {
                    // Select all entities
                    m_SelectionContext.ClearSelection();
                    auto view = m_ActiveScene->GetRegistry().view<Pillar::TagComponent>();
                    for (auto entity : view)
                    {
                        Pillar::Entity e(entity, m_ActiveScene.get());
                        m_SelectionContext.AddToSelection(e);
                    }
                    size_t count = m_SelectionContext.GetSelectionCount();
                    ConsolePanel::Log("Selected " + std::to_string(count) + " entities", LogLevel::Info);
                }
                break;
            case PIL_KEY_DELETE:
                // Delete selected entity
                if (m_SelectionContext.HasSelection())
                {
                    auto selected = m_SelectionContext.GetPrimarySelection();
                    if (selected)
                    {
                        DeleteEntity(selected);
                        m_SelectionContext.ClearSelection();
                    }
                }
                break;
            case PIL_KEY_ESCAPE:
                // Clear selection
                if (m_SelectionContext.HasSelection())
                {
                    m_SelectionContext.ClearSelection();
                    ConsolePanel::Log("Selection cleared", LogLevel::Trace);
                }
                break;
            case PIL_KEY_W:
                if (!control) // Only if Ctrl is not pressed (Ctrl+W might be close)
                {
                    // Translate gizmo mode
                    m_ViewportPanel->SetGizmoMode(PillarEditor::GizmoMode::Translate);
                    ConsolePanel::Log("Gizmo mode: Translate", LogLevel::Trace);
                }
                break;
            case PIL_KEY_E:
                if (!control)
                {
                    // Rotate gizmo mode
                    m_ViewportPanel->SetGizmoMode(PillarEditor::GizmoMode::Rotate);
                    ConsolePanel::Log("Gizmo mode: Rotate", LogLevel::Trace);
                }
                break;
            case PIL_KEY_R:
                if (!control)
                {
                    // Scale gizmo mode
                    m_ViewportPanel->SetGizmoMode(PillarEditor::GizmoMode::Scale);
                    ConsolePanel::Log("Gizmo mode: Scale", LogLevel::Trace);
                }
                break;
            case PIL_KEY_Q:
                // No gizmo mode
                m_ViewportPanel->SetGizmoMode(PillarEditor::GizmoMode::None);
                ConsolePanel::Log("Gizmo mode: None", LogLevel::Trace);
                break;
            case PIL_KEY_F:
                // Focus on selected entity
                if (m_SelectionContext.HasSelection())
                {
                    auto selected = m_SelectionContext.GetPrimarySelection();
                    if (selected && selected.HasComponent<Pillar::TransformComponent>())
                    {
                        m_ViewportPanel->FocusOn(selected);
                        ConsolePanel::Log("Focused on: " + selected.GetComponent<Pillar::TagComponent>().Tag, LogLevel::Trace);
                    }
                }
                break;
            case PIL_KEY_H:
                // Reset camera to origin
                m_ViewportPanel->ResetCamera();
                ConsolePanel::Log("Camera reset to origin", LogLevel::Trace);
                break;
        }

        return false;
    }

    void EditorLayer::DrawMenuBar()
    {
        if (ImGui::BeginMenuBar())
        {
            if (ImGui::BeginMenu("File"))
            {
                if (ImGui::MenuItem("New Scene", "Ctrl+N"))
                {
                    NewScene();
                    CreateDefaultEntities();
                }
                
                if (ImGui::MenuItem("New 3D Scene"))
                {
                    NewScene();
                    CreateDefault3DEntities();
                }

                if (ImGui::MenuItem("Open Scene...", "Ctrl+O"))
                    OpenScene();

                ImGui::Separator();

                if (ImGui::MenuItem("Save Scene", "Ctrl+S"))
                    SaveScene();
                
                if (ImGui::MenuItem("Save Scene As...", "Ctrl+Shift+S"))
                    SaveSceneAs();

                ImGui::Separator();

                if (ImGui::MenuItem("Import 3D Model...", nullptr, false, !m_ModelImport.IsRunning()))
                    ImportModel();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("Blender: File > Export > glTF 2.0 (.glb)");

                ImGui::Separator();

                if (ImGui::MenuItem("Add File IDs to Old Scenes"))
                    AddFileIDs();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Lets scenes, prefabs, templates and animations saved by older versions\n"
                                      "keep finding their images and sounds after you rename them");

                ImGui::Separator();

                if (ImGui::MenuItem("Exit"))
                {
                    Pillar::WindowCloseEvent closeEvent;
                    Pillar::Application::Get().OnEvent(closeEvent);
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Edit"))
            {
                // Undo/Redo with action names
                bool canUndo = m_CommandHistory.CanUndo();
                bool canRedo = m_CommandHistory.CanRedo();
                
                std::string undoLabel = canUndo ? "Undo " + m_CommandHistory.GetUndoName() : "Undo";
                std::string redoLabel = canRedo ? "Redo " + m_CommandHistory.GetRedoName() : "Redo";
                
                if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, canUndo))
                {
                    m_CommandHistory.Undo();
                }
                
                if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, canRedo))
                {
                    m_CommandHistory.Redo();
                }
                
                ImGui::Separator();
                
                if (ImGui::MenuItem("Select All", "Ctrl+A"))
                {
                    m_SelectionContext.ClearSelection();
                    auto view = m_ActiveScene->GetRegistry().view<Pillar::TagComponent>();
                    for (auto entity : view)
                    {
                        Pillar::Entity e(entity, m_ActiveScene.get());
                        m_SelectionContext.AddToSelection(e);
                    }
                    ConsolePanel::Log("Selected all entities", LogLevel::Info);
                }
                
                if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, m_SelectionContext.HasSelection()))
                {
                    auto selected = m_SelectionContext.GetPrimarySelection();
                    if (selected)
                    {
                        auto duplicated = m_ActiveScene->DuplicateEntity(selected);
                        m_SelectionContext.Select(duplicated);
                    }
                }
                
                if (ImGui::MenuItem("Delete", "Delete", false, m_SelectionContext.HasSelection()))
                {
                    auto selected = m_SelectionContext.GetPrimarySelection();
                    if (selected)
                    {
                        DeleteEntity(selected);
                        m_SelectionContext.ClearSelection();
                    }
                }
                
                ImGui::Separator();
                
                if (ImGui::MenuItem("Deselect All", "Escape"))
                {
                    m_SelectionContext.ClearSelection();
                }

                ImGui::Separator();
                
                if (ImGui::MenuItem("Preferences..."))
                {
                    m_ShowPreferences = true;
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Entity"))
            {
                if (ImGui::MenuItem("Create Empty Entity"))
                {
                    auto entity = m_ActiveScene->CreateEntity("New Entity");
                    m_SelectionContext.Select(entity);
                    ConsolePanel::Log("Created new entity", LogLevel::Info);
                }
                
                ImGui::Separator();

                if (ImGui::MenuItem("Cube"))
                    CreateMeshEntity("Cube", Pillar::BuiltinAssets::Cube);
                if (ImGui::MenuItem("Sphere"))
                    CreateMeshEntity("Sphere", Pillar::BuiltinAssets::Sphere);
                if (ImGui::MenuItem("Capsule"))
                    CreateMeshEntity("Capsule", Pillar::BuiltinAssets::Capsule);
                if (ImGui::MenuItem("Cylinder"))
                    CreateMeshEntity("Cylinder", Pillar::BuiltinAssets::Cylinder);
                if (ImGui::MenuItem("Plane"))
                    CreateMeshEntity("Plane", Pillar::BuiltinAssets::Plane);
                if (ImGui::MenuItem("Sun"))
                    CreateSunEntity();
                if (ImGui::MenuItem("Lamp"))
                    CreateLampEntity(Pillar::LampShape::Point);
                if (ImGui::MenuItem("Spotlight"))
                    CreateLampEntity(Pillar::LampShape::Spot);
                if (ImGui::MenuItem("3D Camera"))
                    Create3DCameraEntity();
                if (ImGui::MenuItem("Character"))
                    CreateCharacterEntity();
                if (ImGui::BeginMenu("Creature"))
                {
                    const char* names[] = { "Spider", "Crab", "Dog", "Strider" };
                    for (int i = 0; i < 4; ++i)
                        if (ImGui::MenuItem(names[i]))
                            CreateCreatureEntity(static_cast<Pillar::CreatureShape>(i));
                    ImGui::EndMenu();
                }

                ImGui::Separator();

                if (ImGui::BeginMenu("Create..."))
                {
                    if (ImGui::MenuItem("Player"))
                    {
                        auto entity = m_ActiveScene->CreateEntity("Player");
                        m_SelectionContext.Select(entity);
                    }
                    if (ImGui::MenuItem("Enemy"))
                    {
                        auto entity = m_ActiveScene->CreateEntity("Enemy");
                        m_SelectionContext.Select(entity);
                    }
                    if (ImGui::MenuItem("Ground"))
                    {
                        auto entity = m_ActiveScene->CreateEntity("Ground");
                        auto& transform = entity.GetComponent<Pillar::TransformComponent>();
                        transform.SetScale(10.0f, 1.0f);
                        transform.Position.y = -3.0f;
                        m_SelectionContext.Select(entity);
                    }
                    ImGui::EndMenu();
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("View"))
            {
                bool hierarchyVisible = m_HierarchyPanel->IsVisible();
                if (ImGui::MenuItem("Hierarchy", nullptr, hierarchyVisible))
                {
                    m_HierarchyPanel->SetVisible(!hierarchyVisible);
                }
                
                bool inspectorVisible = m_InspectorPanel->IsVisible();
                if (ImGui::MenuItem("Inspector", nullptr, inspectorVisible))
                {
                    m_InspectorPanel->SetVisible(!inspectorVisible);
                }
                
                bool contentBrowserVisible = m_ContentBrowserPanel->IsVisible();
                if (ImGui::MenuItem("Content Browser", nullptr, contentBrowserVisible))
                {
                    m_ContentBrowserPanel->SetVisible(!contentBrowserVisible);
                }
                
                bool consoleVisible = m_ConsolePanel->IsVisible();
                if (ImGui::MenuItem("Console", nullptr, consoleVisible))
                {
                    m_ConsolePanel->SetVisible(!consoleVisible);
                }
                
                bool spriteSheetEditorVisible = m_SpriteSheetEditorPanel->IsVisible();
                if (ImGui::MenuItem("Sprite Sheet Editor", nullptr, spriteSheetEditorVisible))
                {
                    m_SpriteSheetEditorPanel->SetVisible(!spriteSheetEditorVisible);
                }

                bool animationEditorVisible = m_AnimationEditorPanel && m_AnimationEditorPanel->IsVisible();
                if (ImGui::MenuItem("Animation Editor", nullptr, animationEditorVisible))
                {
                    m_AnimationEditorPanel->SetVisible(!animationEditorVisible);
                }

                if (ImGui::MenuItem("Creature Workshop", nullptr, m_CreaturePanel->IsVisible()))
                    m_CreaturePanel->IsVisible() ? m_CreaturePanel->SetVisible(false) : m_CreaturePanel->Open();
                
                ImGui::Separator();
                
                if (ImGui::MenuItem("3D View", "3", m_ViewportPanel->GetCamera().Is3D()))
                    m_ViewportPanel->Set3D(!m_ViewportPanel->GetCamera().Is3D());

                if (ImGui::MenuItem("Reset Camera", "H"))
                {
                    m_ViewportPanel->ResetCamera();
                }
                
                if (ImGui::MenuItem("Reset Layout"))
                {
                    ResetDockspaceLayout();
                }
                
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Help"))
            {
                if (ImGui::MenuItem("About Pillar Editor"))
                {
                    ConsolePanel::Log("Pillar Engine Editor v0.1", LogLevel::Info);
                    ConsolePanel::Log("A 2D game engine editor", LogLevel::Info);
                }
                
                ImGui::Separator();
                
                ImGui::TextDisabled("File Operations:");
                ImGui::BulletText("Ctrl+N: New Scene");
                ImGui::BulletText("Ctrl+O: Open Scene");
                ImGui::BulletText("Ctrl+S: Save Scene");
                ImGui::BulletText("Ctrl+Shift+S: Save Scene As");
                ImGui::Separator();
                ImGui::TextDisabled("Viewport Controls:");
                ImGui::BulletText("Left Click: Select entity");
                ImGui::BulletText("Ctrl+Click: Add to selection");
                ImGui::BulletText("Middle Mouse: Pan");
                ImGui::BulletText("Scroll Wheel: Zoom");
                ImGui::BulletText("H: Reset camera");
                ImGui::Separator();
                ImGui::TextDisabled("Gizmo Controls:");
                ImGui::BulletText("Q: No gizmo");
                ImGui::BulletText("W: Translate mode");
                ImGui::BulletText("E: Rotate mode");
                ImGui::BulletText("R: Scale mode");
                ImGui::BulletText("Hold Ctrl: Snap to grid");
                ImGui::Separator();
                ImGui::TextDisabled("Entity Controls:");
                ImGui::BulletText("F: Focus on selection");
                ImGui::BulletText("Escape: Clear selection");
                ImGui::BulletText("Delete: Delete selection");
                ImGui::BulletText("Ctrl+A: Select all");
                ImGui::BulletText("Ctrl+D: Duplicate");
                
                ImGui::EndMenu();
            }

            ImGui::EndMenuBar();
        }
    }

    void EditorLayer::DrawToolbar()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 6));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(8, 4));

        ImGuiWindowFlags toolbarFlags = ImGuiWindowFlags_NoScrollbar | 
                                        ImGuiWindowFlags_NoScrollWithMouse;

        ImGui::Begin("Playback Controls", nullptr, toolbarFlags);

        float buttonHeight = 28.0f;
        float buttonWidth = 60.0f;

        // Play button
        bool isPlaying = m_EditorState == EditorState::Play;
        if (isPlaying)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.5f, 0.1f, 1.0f));
        
        if (ImGui::Button(isPlaying ? "Stop" : "Play", ImVec2(buttonWidth, buttonHeight)))
        {
            if (m_EditorState == EditorState::Edit)
                OnPlay();
            else
                OnStop();
        }
        
        if (ImGui::IsItemHovered())
        {
            if (isPlaying)
                ImGui::SetTooltip("Stop playing and return to edit mode");
            else
                ImGui::SetTooltip("Start playing the scene");
        }
        
        if (isPlaying)
            ImGui::PopStyleColor();

        ImGui::SameLine();

        // Pause button
        bool isPaused = m_EditorState == EditorState::Pause;
        bool canPause = m_EditorState == EditorState::Play || m_EditorState == EditorState::Pause;
        
        if (!canPause)
            ImGui::BeginDisabled();
        
        if (isPaused)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.5f, 0.5f, 0.1f, 1.0f));
        
        if (ImGui::Button(isPaused ? "Resume" : "Pause", ImVec2(buttonWidth, buttonHeight)))
        {
            if (m_EditorState == EditorState::Play)
                OnPause();
            else if (m_EditorState == EditorState::Pause)
                OnPlay();
        }
        
        if (isPaused)
            ImGui::PopStyleColor();
        
        if (!canPause)
            ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
        ImGui::SameLine();

        // Editor state indicator
        const char* stateText = "EDIT";
        ImVec4 stateColor = ImVec4(0.5f, 0.8f, 1.0f, 1.0f);
        
        switch (m_EditorState)
        {
            case EditorState::Edit:
                stateText = "EDIT MODE";
                stateColor = ImVec4(0.5f, 0.8f, 1.0f, 1.0f);
                break;
            case EditorState::Play:
                stateText = "PLAYING";
                stateColor = ImVec4(0.2f, 1.0f, 0.2f, 1.0f);
                break;
            case EditorState::Pause:
                stateText = "PAUSED";
                stateColor = ImVec4(1.0f, 1.0f, 0.2f, 1.0f);
                break;
        }

        ImGui::TextColored(stateColor, "%s", stateText);

        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    void EditorLayer::DrawStatsPanel()
    {
        ImGui::Begin("Stats");

        // Frame stats
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Performance");
        ImGui::Separator();
        
        float fps = m_LastFrameTime > 0.0f ? 1.0f / m_LastFrameTime : 0.0f;
        ImGui::Text("FPS: %.1f", fps);
        ImGui::Text("Frame Time: %.3f ms", m_LastFrameTime * 1000.0f);
        
        ImGui::Spacing();

        // Scene stats
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Scene");
        ImGui::Separator();
        
        if (m_ActiveScene)
        {
            // Editable scene name
            ImGui::Text("Name:");
            ImGui::SameLine();
            
            static char sceneNameBuffer[256];
            std::string currentName = m_ActiveScene->GetName();
            
            // Initialize buffer with current name if different
            static std::string lastSceneName = currentName;
            if (lastSceneName != currentName)
            {
                strncpy_s(sceneNameBuffer, currentName.c_str(), sizeof(sceneNameBuffer) - 1);
                lastSceneName = currentName;
            }
            
            // First time initialization
            static bool initialized = false;
            if (!initialized)
            {
                strncpy_s(sceneNameBuffer, currentName.c_str(), sizeof(sceneNameBuffer) - 1);
                initialized = true;
            }
            
            ImGui::PushItemWidth(-1);
            if (ImGui::InputText("##SceneName", sceneNameBuffer, sizeof(sceneNameBuffer)))
            {
                if (strlen(sceneNameBuffer) > 0)
                {
                    m_ActiveScene->SetName(sceneNameBuffer);
                    lastSceneName = sceneNameBuffer;
                }
            }
            ImGui::PopItemWidth();
            
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Edit scene name");
            
            ImGui::Text("Entities: %zu", m_ActiveScene->GetEntityCount());
            ImGui::Text("State: %s", m_ActiveScene->IsPlaying() ? "Playing" : "Edit");
        }
        else
        {
            ImGui::TextDisabled("No scene loaded");
        }
        
        ImGui::Spacing();

        // Camera stats
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Camera");
        ImGui::Separator();
        
        auto& cam = m_ViewportPanel->GetCamera();
        if (cam.Is3D())
        {
            const glm::vec3 eye = cam.GetEye();
            ImGui::Text("Position: (%.2f, %.2f, %.2f)", eye.x, eye.y, eye.z);
        }
        else
        {
            glm::vec3 pos = cam.GetPosition();
            ImGui::Text("Position: (%.2f, %.2f)", pos.x, pos.y);
            ImGui::Text("Zoom: %.2fx", 1.0f / cam.GetZoomLevel());
        }
        
        ImGui::Spacing();

        // Selection stats
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Selection");
        ImGui::Separator();
        
        size_t selectionCount = m_SelectionContext.GetSelectionCount();
        ImGui::Text("Selected: %zu entities", selectionCount);
        
        if (selectionCount > 0)
        {
            auto primary = m_SelectionContext.GetPrimarySelection();
            if (primary && primary.HasComponent<Pillar::TagComponent>())
            {
                ImGui::Text("Primary: %s", primary.GetComponent<Pillar::TagComponent>().Tag.c_str());
            }
        }

        ImGui::End();
    }

    void EditorLayer::DrawPreferencesWindow()
    {
        ImGui::SetNextWindowSize(ImVec2(500, 400), ImGuiCond_FirstUseEver);
        
        if (ImGui::Begin("Preferences", &m_ShowPreferences))
        {
            // Auto-Save Settings
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Auto-Save Settings");
            ImGui::Separator();
            
            auto& settings = EditorSettings::Get();
            
            ImGui::Checkbox("Enable Auto-Save", &settings.AutoSaveEnabled);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Automatically save backup copies of your scene");
            
            if (settings.AutoSaveEnabled)
            {
                ImGui::Spacing();
                ImGui::Text("Auto-Save Interval:");
                
                // Convert seconds to minutes for display
                float intervalMinutes = settings.AutoSaveInterval / 60.0f;
                
                if (ImGui::SliderFloat("##AutoSaveInterval", &intervalMinutes, 1.0f, 30.0f, "%.1f min"))
                {
                    // Clamp and convert back to seconds
                    intervalMinutes = std::max(1.0f, std::min(30.0f, intervalMinutes));
                    settings.AutoSaveInterval = intervalMinutes * 60.0f;
                }
                
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("How often to auto-save (1-30 minutes)");
                
                // Show time until next auto-save
                if (!m_CurrentScenePath.empty() && m_SceneModified)
                {
                    float timeRemaining = settings.AutoSaveInterval - m_AutoSaveTimer;
                    if (timeRemaining > 0)
                    {
                        int minutes = (int)(timeRemaining / 60.0f);
                        int seconds = (int)timeRemaining % 60;
                        ImGui::Text("Next auto-save in: %dm %ds", minutes, seconds);
                    }
                }
                else if (!m_CurrentScenePath.empty() && !m_SceneModified)
                {
                    ImGui::TextDisabled("No unsaved changes");
                }
                else
                {
                    ImGui::TextDisabled("No scene loaded");
                }
            }
            
            ImGui::Spacing();
            ImGui::Spacing();
            
            // Viewport Settings
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Viewport Settings");
            ImGui::Separator();
            
            ImGui::Checkbox("Show Grid", &settings.ShowGrid);
            ImGui::SliderFloat("Grid Size", &settings.GridSize, 0.1f, 10.0f, "%.1f");
            ImGui::SliderFloat("Camera Speed", &settings.CameraSpeed, 1.0f, 20.0f, "%.1f");
            
            ImGui::Spacing();
            ImGui::Spacing();
            
            // Editor Preferences
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Editor Preferences");
            ImGui::Separator();
            
            ImGui::Checkbox("Show FPS", &settings.ShowFPS);
            ImGui::Checkbox("Show Entity Count", &settings.ShowEntityCount);
            ImGui::Checkbox("Confirm on Delete", &settings.ConfirmOnDelete);
            ImGui::Checkbox("Auto Focus on Select", &settings.AutoFocusOnSelect);
            
            ImGui::Spacing();
            ImGui::Spacing();
            
            // Recent Files
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Recent Files");
            ImGui::Separator();
            
            if (ImGui::Button("Clear Recent Files"))
            {
                settings.ClearRecentFiles();
            }
            
            ImGui::Text("%zu recent file(s)", settings.RecentFiles.size());
            
            ImGui::Spacing();
            ImGui::Spacing();
            
            // Action buttons
            ImGui::Separator();
            if (ImGui::Button("Save Settings"))
            {
                settings.Save();
                ConsolePanel::Log("Preferences saved", LogLevel::Info);
            }
            
            ImGui::SameLine();
            
            if (ImGui::Button("Close"))
            {
                m_ShowPreferences = false;
            }
        }
        
        ImGui::End();
    }

    void EditorLayer::DrawStatusBar()
    {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        
        // Position at bottom of main viewport
        float statusBarHeight = 26.0f;
        ImVec2 statusBarPos = ImVec2(viewport->Pos.x, viewport->Pos.y + viewport->Size.y - statusBarHeight);
        ImVec2 statusBarSize = ImVec2(viewport->Size.x, statusBarHeight);
        
        ImGui::SetNextWindowPos(statusBarPos);
        ImGui::SetNextWindowSize(statusBarSize);
        ImGui::SetNextWindowViewport(viewport->ID);
        
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | 
                                 ImGuiWindowFlags_NoMove | 
                                 ImGuiWindowFlags_NoDocking |
                                 ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus;
        
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 4));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(16, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        
        if (ImGui::Begin("##StatusBar", nullptr, flags))
        {
            // Left side: FPS
            float fps = m_LastFrameTime > 0.0f ? 1.0f / m_LastFrameTime : 0.0f;
            ImGui::Text("FPS: %.0f", fps);
            
            // Vertical separator
            ImGui::SameLine();
            ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
            
            // Entity count
            ImGui::SameLine();
            if (m_ActiveScene)
            {
                size_t entityCount = m_ActiveScene->GetEntityCount();
                ImGui::Text("Entities: %zu", entityCount);
            }
            else
            {
                ImGui::TextDisabled("No scene");
            }
            
            // Selected count
            ImGui::SameLine();
            size_t selectionCount = m_SelectionContext.GetSelectionCount();
            if (selectionCount > 0)
            {
                ImGui::Text("| Selected: %zu", selectionCount);
            }
            
            // Vertical separator
            ImGui::SameLine();
            ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
            
            // Current gizmo tool
            ImGui::SameLine();
            std::string toolName = "None";
            if (m_ViewportPanel)
            {
                switch (m_ViewportPanel->GetGizmoMode())
                {
                    case GizmoMode::Translate: toolName = "Translate (W)"; break;
                    case GizmoMode::Rotate: toolName = "Rotate (E)"; break;
                    case GizmoMode::Scale: toolName = "Scale (R)"; break;
                    default: toolName = "Select (Q)"; break;
                }
            }
            ImGui::Text("Tool: %s", toolName.c_str());
            
            // Vertical separator
            ImGui::SameLine();
            ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
            
            // Camera zoom
            ImGui::SameLine();
            if (m_ViewportPanel)
            {
                if (m_ViewportPanel->GetCamera().Is3D())
                    ImGui::Text("3D view");
                else
                    ImGui::Text("Zoom: %.0f%%", m_ViewportPanel->GetCamera().GetZoomLevel() * 100.0f);
            }
            
            // Right side: Play mode indicator
            ImGui::SameLine();
            float rightOffset = 120.0f;
            float availableWidth = ImGui::GetContentRegionAvail().x;
            if (availableWidth > rightOffset)
            {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + availableWidth - rightOffset);
            }
            
            if (m_EditorState == EditorState::Play)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.2f, 0.9f, 0.2f, 1.0f));
                ImGui::Text("Playing");
                ImGui::PopStyleColor();
            }
            else if (m_EditorState == EditorState::Pause)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.0f, 1.0f));
                ImGui::Text("Paused");
                ImGui::PopStyleColor();
            }
            else
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
                ImGui::Text("Stopped");
                ImGui::PopStyleColor();
            }
        }
        ImGui::End();
        
        ImGui::PopStyleVar(3);
    }

    void EditorLayer::DeleteEntity(Pillar::Entity entity)
    {
        if (!entity)
            return;

        const auto* tag = entity.TryGetComponent<Pillar::TagComponent>();
        std::string message = "Deleted entity: " + (tag ? tag->Tag : std::string("Entity"));
        if (const size_t below = m_ActiveScene->GetEntityAndDescendants(entity).size() - 1; below > 0)
            message += " and " + std::to_string(below) + " below it";

        m_CommandHistory.ExecuteCommand(std::make_unique<DeleteEntityCommand>(this, entity));
        ConsolePanel::Log(message, LogLevel::Info);
    }

    void EditorLayer::NewScene()
    {
        m_ActiveScene = std::make_shared<Pillar::Scene>("Untitled");
        m_CurrentScenePath.clear();
        m_CommandHistory.Clear();
        
        // Update panel contexts
        m_HierarchyPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_InspectorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_ViewportPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_CreaturePanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_SpriteSheetEditorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_TemplateLibraryPanel->SetScene(m_ActiveScene);
        m_LayerEditorPanel->SetScene(m_ActiveScene);
        
        // Set animation system
        m_AnimationSystem->OnAttach(m_ActiveScene.get());
        m_ActiveScene->SetAnimationSystem(m_AnimationSystem.get());

        m_SelectionContext.ClearSelection();
        
        // Reset camera to origin when creating new scene
        m_ViewportPanel->ResetCamera();
        
        // Reset auto-save state
        SetSceneModified(false);
        m_AutoSaveTimer = 0.0f;
        
        ConsolePanel::Log("Created new scene", LogLevel::Info);
    }

    void EditorLayer::SetActiveScene(const std::shared_ptr<Pillar::Scene>& scene, bool resetCamera)
    {
        m_ActiveScene = scene;

        m_HierarchyPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_InspectorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_ViewportPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_CreaturePanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_SpriteSheetEditorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_TemplateLibraryPanel->SetScene(m_ActiveScene);
        m_LayerEditorPanel->SetScene(m_ActiveScene);

        if (resetCamera)
            m_ViewportPanel->ResetCamera();
    }

    void EditorLayer::CreateThesisMenuScene()
    {
        m_ThesisMenuScene = std::make_shared<Pillar::Scene>("Thesis Menu");

        // Switch active scene to the thesis background
        m_ViewportPanel->Set3D(false);
        SetActiveScene(m_ThesisMenuScene, true);
        m_CurrentScenePath.clear();
        m_SelectionContext.ClearSelection();
        m_ThesisMenuTime = 0.0f;
        m_ThesisMenuAppliedInitialVelocities = false;

        // Force lit preview for the background scene
        if (m_ViewportPanel)
            m_ViewportPanel->SetLitPreviewEnabled(true);

        // Ensure editor gizmos are not active during the splash screen.
        if (m_ViewportPanel)
            m_ViewportPanel->SetGizmoMode(PillarEditor::GizmoMode::None);

        // Detach the editor-scene animation system while we are in the menu.
        if (m_AnimationSystem)
            m_AnimationSystem->OnDetach();

        // Scene geometry
        {
            auto bg = m_ActiveScene->CreateEntity("Backdrop");
            auto& t = bg.GetComponent<Pillar::TransformComponent>();
            t.SetPosition(0.0f, 0.0f);
            t.SetScale(40.0f, 24.0f);

            auto& s = bg.AddComponent<Pillar::SpriteComponent>();
            s.Color = { 0.08f, 0.09f, 0.11f, 1.0f };
            s.Size = { 40.0f, 24.0f };
            s.ZIndex = -20.0f;
        }

        // Ground
        {
            auto ground = m_ActiveScene->CreateEntity("Ground");
            auto& transform = ground.GetComponent<Pillar::TransformComponent>();
            transform.SetPosition(0.0f, -6.0f);
            transform.SetScale(1.0f, 1.0f);

            auto& sprite = ground.AddComponent<Pillar::SpriteComponent>();
            sprite.Color = { 0.14f, 0.14f, 0.16f, 1.0f };
            sprite.Size = { 28.0f, 1.5f };
            sprite.ZIndex = -5.0f;

            auto& rb = ground.AddComponent<Pillar::RigidbodyComponent>(Pillar::BodyType::Static);
            rb.FixedRotation = true;
            auto collider = Pillar::ColliderComponent::Box({ 14.0f, 0.75f });
            collider.Friction = 0.9f;
            collider.Restitution = 0.1f;
            ground.AddComponent<Pillar::ColliderComponent>(collider);

            Pillar::ShadowCaster2DComponent caster;
            caster.Points = {
                { -14.0f, -0.75f },
                {  14.0f, -0.75f },
                {  14.0f,  0.75f },
                { -14.0f,  0.75f }
            };
            ground.AddComponent<Pillar::ShadowCaster2DComponent>(caster);
        }

        // A few platforms (shadow casters)
        {
            for (int i = 0; i < 3; i++)
            {
                auto platform = m_ActiveScene->CreateEntity("Platform");
                auto& t = platform.GetComponent<Pillar::TransformComponent>();
                t.SetPosition(-8.0f + i * 8.0f, -1.5f + i * 1.5f);
                t.SetScale(1.0f, 1.0f);

                auto& s = platform.AddComponent<Pillar::SpriteComponent>();
                s.Color = { 0.18f, 0.18f, 0.20f, 1.0f };
                s.Size = { 7.0f, 0.8f };
                s.ZIndex = -4.0f;

                auto& rb = platform.AddComponent<Pillar::RigidbodyComponent>(Pillar::BodyType::Static);
                rb.FixedRotation = true;
                auto collider = Pillar::ColliderComponent::Box({ 3.5f, 0.4f });
                collider.Friction = 0.8f;
                collider.Restitution = 0.05f;
                platform.AddComponent<Pillar::ColliderComponent>(collider);

                Pillar::ShadowCaster2DComponent caster;
                caster.Points = {
                    { -3.5f, -0.4f },
                    {  3.5f, -0.4f },
                    {  3.5f,  0.4f },
                    { -3.5f,  0.4f }
                };
                platform.AddComponent<Pillar::ShadowCaster2DComponent>(caster);
            }
        }

        // Dynamic objects
        {
            std::mt19937 rng(1337u);
            std::uniform_real_distribution<float> distX(-9.0f, 9.0f);
            std::uniform_real_distribution<float> distY(1.0f, 7.0f);

            for (int i = 0; i < 10; i++)
            {
                auto e = m_ActiveScene->CreateEntity("ThesisDynamic_" + std::to_string(i));
                auto& t = e.GetComponent<Pillar::TransformComponent>();
                t.SetPosition(distX(rng), distY(rng));
                t.SetScale(1.0f, 1.0f);

                auto& s = e.AddComponent<Pillar::SpriteComponent>();
                s.Size = { 1.0f, 1.0f };
                s.Color = { 0.35f + 0.05f * (i % 4), 0.35f, 0.45f + 0.04f * (i % 3), 1.0f };
                s.ZIndex = -3.0f;

                auto& rb = e.AddComponent<Pillar::RigidbodyComponent>(Pillar::BodyType::Dynamic);
                rb.GravityScale = 1.0f;
                rb.LinearDamping = 0.015f;
                rb.AngularDamping = 0.01f;

                Pillar::ColliderComponent c;
                if (i % 2 == 0)
                {
                    c = Pillar::ColliderComponent::Box({ 0.6f, 0.6f });
                    s.Size = { 1.2f, 1.2f };

                    Pillar::ShadowCaster2DComponent caster;
                    caster.Points = {
                        { -0.6f, -0.6f },
                        {  0.6f, -0.6f },
                        {  0.6f,  0.6f },
                        { -0.6f,  0.6f }
                    };
                    e.AddComponent<Pillar::ShadowCaster2DComponent>(caster);
                }
                else
                {
                    c = Pillar::ColliderComponent::Circle(0.55f);
                    s.Size = { 1.1f, 1.1f };
                }
                c.Density = 1.0f;
                if (i % 2 == 0)
                {
                    // Boxes: more lively motion
                    c.Friction = 0.15f;
                    c.Restitution = 0.70f;
                }
                else
                {
                    // Circles: slightly calmer
                    c.Friction = 0.25f;
                    c.Restitution = 0.75f;
                }
                e.AddComponent<Pillar::ColliderComponent>(c);
            }
        }

        // Lights
        {
            auto light = m_ActiveScene->CreateEntity("ThesisLight");
            auto& t = light.GetComponent<Pillar::TransformComponent>();
            t.SetPosition(5.0f, 3.0f);
            t.SetScale(1.0f, 1.0f);

            auto& l = light.AddComponent<Pillar::Light2DComponent>();
            l.Type = Pillar::Light2DType::Point;
            l.Color = { 0.55f, 0.75f, 1.0f };
            l.Intensity = 1.7f;
            l.Radius = 13.0f;
            l.CastShadows = true;
            l.ShadowStrength = 0.9f;
        }

        {
            auto warm = m_ActiveScene->CreateEntity("WarmLight");
            auto& t = warm.GetComponent<Pillar::TransformComponent>();
            t.SetPosition(-7.0f, 1.0f);

            auto& l = warm.AddComponent<Pillar::Light2DComponent>();
            l.Type = Pillar::Light2DType::Point;
            l.Color = { 1.0f, 0.75f, 0.45f };
            l.Intensity = 1.2f;
            l.Radius = 10.0f;
            l.CastShadows = true;
            l.ShadowStrength = 0.8f;
        }

        // Attach systems to the new active scene so physics can create bodies
        if (m_PhysicsSystem)
            m_PhysicsSystem->OnAttach(m_ActiveScene.get());
    }

    void EditorLayer::EnterEditorFromThesisMenu()
    {
        // Detach menu-attached systems
        if (m_PhysicsSystem)
            m_PhysicsSystem->OnDetach();

        // Restore the preserved startup editor scene
        if (m_StartupEditorScene)
        {
            m_CurrentScenePath = m_StartupEditorScenePath;
            SetActiveScene(m_StartupEditorScene, true);

            // Ensure edit-mode animation wiring is correct
            if (m_AnimationSystem)
            {
                m_AnimationSystem->OnAttach(m_ActiveScene.get());
                m_ActiveScene->SetAnimationSystem(m_AnimationSystem.get());
            }
        }

        // Turn off lit preview by default for editing (user can enable it)
        if (m_ViewportPanel)
            m_ViewportPanel->SetLitPreviewEnabled(false);

        m_EditorState = EditorState::Edit;
        ConsolePanel::Log("Entered editor", LogLevel::Info);
    }

    void EditorLayer::ExitApplicationFromMenu()
    {
        Pillar::Application::Get().Close();
    }

    void EditorLayer::DrawThesisMenu()
    {
        // Fullscreen background: viewport framebuffer
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->Pos);
        ImGui::SetNextWindowSize(viewport->Size);
        ImGui::SetNextWindowViewport(viewport->ID);

        ImGuiWindowFlags bgFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##ThesisMenuBackground", nullptr, bgFlags);

        std::uintptr_t texID = m_ViewportPanel ? m_ViewportPanel->GetFramebufferImGuiTextureID() : 0;
        if (texID != 0)
        {
            ImVec2 size = viewport->Size;
            ImGui::Image((ImTextureID)texID, size, ImVec2(0, 1), ImVec2(1, 0));
        }

        ImGui::End();
        ImGui::PopStyleVar();

        // Centered overlay
        const float overlayWidth = 760.0f;
        const float overlayHeight = 320.0f;
        ImVec2 center = ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f);

        ImGui::SetNextWindowPos(ImVec2(center.x - overlayWidth * 0.5f, center.y - overlayHeight * 0.5f));
        ImGui::SetNextWindowSize(ImVec2(overlayWidth, overlayHeight));
        ImGui::SetNextWindowBgAlpha(0.78f);

        ImGuiWindowFlags overlayFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

        ImGui::Begin("##ThesisMenuOverlay", nullptr, overlayFlags);

        // Bigger typography for the thesis splash.
        ImGui::SetWindowFontScale(1.25f);

        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + overlayWidth - 40.0f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10.0f);

        ImGui::SetWindowFontScale(1.55f);
        ImGui::Text("Design and implementation of a 2D game engine for shooter games");
        ImGui::SetWindowFontScale(1.25f);
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("Authors:");
        ImGui::BulletText("Chika Libuku");
        ImGui::BulletText("Omar Akkawi");
        ImGui::BulletText(u8"Ayse Sila Solak");

        ImGui::Spacing();
        ImGui::Text("Supervisor:");
        ImGui::BulletText(u8"Dr hab. inz. Jerzy Balicki, prof. PW");

        ImGui::PopTextWrapPos();

        ImGui::SetCursorPosY(overlayHeight - 70.0f);
        ImGui::Separator();

        float buttonWidth = 180.0f;
        float totalButtons = buttonWidth * 2.0f + 16.0f;
        float startX = (overlayWidth - totalButtons) * 0.5f;
        ImGui::SetCursorPosX(startX);

        if (ImGui::Button("Enter Editor", ImVec2(buttonWidth, 0.0f)))
            EnterEditorFromThesisMenu();

        ImGui::SameLine();
        if (ImGui::Button("Exit", ImVec2(buttonWidth, 0.0f)))
            ExitApplicationFromMenu();

        ImGui::SetCursorPosY(overlayHeight - 28.0f);
        ImGui::SetCursorPosX(12.0f);
        ImGui::TextDisabled("Tip: Press Enter to start, Esc to exit");

        // Reset to default for any subsequent ImGui windows.
        ImGui::SetWindowFontScale(1.0f);

        ImGui::End();
    }

    void EditorLayer::OpenScene()
    {
        // Open file dialog
        auto filepath = FileDialog::OpenFile(L"Pillar Scene (*.scene.json)\0*.scene.json\0All Files (*.*)\0*.*\0");
        
        if (filepath.has_value())
        {
            OpenScene(filepath.value());
        }
    }

    void EditorLayer::OpenScene(const std::string& filepath)
    {
        if (!std::filesystem::exists(std::filesystem::u8path(filepath)))
        {
            ConsolePanel::Log("File not found: " + filepath, LogLevel::Error);
            return;
        }

        m_ActiveScene = std::make_shared<Pillar::Scene>();
        m_CommandHistory.Clear();
        Pillar::SceneSerializer serializer(m_ActiveScene.get());
        
        if (serializer.Deserialize(filepath))
        {
            m_CurrentScenePath = filepath;
            
            // Update panel contexts
            m_HierarchyPanel->SetContext(m_ActiveScene, &m_SelectionContext);
            m_InspectorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
            m_ViewportPanel->SetContext(m_ActiveScene, &m_SelectionContext);
            m_CreaturePanel->SetContext(m_ActiveScene, &m_SelectionContext);
            m_SpriteSheetEditorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
            m_TemplateLibraryPanel->SetScene(m_ActiveScene);
            m_LayerEditorPanel->SetScene(m_ActiveScene);
            
            // Set animation system
            m_AnimationSystem->OnAttach(m_ActiveScene.get());
            m_ActiveScene->SetAnimationSystem(m_AnimationSystem.get());

            m_SelectionContext.ClearSelection();
            
            // Reset camera when loading scene, and look at it the way it was made
            m_ViewportPanel->ResetCamera();
            const auto camera = Pillar::SceneRenderer::FindCamera(*m_ActiveScene, 1.0f);
            m_ViewportPanel->Set3D(camera ? camera->IsPerspective()
                                          : !m_ActiveScene->GetRegistry().storage<Pillar::MeshRendererComponent>().empty());
            
            // Add to recent files
            EditorSettings::Get().AddRecentFile(filepath);
            
            // Reset auto-save state
            SetSceneModified(false);
            m_AutoSaveTimer = 0.0f;
            
            ConsolePanel::Log("Opened scene: " + filepath, LogLevel::Info);
        }
        else
        {
            ConsolePanel::Log("Failed to parse scene: " + filepath, LogLevel::Error);
            NewScene();
        }
    }

    void EditorLayer::SaveScene()
    {
        if (!m_CurrentScenePath.empty())
        {
            Pillar::SceneSerializer serializer(m_ActiveScene.get());
            if (serializer.Serialize(m_CurrentScenePath))
            {
                // Reset auto-save state after successful save
                SetSceneModified(false);
                m_AutoSaveTimer = 0.0f;
                
                ConsolePanel::Log("Saved scene: " + m_CurrentScenePath, LogLevel::Info);
            }
            else
            {
                ConsolePanel::Log("Failed to save scene", LogLevel::Error);
            }
        }
        else
        {
            SaveSceneAs();
        }
    }

    void EditorLayer::SaveSceneAs()
    {
        // Open save file dialog
        auto filepath = FileDialog::SaveFile(L"Pillar Scene (*.scene.json)\0*.scene.json\0All Files (*.*)\0*.*\0");
        
        if (filepath.has_value())
        {
            std::string path = filepath.value();
            
            // Ensure .scene.json extension
            if (path.find(".scene.json") == std::string::npos)
            {
                path += ".scene.json";
            }
            
            m_CurrentScenePath = path;
            
            Pillar::SceneSerializer serializer(m_ActiveScene.get());
            if (serializer.Serialize(path))
            {
                // Add to recent files
                EditorSettings::Get().AddRecentFile(path);
                
                // Reset auto-save state after successful save
                SetSceneModified(false);
                m_AutoSaveTimer = 0.0f;
                
                ConsolePanel::Log("Saved scene as: " + path, LogLevel::Info);
            }
            else
            {
                ConsolePanel::Log("Failed to save scene", LogLevel::Error);
            }
        }
    }

    void EditorLayer::PerformAutoSave()
    {
        if (m_CurrentScenePath.empty())
            return;

        // Create backup filename: scene.scene.json -> scene.autosave.scene.json
        std::string backupPath = m_CurrentScenePath;
        size_t dotPos = backupPath.find_last_of('.');
        if (dotPos != std::string::npos)
        {
            backupPath.insert(dotPos, ".autosave");
        }
        else
        {
            backupPath += ".autosave";
        }

        // Save to backup file
        Pillar::SceneSerializer serializer(m_ActiveScene.get());
        if (serializer.Serialize(backupPath))
        {
            ConsolePanel::Log("Auto-saved scene to: " + backupPath, LogLevel::Info);
            m_SceneModified = false;  // Reset modified flag after successful auto-save
        }
        else
        {
            ConsolePanel::Log("Failed to auto-save scene", LogLevel::Warn);
        }
    }

    void EditorLayer::OnPlay()
    {
        if (m_EditorState == EditorState::Pause)
        {
            m_EditorState = EditorState::Play;
            ConsolePanel::Log("Resumed play mode", LogLevel::Info);
            return;
        }

        m_EditorState = EditorState::Play;
        
        // Backup the editor scene
        m_EditorScene = Pillar::Scene::Copy(m_ActiveScene);
        m_CommandHistory.SetAside();
        
        // Attach all systems to the active scene
        if (m_AnimationSystem)
            m_AnimationSystem->OnAttach(m_ActiveScene.get());
        if (m_VelocitySystem)
            m_VelocitySystem->OnAttach(m_ActiveScene.get());
        if (m_PhysicsSystem)
            m_PhysicsSystem->OnAttach(m_ActiveScene.get());
        if (m_CreatureSystem)
            m_CreatureSystem->OnAttach(m_ActiveScene.get());
        if (m_BodySystem)
            m_BodySystem->OnAttach(m_ActiveScene.get());
        if (m_MotionSystem)
            m_MotionSystem->OnAttach(m_ActiveScene.get());
        if (m_PersonSystem)
            m_PersonSystem->OnAttach(m_ActiveScene.get());
        if (m_AudioSystem)
            m_AudioSystem->OnAttach(m_ActiveScene.get());
        if (m_ParticleSystem)
            m_ParticleSystem->OnAttach(m_ActiveScene.get());
        if (m_ParticleEmitterSystem)
            m_ParticleEmitterSystem->OnAttach(m_ActiveScene.get());
        if (m_BulletCollisionSystem)
            m_BulletCollisionSystem->OnAttach(m_ActiveScene.get());
        if (m_XPCollectionSystem)
            m_XPCollectionSystem->OnAttach(m_ActiveScene.get());
        if (m_Lighting2DSystem)
            m_Lighting2DSystem->OnAttach(m_ActiveScene.get());
        
        // Start runtime
        m_ActiveScene->OnRuntimeStart();
        
        ConsolePanel::Log("Entered Play mode", LogLevel::Info);
    }

    void EditorLayer::OnPause()
    {
        if (m_EditorState != EditorState::Play)
            return;
            
        m_EditorState = EditorState::Pause;
        ConsolePanel::Log("Paused", LogLevel::Info);
    }

    void EditorLayer::OnStop()
    {
        if (m_EditorState == EditorState::Edit)
            return;

        m_EditorState = EditorState::Edit;
        
        // Detach all systems
        if (m_AnimationSystem)
            m_AnimationSystem->OnDetach();
        if (m_VelocitySystem)
            m_VelocitySystem->OnDetach();
        if (m_PersonSystem)
            m_PersonSystem->OnDetach();
        if (m_MotionSystem)
            m_MotionSystem->OnDetach();
        if (m_BodySystem)
            m_BodySystem->OnDetach();
        if (m_CreatureSystem)
            m_CreatureSystem->OnDetach();
        if (m_PhysicsSystem)
            m_PhysicsSystem->OnDetach();
        if (m_AudioSystem)
            m_AudioSystem->OnDetach();
        if (m_ParticleSystem)
            m_ParticleSystem->OnDetach();
        if (m_ParticleEmitterSystem)
            m_ParticleEmitterSystem->OnDetach();
        if (m_BulletCollisionSystem)
            m_BulletCollisionSystem->OnDetach();
        if (m_XPCollectionSystem)
            m_XPCollectionSystem->OnDetach();
        if (m_Lighting2DSystem)
            m_Lighting2DSystem->OnDetach();
        
        // Stop runtime
        m_ActiveScene->OnRuntimeStop();
        
        // Restore editor scene
        m_ActiveScene = m_EditorScene;
        m_EditorScene = nullptr;
        m_CommandHistory.BringBack();
        
        // Update panel contexts
        m_HierarchyPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_InspectorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_ViewportPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_CreaturePanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_SpriteSheetEditorPanel->SetContext(m_ActiveScene, &m_SelectionContext);
        m_LayerEditorPanel->SetScene(m_ActiveScene);

        m_SelectionContext.ClearSelection();
        
        ConsolePanel::Log("Stopped - Returned to Edit mode", LogLevel::Info);
    }

}
