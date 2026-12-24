#include "Pillar/Renderer/ViewVolume.h"

namespace Pillar {

    ViewVolume::ViewVolume(const glm::mat4& viewProjection)
    {
        const glm::mat4 rows = glm::transpose(viewProjection);
        for (const glm::vec4& wall : { rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1], rows[3] - rows[1],
                                       rows[3] - rows[2], // Near
                                       rows[2] })         // Far
        {
            // A perspective camera sees to any distance, so it has no wall at the far end.
            const float length = glm::length(glm::vec3(wall));
            if (length > 0.0f)
                m_Walls[m_Count++] = wall / length;
        }
    }

}
