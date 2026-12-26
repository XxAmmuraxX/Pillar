#pragma once

#include "Pillar/Core.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace Pillar {

    // The part of the world a camera sees, for skipping what lies outside. It is enclosed by flat
    // walls: a box for an orthographic camera and a pyramid for a perspective one.
    class PIL_API ViewVolume
    {
    public:
        ViewVolume() = default;
        // Works for the matrices of Projection.h, where depth is 1 at the near end and 0 far away.
        explicit ViewVolume(const glm::mat4& viewProjection);

        // Whether any part of the ball may be visible. Near a corner it can say yes too often.
        bool Touches(const glm::vec3& center, float radius) const
        {
            for (uint32_t i = 0; i < m_Count; ++i)
                if (glm::dot(glm::vec3(m_Walls[i]), center) + m_Walls[i].w < -radius)
                    return false;
            return true;
        }
        // The same for anything whose corners these are and that is nowhere hollow. It can also say yes too often.
        bool TouchesAny(const glm::vec3* corners, uint32_t count) const
        {
            for (uint32_t i = 0; i < m_Count; ++i)
            {
                bool isOutside = true;
                for (uint32_t corner = 0; corner < count && isOutside; ++corner)
                    isOutside = glm::dot(glm::vec3(m_Walls[i]), corners[corner]) + m_Walls[i].w < 0.0f;
                if (isOutside)
                    return false;
            }
            return true;
        }

    private:
        // dot(wall, vec4(point, 1)) is how far the point is on the visible side.
        std::array<glm::vec4, 6> m_Walls;
        uint32_t m_Count = 0;
    };

}
