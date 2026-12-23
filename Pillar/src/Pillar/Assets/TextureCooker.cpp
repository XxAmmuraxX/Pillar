#include "Pillar/Assets/TextureCooker.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/BlockCompression.h"
#include "Pillar/Assets/CookedCache.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Assets/ParallelFor.h"
#include <stb_image.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <memory>

namespace Pillar {

    namespace {

        // A cooked texture is this, followed by the bytes of its levels.
        struct CookedTextureHeader
        {
            uint32_t Format, Width, Height, LevelCount;
        };

        size_t GetLevelSize(TextureFormat format, uint32_t width, uint32_t height)
        {
            if (format == TextureFormat::RGBA8)
                return size_t(width) * height * 4;
            return size_t((width + 3) / 4) * ((height + 3) / 4) * (format == TextureFormat::BC4 ? 8 : 16);
        }

        // The smallest format that has all channels the image uses.
        TextureFormat ChooseFormat(const uint8_t* rgba, size_t size, const TextureImportSettings& settings)
        {
            if (!settings.Compress)
                return TextureFormat::RGBA8;
            if (settings.Usage == TextureUsage::Color)
                return TextureFormat::BC7;
            if (settings.Usage == TextureUsage::NormalMap)
                return TextureFormat::BC5;

            // Metallic-roughness textures of glTF end up as BC7: they use green and blue, and BC5
            // would only have room for them as red and green, where shaders don't look for them.
            uint8_t green = 0, blue = 0, alpha = 255;
            for (size_t i = 0; i < size; i += 4)
            {
                green |= rgba[i + 1];
                blue |= rgba[i + 2];
                alpha &= rgba[i + 3];
            }
            if (blue || alpha != 255)
                return TextureFormat::BC7;
            return green ? TextureFormat::BC5 : TextureFormat::BC4;
        }

        uint8_t ToByte(float value) { return static_cast<uint8_t>(value * 255.0f + 0.5f); }

        uint8_t LinearToSrgbByte(float value)
        {
            // Fine enough to be off by at most 1 at the darkest shades.
            static constexpr int Steps = 16384;
            static const auto Table = [] {
                std::array<uint8_t, Steps + 1> table;
                for (int i = 0; i <= Steps; ++i)
                    table[i] = ToByte(LinearToSrgb(float(i) / Steps));
                return table;
            }();
            return Table[static_cast<size_t>(value * Steps + 0.5f)];
        }

        // From x, y and z as they are stored, from 0 to 1.
        void WriteDirection(const float* stored, uint8_t* out)
        {
            float direction[3] = { stored[0] * 2 - 1, stored[1] * 2 - 1, stored[2] * 2 - 1 };
            const float length = std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
            if (length < 0.01f) // Opposite directions cancel out. Straight up is the neutral one.
                direction[0] = direction[1] = 0, direction[2] = 1;
            else
                for (float& value : direction)
                    value /= length;
            for (int c = 0; c < 3; ++c)
                out[c] = ToByte(direction[c] * 0.5f + 0.5f);
        }

        // Makes each level from the one before.
        class MipmapMaker
        {
        public:
            // Changes the pixels only if they are the directions of a normal map.
            MipmapMaker(std::vector<uint8_t> rgba, uint32_t width, uint32_t height, TextureUsage usage)
                : m_Width(width), m_Height(height), m_Usage(usage), m_Bytes(std::move(rgba))
            {
                for (int i = 0; i < 256; ++i)
                {
                    m_ToFloat[i] = i / 255.0f;
                    m_ColorToFloat[i] = usage == TextureUsage::Color ? SrgbToLinear(m_ToFloat[i]) : m_ToFloat[i];
                }
                if (usage == TextureUsage::NormalMap)
                {
                    ParallelFor(height, [this](size_t y) {
                        std::vector<float> row(size_t(m_Width) * 4);
                        ReadRow(y, row.data());
                        WriteRow(y, row.data());
                    });
                }
            }

            uint32_t GetWidth() const { return m_Width; }
            uint32_t GetHeight() const { return m_Height; }
            const std::vector<uint8_t>& GetBytes() const { return m_Bytes; }

