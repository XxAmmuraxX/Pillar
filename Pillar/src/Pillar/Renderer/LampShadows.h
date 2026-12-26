#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/ShadowSheet.h"
#include "Pillar/Renderer/SunShadows.h"
#include "Pillar/Renderer/ViewVolume.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Pillar {

    enum class BulbShadows : uint8_t;
    struct SceneLamp;
    struct SceneView;

    // Decides which lamps get shadow maps, how large those are, and which of them have to be drawn again. A
    // map is a picture of depths as the lamp sees them. A beam needs one. A bulb, which shines all around,
    // needs six, like the inside of a box, or two that are bent like a reflection in a ball. All maps share
    // one image (see ShadowSheet). Lamps that are close to the camera get large ones. If there isn't enough
    // room, those that matter least get smaller ones, and in the end none.
    class PIL_API LampShadows
    {
    public:
        static constexpr uint32_t MaxLamps = 128; // As many as can shine at all
        static constexpr uint32_t MaxMaps = MaxLamps * ShadowSheet::MaxPictures;
        static constexpr uint32_t SmallestMap = 64;

        struct Settings
        {
            uint32_t SheetSize = 0;      // Of the image, in pixels. 0 turns shadows off.
            float Detail = 1.0f;         // Pixels of a map for each pixel of the picture
            BulbShadows Bulbs{};
            bool SoftEdges = false;      // Shadows get softer with the size of the lamp and the distance to what casts them.
            uint32_t Rays = 4;           // For each lamp with soft edges, if Bulbs says that there are any
            bool Keep = true;            // Draw only those maps again in which something has changed.
            uint32_t MostDrawn = 0;      // Per picture. The others wait for the next one, unless the lamp itself has moved. 0: all
        };

        enum Kind : uint32_t { Beam, Box, Bowls, Rays };

        // A block of the mesh shaders.
        struct Constants
        {
            struct Lamp
            {
                // Which way X and Y run in the maps of a beam or of bowls, times what takes the edge of the
                // map to 1. Those of a box follow the axes of the world, and only have the number, in Right.x.
                glm::vec4 Right;    // w: how far away shadows start
                glm::vec4 Up;       // w: how large a pixel is at a distance of 1
                glm::vec4 Tiles[3]; // The middle of each map in the image, two at a time
                glm::vec4 Info;     // Kind; half the size of a map in the image; how strong the shadow is; how large the lamp is
            };
            uint64_t Parts = 0, Unused = 0; // Only for rays: RayScene::GetParts
            glm::vec4 Info; // How many lamps have shadows, the size of a pixel of the image, and 1 if any has soft edges
            Lamp Lamps[MaxLamps];
        };

        // Starts a new picture.
        void Begin(const SceneView& view, const Settings& settings);
        // Give every lamp and its number. Those without shadows, or whose light the camera can't see,
        // are left out.
        void Add(const SceneLamp& lamp, uint32_t number);
        // Turns shadows off for this picture.
        void Clear();
        // Call this when all lamps are there. Finds a place for all maps. The height is that of the picture.
        void Arrange(uint32_t height);
        // Forgets what the image shows, for example because there is a new one.
        void Forget() { m_Sheet.Clear(); }

        // How many lamps have shadows. Before Arrange, how many want them.
        uint32_t GetCount() const { return static_cast<uint32_t>(m_Items.size()); }
        uint32_t GetImageSize() const { return m_Sheet.GetSize(); }
        // The number of the lamp that is the first, second... The first one is the most important.
        uint32_t GetLamp(uint32_t index) const { return m_Items[index].Number; }
        Kind GetKind(uint32_t index) const { return m_Items[index].Is; }
        // One bit for each of its maps that is there, because the camera may see some of its light. After Arrange
        uint32_t GetSeenMaps(uint32_t index) const { return m_Items[index].Count ? m_Items[index].Seen : 0; }
        // If there are too many lamps, the shadows of the last ones fade before others take their place, so
        // that none disappears all at once.
        float GetStrength(uint32_t index) const;

        uint32_t GetMapCount() const { return static_cast<uint32_t>(m_Maps.size()); }
        uint32_t GetFirstMap(uint32_t index) const { return m_Items[index].FirstMap; }
        // Whether the ball can keep any light of this map from something else. It is ignored if it is
        // smaller than a pixel of the map.
        bool Touches(uint32_t map, const glm::vec3& center, float radius) const
        {
            const Item& item = m_Items[m_Maps[map].Item];
            const glm::vec3 way = center - item.Position;
            const float reach = item.Range + radius;
            return glm::dot(way, way) <= reach * reach && radius * 2.0f >= GetPixelSize(map, center, radius) && item.Touches(m_Maps[map].Face, way, radius);
        }
        // Calls found(map) for every map for which that is true.
        template<typename Function>
        void ForEachMap(const glm::vec3& center, float radius, const Function& found) const
        {
            for (const Item& item : m_Items)
            {
                const glm::vec3 way = center - item.Position;
                const float reach = item.Range + radius;
                if (glm::dot(way, way) > reach * reach)
                    continue;
                for (uint32_t face = 0; face < item.Count; ++face)
                    if ((item.Seen >> face & 1) && item.Touches(face, way, radius) && radius * 2.0f >= GetPixelSize(item.FirstMap + face, center, radius))
                        found(item.FirstMap + face);
            }
        }
        // Whether it matters to any lamp at all. Works before Arrange.
        bool TouchesAny(const glm::vec3& center, float radius) const;
        // How large a pixel is in the world where the ball is closest to the lamp.
        float GetPixelSize(uint32_t map, const glm::vec3& center, float radius) const;

        // Into how many pieces to cut an edge of a triangle for each radian that it covers in a bowl of so many pixels.
        // Then none is more than half a pixel beside where it belongs.
        static float GetPieces(uint32_t mapSize) { return std::sqrt(mapSize * 0.5f) * 0.5f; }

        // Give a number for everything that each map would show. If it is the same as when the map was drawn,
        // the map is still right. Returns those that have to be drawn.
        void Choose(const std::vector<uint64_t>& contents, std::vector<uint32_t>& drawn);

        // From the world to the part of the image that belongs to the map, as the matrix of a render pass. For
        // bowls, only what is outside the image is wrong: they need a shader that bends everything.
        glm::mat4 GetMatrix(uint32_t map) const;
        SunShadows::Rect GetTile(uint32_t map) const; // In pixels
        bool IsBowl(uint32_t map) const { return m_Items[m_Maps[map].Item].Is == Bowls; }
        // For that shader: the three axes of the bowl and what each adds up to at the lamp; and in the last
        // row the middle of its tile and half its size, from -1 to 1 across the image, and where shadows start.
        glm::mat4 GetBowl(uint32_t map) const;
        void GetConstants(Constants& result) const;
        const ShadowSheet& GetSheet() const { return m_Sheet; }

    private:
        struct Item
        {
            float Score = 0.0f;
            uint32_t Number = 0;
            Kind Is = Beam;
            uint32_t Count = 1; // Of maps
            glm::vec3 Position{ 0.0f }, Forward{ 0.0f }, Right{ 0.0f }, Up{ 0.0f };
            glm::vec4 Sphere{ 0.0f }; // Around all its light
            float Range = 0.0f, Start = 0.0f;
            float Tangent = 1.0f;     // Of the angle between the middle of a map and its edge
            float Size = 0.0f;        // Of the glowing part
            uint64_t Owner = 0;       // The same for lamps whose maps look the same
            // After Arrange
            uint32_t Entry = 0, FirstMap = 0, MapSize = SmallestMap;
            uint32_t Seen = 0xff;     // One bit for each map whose light the camera may see
            float Pixel = 0.0f;       // Its size at a distance of 1

            void SetMapSize(uint32_t size);
            float GetEdge() const { return Pixel * MapSize * 0.5f; } // The tangent at the very edge of a map
            bool Touches(uint32_t face, const glm::vec3& way, float radius) const;
        };
        struct Map { uint32_t Item, Face; };
        // The axes of a map: X, Y, and the way the lamp looks
        static glm::mat3 GetAxes(const Item& item, uint32_t face);
        float GetWantedSize(const Item& item, float pixelsPerUnit) const;
        bool IsSeen(const Item& item, uint32_t face) const;

        Settings m_Settings;
        glm::vec3 m_Eye{ 0.0f };
        bool m_IsPerspective = true;
        float m_PixelsPerUnit = 0.0f; // Of a picture that is 1 pixel high, at a distance of 1
        ViewVolume m_View;
        std::vector<Item> m_Items; // After Arrange, the most important first
        std::vector<Map> m_Maps;
        std::vector<ShadowSheet::Wish> m_Wishes;
        float m_LeftOut = 0.0f;    // The score of the first one that got nothing
        ShadowSheet m_Sheet;
    };

    inline bool LampShadows::Item::Touches(uint32_t face, const glm::vec3& way, float radius) const
    {
        if (Is == Bowls)
            return glm::dot(way, Forward) * (face ? -1.0f : 1.0f) >= -radius;
        // The light of a map is a pyramid. Its four walls all lean the same way.
        float along;
        glm::vec2 aside;
        if (Is == Box)
        {
            const uint32_t axis = face / 2;
            along = face & 1 ? -way[axis] : way[axis];
            aside = axis == 0 ? glm::vec2(way.y, way.z) : axis == 1 ? glm::vec2(way.x, way.z) : glm::vec2(way.x, way.y);
        }
        else
        {
            along = glm::dot(way, Forward);
            aside = { glm::dot(way, Right), glm::dot(way, Up) };
        }
        const float edge = GetEdge();
        return along + radius >= Start && std::max(std::abs(aside.x), std::abs(aside.y)) - along * edge <= radius * std::sqrt(1.0f + edge * edge);
    }

}
