#include "ViewportPanel.h"
#include "../SelectionContext.h"
#include "../EditorLayer.h"
#include "../Commands/TransformCommand.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "../EditorConstants.h"
#include "../EditorSettings.h"
#include "ConsolePanel.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Rendering/Light2DComponent.h"
#include "Pillar/ECS/Components/Rendering/ShadowCaster2DComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/Events/MouseEvent.h"
#include "Pillar/Input.h"
#include "Pillar/KeyCodes.h"
#include <imgui.h>
#include <ImGuizmo.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>

namespace PillarEditor {

    using namespace Constants;

    ViewportPanel::ViewportPanel(EditorLayer* editorLayer)
        : EditorPanel("Viewport")
        , m_EditorLayer(editorLayer)
    {
        // Create framebuffer with initial size
        Pillar::FramebufferSpecification spec;
        spec.Width = 1280;
        spec.Height = 720;
        m_Framebuffer = Pillar::Framebuffer::Create(spec);

        // Initialize camera at origin with good default zoom
        m_EditorCamera.SetViewportSize(1280.0f, 720.0f);
        m_EditorCamera.SetZoomLevel(5.0f);  // Start zoomed out to see more of the scene
        m_EditorCamera.SetPosition({ 0.0f, 0.0f, 0.0f });

        // Initialize lighting preview settings from editor defaults
        auto& editorSettings = EditorSettings::Get();
        m_LightingSettings.AmbientColor = editorSettings.DefaultAmbientColor;
        m_LightingSettings.AmbientIntensity = editorSettings.DefaultAmbientIntensity;
        m_LightingSettings.EnableShadows = editorSettings.DefaultShadowsEnabled;
    }

