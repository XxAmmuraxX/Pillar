#pragma once

#include "Pillar/Core.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace Pillar {

    struct SceneLamp;
    struct SceneView;

    // Finds out which lamps can reach which part of the picture, so that a pixel only has to look
    // at a few of them. The picture is divided into tiles, and the distance from the camera into
    // slices. Each tile and each slice has one bit per lamp. A lamp whose bit is set in both may
    // reach the pixel. Compared to a list of lamps for every tile, this never overflows.
    class PIL_API LampGrid
    {
    public:
        static constexpr uint32_t MaxLamps = 128;
        static constexpr uint32_t Columns = 32, Rows = 18, Slices = 64;

        using Mask = std::array<uint32_t, MaxLamps / 32>;
        // What the mesh shader reads. It fills the largest block that every GPU can bind.
        struct Constants
        {
            struct Lamp
            {
                glm::vec4 Place; // Position and 1 / range^2. For a sun the way to it and -1.
                glm::vec4 Color; // And the offset of the beam
                glm::vec4 Beam;  // Its direction times its scale, and size^2 of the lamp
            };
            Lamp Lamps[MaxLamps];
            Mask Tiles[Rows * Columns];
            Mask SliceMasks[Slices];
        };
        static_assert(sizeof(Constants) == 16384, "Must fit the smallest limit of uniform blocks");

        // Replaces the content. Lamps the camera can't see the light of are left out. If there are too
        // many, the first ones in the list and the nearest ones stay. The order stays as it is, at least
        // of the first ones.
        void Build(const SceneView& view, const std::vector<SceneLamp>& lamps, bool cull, uint32_t first = 0);

        // One lamp, as shaders want it
        static Constants::Lamp Pack(const SceneLamp& lamp);
        // The smallest ball around everything that the lamp lights: middle and radius.
        static glm::vec4 FindSphere(const SceneLamp& lamp);

        uint32_t GetCount() const { return m_Count; }
        const Constants& GetConstants() const { return m_Constants; }
        // Which part of the picture a lamp may reach: the first column and row, and those after the last ones
        const glm::uvec4& GetTiles(uint32_t lamp) const { return m_Items[lamp].Tiles; }
        float GetInAir(uint32_t lamp) const { return m_Items[lamp].InAir; }
        // How a distance along the view becomes a slice: x * log2(distance) + y * distance + z.
        const glm::vec3& GetSliceFormula() const { return m_SliceFormula; }

    private:
        struct Item
        {
            const SceneLamp* Lamp;
            glm::vec4 Sphere; // Around everything it reaches
            float Near;       // Distance of the sphere's nearest point along the view
            glm::uvec4 Tiles{ 0 };
            float InAir = 1.0f;
        };
        std::vector<Item> m_Items;
        Constants m_Constants{};
        glm::vec3 m_SliceFormula{ 0.0f };
        uint32_t m_Count = 0;
    };

}
