#pragma once

#include "Pillar/Core.h"
#include <string>
#include <memory>
#include <optional>
#include <cstdint>
#include <vector>

namespace Pillar {

    enum class TextureFilter { Nearest, Linear };

    // The BC formats stay compressed on the GPU, in blocks of 4 by 4 pixels.
    enum class TextureFormat : uint8_t
    {
        RGBA8, // 4 bytes per pixel, exact.
        BC4,   // Half a byte per pixel: red only.
        BC5,   // 1 byte per pixel: red and green, such as the x and y of a normal map.
        BC7    // 1 byte per pixel: colour with alpha.
    };

    // Pixels ready for the GPU, with every smaller copy the texture should have.
    struct TextureImage
    {
        TextureFormat Format = TextureFormat::RGBA8;
        uint32_t Width = 0;
        uint32_t Height = 0;
        // Full size first, each next one half as large (rounded down, at least 1 pixel). One level
        // means no smaller copies; otherwise all of them down to 1x1. The bottom row comes first.
        // A compressed level is padded up to whole blocks.
        std::vector<std::vector<uint8_t>> Levels;
    };

    // How a texture looks when it is not drawn at its own size. The defaults suit pixel art.
    struct TextureSettings
    {
        // Nearest shows hard pixels when the texture is enlarged, Linear blends between them.
        TextureFilter Magnification = TextureFilter::Nearest;
        // Keeps smaller copies of the texture, which stop distant or shrunken surfaces from
        // flickering and cost a third more memory. Leave this off for sprite sheets and atlases:
        // in the small copies neighbouring sprites run into each other.
        bool Mipmaps = false;
        // Keeps surfaces seen at a flat angle sharp: 1 is off, 16 the most. Limited to what the
        // GPU supports. Only worth it together with Mipmaps, and ignored with Nearest
        // magnification because Intel GPUs would then blend enlarged pixels anyway.
        uint32_t MaxAnisotropy = 1;

        bool IsAnisotropic() const { return MaxAnisotropy > 1 && Magnification == TextureFilter::Linear; }
    };

    class PIL_API Texture
    {
    public:
        virtual ~Texture() = default;

        virtual uint32_t GetWidth() const = 0;
        virtual uint32_t GetHeight() const = 0;
        virtual std::uintptr_t GetImGuiTextureID() const = 0;
    };

    class PIL_API Texture2D : public Texture
    {
    public:
        // Takes the full-size image of an RGBA8 texture. The smaller copies follow from it.
        virtual void SetData(const void* data, uint32_t size) = 0;

        static std::shared_ptr<Texture2D> Create(const std::string& path, const TextureSettings& settings = {});
        // The pixels of an image file, without smaller copies. Needs the full path, unlike Create.
        // Works on any thread. Logs what went wrong.
        static std::optional<TextureImage> ReadImage(const std::string& path);
        static std::shared_ptr<Texture2D> Create(uint32_t width, uint32_t height, const TextureSettings& settings = {});
        // The image's levels are used as they are and decide about the smaller copies, so
        // TextureSettings::Mipmaps has no effect. Returns null if the image is not valid or the GPU
        // cannot read its format (see GraphicsDevice::SupportsTextureFormat).
        static std::shared_ptr<Texture2D> Create(const TextureImage& image, const TextureSettings& settings = {});
    };

    // Full size down to a single pixel, halving each time.
    inline uint32_t MipLevelCount(uint32_t width, uint32_t height)
    {
        uint32_t levels = 1;
        for (uint32_t size = width > height ? width : height; size > 1; size /= 2)
            ++levels;
        return levels;
    }

    // Bytes in one level of a TextureImage.
    inline uint32_t TextureLevelSize(TextureFormat format, uint32_t width, uint32_t height)
    {
        if (format == TextureFormat::RGBA8)
            return width * height * 4;
        const uint32_t blocks = ((width + 3) / 4) * ((height + 3) / 4);
        return blocks * (format == TextureFormat::BC4 ? 8 : 16);
    }

}
