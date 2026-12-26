#include "Pillar/Renderer/LampShadows.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/Renderer3D.h"

#include <array>
#include <cmath>
#include <cstring>

namespace Pillar {

    static_assert(LampShadows::MaxLamps == LampGrid::MaxLamps);
    static_assert(sizeof(LampShadows::Constants) <= 16384, "Must fit the smallest limit of uniform blocks");

    // Blurring the edge of a shadow reads 3 pixels to each side, and that starts up to 2 pixels beside the place.
    static constexpr float Margin = 6.0f;
    // A wider beam would leave too few pixels for its middle.
    static constexpr float WidestAngle = glm::radians(80.0f);

    // One number for all of them. The same numbers always give the same one.
    template<typename... Floats>
    static uint64_t MakeOwner(uint32_t kind, Floats... values)
    {
        uint64_t result = kind + 1;
        const auto add = [&](float value) {
            uint32_t bits;
            value += 0.0f; // -0 becomes 0
            std::memcpy(&bits, &value, sizeof(bits));
            result = (result ^ bits) * 0x9e3779b97f4a7c15ull;
            result ^= result >> 32;
        };
        (add(values), ...);
        return result ? result : 1;
    }

    void LampShadows::Item::SetMapSize(uint32_t size)
    {
        MapSize = size;
        Pixel = Tangent / (size * 0.5f - Margin);
    }

    void LampShadows::Clear()
    {
        m_Items.clear();
        m_Maps.clear();
        m_LeftOut = 0.0f;
    }

    void LampShadows::Begin(const SceneView& view, const Settings& settings)
    {
        Clear();
        m_Settings = settings;
        m_Eye = view.GetPosition();
        m_IsPerspective = view.IsPerspective();
        m_PixelsPerUnit = std::abs(view.Projection[1][1]) * 0.5f;
        m_View = ViewVolume(view.GetViewProjection());
    }

