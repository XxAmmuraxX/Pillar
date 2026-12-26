#pragma once

#include "Pillar/Core.h"

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Pillar {

    class CommandList;
    class Framebuffer;
    class Pipeline;
    class Texture2D;
    class VertexBuffer;

    // The average colours of textures, one pixel for each. A ray that only wants to know how much light a wall gives back doesn't
    // have to look at its pattern. The first one is white, for things without a texture.
    class PIL_API TextureColors
    {
    public:
        static constexpr uint32_t Most = 2048; // All others count as white.

        // Which pixel belongs to the texture. New ones are measured by the next call of Measure.
        uint32_t Find(const std::shared_ptr<const Texture2D>& texture);
        // Between passes. False if it didn't work.
        bool Measure(CommandList& commands, const VertexBuffer& triangle);
        const std::shared_ptr<Framebuffer>& GetImage() const { return m_Image; }

    private:
        struct Entry
        {
            std::weak_ptr<const Texture2D> Texture; // Another one can end up at the same address.
            uint32_t Place;
        };
        std::unordered_map<const Texture2D*, Entry> m_Places;
        std::vector<std::pair<std::shared_ptr<const Texture2D>, uint32_t>> m_New;
        std::vector<uint32_t> m_Free;
        std::shared_ptr<Framebuffer> m_Image;
        std::shared_ptr<Pipeline> m_Pipeline;
        uint32_t m_Used = 1;
        bool m_HasFailed = false;
    };

}
