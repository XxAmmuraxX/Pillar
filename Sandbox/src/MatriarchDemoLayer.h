#pragma once

#include "Pillar.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"
#include "Pillar/Renderer/Projection.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <memory>

// The Matriarch as a print: an ordinary scene with shadows and lamps, and screen effects over it.
class MatriarchDemoLayer : public Pillar::Layer
{
public:
    MatriarchDemoLayer() : Layer("MatriarchDemoLayer") {}

    void OnAttach() override
    {
        m_Scene = std::make_unique<Pillar::Scene>("Matriarch");
        m_Ready = m_Street.Load(*m_Scene);
        m_Torch = m_Scene->CreateEntity("Torch");
        m_Torch.GetComponent<Pillar::TransformComponent>().Position = { 13.0f, 2.0f, 26.0f };
        auto& torch = m_Torch.AddComponent<Pillar::LampComponent>();
        torch.Shape = Pillar::LampShape::Spot;
        torch.Color = { 1.0f, 0.86f, 0.62f };
        torch.Range = 130.0f;
        torch.InnerAngle = 0.24f;
        torch.OuterAngle = 0.42f;
        torch.CastsShadows = true;
        m_Effects.Init();
        Reset();
        PIL_INFO("Matriarch: F1 panel, P print in dots, L ink lines, F night and a torch, G smooth print, T three colours, H street, arrows turn, W/S nearer and farther, R reset, Esc close");
    }

    void OnDetach() override
    {
        m_Street = {};
        m_Torch = {};
        m_Scene.reset();
    }

    void OnUpdate(float dt) override
    {
        if (!ImGui::GetIO().WantTextInput)
            HandleKeys(std::min(dt, 0.1f));
        if (!m_Ready)
            return;

        const float width = static_cast<float>(Pillar::Renderer::GetFrameWidth()), height = static_cast<float>(Pillar::Renderer::GetFrameHeight());
        if (width == 0.0f || height == 0.0f)
            return;
        const Pillar::SceneView view = GetView(m_Yaw, m_Pitch, m_Distance, width / height);
        m_Street.SetSundownLight(m_Effects.Stipple->IsEnabled());
        m_Street.SetNight(m_HasTorch);
        MoveTorch(view, { width, height });
        m_Effects.Backdrop->SetView(view, m_ShowStreet && !m_HasTorch);
        m_Effects.Render(*m_Scene, view, glm::vec4(0.0f));
    }

    void OnImGuiRender() override
    {
        if (m_Ready && !m_ShowPanel)
            return;
        ImGui::SetNextWindowSizeConstraints({ 340.0f, 0.0f }, { 480.0f, ImGui::GetMainViewport()->WorkSize.y });
        if (ImGui::Begin("The Matriarch", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (!m_Ready)
                ImGui::TextUnformatted("The models are missing. See the log.");
            else
            {
                if (ImGui::Checkbox("Street (H)", &m_ShowStreet))
                    m_Street.ShowStreet(m_ShowStreet);
                ImGui::SameLine();
                ImGui::Checkbox("Shadows", &Pillar::Renderer3D::GetOptions().Shadows);
                ImGui::Checkbox("Night, and a torch that points at the mouse (F)", &m_HasTorch);
                ImGui::Separator();
                m_Effects.DrawControls();
                ImGui::Separator();
                if (ImGui::Button("Reset (R)"))
                    Reset();
                ImGui::SameLine();
                ImGui::TextUnformatted("Arrows turn, W/S nearer and farther");
            }
        }
        ImGui::End();
    }

    // The camera the scene was made for: 44.6 mm at 3:2. It steps back in narrow windows, so that
    // the legs stay in the picture.
    static Pillar::SceneView GetView(float yaw, float pitch, float distance, float aspect)
    {
        const glm::vec3 target(0.0f, 8.35f, 0.0f);
        const glm::vec3 eye = target + distance * glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
        const float angle = 2.0f * std::atan(12.0f / 44.6f * std::max(1.0f, 1.5f / aspect));
        return { glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f)), Pillar::PerspectiveProjection(angle, aspect, 0.1f) };
    }

    static constexpr float StartPitch = -0.119f, StartDistance = 38.27f;