    void LampShadows::Add(const SceneLamp& lamp, uint32_t number)
    {
        if (m_Settings.SheetSize == 0 || !lamp.CastsShadows || !lamp.HasPlace || !(lamp.Intensity > 0.0f) || !(lamp.Range > std::max(lamp.ShadowStart, 0.0f)))
            return;
        const float length = glm::length(lamp.Direction);
        const bool isBeam = lamp.OuterAngle > 0.0f;
        if (isBeam && !(length > 0.0f))
            return;
        const glm::vec4 sphere = LampGrid::FindSphere(lamp);
        if (!m_View.Touches(glm::vec3(sphere), sphere.w))
            return;

        Item item;
        // How bright it would light something at the camera. What is close covers most of the picture.
        const glm::vec3 way = lamp.Position - m_Eye;
        item.Score = lamp.Intensity * glm::dot(SrgbToLinear(lamp.Color), glm::vec3(0.2126f, 0.7152f, 0.0722f)) /
                     (m_IsPerspective ? std::max(glm::dot(way, way), 1.0f) : 1.0f);
        item.Number = number;
        item.Position = lamp.Position;
        item.Sphere = sphere;
        item.Range = lamp.Range;
        item.Start = std::max(lamp.ShadowStart, 1e-3f);
        item.Size = std::max(lamp.Size, 0.0f);
        const glm::vec3& p = item.Position;
        if (m_Settings.Bulbs == BulbShadows::Rays)
        {
            item.Is = Rays;
            item.Count = 0;
        }
        else if (isBeam)
        {
            item.Is = Beam;
            item.Forward = lamp.Direction / length;
            item.Right = glm::normalize(glm::cross(item.Forward, std::abs(item.Forward.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
            item.Up = glm::cross(item.Right, item.Forward);
            item.Tangent = std::tan(std::min(lamp.OuterAngle, WidestAngle));
            item.Owner = MakeOwner(Beam, p.x, p.y, p.z, item.Start, item.Forward.x, item.Forward.y, item.Forward.z, item.Tangent);
        }
        else if (m_Settings.Bulbs == BulbShadows::TwoBowls)
        {
            // One looks down and one up. So the line between them goes round the walls and not across the floor.
            item.Is = Bowls;
            item.Count = 2;
            item.Forward = { 0, -1, 0 };
            item.Right = { 1, 0, 0 };
            item.Up = { 0, 0, -1 };
            item.Owner = MakeOwner(Bowls, p.x, p.y, p.z, item.Start);
        }
        else
        {
            item.Is = Box;
            item.Count = 6;
            // Each map begins at a flat side of a box. This one fits into the ball in which nothing casts shadows, with
            // the edges where the maps overlap. A larger one would also cut holes into what is a little farther away,
            // such as a lampshade.
            item.Start *= 0.5f;
            item.Owner = MakeOwner(Box, p.x, p.y, p.z, item.Start);
        }
        item.SetMapSize(SmallestMap);
        m_Items.push_back(item);
    }

    float LampShadows::GetWantedSize(const Item& item, float pixelsPerUnit) const
    {
        // About as many pixels as what it lights covers in the picture. Where the camera is in its light, it can't
        // be more than when the picture is all of it.
        const float distance = m_IsPerspective ? std::max(glm::distance(item.Position, m_Eye), item.Range) : 1.0f;
        const float size = pixelsPerUnit * item.Tangent * item.Range / distance;
        return item.Is == Bowls ? size * 2.0f : size; // In its middle a bowl is only half as fine as a flat picture.
    }

    void LampShadows::Arrange(uint32_t height)
    {
        std::stable_sort(m_Items.begin(), m_Items.end(), [](const Item& a, const Item& b) { return a.Score > b.Score; });
        m_Maps.clear();
        m_LeftOut = 0.0f;
        const auto leaveOut = [&] {
            m_LeftOut = m_Items.back().Score;
            m_Items.pop_back();
        };
        while (m_Items.size() > MaxLamps)
            leaveOut();
        if (m_Items.empty() || m_Settings.Bulbs == BulbShadows::Rays)
            return;

        uint32_t sheetSize = SmallestMap * 2;
        while (sheetSize * 2 <= m_Settings.SheetSize)
            sheetSize *= 2;
        m_Sheet.Begin(sheetSize);
        const uint32_t largest = sheetSize / 2;
        const uint64_t capacity = uint64_t(sheetSize) * sheetSize;
        uint64_t used = 0;
        const auto getArea = [](const Item& item) { return uint64_t(item.MapSize) * item.MapSize * item.Count; };
        for (Item& item : m_Items)
        {
            const float wanted = GetWantedSize(item, m_PixelsPerUnit * height * m_Settings.Detail);
            // Maps keep their size until it is clearly wrong. Otherwise they would be drawn again all the time
            // while the camera moves.
            const ShadowSheet::Entry* last = m_Settings.Keep ? m_Sheet.Find(item.Owner, item.Count) : nullptr;
            uint32_t size = SmallestMap;
            if (last && wanted > last->Size * 0.6f && wanted < last->Size * 1.65f)
                size = last->Size;
            else
                while (size < largest && size * 1.4142f < wanted)
                    size *= 2;
            item.SetMapSize(std::min(size, largest));
            used += getArea(item);
        }
        while (used > capacity)
        {
            // One round through all of them, from the least important one on. Each gives away half of its size.
            bool isSmaller = false;
            for (size_t i = m_Items.size(); i-- > 0 && used > capacity;)
                if (m_Items[i].MapSize > SmallestMap)
                {
                    used -= getArea(m_Items[i]);
                    m_Items[i].SetMapSize(m_Items[i].MapSize / 2);
                    used += getArea(m_Items[i]);
                    isSmaller = true;
                }
            if (!isSmaller)
            {
                used -= getArea(m_Items.back());
                leaveOut();
            }
        }

        m_Wishes.clear();
        for (const Item& item : m_Items)
            m_Wishes.push_back({ item.Owner, item.MapSize, item.Count });
        m_Sheet.Place(m_Wishes);
        for (uint32_t i = 0; i < m_Items.size(); ++i)
        {
            Item& item = m_Items[i];
            item.Entry = m_Wishes[i].Entry;
            item.FirstMap = GetMapCount();
            item.Seen = 0;
            for (uint32_t face = 0; face < item.Count; ++face)
            {
                m_Maps.push_back({ i, face });
                item.Seen |= uint32_t(IsSeen(item, face)) << face;
            }
        }
    }

    glm::mat3 LampShadows::GetAxes(const Item& item, uint32_t face)
    {
        if (item.Is == Beam)
            return { item.Right, item.Up, item.Forward };
        if (item.Is == Bowls)
            return { item.Right, item.Up, face ? -item.Forward : item.Forward };
        const float side = face & 1 ? -1.0f : 1.0f;
        switch (face / 2)
        {
            case 0:  return { glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), glm::vec3(side, 0, 0) };
            case 1:  return { glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, side, 0) };
            default: return { glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, side) };
        }
    }

