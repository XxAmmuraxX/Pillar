#include "Pillar/Renderer/PerspectiveCamera.h"

#include "Pillar/Renderer/Projection.h"

#include <cmath>

namespace Pillar {

    PerspectiveCamera::PerspectiveCamera(float verticalFov, float aspectRatio, float nearClip)
        : m_VerticalFov(verticalFov), m_AspectRatio(aspectRatio), m_NearClip(nearClip)
    {
        RecalculateProjection();
    }

    void PerspectiveCamera::SetAspectRatio(float aspectRatio)
    {
        if (!std::isfinite(aspectRatio) || aspectRatio <= 0.0f)
            return;
        m_AspectRatio = aspectRatio;
        RecalculateProjection();
    }

    void PerspectiveCamera::LookAt(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up)
    {
        m_Position = position;
        m_ViewMatrix = glm::lookAt(position, target, up);
        m_ViewProjectionMatrix = m_ProjectionMatrix * m_ViewMatrix;
    }

    void PerspectiveCamera::RecalculateProjection()
    {
        m_ProjectionMatrix = PerspectiveProjection(m_VerticalFov, m_AspectRatio, m_NearClip);
        m_ViewProjectionMatrix = m_ProjectionMatrix * m_ViewMatrix;
    }

}
