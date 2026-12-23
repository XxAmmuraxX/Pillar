#pragma once

#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Events/Event.h"
#include "Pillar/Events/MouseEvent.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace PillarEditor {

    // Looks at the scene from the front in 2D. In 3D it can go anywhere:
    //   right mouse button   look around, and fly with W A S D, Q (down) and E (up)
    //   middle mouse button  slide sideways
    //   Alt + left button    circle around the point it looks at
    //   wheel                move closer or away; while flying, change the speed
    class EditorCamera
    {
    public:
        EditorCamera();
        EditorCamera(float aspectRatio);

        void OnUpdate(float deltaTime);
        void OnEvent(Pillar::Event& e);

        void SetViewportSize(float width, float height);
        void FocusOnPosition(const glm::vec2& position);

        bool Is3D() const { return m_3D; }
        void Set3D(bool enabled) { m_3D = enabled; }
        // Moves the 3D camera back until a ball of this size fills most of the view.
        void Focus3D(const glm::vec3& center, float radius);
        void Reset3D();
        // Of the mode it is in.
        Pillar::SceneView GetView() const;
        glm::vec3 GetEye() const { return m_Eye; }
        float GetFlySpeed() const { return m_FlySpeed; }
        // Letter keys steer the camera then, and must not do anything else.
        bool IsFlying() const { return m_Drag == Drag::Look; }
        bool IsMoving() const { return m_IsPanning || m_Drag != Drag::None; }

        const Pillar::OrthographicCamera& GetCamera() const { return m_Camera; }
        Pillar::OrthographicCamera& GetCamera() { return m_Camera; }

        float GetZoomLevel() const { return m_ZoomLevel; }
        void SetZoomLevel(float level);

        const glm::vec3& GetPosition() const { return m_Position; }
        void SetPosition(const glm::vec3& position);

        // Settings
        void SetPanSpeed(float speed) { m_PanSpeed = speed; }
        void SetZoomSpeed(float speed) { m_ZoomSpeed = speed; }
        float GetPanSpeed() const { return m_PanSpeed; }
        float GetZoomSpeed() const { return m_ZoomSpeed; }

    private:
        bool OnMouseScrolled(Pillar::MouseScrolledEvent& e);
        void UpdateProjection();
        void UpdateView();
        void Update3D(float deltaTime, const glm::vec2& mouse);
        glm::quat GetOrientation() const;

    private:
        Pillar::OrthographicCamera m_Camera;
        
        glm::vec3 m_Position = { 0.0f, 0.0f, 0.0f };
        float m_ZoomLevel = 5.0f;  // Default zoom to see more of the scene
        float m_AspectRatio = 16.0f / 9.0f;

        float m_ViewportWidth = 1280.0f;
        float m_ViewportHeight = 720.0f;

        // Camera controls
        float m_PanSpeed = 1.0f;
        float m_ZoomSpeed = 0.15f;  // Increased for better responsiveness
        float m_MinZoom = 0.5f;
        float m_MaxZoom = 50.0f;

        // Mouse state for panning
        bool m_IsPanning = false;
        glm::vec2 m_LastMousePosition = { 0.0f, 0.0f };

        // 3D
        enum class Drag { None, Look, Slide, Circle };
        static constexpr float FieldOfView = 0.8726646f; // 50 degrees
        bool m_3D = false;
        Drag m_Drag = Drag::None;
        glm::vec3 m_Eye{ 0.0f };
        float m_Yaw = 0.0f;   // Radians to the left of -Z
        float m_Pitch = 0.0f; // Radians up
        float m_Distance = 8.0f; // To the point that Circle goes around
        float m_FlySpeed = 6.0f; // Units per second
    };

}
