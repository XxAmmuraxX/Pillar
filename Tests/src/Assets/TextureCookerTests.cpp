// TextureCookerTests: textures keep their look when they are shrunk and compressed.
#include "BlockDecoder.h"
#include "GltfFile.h"
#include "Pillar/Assets/BlockCompression.h"
#include "Pillar/Assets/TextureCooker.h"

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <functional>
#include <random>

using namespace Pillar;
using AssetTests::BlockDecoder;

namespace {

    using Pixel = std::array<uint8_t, 4>;

    struct Picture
    {
        uint32_t Width, Height;
        std::vector<uint8_t> Rgba;

        Picture(uint32_t width, uint32_t height, const std::function<Pixel(uint32_t, uint32_t)>& getPixel) : Width(width), Height(height)
        {
            for (uint32_t y = 0; y < height; ++y)
                for (uint32_t x = 0; x < width; ++x)
                {
                    const Pixel pixel = getPixel(x, y);
                    Rgba.insert(Rgba.end(), pixel.begin(), pixel.end());
                }
        }
    };

    TextureImportSettings MakeSettings(TextureUsage usage, TextureStyle style, bool compress)
    {
        TextureImportSettings settings;
        settings.Usage = usage;
        settings.Style = style;
        settings.Compress = compress;
        return settings;
    }

    std::vector<uint8_t> GetLevel(const TextureImage& image, uint32_t level)
    {
        return BlockDecoder::Decode(image.Format, image.Levels.at(level), std::max(image.Width >> level, 1u), std::max(image.Height >> level, 1u));
    }

    // In dB over the first channels: 40 is hard to tell from the original, and 50 impossible.
    double MeasureQuality(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int channels)
    {
        EXPECT_EQ(a.size(), b.size());
        double sum = 0;
        for (size_t i = 0; i < a.size(); ++i)
            if (static_cast<int>(i % 4) < channels)
                sum += (a[i] - b[i]) * (a[i] - b[i]);
        const double mean = sum / (a.size() / 4 * channels);
        return mean > 0 ? 10 * std::log10(255 * 255 / mean) : 99;
    }

    uint8_t Clamp(double value) { return static_cast<uint8_t>(std::clamp(value, 0.0, 255.0) + 0.5); }

    constexpr uint32_t Size = 128;

    // Soft light, a pattern, edges between unrelated colours, and grain, as photos have.
    Pixel GetPhotoPixel(uint32_t x, uint32_t y, std::mt19937& random)
    {
        const double light = 0.6 + 0.4 * std::sin(x * 0.05) * std::cos(y * 0.04), grain = int(random() % 9) - 4.0;
        const double pattern = 20 * std::sin(x * 0.9 + y * 0.3) * std::sin(y * 0.7);
        const bool leaf = std::sin(x * 0.11 + 2 * std::sin(y * 0.07)) + std::sin(y * 0.13) > 0.3;
        const double r = leaf ? 60 : 190, g = leaf ? 140 : 120, b = leaf ? 40 : 90;
        return { Clamp(r * light + pattern + grain), Clamp(g * light + pattern * 0.8 + grain), Clamp(b * light + pattern * 0.5 + grain), 255 };
    }

}

TEST(TextureCookerTests, SolidColoursAreExact)
{
    // Each block has another colour. Together they have every value in every channel.
    const Picture picture(64, 64, [](uint32_t x, uint32_t y) {
        const uint32_t block = y / 4 * 16 + x / 4;
        return Pixel{ uint8_t(block), uint8_t(255 - block), uint8_t(block * 7), uint8_t(block * 13) };
    });
    const auto expectSame = [&](TextureFormat format, int channels) {
        const auto blocks = CompressBlocks(format, picture.Rgba.data(), 64, 64);
        EXPECT_EQ(MeasureQuality(BlockDecoder::Decode(format, blocks, 64, 64), picture.Rgba, channels), 99);
    };
    expectSame(TextureFormat::BC4, 1);
    expectSame(TextureFormat::BC5, 2);
    expectSame(TextureFormat::BC7, 4);
}