            void Halve()
            {
                const uint32_t width = std::max(m_Width / 2, 1u), height = std::max(m_Height / 2, 1u);
                const auto columns = GetCovered(m_Width, width), rows = GetCovered(m_Height, height);
                std::vector<float> pixels(size_t(width) * height * 4);
                ParallelFor(height, [&](size_t y) {
                    std::vector<float> decoded(m_Pixels.empty() ? size_t(m_Width) * 4 : 0);
                    std::vector<float> weights(width);
                    float* target = &pixels[y * width * 4];
                    for (int i = 0; i < rows[y].Count; ++i)
                    {
                        const float* source = decoded.data();
                        if (m_Pixels.empty())
                            ReadRow(rows[y].First + i, decoded.data());
                        else
                            source = &m_Pixels[(rows[y].First + i) * m_Width * 4];
                        for (uint32_t x = 0; x < width; ++x)
                            for (int k = 0; k < columns[x].Count; ++k)
                                AddPixel(source + (columns[x].First + k) * 4, rows[y].Shares[i] * columns[x].Shares[k],
                                         target + x * 4, weights[x]);
                    }
                    for (uint32_t x = 0; x < width; ++x)
                        for (int c = 0; c < 3; ++c)
                            target[x * 4 + c] = std::min(target[x * 4 + c] / weights[x], 1.0f);
                });

                m_Pixels = std::move(pixels);
                m_Width = width;
                m_Height = height;
                m_Bytes.resize(m_Pixels.size());
                ParallelFor(height, [this](size_t y) { WriteRow(y, &m_Pixels[y * m_Width * 4]); });
            }

        private:
            // The pixels that one pixel of the smaller level covers along one axis: 2, or 3 if the
            // larger level has an odd size.
            struct Covered
            {
                size_t First = 0;
                int Count = 0;
                float Shares[3] = {};
            };

            static std::vector<Covered> GetCovered(uint64_t from, uint64_t to)
            {
                std::vector<Covered> all(to);
                for (uint64_t i = 0; i < to; ++i)
                {
                    // Measured in steps of 1 / to of a pixel, where everything is a whole number.
                    const uint64_t begin = i * from, end = begin + from;
                    Covered& covered = all[i];
                    covered.First = begin / to;
                    for (uint64_t pixel = covered.First; pixel * to < end; ++pixel)
                        covered.Shares[covered.Count++] =
                            float(std::min(end, (pixel + 1) * to) - std::max(begin, pixel * to)) / float(from);
                }
                return all;
            }

            void AddPixel(const float* pixel, float share, float* sum, float& weight) const
            {
                // The more see-through a pixel is, the less its colour counts. The small number
                // keeps the colour where all pixels are see-through.
                const float colorShare = m_Usage == TextureUsage::Color ? share * (pixel[3] + 0.0001f) : share;
                sum[0] += pixel[0] * colorShare;
                sum[1] += pixel[1] * colorShare;
                sum[2] += pixel[2] * colorShare;
                sum[3] += pixel[3] * share;
                weight += colorShare;
            }

            // From the bytes to numbers that can be averaged.
            void ReadRow(size_t y, float* row) const
            {
                const uint8_t* bytes = &m_Bytes[y * m_Width * 4];
                for (size_t i = 0; i < size_t(m_Width) * 4; i += 4)
                {
                    for (int c = 0; c < 3; ++c)
                        row[i + c] = m_ColorToFloat[bytes[i + c]];
                    row[i + 3] = m_ToFloat[bytes[i + 3]];
                }
            }

            void WriteRow(size_t y, const float* row)
            {
                uint8_t* bytes = &m_Bytes[y * m_Width * 4];
                for (size_t i = 0; i < size_t(m_Width) * 4; i += 4)
                {
                    if (m_Usage == TextureUsage::NormalMap)
                        WriteDirection(row + i, bytes + i);
                    else
                        for (int c = 0; c < 3; ++c)
                            bytes[i + c] = m_Usage == TextureUsage::Color ? LinearToSrgbByte(row[i + c]) : ToByte(row[i + c]);
                    bytes[i + 3] = ToByte(std::min(row[i + 3], 1.0f));
                }
            }

