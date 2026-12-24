#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace Pillar {

    // Every projection in the engine uses reversed depth: 1 at the near plane, falling to 0 far away.
    // Clear depth to 0 and test with CompareOp::Greater (both are the defaults).
    // Floats are most precise near 0, which evens out perspective crowding distant depths together.

    // Right-handed view space: the camera looks down -Z.
    inline glm::mat4 OrthographicProjection(float left, float right, float bottom, float top, float nearClip, float farClip)
    {
        return glm::ortho(left, right, bottom, top, farClip, nearClip);
    }

    // The vertical field of view is in radians. There is no far plane: depth is nearClip / distance.
    inline glm::mat4 PerspectiveProjection(float verticalFov, float aspectRatio, float nearClip)
    {
        const float scale = 1.0f / std::tan(verticalFov * 0.5f);
        glm::mat4 projection(0.0f);
        projection[0][0] = scale / aspectRatio;
        projection[1][1] = scale;
        projection[2][3] = -1.0f;
        projection[3][2] = nearClip;
        return projection;
    }

}