TEST(TextureCookerTests, QualityIsHigh)
{
    std::mt19937 random(1);
    const auto measure = [](const char* name, TextureFormat format, int channels, double least, const std::function<Pixel(uint32_t, uint32_t)>& getPixel) {
        const Picture picture(Size, Size, getPixel);
        const auto blocks = CompressBlocks(format, picture.Rgba.data(), Size, Size);
        const double quality = MeasureQuality(BlockDecoder::Decode(format, blocks, Size, Size), picture.Rgba, channels);
        EXPECT_GT(quality, least) << name;
    };
    const auto gradient = [](uint32_t x, uint32_t y) { return Pixel{ uint8_t(x * 2), uint8_t(y * 2), uint8_t(255 - x - y / 2), 255 }; };
    const auto noise = [&](uint32_t, uint32_t) { return Pixel{ uint8_t(random()), uint8_t(random()), uint8_t(random()), 255 }; };
    const auto photo = [&](uint32_t x, uint32_t y) { return GetPhotoPixel(x, y, random); };
    measure("BC7 gradient", TextureFormat::BC7, 4, 47, gradient);
    measure("BC7 noise", TextureFormat::BC7, 4, 17.5, noise);
    measure("BC7 photo", TextureFormat::BC7, 4, 46.5, photo);
    measure("BC7 cut-out", TextureFormat::BC7, 4, 37, [&](uint32_t x, uint32_t y) {
        Pixel pixel = photo(x, y);
        pixel[3] = Clamp((12 - std::hypot(x % 32 - 16.0, y % 32 - 16.0)) * 255 + 127);
        return pixel;
    });
    measure("BC5 normal map", TextureFormat::BC5, 2, 44.5, [](uint32_t x, uint32_t y) {
        const glm::dvec3 n = glm::normalize(glm::dvec3(std::sin(x * 0.4) * 0.5, std::sin(y * 0.3 + x * 0.1) * 0.4, 1));
        return Pixel{ Clamp((n.x * 0.5 + 0.5) * 255), Clamp((n.y * 0.5 + 0.5) * 255), Clamp((n.z * 0.5 + 0.5) * 255), 255 };
    });
    measure("BC4 photo", TextureFormat::BC4, 1, 41.5, photo);
    measure("BC4 noise", TextureFormat::BC4, 1, 29.5, noise);
}

TEST(TextureCookerTests, OpaqueStaysOpaque)
{
    std::mt19937 random(2);
    const Picture picture(Size, Size, [&](uint32_t, uint32_t) { return Pixel{ uint8_t(random()), uint8_t(random()), uint8_t(random()), 255 }; });
    const auto image = MakeTextureImage(picture.Rgba.data(), Size, Size, MakeSettings(TextureUsage::Color, TextureStyle::Smooth, true));
    for (uint32_t level = 0; level < image.Levels.size(); ++level)
    {
        const auto pixels = GetLevel(image, level);
        for (size_t i = 3; i < pixels.size(); i += 4)
            ASSERT_EQ(pixels[i], 255) << "level " << level;
    }
}

TEST(TextureCookerTests, SidesNeedNotBeMultiplesOf4)
{
    for (const auto [width, height] : { std::pair(1u, 1u), std::pair(5u, 3u), std::pair(4u, 9u) })
    {
        const Picture picture(width, height, [](uint32_t x, uint32_t y) { return Pixel{ uint8_t(x * 5), uint8_t(y * 5), 50, 255 }; });
        const auto blocks = CompressBlocks(TextureFormat::BC7, picture.Rgba.data(), width, height);
        EXPECT_GT(MeasureQuality(BlockDecoder::Decode(TextureFormat::BC7, blocks, width, height), picture.Rgba, 4), 40);
    }
}

