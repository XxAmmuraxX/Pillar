#pragma once

#include "Pillar/Core.h"

#include <glm/glm.hpp>

namespace Pillar {

    // Right-handed camera: X right, Y up, looking down -Z by default. Sees to any distance beyond the near plane.
    class PIL_API PerspectiveCamera
    {
    public:
        // The vertical field of view is in radians. Aspect ratio is width / height.
        PerspectiveCamera(float verticalFov, float aspectRatio, float nearClip = 0.1f);

        // Ignored unless finite and positive, so a minimized viewport keeps the last projection.
        void SetAspectRatio(float aspectRatio);

        // The target must differ from the position, and up must not be parallel to the view direction.
        void LookAt(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up = { 0.0f, 1.0f, 0.0f });

        float GetAspectRatio() const { return m_AspectRatio; }
        const glm::vec3& GetPosition() const { return m_Position; }

        const glm::mat4& GetProjectionMatrix() const { return m_ProjectionMatrix; }
        const glm::mat4& GetViewMatrix() const { return m_ViewMatrix; }
        const glm::mat4& GetViewProjectionMatrix() const { return m_ViewProjectionMatrix; }

    private:
        void RecalculateProjection();

        float m_VerticalFov;
        float m_AspectRatio;
        float m_NearClip;
        glm::vec3 m_Position{ 0.0f };
        glm::mat4 m_ProjectionMatrix{ 1.0f };
        glm::mat4 m_ViewMatrix{ 1.0f };
        glm::mat4 m_ViewProjectionMatrix{ 1.0f };
    };

}
