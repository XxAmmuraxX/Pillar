#include "EditorCamera.h"
#include "Pillar/Input.h"
#include "Pillar/KeyCodes.h"
#include "Pillar/Renderer/Projection.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace PillarEditor {

    EditorCamera::EditorCamera()
        : m_Camera(-m_AspectRatio * m_ZoomLevel, m_AspectRatio * m_ZoomLevel, -m_ZoomLevel, m_ZoomLevel)
    {
        UpdateProjection();
        UpdateView();
        Reset3D();
    }

    EditorCamera::EditorCamera(float aspectRatio)
        : m_AspectRatio(aspectRatio),
          m_Camera(-aspectRatio * m_ZoomLevel, aspectRatio * m_ZoomLevel, -m_ZoomLevel, m_ZoomLevel)
    {
        UpdateProjection();
        UpdateView();
        Reset3D();
    }

    void EditorCamera::OnUpdate(float deltaTime)
    {
        // Get current mouse position
        auto [mouseX, mouseY] = Pillar::Input::GetMousePosition();
        glm::vec2 currentMousePos = { mouseX, mouseY };
        if (m_3D || m_Drag != Drag::None)
        {
            m_IsPanning = false;
            Update3D(deltaTime, currentMousePos);
            return;
        }

        // Middle mouse button panning
        if (Pillar::Input::IsMouseButtonPressed(2)) // Middle mouse button
        {
            if (!m_IsPanning)
            {
                m_IsPanning = true;
                m_LastMousePosition = currentMousePos;
            }
            else
            {
                glm::vec2 delta = currentMousePos - m_LastMousePosition;
                
                // Convert screen delta to world space delta
                // The conversion factor depends on viewport size and zoom level
                float worldUnitsPerPixelX = (2.0f * m_AspectRatio * m_ZoomLevel) / m_ViewportWidth;
                float worldUnitsPerPixelY = (2.0f * m_ZoomLevel) / m_ViewportHeight;

                m_Position.x -= delta.x * worldUnitsPerPixelX * m_PanSpeed;
                m_Position.y += delta.y * worldUnitsPerPixelY * m_PanSpeed;  // Y is inverted
                
                m_LastMousePosition = currentMousePos;
                UpdateView();
            }
        }
        else
        {
            m_IsPanning = false;
        }
    }

    void EditorCamera::OnEvent(Pillar::Event& e)
    {
        Pillar::EventDispatcher dispatcher(e);
        dispatcher.Dispatch<Pillar::MouseScrolledEvent>(
            [this](Pillar::MouseScrolledEvent& event) { return OnMouseScrolled(event); }
        );
    }

    glm::quat EditorCamera::GetOrientation() const
    {
        return glm::angleAxis(m_Yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(m_Pitch, glm::vec3(1, 0, 0));
    }

    void EditorCamera::Update3D(float deltaTime, const glm::vec2& mouse)
    {
        using Pillar::Input;
        const bool alt = Input::IsKeyPressed(PIL_KEY_LEFT_ALT) || Input::IsKeyPressed(PIL_KEY_RIGHT_ALT);
        const Drag drag = !m_3D ? Drag::None
            : Input::IsMouseButtonPressed(1) ? Drag::Look
            : Input::IsMouseButtonPressed(2) ? Drag::Slide
            : Input::IsMouseButtonPressed(0) && (alt || m_Drag == Drag::Circle) ? Drag::Circle : Drag::None;
        if (drag != m_Drag)
        {
            // Hidden while flying, so that it can't run into the edge of the screen.
            Input::SetCursorMode(drag == Drag::Look ? Pillar::CursorMode::Locked : Pillar::CursorMode::Normal);
            m_Drag = drag;
            m_LastMousePosition = mouse;
            return;
        }
        if (drag == Drag::None)
            return;

        const glm::vec2 delta = mouse - m_LastMousePosition;
        m_LastMousePosition = mouse;
        if (drag == Drag::Slide)
        {
            const float unitsPerPixel = 2.0f * m_Distance * std::tan(FieldOfView * 0.5f) / m_ViewportHeight;
            m_Eye += GetOrientation() * glm::vec3(-delta.x, delta.y, 0.0f) * unitsPerPixel;
            return;
        }

        const glm::vec3 center = m_Eye + GetOrientation() * glm::vec3(0, 0, -m_Distance);
        constexpr float radiansPerPixel = 0.004f;
        m_Yaw = std::remainder(m_Yaw - delta.x * radiansPerPixel, glm::two_pi<float>());
        m_Pitch = std::clamp(m_Pitch - delta.y * radiansPerPixel, -1.55f, 1.55f); // Not quite straight up or down
        if (drag == Drag::Circle)
        {
            m_Eye = center + GetOrientation() * glm::vec3(0, 0, m_Distance);
            return;
        }

        const auto key = [](int positive, int negative) {
            return float(Input::IsKeyPressed(positive)) - float(Input::IsKeyPressed(negative));
        };
        const glm::vec3 direction = GetOrientation() * glm::vec3(key(PIL_KEY_D, PIL_KEY_A), 0.0f, key(PIL_KEY_S, PIL_KEY_W)) +
                                    glm::vec3(0.0f, key(PIL_KEY_E, PIL_KEY_Q), 0.0f);
        if (glm::length(direction) > 0.0f)
        {
            const bool fast = Input::IsKeyPressed(PIL_KEY_LEFT_SHIFT) || Input::IsKeyPressed(PIL_KEY_RIGHT_SHIFT);
            m_Eye += glm::normalize(direction) * (m_FlySpeed * (fast ? 4.0f : 1.0f) * std::min(deltaTime, 0.1f));
        }
    }

    Pillar::SceneView EditorCamera::GetView() const
    {
        if (!m_3D)
            return { m_Camera.GetViewMatrix(), m_Camera.GetProjectionMatrix() };
        const glm::mat4 view = glm::mat4_cast(glm::conjugate(GetOrientation())) * glm::translate(glm::mat4(1.0f), -m_Eye);
        return { view, Pillar::PerspectiveProjection(FieldOfView, m_AspectRatio, 0.05f) };
    }

    void EditorCamera::Focus3D(const glm::vec3& center, float radius)
    {
        const float narrowest = std::min(1.0f, m_AspectRatio);
        m_Distance = std::max(radius, 0.05f) * 1.3f / (std::sin(FieldOfView * 0.5f) * narrowest);
        m_Eye = center + GetOrientation() * glm::vec3(0, 0, m_Distance);
    }

    void EditorCamera::Reset3D()
    {
        m_Yaw = 0.6f;
        m_Pitch = -0.45f;
        m_FlySpeed = 6.0f;
        Focus3D(glm::vec3(0.0f), 3.0f);
    }

    bool EditorCamera::OnMouseScrolled(Pillar::MouseScrolledEvent& e)
    {
        if (m_3D)
        {
            if (IsFlying())
                m_FlySpeed = std::clamp(m_FlySpeed * std::pow(1.2f, e.GetYOffset()), 0.1f, 1000.0f);
            else
            {
                const float distance = std::max(m_Distance * std::pow(0.85f, e.GetYOffset()), 0.05f);
                m_Eye += GetOrientation() * glm::vec3(0, 0, distance - m_Distance);
                m_Distance = distance;
            }
            return true;
        }

        // Zoom speed is proportional to current zoom level for smooth feel
        float zoomFactor = 1.0f - e.GetYOffset() * m_ZoomSpeed;
        zoomFactor = std::clamp(zoomFactor, 0.8f, 1.2f);  // Clamp to prevent extreme jumps
        
        float newZoom = m_ZoomLevel * zoomFactor;
        m_ZoomLevel = std::clamp(newZoom, m_MinZoom, m_MaxZoom);
        
        UpdateProjection();
        return true;  // Consume the event so it doesn't propagate
    }

    void EditorCamera::SetViewportSize(float width, float height)
    {
        if (width <= 0 || height <= 0)
            return;

        m_ViewportWidth = width;
        m_ViewportHeight = height;
        m_AspectRatio = width / height;
        UpdateProjection();
    }

    void EditorCamera::FocusOnPosition(const glm::vec2& position)
    {
        m_Position.x = position.x;
        m_Position.y = position.y;
        UpdateView();
    }

    void EditorCamera::SetZoomLevel(float level)
    {
        m_ZoomLevel = std::clamp(level, m_MinZoom, m_MaxZoom);
        UpdateProjection();
    }

    void EditorCamera::SetPosition(const glm::vec3& position)
    {
        m_Position = position;
        UpdateView();
    }

    void EditorCamera::UpdateProjection()
    {
        float left = -m_AspectRatio * m_ZoomLevel;
        float right = m_AspectRatio * m_ZoomLevel;
        float bottom = -m_ZoomLevel;
        float top = m_ZoomLevel;
        
        m_Camera.SetProjection(left, right, bottom, top);
    }

    void EditorCamera::UpdateView()
    {
        m_Camera.SetPosition(m_Position);
    }

}
