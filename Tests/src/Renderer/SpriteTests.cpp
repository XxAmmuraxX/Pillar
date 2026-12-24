// Renderer2D sprites on every backend: tint precision, upload size and the two ways to draw them.

#include "BackendFixture.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/PerspectiveCamera.h"
#include "Pillar/Renderer/Renderer2D.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <functional>
#include <random>

using namespace Pillar;
using namespace BackendTests;

namespace {

    class SpriteTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ 256, 4 });
        }

        void TearDown() override
        {
            Renderer::GetOptions() = {};
            Target.reset();
            BackendTest::TearDown();
        }

        // One world unit is one pixel and the origin is the bottom-left corner.
        void Render(const std::function<void()>& draw)
        {
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
            Renderer2D::BeginScene(OrthographicCamera(0, 256, 0, 4));
            draw();
            Renderer2D::EndScene();
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }
    };

    TEST_P(SpriteTest, TintsKeepEveryEightBitLevel)
    {
        Render([] {
            for (int level = 0; level < 256; ++level)
                Renderer2D::DrawQuad(glm::vec2(level + 0.5f, 2.0f), { 1.0f, 4.0f },
                    { level / 255.0f, 1.0f - level / 255.0f, 0.5f, 1.0f });
        });
        for (int level = 0; level < 256; level += 15)
        {
            const Color pixel = ReadPixel(*Target, level, 2);
            EXPECT_EQ(pixel[0], level);
            EXPECT_EQ(pixel[1], 255 - level);
            EXPECT_NEAR(pixel[2], 128, 1);
        }
    }

    TEST_P(SpriteTest, TintsOutsideZeroToOneAreClamped)
    {
        // A half-bright texture shows the clamp: a tint of 2 no longer brightens it.
        const Color grey{ 128, 128, 128, 255 };
        auto texture = Texture2D::Create(1, 1);
        texture->SetData(grey.data(), sizeof(grey));
        Render([&] {
            Renderer2D::DrawQuad(glm::vec2(128.0f, 2.0f), { 256.0f, 4.0f }, { 2.0f, -1.0f, 1.0f, 3.0f }, texture);
        });
        EXPECT_EQ(ReadPixel(*Target, 100, 2), (Color{ 128, 0, 128, 255 }));
    }

    TEST_P(SpriteTest, UploadsOneSmallRecordPerSprite)
    {
        for (bool instanced : { true, false })
        {
            SCOPED_TRACE(instanced);
            Renderer::GetOptions().InstancedSprites = instanced;
            RenderPassInfo pass;
            pass.Target = Target.get();
            Render([] { Renderer2D::DrawQuad(glm::vec2(0.0f), glm::vec2(1.0f), glm::vec4(1.0f)); }); // Sets things up
            Render([] {
                for (int i = 0; i < 10; ++i)
                    Renderer2D::DrawQuad(glm::vec2(i, 2.0f), glm::vec2(1.0f), glm::vec4(1.0f));
            });
            const uint64_t frame = Renderer::GetFrameIndex();
            Renderer::GetDevice()->WaitIdle();
            for (int i = 0; i < 100 && Renderer::GetStats().Frame < frame; ++i)
            {
                ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
                ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
            }
            ASSERT_EQ(Renderer::GetStats().Frame, frame);
            EXPECT_EQ(Renderer::GetStats().UploadedBytes, 10u * (instanced ? 60u : 4u * 28u));
            EXPECT_EQ(Renderer::GetStats().Triangles, 20u);
        }
    }

    TEST_P(SpriteTest, InstancesLookLikeFourVertices)
    {
        constexpr uint32_t width = 320, height = 240;
        auto target = Framebuffer::Create({ width, height });
        std::mt19937 random(11);
        const auto between = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };

        // More than there are slots, so that batches also end because of them.
        std::vector<std::shared_ptr<Texture2D>> textures;
        for (int i = 0; i < 40; ++i)
        {
            std::array<uint32_t, 16 * 16> pixels;
            for (auto& pixel : pixels)
                pixel = static_cast<uint32_t>(random()) | 0x80000000u;
            textures.push_back(Texture2D::Create(16, 16));
            textures.back()->SetData(pixels.data(), sizeof(pixels));
        }

        PerspectiveCamera perspective(glm::radians(60.0f), float(width) / height);
        perspective.LookAt({ 60, -40, 260 }, { 0, 0, 0 });
        const glm::mat4 cameras[] = { OrthographicCamera(-160, 160, -120, 120).GetViewProjectionMatrix(), perspective.GetViewProjectionMatrix() };
        const uint32_t seed = static_cast<uint32_t>(random());
        const auto draw = [&](const glm::mat4& camera, bool instanced, std::vector<Color>& picture) {
            Renderer::GetOptions().InstancedSprites = instanced;
            random.seed(seed);
            RenderPassInfo pass;
            pass.Target = target.get();
            pass.ClearColor = pass.ClearDepth = true;
            pass.ClearDepthValue = (camera * glm::vec4(0, 0, 0, 1)).z / (camera * glm::vec4(0, 0, 0, 1)).w;
            ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
            Renderer2D::BeginScene(camera, pass);
            for (int i = 0; i < 3000; ++i)
            {
                if (i % 1000 == 500)
                    Renderer2D::SetDepthTest(i != 1500);
                const glm::vec3 position(between(-160, 160), between(-120, 120), between(-60, 60));
                const glm::vec2 size(between(1, 30), between(1, 30));
                const glm::vec4 color(between(0, 1), between(0, 1), between(0, 1), between(0.3f, 1));
                const auto& texture = textures[random() % textures.size()];
                // Also outside 0 to 1, where the texture repeats.
                const glm::vec2 from(between(-1, 1), between(-1, 1)), to = from + glm::vec2(between(0.1f, 2), between(0.1f, 2));
                const bool flipX = random() % 2, flipY = random() % 2;
                switch (random() % 4)
                {
                    case 0: Renderer2D::DrawQuad(position, size, color); break;
                    case 1: Renderer2D::DrawQuad(position, size, color, texture, from, to, flipX, flipY); break;
                    case 2: Renderer2D::DrawRotatedQuad(position, size, between(-7, 7), color, texture, from, to, flipX, flipY); break;
                    default:
                    {
                        // Turned in space and then stretched along the world's axes, which skews it.
                        const glm::vec3 axis(between(-1, 1), between(-1, 1), between(0.1f, 1));
                        const glm::mat4 turned = glm::rotate(glm::mat4(1.0f), between(-7, 7), glm::normalize(axis));
                        const glm::mat4 skewed = glm::scale(glm::translate(glm::mat4(1.0f), position), { between(0.5f, 2), between(-2, 2), 1 }) * turned;
                        Renderer2D::DrawQuad(glm::scale(skewed, glm::vec3(size, 1)), color, texture, from, to, flipX, flipY);
                    }
                }
            }
            Renderer2D::EndScene();
            auto commands = CommandList::Create();
            commands->Begin();
            const auto pixels = commands->ReadPixels(*target, 0, 0, width, height);
            commands->End();
            ASSERT_TRUE(Renderer::Submit(*commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
            Renderer::GetDevice()->WaitIdle();
            ASSERT_TRUE(pixels->IsReady());
            for (uint32_t i = 0; i < width * height; ++i)
                picture.push_back(pixels->At<Color>(i % width, i / width));
        };
        for (const glm::mat4& camera : cameras)
        {
            std::vector<Color> vertices, instances;
            draw(camera, false, vertices);
            draw(camera, true, instances);
            ASSERT_EQ(vertices.size(), instances.size());
            uint32_t different = 0, drawn = 0;
            for (size_t i = 0; i < vertices.size(); ++i)
            {
                drawn += vertices[i] != Color{ 0, 0, 0, 255 };
                for (int channel = 0; channel < 4; ++channel)
                    if (std::abs(vertices[i][channel] - instances[i][channel]) > 1)
                    {
                        ++different;
                        break;
                    }
            }
            EXPECT_GT(drawn, vertices.size() / 2);
            EXPECT_EQ(different, 0u);
        }
    }

    TEST_P(SpriteTest, PerspectiveCamerasShrinkDistantSprites)
    {
        auto target = Framebuffer::Create({ 100, 100 });
        // Sees from -4 to 4 at the origin, 4 units away.
        PerspectiveCamera camera(glm::half_pi<float>(), 1.0f);
        camera.LookAt({ 0, 0, 4 }, { 0, 0, 0 });
        const glm::vec4 red(1, 0, 0, 1), green(0, 1, 0, 1);
        const auto draw = [&] {
            Renderer2D::DrawQuad(glm::vec3(0, 0, -4), glm::vec2(4.0f), green); // 8 away: from -1 to 1 on the origin's plane
            Renderer2D::DrawQuad(glm::vec3(-3, -3, 0), glm::vec2(1.0f), red);
        };

        for (bool ownPass : { true, false })
        {
            SCOPED_TRACE(ownPass);
            RenderPassInfo pass;
            pass.Target = target.get();
            pass.ClearColor = true;
            ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            if (ownPass)
            {
                Renderer2D::BeginScene(camera.GetViewProjectionMatrix(), pass);
                draw();
                Renderer2D::EndScene();
            }
            else
            {
                auto commands = CommandList::Create();
                ASSERT_TRUE(commands->Begin());
                commands->BeginRenderPass(pass);
                Renderer2D::BeginScene(camera.GetViewProjectionMatrix(), *commands);
                draw();
                Renderer2D::EndScene();
                commands->End();
                ASSERT_TRUE(Renderer::Submit(*commands));
            }
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

            // One unit on the origin's plane is 12.5 pixels.
            EXPECT_EQ(ReadPixel(*target, 50 + 11, 50), (Color{ 0, 255, 0, 255 }));
            EXPECT_EQ(ReadPixel(*target, 50 + 14, 50), (Color{ 0, 0, 0, 255 }));
            EXPECT_EQ(ReadPixel(*target, 50 - 37, 50 - 37), (Color{ 255, 0, 0, 255 }));
            EXPECT_EQ(ReadPixel(*target, 50 - 46, 50 - 37), (Color{ 0, 0, 0, 255 }));
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SpriteTest, ::testing::ValuesIn(Backends()), BackendName);

}