TEST(TextureCookerTests, ColoursAreAveragedAsLight)
{
    const Picture board(4, 2, [](uint32_t x, uint32_t y) { const uint8_t v = (x + y) % 2 ? 255 : 0; return Pixel{ v, v, v, 255 }; });
    const auto color = MakeTextureImage(board.Rgba.data(), 4, 2, MakeSettings(TextureUsage::Color, TextureStyle::Smooth, false));
    ASSERT_EQ(color.Levels.size(), 3u);
    EXPECT_EQ(color.Format, TextureFormat::RGBA8);
    EXPECT_EQ(color.Levels[0], board.Rgba);
    EXPECT_EQ(color.Levels[1], (std::vector<uint8_t>{ 188, 188, 188, 255, 188, 188, 188, 255 })); // Half the light
    EXPECT_EQ(color.Levels[2], (std::vector<uint8_t>{ 188, 188, 188, 255 }));

    const auto data = MakeTextureImage(board.Rgba.data(), 4, 2, MakeSettings(TextureUsage::Data, TextureStyle::Smooth, false));
    EXPECT_EQ(data.Levels[2], (std::vector<uint8_t>{ 128, 128, 128, 255 }));
}

TEST(TextureCookerTests, SeeThroughPixelsDontLendTheirColour)
{
    const Picture picture(2, 2, [](uint32_t x, uint32_t) { return x ? Pixel{ 0, 255, 0, 0 } : Pixel{ 200, 0, 0, 255 }; });
    const auto image = MakeTextureImage(picture.Rgba.data(), 2, 2, MakeSettings(TextureUsage::Color, TextureStyle::Smooth, false));
    const auto& pixel = image.Levels[1];
    EXPECT_NEAR(pixel[0], 200, 1);
    EXPECT_LE(pixel[1], 1);
    EXPECT_EQ(pixel[3], 128);

    // Without any other pixels, the colour stays.
    const Picture empty(2, 2, [](uint32_t, uint32_t) { return Pixel{ 10, 100, 200, 0 }; });
    EXPECT_EQ(MakeTextureImage(empty.Rgba.data(), 2, 2, MakeSettings(TextureUsage::Color, TextureStyle::Smooth, false)).Levels[1],
              (std::vector<uint8_t>{ 10, 100, 200, 0 }));
}

TEST(TextureCookerTests, OddSizesCoverEveryPixel)
{
    const Picture picture(5, 3, [](uint32_t x, uint32_t y) { const uint8_t v = x == 4 && y == 2 ? 255 : 0; return Pixel{ v, 0, 0, 255 }; });
    const auto image = MakeTextureImage(picture.Rgba.data(), 5, 3, MakeSettings(TextureUsage::Data, TextureStyle::Smooth, false));
    ASSERT_EQ(image.Levels.size(), 3u);
    ASSERT_EQ(image.Levels[1].size(), 2u * 4);
    EXPECT_EQ(image.Levels[1][0], 0);
    EXPECT_EQ(image.Levels[1][4], 34); // One pixel of the 2.5 x 3 it covers
    EXPECT_EQ(image.Levels[2][0], 17); // One of 5 x 3
}

TEST(TextureCookerTests, NormalMapsKeepTheirLength)
{
    // Slopes to the left and right, which would average to a short direction.
    const Picture picture(4, 4, [](uint32_t x, uint32_t) { return x % 2 ? Pixel{ 218, 128, 218, 255 } : Pixel{ 128, 218, 218, 255 }; });
    const auto settings = MakeSettings(TextureUsage::NormalMap, TextureStyle::Smooth, false);
    const auto image = MakeTextureImage(picture.Rgba.data(), 4, 4, settings);
    for (const auto& level : image.Levels)
        for (size_t i = 0; i < level.size(); i += 4)
            EXPECT_NEAR(glm::length(glm::vec3(level[i], level[i + 1], level[i + 2]) / 127.5f - 1.0f), 1.0f, 0.01f);

    // Opposite directions have no average.
    const Picture opposite(2, 1, [](uint32_t x, uint32_t) { return x ? Pixel{ 255, 128, 128, 255 } : Pixel{ 0, 127, 127, 255 }; });
    EXPECT_EQ(MakeTextureImage(opposite.Rgba.data(), 2, 1, settings).Levels[1], (std::vector<uint8_t>{ 128, 128, 255, 255 }));
}

