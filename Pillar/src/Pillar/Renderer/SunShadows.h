#pragma once

#include "Pillar/Core.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace Pillar {

    struct SceneView;

    // Decides which parts of the world the sun's shadow map shows. The map is a picture of depths
    // as the sun sees them. One picture of everything would be far too coarse close to the camera,
    // so it holds up to four, side by side. The first shows a small area right in front of the
    // camera, and each next one a larger area farther away.
    class PIL_API SunShadows
    {
    public:
        static constexpr uint32_t MaxCascades = 4;

        // Part of the block at the top of the mesh shaders.
        struct Constants
        {
            glm::vec4 Rows[3];             // Turns the world so that +Z points to the sun.
            glm::vec4 Places[MaxCascades]; // In that turned world: middle, far end and 1 / radius
            glm::vec4 Tiles[MaxCascades];  // In the map: middle and half the size; 1 / depth range
            glm::vec4 Info;                // Number of cascades, last distance with shadows, size of a pixel
        };

        // Starts a new picture. The map is square. Without perspective, nothing is placed yet.
        void Begin(const SceneView& view, const glm::vec3& direction, float distance, uint32_t mapSize);
        // Without perspective there are no near and far parts of the picture, only one area. Give
        // the distances between which there is something to see.
        void PlaceFlat(const SceneView& view, float nearest, float farthest);
        // Turns shadows off for this picture.
        void Clear() { m_Count = 0; m_IsFlat = false; }

        bool IsActive() const { return m_Count > 0 || m_IsFlat; }
        uint32_t GetCount() const { return m_Count; }
        uint32_t GetMapSize() const { return m_MapSize; }

        // Whether the ball can cast a shadow on something that the cascade shows. It is ignored if
        // it is smaller than a pixel of the map.
        bool Touches(uint32_t cascade, const glm::vec3& center, float radius) const;
        bool TouchesAny(const glm::vec3& center, float radius) const;
        // Moves the near end of the cascade back until the ball fits in.
        void Include(uint32_t cascade, const glm::vec3& center, float radius);
        // The same for everything that a copy of this has included.
        void Include(const SunShadows& copy);

        // How large a pixel of the cascade is in the world.
        float GetPixelSize(uint32_t cascade) const { return m_Cascades[cascade].Pixel; }

        // From the world to the cascade's part of the map, as the matrix of a render pass.
        glm::mat4 GetMatrix(uint32_t cascade) const;
        struct Rect { int32_t X, Y; uint32_t Size; };
        Rect GetTile(uint32_t cascade) const; // In pixels
        Constants GetConstants() const;

    private:
        struct Cascade
        {
            glm::vec2 Center{ 0.0f };
            float Radius = 1.0f;
            float Near = 1.0f, Far = 0.0f; // The sun is on the near side, where Z is greater.
            float Pixel = 1.0f;            // Size of a pixel in the world
        };
        // Covers a ball with the next cascade.
        void Add(const glm::vec3& center, float radius, uint32_t tileSize);

        glm::mat3 m_ToSun{ 1.0f };
        std::array<Cascade, MaxCascades> m_Cascades;
        uint32_t m_Count = 0;
        uint32_t m_MapSize = 1;
        float m_Distance = 0.0f;
        bool m_IsFlat = false; // Waiting for PlaceFlat
    };

}
