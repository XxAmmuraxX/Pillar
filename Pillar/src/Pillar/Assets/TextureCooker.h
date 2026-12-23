#pragma once

#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Renderer/Texture.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace Pillar {

    // Part of the key of cooked files (see CookedCache.h). Raise it whenever the same source would
    // give different bytes.
    constexpr uint32_t TextureCookerVersion = 1;

    // Whether CookTexture accepts an image file, judged by its first bytes: at most 16 megapixels
    // and 8192 pixels on a side.
    bool CanCookTexture(const std::vector<uint8_t>& file);

    // Turns an image file into the bytes of a texture that is ready for the GPU. Made for
    // GetOrCook, so no bytes means that the file is damaged or can't be used.
    std::vector<uint8_t> CookTexture(const std::vector<uint8_t>& file, const AssetMeta& meta);

    // Reads an image file that CanCookTexture accepts, through the cooked files in cookedFolder:
    // the first time takes seconds for a large image, the next times take milliseconds.
    // Can run on any thread. Returns nothing if the image or its .meta file can't be used.
    std::optional<TextureImage> LoadCookedTexture(const std::filesystem::path& image, const std::filesystem::path& cookedFolder);

    // Whether a texture is worth cooking. Pixel art without compression loads just as fast as it is.
    inline bool NeedsCooking(const TextureImportSettings& settings) { return settings.Style == TextureStyle::Smooth || settings.Compress; }

    // Reads what CookTexture returned. Returns nothing if the bytes are damaged.
    std::optional<TextureImage> ReadCookedTexture(const std::vector<uint8_t>& bytes);

    // rgba holds width * height pixels of 4 bytes, bottom row first.
    //
    // Smooth textures get all smaller copies, made so that they look like the original from far
    // away: colours are averaged as amounts of light, see-through pixels don't lend their colour
    // to their neighbours, and the directions in a normal map keep their length. Colours stay sRGB.
    //
    // Compressed textures give a shader the same channels as uncompressed ones, with one exception:
    // normal maps are stored as BC5, which has no blue. A shader has to work out z from x and y.
    TextureImage MakeTextureImage(const uint8_t* rgba, uint32_t width, uint32_t height, const TextureImportSettings& settings);

}
