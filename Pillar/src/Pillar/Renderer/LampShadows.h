#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/SunShadows.h"
#include "Pillar/Renderer/ViewVolume.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

namespace Pillar {

    struct SceneLamp;
    struct SceneView;

    // Decides which spots get a shadow map, and what it shows. A map is a picture of depths as the lamp
    // sees them. All of them share one square image, in which each has a quarter. If more lamps want
    // shadows than there are maps, those that are brightest close to the camera get them.
    class PIL_API LampShadows
    {
    public:
        static constexpr uint32_t MaxMaps = 4;

        // Part of the block at the top of the mesh shaders.
        struct Constants
        {
            struct Map
            {
                // Which way X and Y run in the map. Their dot products with the way from the lamp to a
                // point, divided by how far that is along the beam, go from -1 to 1 across the map.
                glm::vec4 Right; // w: how far away shadows start
                glm::vec4 Up;    // w: how large a pixel is at a distance of 1
                glm::vec4 Tile;  // In the image: middle and half the size; how strong the shadow is
            };
            Map Maps[MaxMaps];
            glm::vec4 Info; // One bit for each map, and the size of a pixel of the image
        };

        // Starts a new picture. A size of 0 turns shadows off.
        void Begin(const SceneView& view, uint32_t imageSize);
        // Give every lamp and its number. Those without shadows, or whose light the camera can't see,
        // are left out.
        void Add(const SceneLamp& lamp, uint32_t number);
        // Turns shadows off for this picture.
        void Clear() { m_Count = 0; }

        uint32_t GetCount() const { return std::min(m_Count, MaxMaps); }
        uint32_t GetImageSize() const { return m_ImageSize; }
        // The number of the lamp that got this map. The first map belongs to the most important lamp.
        uint32_t GetLamp(uint32_t map) const { return m_Items[map].Number; }
        // The last two shadows fade out before their maps go to other lamps, so that none disappears
        // all at once.
        float GetStrength(uint32_t map) const;

        // Whether the ball can keep any light of this lamp from something else. It is ignored if it is
        // smaller than a pixel of the map.
        bool Touches(uint32_t map, const glm::vec3& center, float radius) const;
        bool TouchesAny(const glm::vec3& center, float radius) const;
        // How large a pixel is in the world where the ball is closest to the lamp.
        float GetPixelSize(uint32_t map, const glm::vec3& center, float radius) const;

        // From the world to the part of the image that belongs to the map, as the matrix of a render pass.
        glm::mat4 GetMatrix(uint32_t map) const;
        SunShadows::Rect GetTile(uint32_t map) const; // In pixels
        Constants GetConstants() const;

    private:
        struct Item
        {
            float Score = 0.0f;
            uint32_t Number = 0;
            glm::vec3 Position{ 0.0f }, Forward{ 0.0f }, Right{ 0.0f }, Up{ 0.0f };
            float Range = 0.0f, Start = 0.0f;
            float Pixel = 0.0f; // Its size at a distance of 1
            ViewVolume Volume;
        };
        float GetScale(const Item& item) const { return 4.0f / (item.Pixel * m_ImageSize); } // Of a point at a distance of 1, to -1 to 1 across the map

        glm::vec3 m_Eye{ 0.0f };
        bool m_IsPerspective = true;
        ViewVolume m_View;
        uint32_t m_ImageSize = 0;
        std::array<Item, MaxMaps + 1> m_Items; // The most important first. The last one has no map.
        uint32_t m_Count = 0;
    };

}