    bool LampShadows::IsSeen(const Item& item, uint32_t face) const
    {
        const glm::mat3 axes = GetAxes(item, face);
        std::array<glm::vec3, 8> corners;
        uint32_t count = 0;
        const bool isBowl = item.Is == Bowls;
        const float side = isBowl ? item.Range : item.Range * item.GetEdge();
        for (const float x : { -side, side })
            for (const float y : { -side, side })
            {
                const glm::vec3 corner = item.Position + axes[0] * x + axes[1] * y;
                corners[count++] = corner + axes[2] * item.Range;
                if (isBowl)
                    corners[count++] = corner;
            }
        if (!isBowl)
            corners[count++] = item.Position;
        return m_View.TouchesAny(corners.data(), count);
    }

    float LampShadows::GetStrength(uint32_t index) const
    {
        if (m_LeftOut <= 0.0f || index == 0)
            return 1.0f;
        return std::clamp((m_Items[index].Score / m_LeftOut - 1.0f) * 4.0f, 0.0f, 1.0f);
    }

    bool LampShadows::TouchesAny(const glm::vec3& center, float radius) const
    {
        for (const Item& item : m_Items)
        {
            const glm::vec3 way = center - glm::vec3(item.Sphere);
            const float reach = item.Sphere.w + radius;
            if (glm::dot(way, way) <= reach * reach && (item.Is != Beam || item.Touches(0, center - item.Position, radius)))
                return true;
        }
        return false;
    }

    float LampShadows::GetPixelSize(uint32_t map, const glm::vec3& center, float radius) const
    {
        const Item& item = m_Items[m_Maps[map].Item];
        const uint32_t face = m_Maps[map].Face;
        const glm::vec3 way = center - item.Position;
        const float along = item.Is == Beam ? glm::dot(way, item.Forward) :
                            item.Is == Box  ? (face & 1 ? -way[face / 2] : way[face / 2]) : glm::length(way) + std::abs(glm::dot(way, item.Forward));
        return item.Pixel * std::max(along - radius, item.Start);
    }

    void LampShadows::Choose(const std::vector<uint64_t>& contents, std::vector<uint32_t>& drawn)
    {
        drawn.clear();
        std::vector<std::pair<float, uint32_t>> waiting; // They still show how it was a moment ago.
        for (uint32_t map = 0; map < m_Maps.size(); ++map)
        {
            const auto [index, face] = m_Maps[map];
            const Item& item = m_Items[index];
            if (!(item.Seen >> face & 1))
                continue;
            ShadowSheet::Entry& entry = m_Sheet.GetEntry(item.Entry);
            const uint64_t content = contents[map] ? contents[map] : 1;
            if (m_Settings.Keep && entry.Content[face] == content)
                entry.Waits[face] = 0;
            else if (m_Settings.Keep && entry.Content[face] && m_Settings.MostDrawn)
                waiting.push_back({ item.Score * static_cast<float>(1 + entry.Waits[face]), map });
            else
                drawn.push_back(map);
        }
        std::stable_sort(waiting.begin(), waiting.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& [score, map] : waiting)
        {
            if (drawn.size() < m_Settings.MostDrawn)
                drawn.push_back(map);
            else
                ++m_Sheet.GetEntry(m_Items[m_Maps[map].Item].Entry).Waits[m_Maps[map].Face];
        }
        std::sort(drawn.begin(), drawn.end());
        for (const uint32_t map : drawn)
        {
            ShadowSheet::Entry& entry = m_Sheet.GetEntry(m_Items[m_Maps[map].Item].Entry);
            entry.Content[m_Maps[map].Face] = contents[map] ? contents[map] : 1;
            entry.Waits[m_Maps[map].Face] = 0;
        }
    }