TEST(TextureCookerTests, FormatKeepsTheChannelsInUse)
{
    const auto getFormat = [](TextureUsage usage, Pixel pixel, bool compress = true) {
        return MakeTextureImage(pixel.data(), 1, 1, MakeSettings(usage, TextureStyle::Smooth, compress)).Format;
    };
    EXPECT_EQ(getFormat(TextureUsage::Color, { 9, 0, 0, 255 }), TextureFormat::BC7);
    EXPECT_EQ(getFormat(TextureUsage::NormalMap, { 128, 128, 255, 255 }), TextureFormat::BC5);
    EXPECT_EQ(getFormat(TextureUsage::Data, { 9, 0, 0, 255 }), TextureFormat::BC4);
    EXPECT_EQ(getFormat(TextureUsage::Data, { 9, 9, 0, 255 }), TextureFormat::BC5);
    EXPECT_EQ(getFormat(TextureUsage::Data, { 0, 9, 9, 255 }), TextureFormat::BC7);
    EXPECT_EQ(getFormat(TextureUsage::Data, { 9, 0, 0, 254 }), TextureFormat::BC7);
    for (const TextureUsage usage : { TextureUsage::Color, TextureUsage::Data, TextureUsage::NormalMap })
        EXPECT_EQ(getFormat(usage, { 9, 0, 0, 255 }, false), TextureFormat::RGBA8);
}

TEST(TextureCookerTests, CookedTexturesAreReadBack)
{
    const Picture picture(6, 5, [](uint32_t x, uint32_t y) { return Pixel{ uint8_t(x * 40), uint8_t(y * 50), 7, uint8_t(255 - x) }; });
    const std::string png = AssetTests::MakePng(6, 5, picture.Rgba);
    const std::vector<uint8_t> file(png.begin(), png.end());
    EXPECT_TRUE(CanCookTexture(file));

    AssetMeta meta;
    const auto pixelArt = ReadCookedTexture(CookTexture(file, meta));
    ASSERT_TRUE(pixelArt);
    EXPECT_EQ(pixelArt->Format, TextureFormat::RGBA8);
    EXPECT_EQ(pixelArt->Width, 6u);
    EXPECT_EQ(pixelArt->Height, 5u);
    ASSERT_EQ(pixelArt->Levels.size(), 1u);
    // Image files begin with the top row, textures with the bottom one.
    for (uint32_t y = 0; y < 5; ++y)
        EXPECT_TRUE(std::equal(&picture.Rgba[y * 24], &picture.Rgba[y * 24] + 24, &pixelArt->Levels[0][(4 - y) * 24]));

    for (const TextureUsage usage : { TextureUsage::Color, TextureUsage::Data, TextureUsage::NormalMap })
    {
        meta.Texture = MakeSettings(usage, TextureStyle::Smooth, true);
        const auto bytes = CookTexture(file, meta);
        EXPECT_EQ(CookTexture(file, meta), bytes);
        const auto image = ReadCookedTexture(bytes);
        ASSERT_TRUE(image);
        EXPECT_EQ(image->Levels.size(), 3u);
        if (usage != TextureUsage::NormalMap)
            EXPECT_NEAR(GetLevel(*image, 0)[1], 200, 10); // Of the bottom row

        // Anything that is cut off, added or out of range is noticed.
        for (size_t size = 0; size < bytes.size(); ++size)
            EXPECT_FALSE(ReadCookedTexture({ bytes.begin(), bytes.begin() + size }));
        auto damaged = bytes;
        damaged.push_back(0);
        EXPECT_FALSE(ReadCookedTexture(damaged));
        for (size_t i = 0; i < 16; ++i)
        {
            damaged = bytes;
            damaged[i] ^= 0x80;
            EXPECT_FALSE(ReadCookedTexture(damaged)) << i;
        }
    }
}

TEST(TextureCookerTests, UnusableFilesAreRefused)
{
    const Picture picture(4, 4, [](uint32_t, uint32_t) { return Pixel{ 1, 2, 3, 255 }; });
    const std::string good = AssetTests::MakePng(4, 4, picture.Rgba);
    std::string large = good, cut = good.substr(0, 60);
    large.replace(16, 8, std::string("\0\0\x20\0\0\0\x08\x01", 8)); // 8192 x 2049
    for (const std::string& text : { std::string(), std::string("not an image"), large, cut })
        EXPECT_TRUE(CookTexture({ text.begin(), text.end() }, AssetMeta()).empty());
    EXPECT_FALSE(CanCookTexture({ large.begin(), large.end() }));
}