            uint32_t m_Width, m_Height;
            TextureUsage m_Usage;
            float m_ToFloat[256], m_ColorToFloat[256];
            std::vector<uint8_t> m_Bytes;
            std::vector<float> m_Pixels; // The same without rounding. Not kept for the first level, which is large.
        };

    }

    bool CanCookTexture(const std::vector<uint8_t>& file)
    {
        constexpr int64_t MaxPixels = 16 * 1024 * 1024;
        int width = 0, height = 0;
        return file.size() <= INT_MAX &&
               stbi_info_from_memory(file.data(), static_cast<int>(file.size()), &width, &height, nullptr) &&
               width > 0 && height > 0 && int64_t(width) * height <= MaxPixels;
    }

    std::vector<uint8_t> CookTexture(const std::vector<uint8_t>& file, const AssetMeta& meta)
    {
        if (!CanCookTexture(file))
            return {};
        int width = 0, height = 0;
        stbi_set_flip_vertically_on_load_thread(1);
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(file.data(), static_cast<int>(file.size()), &width, &height, nullptr, STBI_rgb_alpha), stbi_image_free);
        if (!pixels)
            return {};

        const TextureImage image = MakeTextureImage(pixels.get(), width, height, meta.Texture);
        const CookedTextureHeader header{ static_cast<uint32_t>(image.Format), image.Width, image.Height,
                                          static_cast<uint32_t>(image.Levels.size()) };
        std::vector<uint8_t> bytes;
        AssetFiles::Append(bytes, &header, 1);
        for (const auto& level : image.Levels)
            AssetFiles::Append(bytes, level.data(), level.size());
        return bytes;
    }

    std::optional<TextureImage> LoadCookedTexture(const std::filesystem::path& image, const std::filesystem::path& cookedFolder)
    {
        const auto meta = LoadAssetMeta(image);
        const auto file = meta ? AssetFiles::Read(image) : std::nullopt;
        if (!file || !CanCookTexture(*file))
            return std::nullopt;
        return ReadCookedTexture(GetOrCook(cookedFolder, MakeCookedKey(*meta, *file, TextureCookerVersion),
                                           [&] { return CookTexture(*file, *meta); }));
    }

    std::optional<TextureImage> ReadCookedTexture(const std::vector<uint8_t>& bytes)
    {
        AssetFiles::ByteReader reader(bytes);
        CookedTextureHeader header{};
        constexpr uint32_t MaxSize = 65536;
        if (!reader.Read(&header, 1) || header.Format > static_cast<uint32_t>(TextureFormat::BC7) || header.Width == 0 ||
            header.Height == 0 || header.Width > MaxSize || header.Height > MaxSize ||
            (header.LevelCount != 1 && header.LevelCount != MipLevelCount(header.Width, header.Height)))
            return std::nullopt;

        TextureImage image{ static_cast<TextureFormat>(header.Format), header.Width, header.Height, {} };
        image.Levels.resize(header.LevelCount);
        for (uint32_t i = 0; i < header.LevelCount; ++i)
            if (!reader.Read(image.Levels[i], GetLevelSize(image.Format, std::max(image.Width >> i, 1u), std::max(image.Height >> i, 1u))))
                return std::nullopt;
        if (reader.GetRemaining())
            return std::nullopt;
        return image;
    }

    TextureImage MakeTextureImage(const uint8_t* rgba, uint32_t width, uint32_t height, const TextureImportSettings& settings)
    {
        const size_t size = size_t(width) * height * 4;
        TextureImage image{ ChooseFormat(rgba, size, settings), width, height, {} };
        const uint32_t levels = settings.Style == TextureStyle::Smooth ? MipLevelCount(width, height) : 1;
        MipmapMaker maker({ rgba, rgba + size }, width, height, settings.Usage);
        for (uint32_t i = 0; i < levels; ++i)
        {
            if (i > 0)
                maker.Halve();
            image.Levels.push_back(image.Format == TextureFormat::RGBA8
                                       ? maker.GetBytes()
                                       : CompressBlocks(image.Format, maker.GetBytes().data(), maker.GetWidth(), maker.GetHeight()));
        }
        return image;
    }

}
