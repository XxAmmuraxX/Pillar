#include "Pillar/Renderer/LampShadows.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Renderer3D.h"

#include <cmath>

namespace Pillar {

    // Blurring the edge of a shadow reads this many pixels to each side.
    static constexpr float Margin = 4.0f;
    // A wider beam would leave too few pixels for its middle.
    static constexpr float WidestAngle = glm::radians(80.0f);

    void LampShadows::Begin(const SceneView& view, uint32_t imageSize)
    {
        Clear();
        m_ImageSize = imageSize;
        m_Eye = view.GetPosition();
        m_IsPerspective = view.IsPerspective();
        m_View = ViewVolume(view.GetViewProjection());
    }

    void LampShadows::Add(const SceneLamp& lamp, uint32_t number)
    {
        const float length = glm::length(lamp.Direction);
        if (m_ImageSize == 0 || !lamp.CastsShadows || !lamp.HasPlace || !(lamp.OuterAngle > 0.0f) || !(length > 0.0f) ||
            !(lamp.Intensity > 0.0f) || !(lamp.Range > std::max(lamp.ShadowStart, 0.0f)))
            return;
        const glm::vec4 sphere = LampGrid::FindSphere(lamp);
        if (!m_View.Touches(glm::vec3(sphere), sphere.w))
            return;

        Item item;
        // How bright it would light something at the camera. What is close covers most of the picture.
        const glm::vec3 way = lamp.Position - m_Eye;
        item.Score = lamp.Intensity * glm::dot(SrgbToLinear(lamp.Color), glm::vec3(0.2126f, 0.7152f, 0.0722f)) /
                     (m_IsPerspective ? std::max(glm::dot(way, way), 1.0f) : 1.0f);
        uint32_t place = m_Count;
        while (place > 0 && m_Items[place - 1].Score < item.Score)
            --place;
        if (place > MaxMaps)
            return;

        item.Number = number;
        item.Position = lamp.Position;
        item.Forward = lamp.Direction / length;
        item.Right = glm::normalize(glm::cross(item.Forward, std::abs(item.Forward.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
        item.Up = glm::cross(item.Right, item.Forward);
        item.Range = lamp.Range;
        item.Start = std::max(lamp.ShadowStart, 1e-3f);
        const float half = m_ImageSize / 4.0f; // Of the map, in pixels
        item.Pixel = std::tan(std::min(lamp.OuterAngle, WidestAngle)) / (half - Margin);

        const float angle = 2.0f * std::atan(item.Pixel * half);
        const glm::mat4 turned = glm::transpose(glm::mat4(glm::vec4(item.Right, -glm::dot(item.Right, item.Position)), glm::vec4(item.Up, -glm::dot(item.Up, item.Position)),
                                                          glm::vec4(-item.Forward, glm::dot(item.Forward, item.Position)), glm::vec4(0, 0, 0, 1)));
        item.Volume = ViewVolume(PerspectiveProjection(angle, 1.0f, item.Start) * turned);

        m_Count = std::min(m_Count + 1, MaxMaps + 1);
        for (uint32_t i = m_Count - 1; i > place; --i)
            m_Items[i] = m_Items[i - 1];
        m_Items[place] = item;
    }

    float LampShadows::GetStrength(uint32_t map) const
    {
        if (m_Count <= MaxMaps || map < MaxMaps / 2)
            return 1.0f;
        return std::clamp((m_Items[map].Score / std::max(m_Items[MaxMaps].Score, 1e-20f) - 1.0f) * 4.0f, 0.0f, 1.0f);
    }

    bool LampShadows::Touches(uint32_t map, const glm::vec3& center, float radius) const
    {
        const Item& item = m_Items[map];
        const glm::vec3 way = center - item.Position;
        const float reach = item.Range + radius;
        return glm::dot(way, way) <= reach * reach && radius * 2.0f >= GetPixelSize(map, center, radius) && item.Volume.Touches(center, radius);
    }

    bool LampShadows::TouchesAny(const glm::vec3& center, float radius) const
    {
        for (uint32_t i = 0; i < GetCount(); ++i)
            if (Touches(i, center, radius))
                return true;
        return false;
    }

    float LampShadows::GetPixelSize(uint32_t map, const glm::vec3& center, float radius) const
    {
        const Item& item = m_Items[map];
        return item.Pixel * std::max(glm::dot(center - item.Position, item.Forward) - radius, item.Start);
    }

    SunShadows::Rect LampShadows::GetTile(uint32_t map) const
    {
        const uint32_t size = m_ImageSize / 2;
        return { static_cast<int32_t>(map % 2 * size), static_cast<int32_t>(map / 2 * size), size };
    }

    LampShadows::Constants LampShadows::GetConstants() const
    {
        Constants result{};
        for (uint32_t i = 0; i < GetCount(); ++i)
        {
            const Item& item = m_Items[i];
            const float scale = GetScale(item);
            result.Maps[i] = { glm::vec4(item.Right * scale, item.Start), glm::vec4(item.Up * scale, item.Pixel),
                               glm::vec4(0.25f + 0.5f * (i % 2), 0.25f + 0.5f * (i / 2), 0.25f, GetStrength(i)) };
        }
        result.Info = { static_cast<float>((1u << GetCount()) - 1), 1.0f / std::max(m_ImageSize, 1u), 0.0f, 0.0f };
        return result;
    }

    glm::mat4 LampShadows::GetMatrix(uint32_t map) const
    {
        const Item& item = m_Items[map];
        const float scale = GetScale(item) * 0.5f; // The map is half as wide as the image.
        const glm::vec2 middle(map % 2 ? 0.5f : -0.5f, map / 2 ? 0.5f : -0.5f);
        const auto row = [&](const glm::vec3& way) { return glm::vec4(way, -glm::dot(way, item.Position)); };
        return glm::transpose(glm::mat4(row(item.Right * scale + item.Forward * middle.x), row(item.Up * scale + item.Forward * middle.y),
                                        glm::vec4(0, 0, 0, item.Start), row(item.Forward)));
    }

}