    SunShadows::Rect LampShadows::GetTile(uint32_t map) const
    {
        return m_Sheet.GetEntry(m_Items[m_Maps[map].Item].Entry).Places[m_Maps[map].Face];
    }

    void LampShadows::GetConstants(Constants& result) const
    {
        const float pixel = 1.0f / std::max(m_Sheet.GetSize(), 1u);
        const bool isSoft = m_Settings.Bulbs == BulbShadows::Rays || m_Settings.SoftEdges && std::any_of(m_Items.begin(), m_Items.end(), [](const Item& item) { return item.Size > 0.0f; });
        result.Info = { static_cast<float>(GetCount()), pixel, isSoft ? 1.0f : 0.0f, static_cast<float>(m_Settings.Rays) };
        for (uint32_t i = 0; i < GetCount(); ++i)
        {
            const Item& item = m_Items[i];
            Constants::Lamp& lamp = result.Lamps[i];
            lamp = {};
            const float scale = item.Is == Rays ? 1.0f : 1.0f / item.GetEdge();
            lamp.Right = glm::vec4(item.Is == Box ? glm::vec3(scale) : item.Right * scale, item.Start);
            lamp.Up = glm::vec4(item.Up * scale, item.Pixel);
            for (uint32_t face = 0; face < item.Count; ++face)
            {
                const SunShadows::Rect tile = GetTile(item.FirstMap + face);
                const glm::vec2 middle = (glm::vec2(tile.X, tile.Y) + tile.Size * 0.5f) * pixel;
                glm::vec4& pair = lamp.Tiles[face / 2];
                face & 1 ? (pair.z = middle.x, pair.w = middle.y) : (pair.x = middle.x, pair.y = middle.y);
            }
            lamp.Info = { static_cast<float>(item.Is), item.MapSize * 0.5f * pixel, GetStrength(i), m_Settings.SoftEdges ? item.Size : 0.0f };
        }
    }

    glm::mat4 LampShadows::GetMatrix(uint32_t map) const
    {
        const Item& item = m_Items[m_Maps[map].Item];
        const glm::mat3 axes = GetAxes(item, m_Maps[map].Face);
        const SunShadows::Rect tile = GetTile(map);
        const float whole = static_cast<float>(m_Sheet.GetSize()), scale = item.MapSize / (whole * item.GetEdge());
        const glm::vec2 middle = (glm::vec2(tile.X, tile.Y) + tile.Size * 0.5f) * (2.0f / whole) - 1.0f; // From -1 to 1 across the image
        const auto row = [&](const glm::vec3& way) { return glm::vec4(way, -glm::dot(way, item.Position)); };
        return glm::transpose(glm::mat4(row(axes[0] * scale + axes[2] * middle.x), row(axes[1] * scale + axes[2] * middle.y),
                                        glm::vec4(0, 0, 0, item.Start), row(axes[2])));
    }

    glm::mat4 LampShadows::GetBowl(uint32_t map) const
    {
        const Item& item = m_Items[m_Maps[map].Item];
        const glm::mat3 axes = GetAxes(item, m_Maps[map].Face);
        const SunShadows::Rect tile = GetTile(map);
        const float whole = static_cast<float>(m_Sheet.GetSize());
        const glm::vec2 middle = (glm::vec2(tile.X, tile.Y) + tile.Size * 0.5f) * (2.0f / whole) - 1.0f;
        const auto row = [&](const glm::vec3& way) { return glm::vec4(way, -glm::dot(way, item.Position)); };
        return { row(axes[0]), row(axes[1]), row(axes[2]), glm::vec4(middle, item.MapSize / (whole * item.GetEdge()), item.Start) };
    }

}
