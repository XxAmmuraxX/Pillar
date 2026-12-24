#pragma once

#include "Pillar/Renderer/Texture.h"
#include <cstdint>
#include <vector>

namespace Pillar {

    // Packs one level of a texture into one of the BC formats, using several threads. rgba holds
    // width * height pixels of 4 bytes. The last blocks repeat the edge if a side isn't a multiple of 4.
    // Blocks of a single colour come out exact, and blocks without see-through pixels stay opaque.
    std::vector<uint8_t> CompressBlocks(TextureFormat format, const uint8_t* rgba, uint32_t width, uint32_t height);

}