    void ViewportPanel::OnUpdate(float deltaTime)
    {
        // Update camera for panning (needs to track mouse even when just hovered)
        // Panning requires continuous updates when middle mouse is held
        if (m_ViewportHovered || m_EditorCamera.IsMoving())
        {
            m_EditorCamera.OnUpdate(deltaTime);
        }
        
        // Handle viewport keyboard shortcuts (only when focused and not typing)
        if (m_ViewportFocused && !ImGui::GetIO().WantTextInput && !m_GizmoInUse && !m_EditorCamera.IsFlying())
        {
            // L - Toggle entity labels
            if (Pillar::Input::IsKeyPressed(PIL_KEY_L))
            {
                m_ShowEntityLabels = !m_ShowEntityLabels;
            }
            
            // C - Toggle collider gizmos
            if (Pillar::Input::IsKeyPressed(PIL_KEY_C))
            {
                m_ShowColliderGizmos = !m_ShowColliderGizmos;
            }
            
            // X - Toggle rigidbody gizmos
            if (Pillar::Input::IsKeyPressed(PIL_KEY_X))
            {
                m_ShowRigidbodyGizmos = !m_ShowRigidbodyGizmos;
            }
            
            // Arrow key nudging
            glm::vec2 nudge(0.0f);
            bool hasNudge = false;
            
            // Determine nudge direction
            if (Pillar::Input::IsKeyPressed(PIL_KEY_LEFT))
            {
                nudge.x = -1.0f;
                hasNudge = true;
            }
            else if (Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT))
            {
                nudge.x = 1.0f;
                hasNudge = true;
            }
            
            if (Pillar::Input::IsKeyPressed(PIL_KEY_UP))
            {
                nudge.y = 1.0f;
                hasNudge = true;
            }
            else if (Pillar::Input::IsKeyPressed(PIL_KEY_DOWN))
            {
                nudge.y = -1.0f;
                hasNudge = true;
            }
            
            // Apply nudge if arrow key was pressed and we have selected entities
            if (hasNudge && m_SelectionContext && !m_SelectionContext->GetSelection().empty())
            {
                // Determine nudge speed based on modifiers
                float nudgeSpeed = 0.1f;  // Default: 0.1 units
                
                if (Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_SHIFT) || 
                    Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_SHIFT))
                {
                    nudgeSpeed = 1.0f;  // Shift: Fast (1.0 unit)
                }
                else if (Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_CONTROL) || 
                         Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_CONTROL))
                {
                    nudgeSpeed = 0.01f;  // Ctrl: Precise (0.01 unit)
                }
                
                nudge *= nudgeSpeed;
                ApplyNudge(nudge);
            }
        }
    }

    void ViewportPanel::OnEvent(Pillar::Event& e)
    {
        // Handle scroll events for zoom when viewport is hovered
        if (m_ViewportHovered || m_EditorCamera.IsMoving())
        {
            m_EditorCamera.OnEvent(e);
            
            // Handle mouse clicks for entity picking
            Pillar::EventDispatcher dispatcher(e);
            dispatcher.Dispatch<Pillar::MouseButtonPressedEvent>(
                [this](Pillar::MouseButtonPressedEvent& event) { return OnMouseButtonPressed(event); }
            );
        }
    }

    void ViewportPanel::RenderScene()
    {
        if (!m_Framebuffer)
            return;

        const bool playing = m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Play;
        const float aspectRatio = m_ViewportSize.x / m_ViewportSize.y;
        m_View = m_EditorCamera.GetView();
        m_ShowsGame = false;
        if (playing && m_Scene)
        {
            if (const auto view = Pillar::SceneRenderer::FindCamera(*m_Scene, aspectRatio))
            {
                m_View = *view;
                m_ShowsGame = true;
            }
        }

        StartMotionPreview();

        // The 2D lights need a camera that looks straight at the sprites.
        const bool lit = m_EnableLitPreview && m_Scene && !m_View.IsPerspective() && m_View.GetForward().z < -0.999f;
        if (lit)
            RenderSceneLit();
        else
            RenderSceneUnlit();

        RenderPick();
        FinishMotionPreview();
    }

    void ViewportPanel::RenderFlatOverlays()
    {
        // These should always be full brightness and on top
        if (m_EditorLayer && m_EditorLayer->GetEditorState() == PillarEditor::EditorState::ThesisMenu)
            return;

        if (!m_View.IsPerspective())
            DrawSelectionOutlines();
        if (m_ShowColliderGizmos)
            DrawColliderGizmos();
        if (m_ShowRigidbodyGizmos)
            DrawRigidbodyGizmos();

        // Draw light gizmos last so they stay on top
        if (m_ShowLightGizmos)
        {
            DrawShadowCasterGizmos();
            DrawLightGizmos();
        }
    }

    void ViewportPanel::RenderSceneLit()
    {
        // Lighting2D wants its own kind of camera
        const float halfHeight = 1.0f / m_View.Projection[1][1], halfWidth = 1.0f / m_View.Projection[0][0];
        const glm::vec3 right(m_View.View[0][0], m_View.View[1][0], m_View.View[2][0]);
        Pillar::OrthographicCamera activeCamera(-halfWidth, halfWidth, -halfHeight, halfHeight);
        activeCamera.SetPosition(glm::vec3(glm::vec2(m_View.GetPosition()), 0.0f));
        activeCamera.SetRotation(glm::degrees(std::atan2(right.y, right.x)));

        bool isThesisMenu = m_EditorLayer &&
            m_EditorLayer->GetEditorState() == PillarEditor::EditorState::ThesisMenu;

        // Use Lighting2D pipeline and composite into the editor framebuffer.
        Pillar::Lighting2D::BeginScene(activeCamera, m_Framebuffer, m_LightingSettings);

        // Draw grid first (will be lit)
        if (!isThesisMenu)
            DrawGrid();

        DrawPlaceholders();
        Pillar::SceneRenderer::DrawSprites(*m_Scene, m_View);

        // Submit lights from scene
        {
            auto lightView = m_Scene->GetRegistry().view<Pillar::TransformComponent, Pillar::Light2DComponent>();
            for (auto entity : lightView)
            {
                auto& light = lightView.get<Pillar::Light2DComponent>(entity);

                Pillar::Light2DSubmit submit;
                submit.Type = light.Type;
                submit.Position = glm::vec2(m_Scene->GetWorldPosition(entity));
                submit.Direction = Pillar::Transform2D::Forward(m_Scene->GetWorldRotationZ(entity));
                submit.Color = light.Color;
                submit.Intensity = light.Intensity;
                submit.Radius = light.Radius;
                submit.InnerAngleRadians = light.InnerAngleRadians;
                submit.OuterAngleRadians = light.OuterAngleRadians;
                submit.CastShadows = light.CastShadows;
                submit.ShadowStrength = light.ShadowStrength;
                submit.LayerMask = light.LayerMask;

                Pillar::Lighting2D::SubmitLight(submit);
            }
        }

        // Submit shadow casters from scene
        {
            auto casterView = m_Scene->GetRegistry().view<Pillar::TransformComponent, Pillar::ShadowCaster2DComponent>();
            for (auto entity : casterView)
            {
                auto& caster = casterView.get<Pillar::ShadowCaster2DComponent>(entity);

                if (caster.Points.size() < 2)
                    continue;

                Pillar::ShadowCaster2DSubmit submit;
                submit.Closed = caster.Closed;
                submit.TwoSided = caster.TwoSided;
                submit.LayerMask = caster.LayerMask;
                submit.WorldPoints.reserve(caster.Points.size());

                const glm::mat4 world = m_Scene->ComputeWorldTransform(entity);
                for (const auto& local : caster.Points)
                    submit.WorldPoints.push_back(glm::vec2(world * glm::vec4(local, 0.0f, 1.0f)));

                Pillar::Lighting2D::SubmitShadowCaster(submit);
            }
        }

        Pillar::Lighting2D::EndScene();

        // Meshes and editor overlays go on top (after composite, directly to framebuffer).
        // The 2D lights fill the whole picture and don't reach meshes.
        auto commands = Pillar::CommandList::Create();
        if (!commands || !commands->Begin())
            return;
        Pillar::SceneRenderer::PrepareMeshes(*m_Scene, m_View, *commands, { m_Framebuffer->GetWidth(), m_Framebuffer->GetHeight() });
        Pillar::RenderPassInfo pass;
        pass.Name = "Editor overlays";
        pass.Target = m_Framebuffer.get();
        pass.ClearDepth = true;
        commands->BeginRenderPass(pass);
        Pillar::Renderer3D::Composite(*commands);
        Pillar::Renderer2D::BeginScene(m_View.GetViewProjection(), *commands);
        RenderFlatOverlays();
        Pillar::Renderer2D::EndScene();
        commands->EndRenderPass();
        commands->End();
        Pillar::Renderer::Submit(*commands);
    }

    void ViewportPanel::RenderSceneUnlit()
    {
        const bool showGrid = !(m_EditorLayer && m_EditorLayer->GetEditorState() == PillarEditor::EditorState::ThesisMenu);
        const glm::mat4 viewProjection = m_View.GetViewProjection();

        auto commands = Pillar::CommandList::Create();
        if (!commands || !commands->Begin())
            return;
        if (m_Scene)
            Pillar::SceneRenderer::PrepareMeshes(*m_Scene, m_View, *commands, { m_Framebuffer->GetWidth(), m_Framebuffer->GetHeight() });

        Pillar::RenderPassInfo pass;
        pass.Name = "Editor scene";
        pass.Target = m_Framebuffer.get();
        pass.ClearColor = pass.ClearDepth = true;
        pass.ClearColorValue = { Viewport::BACKGROUND_COLOR.x, Viewport::BACKGROUND_COLOR.y, Viewport::BACKGROUND_COLOR.z, Viewport::BACKGROUND_COLOR.w };
        commands->BeginRenderPass(pass);

        // The 2D grid lies behind everything
        if (showGrid && !m_View.IsPerspective())
        {
            Pillar::Renderer2D::BeginScene(viewProjection, *commands);
            DrawGrid();
            Pillar::Renderer2D::EndScene();
        }
        const bool hasMeshes = m_Scene && Pillar::Renderer3D::Composite(*commands);
        if (showGrid && m_View.IsPerspective() && !m_ShowsGame)
            m_Grid.Draw(*commands, m_View);

        if (m_Scene)
        {
            Pillar::Renderer2D::BeginScene(viewProjection, *commands);
            Pillar::Renderer2D::SetDepthTest(hasMeshes);
            if (!m_View.IsPerspective())
                DrawPlaceholders();
            Pillar::SceneRenderer::DrawSprites(*m_Scene, m_View);
            Pillar::Renderer2D::SetDepthTest(false);
            RenderFlatOverlays();
            Pillar::Renderer2D::EndScene();
        }
        commands->EndRenderPass();
        commands->End();
        Pillar::Renderer::Submit(*commands);
    }

    bool ViewportPanel::HasPicture(entt::entity entity) const
    {
        return m_Scene->GetRegistry().any_of<Pillar::SpriteComponent, Pillar::MeshRendererComponent>(entity);
    }

    // In 2D, objects without a picture show as a coloured square, so they can be seen and clicked.
    // In 3D they get a marker instead (see ViewportPanel3D.cpp).
    void ViewportPanel::DrawPlaceholders()
    {
        auto view = m_Scene->GetRegistry().view<Pillar::TagComponent, Pillar::TransformComponent>();
        for (auto [entity, tag, transform] : view.each())
        {
            if (HasPicture(entity))
                continue;
            const glm::mat4 quad = glm::scale(GetUnscaledWorldTransform(entity), glm::vec3(GetDrawnSize(entity), 1.0f));
            Pillar::Renderer2D::DrawQuad(quad, GetEntityColor(tag.Tag));
        }
    }

    glm::vec2 ViewportPanel::GetDrawnSize(entt::entity entity)
    {
        auto& registry = m_Scene->GetRegistry();
        const glm::vec2 scale = registry.get<Pillar::TransformComponent>(entity).GetScale2D();
        if (const auto* sprite = registry.try_get<Pillar::SpriteComponent>(entity))
            return sprite->Size * scale;
        return GetEntitySize(registry.get<Pillar::TagComponent>(entity).Tag, scale);
    }

    // GetDrawnSize already counts the entity's own scale, so this leaves it out.
    glm::mat4 ViewportPanel::GetUnscaledWorldTransform(entt::entity entity)
    {
        Pillar::TransformComponent transform = m_Scene->GetRegistry().get<Pillar::TransformComponent>(entity);
        transform.Scale = glm::vec3(1.0f);
        return m_Scene->ComputeParentTransform(entity) * transform.GetTransform();
    }

    void ViewportPanel::DrawSelectionOutlines()
    {
        if (!m_Scene || !m_SelectionContext || !m_SelectionContext->HasSelection())
            return;

        glm::vec4 outlineColor = { Viewport::SELECTION_COLOR.x, Viewport::SELECTION_COLOR.y, Viewport::SELECTION_COLOR.z, Viewport::SELECTION_COLOR.w };
        constexpr float borderThickness = 0.08f;

        const auto& selection = m_SelectionContext->GetSelection();
        for (const auto& selected : selection)
        {
            if (!selected)
                continue;

            if (!selected.HasComponent<Pillar::TransformComponent>() || !selected.HasComponent<Pillar::TagComponent>())
                continue;
            if (selected.HasComponent<Pillar::MeshRendererComponent>())
                continue; // DrawOverlay3D draws a box around those

            auto* spriteComp = selected.TryGetComponent<Pillar::SpriteComponent>();
            if (spriteComp && !spriteComp->Visible)
                continue;

            const glm::mat4 world = GetUnscaledWorldTransform(selected);
            const glm::vec2 half = GetDrawnSize(selected) * 0.5f;
            const glm::vec2 center(world[3]);
            const glm::vec2 corners[4] = {
                glm::vec2(world * glm::vec4(-half.x, -half.y, 0.0f, 1.0f)),
                glm::vec2(world * glm::vec4( half.x, -half.y, 0.0f, 1.0f)),
                glm::vec2(world * glm::vec4( half.x,  half.y, 0.0f, 1.0f)),
                glm::vec2(world * glm::vec4(-half.x,  half.y, 0.0f, 1.0f))
            };

            // A thin bar along each side, just outside it
            for (int side = 0; side < 4; ++side)
            {
                const glm::vec2 from = corners[side];
                const glm::vec2 to = corners[(side + 1) % 4];
                const float length = glm::length(to - from);
                if (length <= 0.0f)
                    continue;

                const glm::vec2 along = (to - from) / length;
                const glm::vec2 middle = (from + to) * 0.5f;
                glm::vec2 outward(along.y, -along.x);
                if (glm::dot(outward, middle - center) < 0.0f)
                    outward = -outward;

                // The top and bottom bars also cover the corners
                const float barLength = side % 2 == 0 ? length + borderThickness * 2.0f : length;
                Pillar::Renderer2D::DrawRotatedQuad(middle + outward * (borderThickness * 0.5f),
                    glm::vec2(barLength, borderThickness), std::atan2(along.y, along.x), outlineColor);
            }
        }
    }

    void ViewportPanel::DrawLightGizmos()
    {
        if (!m_Scene)
            return;

        // NOTE: OrthographicCamera clips to z in [-200, 200]. Keep gizmos inside the frustum.
        const float kGizmoZ = m_View.IsPerspective() ? 0.0f : 199.0f;

        auto view = m_Scene->GetRegistry().view<Pillar::TransformComponent, Pillar::Light2DComponent>();
        for (auto entity : view)
        {
            auto& light = view.get<Pillar::Light2DComponent>(entity);

            glm::vec2 pos(m_Scene->GetWorldPosition(entity));
            glm::vec3 pos3(pos, kGizmoZ);

            Pillar::Entity e(entity, m_Scene.get());
            bool isSelected = m_SelectionContext && m_SelectionContext->IsSelected(e);

            glm::vec4 gizmoColor = isSelected
                ? glm::vec4(1.0f, 1.0f, 0.0f, 0.8f)
                : glm::vec4(light.Color, 0.55f);

            // Small icon/marker always
            Pillar::Renderer2D::DrawQuad(glm::vec3(pos, kGizmoZ), { 0.14f, 0.14f }, glm::vec4(1.0f, 0.9f, 0.3f, 1.0f));

            if (!isSelected)
            {
                // Unselected: compact icon so viewport stays readable
                if (light.Type == Pillar::Light2DType::Point)
                {
                    Pillar::Renderer2D::DrawCircle(pos3, 0.35f, gizmoColor, 24, 2.0f);
                }
                else if (light.Type == Pillar::Light2DType::Spot)
                {
                    float baseAngle = m_Scene->GetWorldRotationZ(entity);
                    glm::vec3 dir = glm::vec3(std::cos(baseAngle), std::sin(baseAngle), 0.0f);
                    glm::vec3 tip = pos3 + dir * 0.55f;
                    Pillar::Renderer2D::DrawLine(pos3, tip, gizmoColor, 2.5f);
                }

                continue;
            }

            // Selected: full gizmo
            if (light.Type == Pillar::Light2DType::Point)
            {
                Pillar::Renderer2D::DrawCircle(pos3, light.Radius, gizmoColor, 48, 2.0f);
            }
            else if (light.Type == Pillar::Light2DType::Spot)
            {
                float baseAngle = m_Scene->GetWorldRotationZ(entity);
                float outer = light.OuterAngleRadians;

                float a0 = baseAngle - outer;
                float a1 = baseAngle + outer;

                glm::vec3 leftOuter = pos3 + glm::vec3(std::cos(a0), std::sin(a0), 0.0f) * light.Radius;
                glm::vec3 rightOuter = pos3 + glm::vec3(std::cos(a1), std::sin(a1), 0.0f) * light.Radius;

                Pillar::Renderer2D::DrawLine(pos3, leftOuter, gizmoColor, 2.0f);
                Pillar::Renderer2D::DrawLine(pos3, rightOuter, gizmoColor, 2.0f);

                DrawArc(pos3, light.Radius, a0, a1, gizmoColor, 24, 2.0f);

                // Direction arrow
                glm::vec3 dir = glm::vec3(std::cos(baseAngle), std::sin(baseAngle), 0.0f);
                glm::vec3 arrowTip = pos3 + dir * (light.Radius * 0.7f);
                Pillar::Renderer2D::DrawLine(pos3, arrowTip, glm::vec4(1.0f, 1.0f, 1.0f, 0.8f), 3.0f);
            }
        }
    }

    void ViewportPanel::DrawShadowCasterGizmos()
    {
        if (!m_Scene)
            return;

        // Keep inside OrthographicCamera frustum (near/far is [-200, 200]).
        constexpr float kGizmoZ = 198.0f;
        glm::vec4 baseColor(0.75f, 0.25f, 1.0f, 0.95f);
        glm::vec4 selectedColor(1.0f, 1.0f, 1.0f, 0.95f);

        auto casterView = m_Scene->GetRegistry().view<Pillar::TransformComponent, Pillar::ShadowCaster2DComponent>();
        for (auto entity : casterView)
        {
            auto& caster = casterView.get<Pillar::ShadowCaster2DComponent>(entity);

            if (caster.Points.size() < 2)
                continue;

            Pillar::Entity e(entity, m_Scene.get());
            bool isSelected = m_SelectionContext && m_SelectionContext->IsSelected(e);

            glm::vec4 color = isSelected ? selectedColor : baseColor;
            float thickness = isSelected ? 3.0f : 2.0f;

            const glm::mat4 world = m_Scene->ComputeWorldTransform(entity);
            auto toWorld = [&world](const glm::vec2& local) { return glm::vec2(world * glm::vec4(local, 0.0f, 1.0f)); };

            const size_t count = caster.Points.size();
            for (size_t i = 0; i + 1 < count; i++)
            {
                glm::vec2 a2 = toWorld(caster.Points[i]);
                glm::vec2 b2 = toWorld(caster.Points[i + 1]);
                Pillar::Renderer2D::DrawLine(glm::vec3(a2, kGizmoZ), glm::vec3(b2, kGizmoZ), color, thickness);
            }

            if (caster.Closed && count >= 3)
            {
                glm::vec2 a2 = toWorld(caster.Points[count - 1]);
                glm::vec2 b2 = toWorld(caster.Points[0]);
                Pillar::Renderer2D::DrawLine(glm::vec3(a2, kGizmoZ), glm::vec3(b2, kGizmoZ), color, thickness);
            }
        }
    }

    void ViewportPanel::DrawArc(const glm::vec3& center, float radius, float startAngleRadians, float endAngleRadians, const glm::vec4& color, int segments, float thickness)
    {
        if (segments < 2)
            segments = 2;

        float start = startAngleRadians;
        float end = endAngleRadians;

        // Ensure consistent direction
        if (end < start)
            std::swap(start, end);

        float step = (end - start) / (float)segments;
        glm::vec3 prev = center + glm::vec3(std::cos(start), std::sin(start), 0.0f) * radius;
        for (int i = 1; i <= segments; i++)
        {
            float a = start + step * (float)i;
            glm::vec3 p = center + glm::vec3(std::cos(a), std::sin(a), 0.0f) * radius;
            Pillar::Renderer2D::DrawLine(prev, p, color, thickness);
            prev = p;
        }
    }

    void ViewportPanel::DrawLightingSettingsPanel()
    {
        if (!m_ShowLightingSettings)
            return;

        bool open = m_ShowLightingSettings;
        if (!ImGui::Begin("Lighting Settings", &open))
        {
            ImGui::End();
            m_ShowLightingSettings = open;
            return;
        }

        ImGui::Text("Global Ambient");
        ImGui::Separator();

        ImGui::ColorEdit3("Color", &m_LightingSettings.AmbientColor.x);
        ImGui::SliderFloat("Intensity", &m_LightingSettings.AmbientIntensity, 0.0f, 1.0f, "%.2f");

        ImGui::Separator();
        ImGui::Checkbox("Enable Shadows", &m_LightingSettings.EnableShadows);

        ImGui::Separator();
        if (ImGui::Button("Reset to Defaults"))
        {
            auto& editorSettings = EditorSettings::Get();
            m_LightingSettings.AmbientColor = editorSettings.DefaultAmbientColor;
            m_LightingSettings.AmbientIntensity = editorSettings.DefaultAmbientIntensity;
            m_LightingSettings.EnableShadows = editorSettings.DefaultShadowsEnabled;
        }

        ImGui::End();
        m_ShowLightingSettings = open;
    }

    void ViewportPanel::DrawGrid()
    {
        // Draw a subtle grid for reference
        // Adjust grid based on zoom level for better visibility
        float zoomLevel = m_EditorCamera.GetZoomLevel();
        float gridSize = 1.0f;
        
        // Determine grid extent based on zoom (render more grid when zoomed out)
        float gridExtent = std::max(20.0f, zoomLevel * 3.0f);
        
        glm::vec4 gridColor = { 0.2f, 0.2f, 0.22f, 0.4f };
        glm::vec4 axisColorX = { 0.5f, 0.2f, 0.2f, 0.6f };  // Red for X axis
        glm::vec4 axisColorY = { 0.2f, 0.5f, 0.2f, 0.6f };  // Green for Y axis

        // Get camera position to center grid around it
        glm::vec3 camPos = m_EditorCamera.GetPosition();
        float startX = std::floor(camPos.x - gridExtent);
        float endX = std::ceil(camPos.x + gridExtent);
        float startY = std::floor(camPos.y - gridExtent);
        float endY = std::ceil(camPos.y + gridExtent);

        // Vertical lines
        for (float x = startX; x <= endX; x += gridSize)
        {
            bool isYAxis = std::abs(x) < 0.001f;
            glm::vec4 color = isYAxis ? axisColorY : gridColor;
            float thickness = isYAxis ? 0.04f : 0.015f;
            Pillar::Renderer2D::DrawQuad(
                glm::vec2(x, camPos.y),
                glm::vec2(thickness, gridExtent * 2.0f),
                color
            );
        }

        // Horizontal lines
        for (float y = startY; y <= endY; y += gridSize)
        {
            bool isXAxis = std::abs(y) < 0.001f;
            glm::vec4 color = isXAxis ? axisColorX : gridColor;
            float thickness = isXAxis ? 0.04f : 0.015f;
            Pillar::Renderer2D::DrawQuad(
                glm::vec2(camPos.x, y),
                glm::vec2(gridExtent * 2.0f, thickness),
                color
            );
        }
    }

    glm::vec4 ViewportPanel::GetEntityColor(const std::string& tag)
    {
        // Color based on entity type/tag
        if (tag == "Player" || tag.find("Player") != std::string::npos)
            return { 0.2f, 0.7f, 0.3f, 1.0f };  // Green
        
        if (tag == "Enemy" || tag.find("Enemy") != std::string::npos)
            return { 0.8f, 0.2f, 0.2f, 1.0f };  // Red
        
        if (tag.find("XP") != std::string::npos || tag.find("Gem") != std::string::npos)
            return { 0.9f, 0.9f, 0.2f, 1.0f };  // Yellow
        
        if (tag == "Ground" || tag.find("Ground") != std::string::npos ||
            tag == "Wall" || tag.find("Wall") != std::string::npos)
            return { 0.4f, 0.35f, 0.3f, 1.0f };  // Brown
        
        if (tag == "Camera" || tag.find("Camera") != std::string::npos)
            return { 0.3f, 0.5f, 0.8f, 1.0f };  // Blue
        
        if (tag.find("Bullet") != std::string::npos)
            return { 1.0f, 0.5f, 0.0f, 1.0f };  // Orange
        
        // Default gray
        return { 0.5f, 0.5f, 0.55f, 1.0f };
    }

    glm::vec2 ViewportPanel::GetEntitySize(const std::string& tag, const glm::vec2& scale)
    {
        // Some entities have default sizes
        if (tag.find("XP") != std::string::npos || tag.find("Gem") != std::string::npos)
            return { 0.3f, 0.3f };
        
        if (tag.find("Bullet") != std::string::npos)
            return { 0.2f, 0.2f };
        
        // Use transform scale
        return scale;
    }

    void ViewportPanel::OnImGuiRender()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Viewport");

        // Track viewport focus/hover state BEFORE rendering image
        // This is important for proper event handling
        m_ViewportFocused = ImGui::IsWindowFocused();
        m_ViewportHovered = ImGui::IsWindowHovered();

        // Get available content region size
        ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
        
        // Ensure minimum size
        viewportPanelSize.x = std::max(viewportPanelSize.x, 100.0f);
        viewportPanelSize.y = std::max(viewportPanelSize.y, 100.0f);
        
        // Handle viewport resize (with threshold to avoid unnecessary resizes)
        uint32_t newWidth = (uint32_t)viewportPanelSize.x;
        uint32_t newHeight = (uint32_t)viewportPanelSize.y;
        uint32_t currentWidth = m_Framebuffer->GetSpecification().Width;
        uint32_t currentHeight = m_Framebuffer->GetSpecification().Height;
        
        if (newWidth > 0 && newHeight > 0 && (newWidth != currentWidth || newHeight != currentHeight))
        {
            m_ViewportSize = { (float)newWidth, (float)newHeight };
            m_Framebuffer->Resize(newWidth, newHeight);
            m_EditorCamera.SetViewportSize((float)newWidth, (float)newHeight);
        }

        // Get viewport bounds for mouse picking later
        ImVec2 viewportMinRegion = ImGui::GetWindowContentRegionMin();
        ImVec2 viewportMaxRegion = ImGui::GetWindowContentRegionMax();
        ImVec2 viewportOffset = ImGui::GetWindowPos();
        m_ViewportBounds[0] = { viewportMinRegion.x + viewportOffset.x, viewportMinRegion.y + viewportOffset.y };
        m_ViewportBounds[1] = { viewportMaxRegion.x + viewportOffset.x, viewportMaxRegion.y + viewportOffset.y };

        // Render framebuffer texture
        std::uintptr_t textureID = m_Framebuffer->GetColorAttachmentImGuiTextureID();
        // Flip Y coordinates for OpenGL texture (UV: 0,1 to 1,0)
        ImGui::Image((ImTextureID)textureID, viewportPanelSize, ImVec2(0, 1), ImVec2(1, 0));

        // Draw gizmos overlay
        DrawOverlay3D();
        DrawGizmos();

        // Draw entity name labels for selected entities
        DrawEntityLabels();

        // Draw gizmo toolbar
        ImGui::SetCursorPos(ImVec2(10, 10));
        DrawGizmoToolbar();

        DrawInfo();

        ImGui::End();
        ImGui::PopStyleVar();

        DrawLightingSettingsPanel();
    }

    void ViewportPanel::ResetCamera()
    {
        m_EditorCamera.SetPosition({ 0.0f, 0.0f, 0.0f });
        m_EditorCamera.SetZoomLevel(5.0f);
        m_EditorCamera.Reset3D();
    }

    bool ViewportPanel::OnMouseButtonPressed(Pillar::MouseButtonPressedEvent& e)
    {
        // Only handle left mouse button
        if (e.GetMouseButton() != 0) // 0 = left button
            return false;

        // Don't pick if ImGuizmo is being used or wants mouse input
        if (ImGuizmo::IsOver() || ImGuizmo::IsUsing())
            return false;

        // Don't pick if we're panning (middle mouse)
        if (Pillar::Input::IsMouseButtonPressed(2))
            return false;

        // Get mouse position using ImGui (which gives us the correct position relative to the window)
        ImVec2 mousePos = ImGui::GetMousePos();
        glm::vec2 screenPos = { mousePos.x, mousePos.y };

        // Check if mouse is within viewport bounds
        if (screenPos.x < m_ViewportBounds[0].x || screenPos.x > m_ViewportBounds[1].x ||
            screenPos.y < m_ViewportBounds[0].y || screenPos.y > m_ViewportBounds[1].y)
        {
            return false;
        }

        if (Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_ALT) || Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_ALT))
            return false; // Alt turns the 3D camera

        const bool ctrlHeld = Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_CONTROL) || Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_CONTROL);
        PickAt(screenPos - m_ViewportBounds[0], ctrlHeld);
        return true;
    }

    void ViewportPanel::SelectClicked(Pillar::Entity clickedEntity, bool ctrlHeld)
    {
        if (!m_SelectionContext)
            return;

        if (clickedEntity)
        {
            // Ctrl adds to the selection or takes away from it
            if (!ctrlHeld)
                m_SelectionContext->Select(clickedEntity);
            else if (m_SelectionContext->IsSelected(clickedEntity))
                m_SelectionContext->RemoveFromSelection(clickedEntity);
            else
                m_SelectionContext->AddToSelection(clickedEntity);
        }
        else if (!ctrlHeld)
        {
            // Clicked on empty space - clear selection
            m_SelectionContext->ClearSelection();
        }
    }

    glm::vec2 ViewportPanel::ScreenToWorld(const glm::vec2& screenPos)
    {
        // Screen space has Y down, world space has Y up
        const glm::vec2 normalized = (screenPos / m_ViewportSize * 2.0f - 1.0f) * glm::vec2(1.0f, -1.0f);
        return glm::vec2(glm::inverse(m_View.GetViewProjection()) * glm::vec4(normalized, 0.5f, 1.0f));
    }

    Pillar::Entity ViewportPanel::GetEntityAtWorldPosition(const glm::vec2& worldPos)
    {
        if (!m_Scene)
            return {};

        const auto contains = [&](entt::entity entity) {
            // Undo where its transform and parents put it, so the click can be compared with its own box
            const glm::mat4 world = GetUnscaledWorldTransform(entity);
            if (std::abs(glm::determinant(world)) < 1e-12f)
                return false;
            const glm::vec2 offset(glm::inverse(world) * glm::vec4(worldPos, world[3].z, 1.0f));
            const glm::vec2 half = glm::abs(GetDrawnSize(entity)) * 0.5f;
            return std::abs(offset.x) <= half.x && std::abs(offset.y) <= half.y;
        };

        // The one drawn last is on top: sprites first, then the squares behind them
        const auto sprites = Pillar::SceneRenderer::GetSpriteOrder(*m_Scene, m_View);
        for (auto it = sprites.rbegin(); it != sprites.rend(); ++it)
            if (contains(*it))
                return Pillar::Entity(*it, m_Scene.get());

        entt::entity found = entt::null;
        for (const auto entity : m_Scene->GetRegistry().view<Pillar::TagComponent, Pillar::TransformComponent>())
            if (!HasPicture(entity) && contains(entity))
                found = entity;
        return found == entt::null ? Pillar::Entity() : Pillar::Entity(found, m_Scene.get());
    }

    void ViewportPanel::DrawGizmos()
    {
        // Only draw gizmos if we have a selection
        if (!m_SelectionContext || !m_SelectionContext->HasSelection())
            return;

        auto selectedEntity = m_SelectionContext->GetPrimarySelection();
        if (!selectedEntity || !selectedEntity.HasComponent<Pillar::TransformComponent>())
            return;

        // Don't draw gizmo if in "None" mode
        if (m_GizmoMode == GizmoMode::None)
            return;

        // Get transform component
        auto& tc = selectedEntity.GetComponent<Pillar::TransformComponent>();

        // Setup ImGuizmo for this window
        ImGuizmo::SetOrthographic(!m_View.IsPerspective());
        ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
        ImGuizmo::SetRect(m_ViewportBounds[0].x, m_ViewportBounds[0].y, 
                         m_ViewportSize.x, m_ViewportSize.y);

        const Pillar::TransformComponent before = tc;
        if (m_EditorCamera.Is3D())
            ManipulateIn3D(selectedEntity, tc);
        else
            ManipulateIn2D(selectedEntity, tc);

        // One undo step covers the whole drag
        const bool isCurrentlyUsing = ImGuizmo::IsUsing();
        if (isCurrentlyUsing && !m_GizmoInUse)
        {
            m_GizmoInUse = true;
            m_GizmoStartTransform = before;
        }
        
        // Create undo command when gizmo manipulation ends
        if (!isCurrentlyUsing && m_GizmoInUse)
        {
            m_GizmoInUse = false;
            
            if (tc != m_GizmoStartTransform && m_EditorLayer)
            {
                const uint64_t id = selectedEntity.GetUUID();
                std::vector<TransformCommand::TransformState> oldStates{ { id, m_GizmoStartTransform } };
                std::vector<TransformCommand::TransformState> newStates{ { id, tc } };
                
                // Determine action name based on gizmo mode
                std::string actionName = "Transform";
                if (m_GizmoMode == GizmoMode::Translate)
                    actionName = "Move";
                else if (m_GizmoMode == GizmoMode::Rotate)
                    actionName = "Rotate";
                else if (m_GizmoMode == GizmoMode::Scale)
                    actionName = "Scale";
                
                auto command = std::make_unique<TransformCommand>(
                    m_EditorLayer, oldStates, newStates, actionName);
                m_EditorLayer->GetCommandHistory().ExecuteCommand(std::move(command));
            }
        }
    }

    void ViewportPanel::ManipulateIn2D(Pillar::Entity selectedEntity, Pillar::TransformComponent& tc)
    {
        const glm::mat4& viewMatrix = m_View.View;
        const glm::mat4& projectionMatrix = m_View.Projection;

        // Create transform matrix from 2D transform. The handles work in world space.
        const auto entity = static_cast<entt::entity>(selectedEntity);
        glm::mat4 transform = m_Scene->ComputeParentTransform(entity);
        transform = glm::translate(transform, glm::vec3(tc.Position.x, tc.Position.y, 0.0f));
        transform = glm::rotate(transform, tc.GetRotationZ(), glm::vec3(0.0f, 0.0f, 1.0f));
        transform = glm::scale(transform, glm::vec3(tc.Scale.x, tc.Scale.y, 1.0f));
        transform[3].z = 0.0f;
        const glm::vec2 oldLengths(glm::length(glm::vec2(transform[0])), glm::length(glm::vec2(transform[1])));

        // Determine gizmo operation
        ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
        if (m_GizmoMode == GizmoMode::Translate)
            operation = ImGuizmo::TRANSLATE;
        else if (m_GizmoMode == GizmoMode::Rotate)
            operation = ImGuizmo::ROTATE;
        else if (m_GizmoMode == GizmoMode::Scale)
            operation = ImGuizmo::SCALE;

        // For 2D, we only want to manipulate X and Y axes (hide Z axis)
        ImGuizmo::MODE mode = ImGuizmo::LOCAL;
        
        // Manipulate the gizmo
        bool snapping = Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_CONTROL) || 
                       Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_CONTROL);
        float snapValue = 0.5f; // 0.5 units for translate, 15 degrees for rotate, 0.5 for scale
        
        if (operation == ImGuizmo::ROTATE)
            snapValue = 15.0f;
        
        float snapValues[3] = { snapValue, snapValue, snapValue };

        // For 2D mode: The gizmo is viewed from looking down the Z axis
        // In orthographic projection, only X and Y axes will be prominently visible
        // The Z axis (blue) will appear as a dot/circle which we can ignore
        
        ImGuizmo::Manipulate(glm::value_ptr(viewMatrix), glm::value_ptr(projectionMatrix),
            operation, mode, glm::value_ptr(transform),
            nullptr, snapping ? snapValues : nullptr);

        // Write back only what this tool changes. That leaves depth and tilt alone, and moving a
        // flipped object can't disturb its rotation or scale.
        if (ImGuizmo::IsUsing())
        {
            const glm::vec2 xAxis(transform[0]);
            const glm::vec2 yAxis(transform[1]);
            if (operation == ImGuizmo::TRANSLATE)
                m_Scene->SetWorldPosition(entity, glm::vec2(transform[3]));
            else if (operation == ImGuizmo::SCALE && !selectedEntity.GetParent())
                tc.SetScale(std::copysign(glm::length(xAxis), tc.Scale.x), std::copysign(glm::length(yAxis), tc.Scale.y));
            else if (operation == ImGuizmo::SCALE)
            {
                // The parents' scale is in these lengths too, so grow by the same factor instead.
                if (oldLengths.x > 0.0f && oldLengths.y > 0.0f)
                    tc.ScaleBy(glm::vec2(glm::length(xAxis), glm::length(yAxis)) / oldLengths);
            }
            else if (glm::length(xAxis) > 0.0f)
                m_Scene->SetWorldRotationZ(entity, tc.Scale.x < 0.0f ? std::atan2(-xAxis.y, -xAxis.x) : std::atan2(xAxis.y, xAxis.x));
        }
    }

    void ViewportPanel::DrawGizmoToolbar()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 6));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 4));

        ImGuiWindowFlags toolbarFlags = ImGuiWindowFlags_NoScrollbar | 
                                        ImGuiWindowFlags_NoScrollWithMouse;

        ImGui::Begin("Transform Tools", nullptr, toolbarFlags);

        const auto button = [](const char* label, bool on, const char* tooltip) {
            ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(0.2f, 0.5f, 0.8f, 1.0f) : ImVec4(0.2f, 0.2f, 0.2f, 0.9f));
            const bool clicked = ImGui::Button(label, ImVec2(ImGui::CalcTextSize(label).x + 22.0f, 28.0f));
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);
            ImGui::SameLine();
            return clicked;
        };
        const auto toggle = [&](const char* label, bool& on, const char* tooltip) {
            if (button(label, on, tooltip))
                on = !on;
        };

        if (button("Select (Q)", m_GizmoMode == GizmoMode::None, "Click objects to select them"))
            m_GizmoMode = GizmoMode::None;
        if (button("Move (W)", m_GizmoMode == GizmoMode::Translate, "Drag an arrow to move the object. Hold Ctrl for whole steps."))
            m_GizmoMode = GizmoMode::Translate;
        if (button("Rotate (E)", m_GizmoMode == GizmoMode::Rotate, "Drag a ring to turn the object. Hold Ctrl for whole steps."))
            m_GizmoMode = GizmoMode::Rotate;
        if (button("Scale (R)", m_GizmoMode == GizmoMode::Scale, "Drag a handle to resize the object. Hold Ctrl for whole steps."))
            m_GizmoMode = GizmoMode::Scale;
        ImGui::Dummy(ImVec2(8, 28));
        ImGui::SameLine();

        if (button("3D view (3)", m_EditorCamera.Is3D(),
                   "Look at the scene from any side\n\nRight mouse button: look around, fly with W A S D Q E, Shift is faster\n"
                   "Middle mouse button: slide\nAlt + left mouse button: circle around\nMouse wheel: closer or away\nF: go to the selected object"))
            Set3D(!m_EditorCamera.Is3D());
        if (m_EditorCamera.Is3D())
            toggle("World axes", m_GizmoWorldAxes, "The handles follow the axes of the world instead of the object's own");
        toggle("Stats", m_ShowStats, "How long a frame takes and what is in it");
        if (!m_EditorCamera.Is3D())
        {
            toggle("2D lights", m_EnableLitPreview, "Show the scene with its 2D lights");
            toggle("Light shapes", m_ShowLightGizmos, "Show the reach of every 2D light");
            toggle("Ambient", m_ShowLightingSettings, "Ambient light and shadows of the 2D lights");
        }

        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    void ViewportPanel::DrawEntityLabels()
    {
        if (!m_ShowEntityLabels || !m_SelectionContext || !m_SelectionContext->HasSelection())
            return;
        if (m_ShowsGame && m_View.IsPerspective()) // As the player sees it
            return;

        auto& selected = m_SelectionContext->GetSelection();
        for (auto entityHandle : selected)
        {
            Pillar::Entity entity{ entityHandle, m_Scene.get() };
            if (entity && entity.HasComponent<Pillar::TagComponent>() && 
                entity.HasComponent<Pillar::TransformComponent>())
            {
                auto& tag = entity.GetComponent<Pillar::TagComponent>();
                
                DrawEntityNameLabel(entity, tag.Tag);
            }
        }
    }

    void ViewportPanel::DrawEntityNameLabel(entt::entity entity, const std::string& name)
    {
        // Convert world position to screen coordinates
        ImVec2 screenPos;
        if (!WorldToScreenImGui(m_Scene->GetWorldPosition(entity), screenPos))
            return;

        // Above the whole mesh, where it doesn't cover the handles
        if (const auto* renderer = m_Scene->GetRegistry().try_get<Pillar::MeshRendererComponent>(entity))
        {
            if (const auto& mesh = Pillar::AssetRegistry::Get().GetMesh(renderer->MeshID))
            {
                const glm::mat4 world = m_Scene->ComputeWorldTransform(entity);
                const auto& box = mesh->GetBox();
                screenPos.y -= 20.0f;
                for (int i = 0; i < 8; ++i)
                {
                    ImVec2 corner;
                    if (WorldToScreenImGui(world * glm::vec4(i & 1 ? box.Max.x : box.Min.x, i & 2 ? box.Max.y : box.Min.y, i & 4 ? box.Max.z : box.Min.z, 1.0f), corner))
                        screenPos.y = std::min(screenPos.y, corner.y);
                }
                // Stay inside the picture when the mesh fills it
                screenPos.y = std::max(screenPos.y, m_ViewportBounds[0].y + 50.0f);
            }
        }
        
        // Get ImGui draw list
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        
        // Calculate text size
        ImVec2 textSize = ImGui::CalcTextSize(name.c_str());
        
        // Position text above entity (offset by 20 pixels)
        ImVec2 textPos = ImVec2(screenPos.x - textSize.x * 0.5f, screenPos.y - textSize.y - 25.0f);
        
        // Draw background rectangle with rounded corners
        ImVec2 bgMin = ImVec2(textPos.x - 4.0f, textPos.y - 2.0f);
        ImVec2 bgMax = ImVec2(textPos.x + textSize.x + 4.0f, textPos.y + textSize.y + 2.0f);
        drawList->AddRectFilled(bgMin, bgMax, IM_COL32(0, 0, 0, 180), 3.0f);
        drawList->AddRect(bgMin, bgMax, IM_COL32(255, 180, 0, 200), 3.0f, 0, 1.0f);
        
        // Draw text
        drawList->AddText(textPos, IM_COL32(255, 255, 255, 255), name.c_str());
    }

    bool ViewportPanel::WorldToScreenImGui(const glm::vec3& worldPos, ImVec2& screenPos) const
    {
        const glm::vec4 clipSpace = m_View.GetViewProjection() * glm::vec4(worldPos, 1.0f);
        if (clipSpace.w <= 0.0f || clipSpace.z > clipSpace.w)
            return false; // Behind the camera

        const glm::vec2 ndc = glm::vec2(clipSpace) / clipSpace.w;
        screenPos = ImVec2(m_ViewportBounds[0].x + (ndc.x + 1.0f) * 0.5f * m_ViewportSize.x,
                           m_ViewportBounds[0].y + (1.0f - ndc.y) * 0.5f * m_ViewportSize.y);
        return true;
    }

    void ViewportPanel::ApplyNudge(const glm::vec2& nudge)
    {
        if (!m_SelectionContext || !m_Scene || !m_EditorLayer)
            return;

        auto& selected = m_SelectionContext->GetSelection();
        if (selected.empty())
            return;

        // Store old and new transform states for undo/redo
        std::vector<TransformCommand::TransformState> oldStates;
        std::vector<TransformCommand::TransformState> newStates;

        auto& registry = m_Scene->GetRegistry();

        for (auto entityHandle : selected)
        {
            if (!registry.valid(entityHandle))
                continue;

            // A child already moves with a selected parent
            bool movesWithParent = false;
            for (Pillar::Entity above = entityHandle.GetParent(); above && !movesWithParent; above = above.GetParent())
                movesWithParent = m_SelectionContext->IsSelected(above);

            if (!movesWithParent && registry.all_of<Pillar::TransformComponent>(entityHandle))
            {
                auto& transform = registry.get<Pillar::TransformComponent>(entityHandle);

                // Store old state
                oldStates.push_back({ entityHandle.GetUUID(), transform });

                // Apply nudge
                // In 3D, up and down go along the floor
                m_Scene->TranslateInWorld(entityHandle, m_EditorCamera.Is3D() ? glm::vec3(nudge.x, 0.0f, -nudge.y) : glm::vec3(nudge, 0.0f));

                // Store new state
                newStates.push_back({ entityHandle.GetUUID(), transform });
            }
        }

        // Create and execute undo command
        if (!oldStates.empty())
        {
            auto command = std::make_unique<TransformCommand>(
                m_EditorLayer, oldStates, newStates, "Nudge Entity"
            );
            m_EditorLayer->GetCommandHistory().ExecuteCommand(std::move(command));
        }
    }

    void ViewportPanel::DrawColliderGizmos()
    {
        if (!m_Scene)
            return;

        // Get all entities with colliders
        auto view = m_Scene->GetRegistry().view<Pillar::TransformComponent, Pillar::ColliderComponent>();

        for (auto entity : view)
        {
            auto& collider = view.get<Pillar::ColliderComponent>(entity);
            const float rotation = m_Scene->GetWorldRotationZ(entity);

            // Determine color based on selection and sensor status
            glm::vec4 color;
            Pillar::Entity e(entity, m_Scene.get());
            bool isSelected = m_SelectionContext && m_SelectionContext->IsSelected(e);

            if (collider.IsSensor)
            {
                // Sensors are yellow/orange
                color = isSelected ? glm::vec4(1.0f, 0.8f, 0.0f, 0.6f) : glm::vec4(1.0f, 0.8f, 0.0f, 0.3f);
            }
            else
            {
                // Regular colliders: green when selected, blue otherwise
                color = isSelected ? glm::vec4(0.0f, 1.0f, 0.0f, 0.6f) : glm::vec4(0.0f, 0.5f, 1.0f, 0.4f);
            }

            // Rotate the collider offset by the entity's rotation
            float cosR = glm::cos(rotation);
            float sinR = glm::sin(rotation);
            glm::vec2 rotatedOffset = glm::vec2(
                collider.Offset.x * cosR - collider.Offset.y * sinR,
                collider.Offset.x * sinR + collider.Offset.y * cosR
            );

            // Calculate world position (transform + rotated offset)
            glm::vec2 worldPos = glm::vec2(m_Scene->GetWorldPosition(entity)) + rotatedOffset;

            // Draw based on shape type
            switch (collider.Type)
            {
            case Pillar::ColliderType::Circle:
            {
                Pillar::Renderer2D::DrawCircle(worldPos, collider.Radius, color, 32, 2.0f);
                break;
            }

            case Pillar::ColliderType::Box:
            {
                glm::vec2 size = collider.HalfExtents * 2.0f;
                DrawWireBox(worldPos, size, rotation, color);
                break;
            }

            case Pillar::ColliderType::Polygon:
            {
                // Draw polygon outline
                if (collider.Vertices.size() >= 3)
                {
                    for (size_t i = 0; i < collider.Vertices.size(); i++)
                    {
                        size_t nextIdx = (i + 1) % collider.Vertices.size();
                        
                        // Rotate vertices by transform rotation
                        glm::vec2 v1 = collider.Vertices[i];
                        glm::vec2 v2 = collider.Vertices[nextIdx];
                        
                        glm::vec2 rotatedV1 = glm::vec2(
                            v1.x * cosR - v1.y * sinR,
                            v1.x * sinR + v1.y * cosR
                        );
                        glm::vec2 rotatedV2 = glm::vec2(
                            v2.x * cosR - v2.y * sinR,
                            v2.x * sinR + v2.y * cosR
                        );
                        
                        glm::vec2 start = worldPos + rotatedV1;
                        glm::vec2 end = worldPos + rotatedV2;
                        
                        Pillar::Renderer2D::DrawLine(start, end, color, 2.0f);
                    }
                }
                break;
            }
            }
        }
    }

    void ViewportPanel::DrawRigidbodyGizmos()
    {
        if (!m_Scene)
            return;

        const bool isPlaying = m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Play;
        const Pillar::PhysicsSystem* physics = isPlaying ? m_Scene->GetPhysicsSystem() : nullptr;

        // Get all entities with rigidbodies
        auto view = m_Scene->GetRegistry().view<Pillar::TransformComponent, Pillar::RigidbodyComponent>();

        for (auto entity : view)
        {
            const glm::vec2 position(m_Scene->GetWorldPosition(entity));
            auto& rb = view.get<Pillar::RigidbodyComponent>(entity);

            Pillar::Entity e(entity, m_Scene.get());
            bool isSelected = m_SelectionContext && m_SelectionContext->IsSelected(e);

            // Determine body type color
            glm::vec4 bodyColor;
            switch (rb.BodyType)
            {
            case Pillar::BodyType::Static:
                // Static: Gray
                bodyColor = glm::vec4(0.7f, 0.7f, 0.7f, 0.9f);
                break;
            case Pillar::BodyType::Kinematic:
                // Kinematic: Cyan/Blue
                bodyColor = glm::vec4(0.3f, 0.7f, 1.0f, 0.9f);
                break;
            case Pillar::BodyType::Dynamic:
                // Dynamic: Bright Green
                bodyColor = glm::vec4(0.4f, 1.0f, 0.4f, 0.9f);
                break;
            }

            // Modify color based on body state (play mode only)
            if (physics)
            {
                if (!rb.IsEnabled)
                {
                    // Inactive: Bright Red
                    bodyColor = glm::vec4(1.0f, 0.3f, 0.3f, 0.9f);
                }
                else if (rb.BodyType != Pillar::BodyType::Static && !physics->IsAwake(entity))
                {
                    // Sleeping: Desaturate and dim
                    bodyColor.r *= 0.5f;
                    bodyColor.g *= 0.5f;
                    bodyColor.b *= 0.5f;
                    bodyColor.a = 0.6f;
                }
            }

            // Make selected bodies even brighter with white outline
            if (isSelected)
            {
                bodyColor.a = 1.0f;
            }

            // === BODY TYPE INDICATOR ===
            // Draw a small circle or icon at the entity center
            float indicatorSize = 0.12f;

            // Draw dark background for contrast
            glm::vec4 bgColor(0.0f, 0.0f, 0.0f, 0.6f);

            if (rb.BodyType == Pillar::BodyType::Static)
            {
                // Static: Filled square (immovable)
                Pillar::Renderer2D::DrawCircle(position, indicatorSize * 1.2f, bgColor, 4, 0.0f);
                Pillar::Renderer2D::DrawCircle(position, indicatorSize, bodyColor, 4, 0.0f);
            }
            else if (rb.BodyType == Pillar::BodyType::Kinematic)
            {
                // Kinematic: Filled diamond shape (controlled movement)
                float halfSize = indicatorSize;
                glm::vec2 top = position + glm::vec2(0.0f, halfSize);
                glm::vec2 right = position + glm::vec2(halfSize, 0.0f);
                glm::vec2 bottom = position + glm::vec2(0.0f, -halfSize);
                glm::vec2 left = position + glm::vec2(-halfSize, 0.0f);

                // Background
                Pillar::Renderer2D::DrawLine(top, right, bgColor, 4.0f);
                Pillar::Renderer2D::DrawLine(right, bottom, bgColor, 4.0f);
                Pillar::Renderer2D::DrawLine(bottom, left, bgColor, 4.0f);
                Pillar::Renderer2D::DrawLine(left, top, bgColor, 4.0f);

                // Main shape
                Pillar::Renderer2D::DrawLine(top, right, bodyColor, 3.0f);
                Pillar::Renderer2D::DrawLine(right, bottom, bodyColor, 3.0f);
                Pillar::Renderer2D::DrawLine(bottom, left, bodyColor, 3.0f);
                Pillar::Renderer2D::DrawLine(left, top, bodyColor, 3.0f);
            }
            else // Dynamic
            {
                // Dynamic: Filled circle (fully simulated)
                Pillar::Renderer2D::DrawCircle(position, indicatorSize * 1.3f, bgColor, 16, 0.0f);
                Pillar::Renderer2D::DrawCircle(position, indicatorSize, bodyColor, 16, 0.0f);
            }

            // === VELOCITY VECTOR (Play Mode, Dynamic Bodies Only) ===
            if (physics && rb.BodyType == Pillar::BodyType::Dynamic)
            {
                glm::vec2 velDir(physics->GetLinearVelocity(entity));
                const float speed = glm::length(velDir);

                // Only draw if moving significantly
                if (speed > 0.5f)
                {
                    // Scale velocity for visibility (clamp to reasonable length)
                    float arrowLength = glm::min(speed * 0.05f, 1.5f);
                    velDir /= speed;

                    glm::vec2 arrowEnd = position + velDir * arrowLength;

                    // Color based on speed (green -> yellow -> red)
                    glm::vec4 velColor;
                    if (speed < 10.0f)
                        velColor = glm::vec4(0.4f, 1.0f, 0.4f, 1.0f); // Bright Green: slow
                    else if (speed < 20.0f)
                        velColor = glm::vec4(1.0f, 1.0f, 0.2f, 1.0f); // Bright Yellow: medium
                    else
                        velColor = glm::vec4(1.0f, 0.4f, 0.2f, 1.0f); // Bright Red: fast

                    // Draw background shadow for contrast
                    glm::vec4 shadowColor(0.0f, 0.0f, 0.0f, 0.7f);
                    Pillar::Renderer2D::DrawLine(position, arrowEnd, shadowColor, 4.0f);

                    // Draw arrow shaft (thicker, more visible)
                    Pillar::Renderer2D::DrawLine(position, arrowEnd, velColor, 3.0f);

                    // Draw filled arrowhead (triangle)
                    float arrowheadSize = 0.15f;
                    glm::vec2 perpendicular(-velDir.y, velDir.x);
                    glm::vec2 arrowBase = arrowEnd - velDir * arrowheadSize;
                    glm::vec2 arrowLeft = arrowBase + perpendicular * arrowheadSize * 0.6f;
                    glm::vec2 arrowRight = arrowBase - perpendicular * arrowheadSize * 0.6f;

                    // Shadow
                    Pillar::Renderer2D::DrawLine(arrowEnd, arrowLeft, shadowColor, 4.0f);
                    Pillar::Renderer2D::DrawLine(arrowEnd, arrowRight, shadowColor, 4.0f);
                    Pillar::Renderer2D::DrawLine(arrowLeft, arrowRight, shadowColor, 4.0f);

                    // Main arrowhead
                    Pillar::Renderer2D::DrawLine(arrowEnd, arrowLeft, velColor, 3.0f);
                    Pillar::Renderer2D::DrawLine(arrowEnd, arrowRight, velColor, 3.0f);
                    Pillar::Renderer2D::DrawLine(arrowLeft, arrowRight, velColor, 3.0f);
                }

                // === CENTER OF MASS INDICATOR ===
                // Draw filled circle at center of mass
                const glm::vec2 comPos(physics->GetCenterOfMass(entity));
                float comSize = 0.06f;
                glm::vec4 comColor(1.0f, 0.6f, 0.1f, 1.0f); // Bright Orange

                // Dark background for contrast
                Pillar::Renderer2D::DrawCircle(comPos, comSize * 1.5f, glm::vec4(0.0f, 0.0f, 0.0f, 0.7f), 12, 0.0f);
                // Filled circle
                Pillar::Renderer2D::DrawCircle(comPos, comSize, comColor, 12, 0.0f);
            }
        }
    }

    void ViewportPanel::DrawWireBox(const glm::vec2& position, const glm::vec2& size, float rotation, const glm::vec4& color)
        {
            // For axis-aligned boxes, use DrawRect for efficiency
            if (rotation == 0.0f)
            {
                Pillar::Renderer2D::DrawRect(position, size, color, 2.0f);
                return;
            }

            // For rotated boxes, manually draw four lines
            float halfWidth = size.x * 0.5f;
            float halfHeight = size.y * 0.5f;

            // Calculate rotated corner positions
            float cosR = glm::cos(rotation);
            float sinR = glm::sin(rotation);

            // Local corner positions (relative to center)
            glm::vec2 corners[4] = {
                { -halfWidth, -halfHeight },  // Bottom-left
                {  halfWidth, -halfHeight },  // Bottom-right
                {  halfWidth,  halfHeight },  // Top-right
                { -halfWidth,  halfHeight }   // Top-left
            };

            // Rotate and translate corners to world space
            glm::vec2 worldCorners[4];
            for (int i = 0; i < 4; i++)
            {
                worldCorners[i] = glm::vec2(
                    position.x + corners[i].x * cosR - corners[i].y * sinR,
                    position.y + corners[i].x * sinR + corners[i].y * cosR
                );
            }

            // Draw four edges
            for (int i = 0; i < 4; i++)
            {
                int nextIdx = (i + 1) % 4;
                Pillar::Renderer2D::DrawLine(worldCorners[i], worldCorners[nextIdx], color, 2.0f);
            }
        }
    }


