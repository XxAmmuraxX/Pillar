#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/ViewVolume.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace Pillar {

    namespace {

        glm::vec3 Normalize(const glm::vec3& direction)
        {
            const float length = glm::length(direction);
            return length > 0.0f ? direction / length : glm::vec3(0.0f, 0.0f, -1.0f);
        }

        // The smallest ball around everything that the lamp lights.
        glm::vec4 FindSphere(const SceneLamp& lamp)
        {
            const float angle = lamp.OuterAngle;
            if (angle <= 0.0f || angle >= glm::half_pi<float>())
                return { lamp.Position, lamp.Range };
            const float side = std::sin(angle), along = std::cos(angle);
            // A narrow cone touches the ball with its tip and its far edge. A wide one lies in it
            // with the far edge around the middle.
            const float distance = angle > glm::quarter_pi<float>() ? lamp.Range * along : lamp.Range * 0.5f / along;
            const float radius = angle > glm::quarter_pi<float>() ? lamp.Range * side : distance;
            return { lamp.Position + Normalize(lamp.Direction) * distance, radius };
        }

        // Which of the evenly spaced columns (or rows) between -1 and 1 the ball reaches. They are
        // separated by flat walls that all go through the camera, or are parallel without
        // perspective. Returns the first one and the one after the last.
        std::pair<uint32_t, uint32_t> FindSpan(const glm::vec4& across, const glm::vec4& depth, const glm::vec4& sphere, uint32_t count)
        {
            const auto distance = [&](uint32_t i) { // How far the middle is past wall i
                const glm::vec4 wall = across - (static_cast<float>(i) / count * 2.0f - 1.0f) * depth;
                return (glm::dot(glm::vec3(wall), glm::vec3(sphere)) + wall.w) / std::max(glm::length(glm::vec3(wall)), 1e-20f);
            };
            uint32_t first = 0, end = count;
            while (first < count && distance(first + 1) > sphere.w)
                ++first;
            while (end > first && distance(end - 1) < -sphere.w)
                --end;
            return { first, end };
        }

        LampGrid::Constants::Lamp Pack(const SceneLamp& lamp)
        {
            LampGrid::Constants::Lamp result;
            const glm::vec3 color = SrgbToLinear(lamp.Color) * std::max(lamp.Intensity, 0.0f);
            const glm::vec3 direction = Normalize(lamp.Direction);
            if (!lamp.HasPlace)
                return { glm::vec4(-direction, -1.0f), glm::vec4(color, 1.0f), glm::vec4(0.0f) };

            float scale = 0.0f, offset = 1.0f;
            if (lamp.OuterAngle > 0.0f)
            {
                const float outer = std::cos(std::min(lamp.OuterAngle, glm::pi<float>()));
                const float inner = std::cos(std::clamp(lamp.InnerAngle, 0.0f, std::min(lamp.OuterAngle, glm::pi<float>())));
                scale = 1.0f / std::max(inner - outer, 0.001f);
                offset = -outer * scale;
            }
            return { glm::vec4(lamp.Position, 1.0f / (lamp.Range * lamp.Range)), glm::vec4(color, offset), glm::vec4(direction, scale) };
        }

    }

    void LampGrid::Build(const SceneView& view, const std::vector<SceneLamp>& lamps, bool cull)
    {
        const glm::mat4 viewProjection = view.GetViewProjection();
        const ViewVolume volume(viewProjection);
        const glm::vec3 position = view.GetPosition(), forward = view.GetForward();

        m_Items.clear();
        for (const SceneLamp& lamp : lamps)
        {
            if (lamp.Intensity <= 0.0f || (lamp.HasPlace && !(lamp.Range > 0.0f)))
                continue;
            if (!lamp.HasPlace)
            {
                m_Items.push_back({ &lamp, glm::vec4(0.0f), -INFINITY });
                continue;
            }
            const glm::vec4 sphere = FindSphere(lamp);
            if (!cull || volume.Touches(glm::vec3(sphere), sphere.w))
                m_Items.push_back({ &lamp, sphere, glm::dot(glm::vec3(sphere) - position, forward) - sphere.w });
        }
        if (m_Items.size() > MaxLamps)
        {
            static bool warned = false;
            if (!warned)
                PIL_CORE_WARN("{} lamps in view at once. Only the nearest {} light the picture", m_Items.size(), MaxLamps);
            warned = true;
            std::nth_element(m_Items.begin(), m_Items.begin() + MaxLamps, m_Items.end(),
                [](const Item& a, const Item& b) { return a.Near < b.Near; });
            m_Items.resize(MaxLamps);
        }
        m_Count = static_cast<uint32_t>(m_Items.size());
        if (!m_Count)
            return;

        // The slices only cover the distances where there are lamps. With perspective, each one is
        // a certain part thicker than the one before, just as things look smaller farther away.
        float nearest = INFINITY, farthest = -INFINITY;
        for (const Item& item : m_Items)
            if (item.Lamp->HasPlace)
            {
                nearest = std::min(nearest, item.Near);
                farthest = std::max(farthest, item.Near + item.Sphere.w * 2.0f);
            }
        if (nearest > farthest)
            nearest = 1.0f, farthest = 2.0f;
        if (view.IsPerspective())
        {
            nearest = std::max(nearest, view.Projection[3][2]); // The near plane
            farthest = std::max(farthest, nearest * 1.01f);
            const float scale = Slices / std::log2(farthest / nearest);
            m_SliceFormula = { scale, 0.0f, -scale * std::log2(nearest) };
        }
        else
        {
            const float scale = Slices / std::max(farthest - nearest, 1e-4f);
            m_SliceFormula = { 0.0f, scale, -scale * nearest };
        }
        const auto getSlice = [&](float distance, float extra) {
            const float slice = m_SliceFormula.x * std::log2(std::max(distance, 1e-6f)) + m_SliceFormula.y * distance + m_SliceFormula.z;
            return static_cast<uint32_t>(std::clamp(slice + extra, 0.0f, Slices - 1.0f));
        };

        std::fill(std::begin(m_Constants.Tiles), std::end(m_Constants.Tiles), Mask{});
        std::fill(std::begin(m_Constants.SliceMasks), std::end(m_Constants.SliceMasks), Mask{});
        const glm::mat4 rows = glm::transpose(viewProjection);
        for (uint32_t i = 0; i < m_Count; ++i)
        {
            const Item& item = m_Items[i];
            m_Constants.Lamps[i] = Pack(*item.Lamp);

            std::pair<uint32_t, uint32_t> columns{ 0, Columns }, lines{ 0, Rows };
            uint32_t firstSlice = 0, lastSlice = Slices - 1;
            if (item.Lamp->HasPlace)
            {
                columns = FindSpan(rows[0], rows[3], item.Sphere, Columns);
                lines = FindSpan(rows[1], rows[3], item.Sphere, Rows);
                // The shader's rounding may differ a little.
                firstSlice = getSlice(item.Near, -0.01f);
                lastSlice = getSlice(item.Near + item.Sphere.w * 2.0f, 0.01f);
            }
            const uint32_t word = i / 32, bit = 1u << (i % 32);
            for (uint32_t y = lines.first; y < lines.second; ++y)
                for (uint32_t x = columns.first; x < columns.second; ++x)
                    m_Constants.Tiles[y * Columns + x][word] |= bit;
            for (uint32_t slice = firstSlice; slice <= lastSlice; ++slice)
                m_Constants.SliceMasks[slice][word] |= bit;
        }
    }

}
