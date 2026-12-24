#include "Pillar/Renderer/SunShadows.h"
#include "Pillar/Renderer/Renderer3D.h"

#include <algorithm>
#include <cmath>

namespace Pillar {

    // Blurring the edge of a shadow reads this many pixels to each side.
    static constexpr float Margin = 3.0f;

    void SunShadows::Begin(const SceneView& view, const glm::vec3& direction, float distance, uint32_t mapSize)
    {
        Clear();
        const float length = glm::length(direction);
        if (!(length > 0.0f) || !(distance > 0.0f))
            return;
        // The turned world only depends on the sun, not on the camera. Otherwise the pixels of the
        // map would slide over the world, and the edges of shadows would crawl.
        const glm::vec3 toSun = -direction / length;
        const glm::vec3 right = glm::normalize(glm::cross(std::abs(toSun.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), toSun));
        m_ToSun = glm::transpose(glm::mat3(right, glm::cross(toSun, right), toSun));
        m_MapSize = mapSize;
        m_Distance = distance;
        if (!view.IsPerspective())
        {
            m_IsFlat = true;
            return;
        }

        // How far the corners of the view are from its middle, at distance 1
        const float x = 1.0f / view.Projection[0][0], y = 1.0f / view.Projection[1][1];
        const float corner = x * x + y * y;
        const glm::vec3 eye = view.GetPosition(), forward = view.GetForward();
        float start = std::max(view.Projection[3][2], distance / 500.0f);
        const float first = start;
        for (uint32_t i = 0; i < MaxCascades; ++i)
        {
            // Between equal steps, which waste the near ones, and equal ratios, which waste the far ones.
            const float part = (i + 1.0f) / MaxCascades;
            const float end = glm::mix(first + (distance - first) * part, first * std::pow(distance / first, part), 0.8f);
            // The smallest ball around this part of the view. It keeps its size when the camera turns.
            const float sum = start + end, difference = end - start;
            float middle = 0.5f * sum * (1.0f + corner), radius;
            if (middle >= end)
            {
                middle = end;
                radius = end * std::sqrt(corner);
            }
            else
                radius = 0.5f * std::sqrt(difference * difference + 2.0f * (start * start + end * end) * corner + sum * sum * corner * corner);
            Add(eye + forward * middle, radius, mapSize / 2);
            start = end;
        }
    }

    void SunShadows::PlaceFlat(const SceneView& view, float nearest, float farthest)
    {
        if (!m_IsFlat)
            return;
        m_IsFlat = false;
        const float x = 1.0f / view.Projection[0][0], y = 1.0f / view.Projection[1][1];
        const float half = std::max(farthest - nearest, 0.0f) * 0.5f;
        // The view need not be centered on the camera.
        const glm::vec4 middle = glm::inverse(view.GetViewProjection()) * glm::vec4(0.0f, 0.0f, 0.5f, 1.0f);
        const glm::vec3 forward = view.GetForward();
        const glm::vec3 center = glm::vec3(middle) + forward * ((nearest + farthest) * 0.5f - glm::dot(glm::vec3(middle) - view.GetPosition(), forward));
        m_Distance = 1e30f;
        Add(center, std::sqrt(x * x + y * y + half * half), m_MapSize);
    }

    void SunShadows::Add(const glm::vec3& center, float radius, uint32_t tileSize)
    {
        radius *= tileSize / (tileSize - 2.0f * Margin - 2.0f);
        // Rounding must not change the size of the pixels from frame to frame.
        const float step = std::exp2(std::floor(std::log2(radius)) - 6.0f);
        Cascade& cascade = m_Cascades[m_Count++];
        cascade.Radius = std::ceil(radius / step) * step;
        cascade.Pixel = 2.0f * cascade.Radius / tileSize;
        const glm::vec3 turned = m_ToSun * center;
        cascade.Center = glm::floor(glm::vec2(turned) / cascade.Pixel) * cascade.Pixel; // Whole pixels only
        cascade.Far = turned.z - cascade.Radius;
        cascade.Near = turned.z + cascade.Radius;
    }

    bool SunShadows::Touches(uint32_t index, const glm::vec3& center, float radius) const
    {
        const Cascade& cascade = m_Cascades[index];
        const glm::vec3 turned = m_ToSun * center;
        const glm::vec2 offset = glm::abs(glm::vec2(turned) - cascade.Center);
        const float reach = cascade.Radius + radius;
        return offset.x <= reach && offset.y <= reach && turned.z + radius >= cascade.Far && radius * 2.0f >= cascade.Pixel;
    }

    bool SunShadows::TouchesAny(const glm::vec3& center, float radius) const
    {
        for (uint32_t i = 0; i < m_Count; ++i)
            if (Touches(i, center, radius))
                return true;
        return m_IsFlat;
    }

    void SunShadows::Include(uint32_t index, const glm::vec3& center, float radius)
    {
        Cascade& cascade = m_Cascades[index];
        cascade.Near = std::max(cascade.Near, glm::dot(glm::vec3(m_ToSun[0].z, m_ToSun[1].z, m_ToSun[2].z), center) + radius);
    }

    void SunShadows::Include(const SunShadows& copy)
    {
        for (uint32_t i = 0; i < m_Count; ++i)
            m_Cascades[i].Near = std::max(m_Cascades[i].Near, copy.m_Cascades[i].Near);
    }

    SunShadows::Rect SunShadows::GetTile(uint32_t cascade) const
    {
        if (m_Count == 1)
            return { 0, 0, m_MapSize };
        const uint32_t size = m_MapSize / 2;
        return { static_cast<int32_t>(cascade % 2 * size), static_cast<int32_t>(cascade / 2 * size), size };
    }

    SunShadows::Constants SunShadows::GetConstants() const
    {
        Constants result{};
        const glm::mat3 rows = glm::transpose(m_ToSun);
        for (int i = 0; i < 3; ++i)
            result.Rows[i] = glm::vec4(rows[i], 0.0f);
        for (uint32_t i = 0; i < m_Count; ++i)
        {
            const Cascade& cascade = m_Cascades[i];
            const Rect tile = GetTile(i);
            const float half = 0.5f * tile.Size / m_MapSize;
            result.Places[i] = { cascade.Center, cascade.Far, 1.0f / cascade.Radius };
            result.Tiles[i] = { static_cast<float>(tile.X) / m_MapSize + half, static_cast<float>(tile.Y) / m_MapSize + half, half,
                                1.0f / (cascade.Near - cascade.Far) };
        }
        result.Info = { static_cast<float>(m_Count), m_Distance, 1.0f / m_MapSize, 0.0f };
        return result;
    }

    glm::mat4 SunShadows::GetMatrix(uint32_t index) const
    {
        const Constants constants = GetConstants();
        const glm::vec4 place = constants.Places[index], tile = constants.Tiles[index];
        const float scale = 2.0f * tile.z * place.w;
        glm::mat4 rows(0.0f);
        rows[0] = constants.Rows[0] * scale;
        rows[1] = constants.Rows[1] * scale;
        rows[2] = constants.Rows[2] * tile.w;
        rows[0].w = tile.x * 2.0f - 1.0f - place.x * scale;
        rows[1].w = tile.y * 2.0f - 1.0f - place.y * scale;
        rows[2].w = -place.z * tile.w;
        rows[3].w = 1.0f;
        return glm::transpose(rows);
    }

}
