#include "Pillar/Renderer/Texture.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/AssetManager.h"

#include <algorithm>

#define STBI_MAX_DIMENSIONS 8192
#ifdef PIL_WINDOWS
#define STBI_WINDOWS_UTF8
#endif
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace Pillar {

    std::shared_ptr<Texture2D> Texture2D::Create(uint32_t width, uint32_t height, const TextureSettings& settings)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateTexture2D(width, height, settings) : nullptr;
    }

    std::shared_ptr<Texture2D> Texture2D::Create(const TextureImage& image, const TextureSettings& settings)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateTexture2D(image, settings) : nullptr;
    }

    std::shared_ptr<Texture2D> GraphicsDevice::CreateTexture2D(const TextureImage& image, const TextureSettings& settings)
    {
        if (!SupportsTextureFormat(image.Format))
        {
            PIL_CORE_ERROR("This GPU cannot read compressed textures");
            return nullptr;
        }
        if (!image.Width || !image.Height || image.Width > 8192 || image.Height > 8192)
        {
            PIL_CORE_ERROR("Texture image of {}x{} pixels: each side must have 1 to 8192", image.Width, image.Height);
            return nullptr;
        }
        const uint32_t allLevels = MipLevelCount(image.Width, image.Height);
        if (image.Levels.size() != 1 && image.Levels.size() != allLevels)
        {
            PIL_CORE_ERROR("Texture image of {}x{} pixels has {} levels: it needs 1 or all {}",
                image.Width, image.Height, image.Levels.size(), allLevels);
            return nullptr;
        }
        for (uint32_t level = 0; level < image.Levels.size(); ++level)
        {
            const uint32_t width = std::max(image.Width >> level, 1u), height = std::max(image.Height >> level, 1u);
            const uint32_t expected = TextureLevelSize(image.Format, width, height);
            if (image.Levels[level].size() != expected)
            {
                PIL_CORE_ERROR("Texture image level {} ({}x{} pixels) has {} bytes instead of {}",
                    level, width, height, image.Levels[level].size(), expected);
                return nullptr;
            }
        }

        TextureSettings applied = settings;
        applied.Mipmaps = image.Levels.size() > 1;
        return CreateTextureImpl(image, applied);
    }

    std::optional<TextureImage> Texture2D::ReadImage(const std::string& path)
    {
        int width = 0, height = 0;
        if (!stbi_info(path.c_str(), &width, &height, nullptr) ||
            width <= 0 || height <= 0 ||
            static_cast<uint64_t>(width) * height > 16u * 1024u * 1024u)
        {
            PIL_CORE_WARN("Texture missing, invalid or over 16 megapixels: {}", path);
            return std::nullopt;
        }

        // All devices receive RGBA8 pixels in the engine's bottom-left convention.
        stbi_set_flip_vertically_on_load_thread(1);
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load(path.c_str(), &width, &height, nullptr, STBI_rgb_alpha), stbi_image_free);
        if (!pixels)
        {
            PIL_CORE_WARN("Could not decode texture: {}", path);
            return std::nullopt;
        }

        TextureImage image{ TextureFormat::RGBA8, static_cast<uint32_t>(width), static_cast<uint32_t>(height), {} };
        image.Levels.emplace_back(pixels.get(), pixels.get() + static_cast<size_t>(width) * height * 4);
        return image;
    }

    std::shared_ptr<Texture2D> Texture2D::Create(const std::string& path, const TextureSettings& settings)
    {
        auto* device = Renderer::GetDevice();
        if (!device)
            return nullptr;
        const auto image = ReadImage(AssetManager::GetTexturePath(path));
        auto texture = image ? device->CreateTexture2D(image->Width, image->Height, settings) : nullptr;
        if (!texture)
            return AssetManager::GetMissingTexture();
        texture->SetData(image->Levels[0].data(), static_cast<uint32_t>(image->Levels[0].size()));
        return texture;
    }

}
