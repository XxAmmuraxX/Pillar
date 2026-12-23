// Enlarged, shrunken and flattened textures on every backend, with and without mipmaps, and
// textures made from ready-made levels and compressed blocks.

#include "BackendFixture.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Texture.h"

#include <functional>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr uint32_t kSize = 64;
    constexpr Color kBlack{ 0, 0, 0, 255 };
    constexpr Color kWhite{ 255, 255, 255, 255 };

    TextureSettings Mipmapped(uint32_t anisotropy = 1)
    {
        TextureSettings settings;
        settings.Mipmaps = true;
        settings.MaxAnisotropy = anisotropy;
        return settings;
    }

    using Bytes = std::vector<uint8_t>;

    Bytes Repeat(const Bytes& pattern, size_t count)
    {
        Bytes result;
        for (size_t i = 0; i < count; ++i)
            result.insert(result.end(), pattern.begin(), pattern.end());
        return result;
    }

    // One channel of a BC4 or BC5 block: the bottom two rows have the first value, the rest the second.
    Bytes TwoRowsEach(uint8_t bottom, uint8_t top)
    {
        // Three bits per pixel choose value 0 or 1, starting with the lowest bits.
        return { bottom, top, 0, 0, 0, 0x49, 0x92, 0x24 };
    }

    // BC7 mode 6 with two equal end points. Seven bits per channel and one shared by all four,
    // so the channels must be all even or all odd.
    Bytes SolidBC7(const Color& color)
    {
        Bytes block(16);
        size_t position = 0;
        const auto put = [&](uint32_t value, size_t bits) {
            for (size_t i = 0; i < bits; ++i, ++position)
                block[position / 8] |= ((value >> i) & 1) << (position % 8);
        };
        put(1 << 6, 7);
        for (uint8_t channel : color)
        {
            put(channel >> 1, 7);
            put(channel >> 1, 7);
        }
        put(color[0] & 1, 1);
        put(color[0] & 1, 1);
        return block;
    }

    class TextureFilterTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ kSize, kSize });
        }

        void TearDown() override
        {
            Target.reset();
            BackendTest::TearDown();
        }

        static void Fill(Texture2D& texture, const std::function<Color(uint32_t, uint32_t)>& color)
        {
            std::vector<Color> pixels;
            for (uint32_t y = 0; y < texture.GetHeight(); ++y)
                for (uint32_t x = 0; x < texture.GetWidth(); ++x)
                    pixels.push_back(color(x, y));
            texture.SetData(pixels.data(), static_cast<uint32_t>(pixels.size() * sizeof(Color)));
        }

        // Draws the texture with its bottom-left corner at the given pixel.
        static void Draw(const std::shared_ptr<Texture2D>& texture, glm::vec2 corner, glm::vec2 size)
        {
            Renderer2D::DrawQuad(corner + size * 0.5f, size, glm::vec4(1.0f), texture);
        }

        void Render(const std::function<void()>& draw)
        {
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
            Renderer2D::BeginScene(OrthographicCamera(0, kSize, 0, kSize));
            draw();
            Renderer2D::EndScene();
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }
    };

    TEST(TextureSettingsTests, MipLevelsReachASinglePixel)
    {
        EXPECT_EQ(MipLevelCount(1, 1), 1u);
        EXPECT_EQ(MipLevelCount(2, 1), 2u);
        EXPECT_EQ(MipLevelCount(5, 37), 6u);
        EXPECT_EQ(MipLevelCount(8192, 16), 14u);
    }

    TEST_P(TextureFilterTest, EnlargedPixelArtKeepsHardEdges)
    {
        for (const TextureSettings& settings : { TextureSettings{}, Mipmapped(), Mipmapped(16) })
        {
            SCOPED_TRACE(::testing::Message() << "mipmaps " << settings.Mipmaps << ", anisotropy " << settings.MaxAnisotropy);
            auto texture = Texture2D::Create(2, 2, settings);
            Fill(*texture, [](uint32_t x, uint32_t y) { return x == y ? kWhite : kBlack; });
            Render([&] { Draw(texture, { 0, 0 }, { 64, 64 }); });
            EXPECT_EQ(ReadPixel(*Target, 31, 10), kWhite);
            EXPECT_EQ(ReadPixel(*Target, 32, 10), kBlack);
            EXPECT_EQ(ReadPixel(*Target, 31, 32), kBlack);
            EXPECT_EQ(ReadPixel(*Target, 32, 32), kWhite);
        }
    }

    TEST_P(TextureFilterTest, LinearMagnificationBlends)
    {
        TextureSettings settings;
        settings.Magnification = TextureFilter::Linear;
        auto texture = Texture2D::Create(2, 1, settings);
        Fill(*texture, [](uint32_t x, uint32_t) { return x ? kWhite : kBlack; });
        Render([&] { Draw(texture, { 0, 0 }, { 64, 64 }); });
        EXPECT_NEAR(ReadPixel(*Target, 32, 32)[0], 128, 6);
        EXPECT_NEAR(ReadPixel(*Target, 24, 32)[0], 68, 6);
    }

    TEST_P(TextureFilterTest, DrawnAtItsOwnSizeEveryPixelIsATexel)
    {
        const auto pattern = [](uint32_t x, uint32_t y) {
            return Color{ static_cast<uint8_t>(x * 97), static_cast<uint8_t>(y * 61), static_cast<uint8_t>((x ^ y) * 41), 255 };
        };
        for (const TextureSettings& settings : { TextureSettings{}, Mipmapped(), Mipmapped(16) })
        {
            // A sprite rarely sits exactly on the pixel grid.
            for (float offset : { 0.0f, 0.3f, -0.3f })
            {
                SCOPED_TRACE(::testing::Message() << "mipmaps " << settings.Mipmaps << ", anisotropy " << settings.MaxAnisotropy << ", offset " << offset);
                auto texture = Texture2D::Create(kSize, kSize, settings);
                Fill(*texture, pattern);
                Render([&] { Draw(texture, { offset, offset }, { kSize, kSize }); });
                for (uint32_t at : { 5u, 20u, 41u, 58u })
                    EXPECT_EQ(ReadPixel(*Target, at, 63 - at), pattern(at, 63 - at)) << at;
            }
        }
    }

    TEST_P(TextureFilterTest, ShrunkenTexturesAreSmoothedWithoutMipmaps)
    {
        // At half size every pixel's centre falls between a black and a white column.
        auto texture = Texture2D::Create(8, 8);
        Fill(*texture, [](uint32_t x, uint32_t) { return x % 2 ? kWhite : kBlack; });
        Render([&] { Draw(texture, { 0, 0 }, { 4, 4 }); });
        EXPECT_NEAR(ReadPixel(*Target, 1, 1)[0], 128, 3);
        EXPECT_NEAR(ReadPixel(*Target, 2, 2)[0], 128, 3);
    }

    TEST_P(TextureFilterTest, MipmapsAverageDetailTooSmallToSee)
    {
        // A quarter of the columns are white. At a sixteenth of the size, one sample per pixel misses them all.
        const auto pattern = [](uint32_t x, uint32_t) { return x % 16 < 4 ? kWhite : kBlack; };
        auto plain = Texture2D::Create(64, 64), smooth = Texture2D::Create(64, 64, Mipmapped());
        Fill(*plain, pattern);
        Fill(*smooth, pattern);
        Render([&] {
            Draw(plain, { 0, 0 }, { 4, 4 });
            Draw(smooth, { 8, 0 }, { 4, 4 });
        });
        for (int x = 0; x < 4; ++x)
        {
            EXPECT_EQ(ReadPixel(*Target, x, 1), kBlack) << x;
            EXPECT_NEAR(ReadPixel(*Target, 8 + x, 1)[0], 64, 4) << x;
        }
    }

    TEST_P(TextureFilterTest, MipmapsFollowNewPixels)
    {
        auto texture = Texture2D::Create(64, 64, Mipmapped());
        const auto solid = [](const Color& color) { return [color](uint32_t, uint32_t) { return color; }; };
        Fill(*texture, solid(kWhite));
        Render([&] { Draw(texture, { 0, 0 }, { 4, 4 }); });
        EXPECT_EQ(ReadPixel(*Target, 1, 1), kWhite);

        const Color red{ 255, 0, 0, 255 };
        Fill(*texture, solid(red));
        Render([&] { Draw(texture, { 0, 0 }, { 4, 4 }); });
        EXPECT_EQ(ReadPixel(*Target, 1, 1), red);
    }

    TEST_P(TextureFilterTest, EveryShapeOfTextureCanHaveMipmaps)
    {
        for (const glm::uvec2& size : { glm::uvec2(1, 1), glm::uvec2(37, 5), glm::uvec2(1, 64), glm::uvec2(100, 3) })
        {
            SCOPED_TRACE(::testing::Message() << size.x << " x " << size.y);
            const Color orange{ 240, 120, 40, 255 };
            auto texture = Texture2D::Create(size.x, size.y, Mipmapped());
            Fill(*texture, [&](uint32_t, uint32_t) { return orange; });
            Render([&] { Draw(texture, { 0, 0 }, { 2, 2 }); });
            EXPECT_EQ(ReadPixel(*Target, 1, 1), orange);
        }
    }

    TEST_P(TextureFilterTest, AnisotropyKeepsDetailOnFlattenedSurfaces)
    {
        // Full width but a sixteenth of the height, like a floor seen at a flat angle. Plain
        // mipmaps blur both directions for the worse one and lose the columns.
        const auto columns = [](uint32_t x, uint32_t) { return x / 4 % 2 ? kWhite : kBlack; };
        TextureSettings settings = Mipmapped();
        settings.Magnification = TextureFilter::Linear;
        auto blurred = Texture2D::Create(64, 64, settings);
        settings.MaxAnisotropy = 16;
        auto sharp = Texture2D::Create(64, 64, settings);
        Fill(*blurred, columns);
        Fill(*sharp, columns);
        Render([&] {
            Draw(blurred, { 0, 0 }, { 64, 4 });
            Draw(sharp, { 0, 8 }, { 64, 4 });
        });
        // Pixels 26 and 30 are in the middle of a black and a white column.
        const auto contrast = [&](int y) { return ReadPixel(*Target, 30, y)[0] - ReadPixel(*Target, 26, y)[0]; };
        EXPECT_LT(contrast(1), 60);
        EXPECT_GT(contrast(9), 180);
    }

    TEST_P(TextureFilterTest, ReadyMadeLevelsAreUsedAsTheyAre)
    {
        // Every level has a colour of its own, which no averaging would produce.
        const Color colors[] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 255, 255, 0, 255 } };
        TextureImage image;
        image.Width = image.Height = 8;
        for (uint32_t level = 0; level < 4; ++level)
            image.Levels.push_back(Repeat({ colors[level].begin(), colors[level].end() }, size_t(64) >> (2 * level)));
        auto texture = Texture2D::Create(image);
        ASSERT_TRUE(texture);
        Render([&] {
            for (uint32_t level = 0; level < 4; ++level)
                Draw(texture, { level * 16.0f, 0 }, glm::vec2(static_cast<float>(8 >> level)));
        });
        for (int level = 0; level < 4; ++level)
            EXPECT_EQ(ReadPixel(*Target, level * 16, 0), colors[level]) << level;

        // Without smaller levels only the full size is left, even if the settings ask for mipmaps.
        image.Levels.resize(1);
        texture = Texture2D::Create(image, Mipmapped());
        ASSERT_TRUE(texture);
        Render([&] { Draw(texture, { 0, 0 }, { 1, 1 }); });
        EXPECT_EQ(ReadPixel(*Target, 0, 0), colors[0]);

        const Bytes gray = Repeat({ 128, 128, 128, 255 }, 64);
        texture->SetData(gray.data(), static_cast<uint32_t>(gray.size()));
        Render([&] { Draw(texture, { 0, 0 }, { 8, 8 }); });
        EXPECT_EQ(ReadPixel(*Target, 4, 4), (Color{ 128, 128, 128, 255 }));
    }

    TEST_P(TextureFilterTest, CompressedBlocksKeepTheirColors)
    {
        const auto* device = Renderer::GetDevice();
        EXPECT_TRUE(device->SupportsTextureFormat(TextureFormat::RGBA8));
        if (!device->SupportsTextureFormat(TextureFormat::BC7))
            GTEST_SKIP() << "this GPU has no compressed textures";

        const auto twoChannels = [](const Bytes& red, const Bytes& green) {
            Bytes block = red;
            block.insert(block.end(), green.begin(), green.end());
            return block;
        };
        const Color opaque{ 201, 101, 51, 255 };
        const struct { TextureFormat Format; Bytes Block; Color Bottom, Top; } cases[] = {
            { TextureFormat::BC4, TwoRowsEach(200, 40), { 200, 0, 0, 255 }, { 40, 0, 0, 255 } },
            { TextureFormat::BC5, twoChannels(TwoRowsEach(200, 40), TwoRowsEach(30, 250)), { 200, 30, 0, 255 }, { 40, 250, 0, 255 } },
            { TextureFormat::BC7, SolidBC7(opaque), opaque, opaque }
        };
        for (const auto& [format, block, bottom, top] : cases)
        {
            SCOPED_TRACE(static_cast<int>(format));
            TextureImage image;
            image.Format = format;
            image.Width = image.Height = 4;
            image.Levels = { block };
            auto texture = Texture2D::Create(image);
            ASSERT_TRUE(texture);
            Render([&] { Draw(texture, { 0, 0 }, { 64, 64 }); });
            for (int channel = 0; channel < 4; ++channel)
            {
                EXPECT_NEAR(ReadPixel(*Target, 40, 31)[channel], bottom[channel], 1) << channel;
                EXPECT_NEAR(ReadPixel(*Target, 40, 32)[channel], top[channel], 1) << channel;
            }
            const Bytes pixels(4 * 4 * 4);
            texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size())); // Only logs an error.
            Render([&] { Draw(texture, { 0, 0 }, { 64, 64 }); });
            EXPECT_NEAR(ReadPixel(*Target, 40, 31)[0], bottom[0], 1);
        }
    }

    TEST_P(TextureFilterTest, CompressedLevelsNeedNotFillTheirBlocks)
    {
        if (!Renderer::GetDevice()->SupportsTextureFormat(TextureFormat::BC7))
            GTEST_SKIP() << "this GPU has no compressed textures";
        // 13x6, 6x3, 3x1 and 1x1 pixels.
        const Color colors[] = { { 255, 1, 1, 255 }, { 1, 255, 1, 255 }, { 1, 1, 255, 255 }, { 255, 255, 1, 255 } };
        const size_t blocks[] = { 4 * 2, 2 * 1, 1, 1 };
        TextureImage image;
        image.Format = TextureFormat::BC7;
        image.Width = 13;
        image.Height = 6;
        for (int level = 0; level < 4; ++level)
            image.Levels.push_back(Repeat(SolidBC7(colors[level]), blocks[level]));
        auto texture = Texture2D::Create(image);
        ASSERT_TRUE(texture);
        EXPECT_EQ(texture->GetWidth(), 13u);
        EXPECT_EQ(texture->GetHeight(), 6u);
        Render([&] {
            Draw(texture, { 0, 0 }, { 13, 6 });
            Draw(texture, { 32, 0 }, { 1, 1 });
        });
        EXPECT_EQ(ReadPixel(*Target, 12, 5), colors[0]);
        EXPECT_EQ(ReadPixel(*Target, 32, 0), colors[3]);
    }

    TEST_P(TextureFilterTest, InvalidImagesAreRejected)
    {
        TextureImage good;
        good.Width = 4;
        good.Height = 2;
        good.Levels = { Bytes(32), Bytes(8), Bytes(4) };
        EXPECT_TRUE(Texture2D::Create(good));

        const auto fails = [&](const std::function<void(TextureImage&)>& spoil) {
            TextureImage image = good;
            spoil(image);
            return Texture2D::Create(image) == nullptr;
        };
        EXPECT_TRUE(fails([](TextureImage& image) { image.Levels.clear(); }));
        EXPECT_TRUE(fails([](TextureImage& image) { image.Levels.resize(2); }));
        EXPECT_TRUE(fails([](TextureImage& image) { image.Levels.push_back(Bytes(4)); }));
        EXPECT_TRUE(fails([](TextureImage& image) { image.Levels[1].pop_back(); }));
        EXPECT_TRUE(fails([](TextureImage& image) { image.Width = 0; }));
        EXPECT_TRUE(fails([](TextureImage& image) { image.Width = 5; }));
        EXPECT_TRUE(fails([](TextureImage& image) { image.Format = TextureFormat::BC7; }));
        EXPECT_TRUE(fails([](TextureImage& image) {
            image.Width = 8193;
            image.Height = 1;
            image.Levels = { Bytes(8193 * 4) };
        }));
    }

    INSTANTIATE_TEST_SUITE_P(Backends, TextureFilterTest, ::testing::ValuesIn(Backends()), BackendName);

}