private:
    void HandleKeys(float dt)
    {
        using Pillar::Input;
        if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
            Pillar::Application::Get().Close();
        if (Input::IsKeyJustPressed(PIL_KEY_F1))
            m_ShowPanel = !m_ShowPanel;
        if (Input::IsKeyJustPressed(PIL_KEY_L))
            m_Effects.InkLines->SetEnabled(!m_Effects.InkLines->IsEnabled());
        if (Input::IsKeyJustPressed(PIL_KEY_P))
            m_Effects.SwitchPrint(*m_Effects.Stipple);
        if (Input::IsKeyJustPressed(PIL_KEY_G))
            m_Effects.SwitchPrint(*m_Effects.Gradient);
        if (Input::IsKeyJustPressed(PIL_KEY_T))
            m_Effects.Threshold->SetEnabled(!m_Effects.Threshold->IsEnabled());
        if (Input::IsKeyJustPressed(PIL_KEY_H))
            m_Street.ShowStreet(m_ShowStreet = !m_ShowStreet);
        if (Input::IsKeyJustPressed(PIL_KEY_F))
            m_HasTorch = !m_HasTorch;
        if (Input::IsKeyJustPressed(PIL_KEY_R))
            Reset();

        const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
        m_Yaw += dt * 0.6f * key(PIL_KEY_RIGHT, PIL_KEY_LEFT);
        m_Distance = std::clamp(m_Distance + dt * 12.0f * key(PIL_KEY_S, PIL_KEY_W), 13.0f, 60.0f);
        m_Pitch = std::clamp(m_Pitch + dt * 0.5f * key(PIL_KEY_UP, PIL_KEY_DOWN), std::asin(-7.85f / m_Distance), 1.35f); // Stays above the road
    }

    // It stands on the right side of the road, so that her shadow falls on the houses to the left.
    void MoveTorch(const Pillar::SceneView& view, const glm::vec2& size)
    {
        m_Torch.GetComponent<Pillar::LampComponent>().Intensity = m_HasTorch ? 900.0f : 0.0f;
        if (!m_HasTorch || ImGui::GetIO().WantCaptureMouse)
            return;
        const auto [x, y] = Pillar::Input::GetMousePosition();
        const glm::vec2 mouse = glm::clamp(glm::vec2(x, y) / size * 2.0f - 1.0f, -1.0f, 1.0f);
        // What the mouse points at, as far away as she is. The camera sees nothing closer than 0.1.
        const glm::vec4 target = glm::inverse(view.GetViewProjection()) * glm::vec4(mouse.x, -mouse.y, 0.1f / m_Distance, 1.0f);
        m_Torch.GetComponent<Pillar::TransformComponent>().LookAt(glm::vec3(target) / target.w);
    }

    void Reset()
    {
        m_Yaw = 0.0f;
        m_Pitch = StartPitch;
        m_Distance = StartDistance;
        m_Street.ShowStreet(m_ShowStreet = true);
        m_HasTorch = false;
        m_Effects.ResetLook();
        m_Effects.Backdrop->SetEnabled(true);
        m_Effects.InkLines->SetEnabled(true);
        m_Effects.Stipple->SetEnabled(true);
        m_Effects.Gradient->SetEnabled(false);
    }

    std::unique_ptr<Pillar::Scene> m_Scene;
    MatriarchStreet m_Street;
    Pillar::Entity m_Torch;
    ScreenEffects m_Effects;
    float m_Yaw = 0.0f, m_Pitch = StartPitch, m_Distance = StartDistance;
    bool m_Ready = false, m_ShowStreet = true, m_ShowPanel = false, m_HasTorch = false;
};
