// The two effects that turn a picture into a printed drawing: ink lines and stipples.

#include "Renderer3DFixture.h"
#include "Pillar/Renderer/PostProcessing.h"

#include <algorithm>
#include <cmath>
#include <numeric>

using namespace Pillar;
using namespace BackendTests;

namespace {

    class PrintEffectTest : public Renderer3DTest
    {
    protected:
        uint32_t Size = 0; // Of the picture, in pixels on a side
        std::shared_ptr<Framebuffer> Picture;
        std::shared_ptr<const PixelReadback> Result;

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            Resize(256);
        }
        void Resize(uint32_t size)
        {
            Size = size;
            Target = Framebuffer::Create({ size, size });
            Picture = Framebuffer::Create({ size, size });
        }
        void TearDown() override
        {
            Result.reset();
            Picture.reset();
            Renderer3DTest::TearDown();
        }

        // Draws meshes on a background, or only the background, and puts the effects over it.
        void Print(PostProcessStack& stack, const glm::vec4& background, const SceneView* view = nullptr, const std::function<void()>& draw = {})
        {
            ASSERT_EQ(Renderer::BeginFrame({ Target.get(), true }), FrameResult::Success);
            ASSERT_TRUE(Commands->Begin());
            if (view)
            {
                Renderer3D::BeginScene(*view, Headlight());
                draw();
                Renderer3D::EndScene(*Commands, { Size, Size });
            }
            RenderPassInfo pass;
            pass.Target = Picture.get();
            pass.ClearColor = pass.ClearDepth = true;
            pass.ClearColorValue = background;
            Commands->BeginRenderPass(pass);
            if (view)
                Renderer3D::Composite(*Commands);
            Commands->EndRenderPass();
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            stack.Process(Picture);
            ASSERT_TRUE(Commands->Begin());
            Result = Commands->ReadPixels(*Target, 0, 0, Size, Size);
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
            Renderer::GetDevice()->WaitIdle();
            ASSERT_TRUE(Result && Result->IsReady());
        }

        Color At(int x, int y) const { return Result->At<Color>(x, y); }
    };

    class InkLinesTest : public PrintEffectTest
    {
    protected:
        PostProcessStack Stack;
        std::shared_ptr<InkLinesEffect> Lines = std::make_shared<InkLinesEffect>();
        // All things and what is behind them look like this, so that only lines can be seen. The tone
        // curve doesn't change it.
        const glm::vec4 Paper{ 0.8f, 0.8f, 0.8f, 1.0f };

        void SetUp() override
        {
            PrintEffectTest::SetUp();
            Stack.Init(Size, Size);
            Stack.AddEffect(Lines);
            Lines->SetColor(glm::vec3(0.0f));
            Lines->SetUnevenness(0.0f);
            Lines->SetHalfDistance(1000.0f);
            SetPixels(2.0f);
        }
        void SetPixels(float thickness) { Lines->SetThickness(thickness * 1080 / Size); }
        void TearDown() override
        {
            Lines.reset();
            Stack.Shutdown();
            PrintEffectTest::TearDown();
        }
        void Draw(const SceneView& view, const std::function<void()>& draw)
        {
            Lines->SetView(view);
            Print(Stack, Paper, &view, draw);
        }

        float InkAt(int x, int y) const
        {
            const int value = At(x, y)[0];
            return value > 202 ? 0.0f : 1.0f - value / 204.0f;
        }
        // In pixels full of ink
        float SumInk(int left, int bottom, int right, int top) const
        {
            float sum = 0.0f;
            for (int y = bottom; y < top; ++y)
                for (int x = left; x < right; ++x)
                    sum += InkAt(x, y);
            return sum;
        }
        float SumInk() const { return SumInk(0, 0, Size, Size); }
    };

    TEST_P(InkLinesTest, LinesGoAroundThings)
    {
        const auto paper = Plain(Paper);
        // The square covers the pixels from 64 to 191 in both.
        const SceneView far{ glm::translate(glm::mat4(1.0f), { 0, 0, -1 }), PerspectiveProjection(2.0f * std::atan(1.0f), 1.0f, 0.1f) };
        for (const SceneView& view : { FlatView(), far })
            for (const uint32_t samples : { 1u, 4u })
            {
                Renderer3D::GetOptions().Samples = samples;
                Draw(view, [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, glm::mat4(1.0f)); });
                for (const int along : { 80, 128, 170 })
                    for (const auto& [outside, inside, farAway] : { std::array{ 62, 65, 57 }, std::array{ 193, 190, 198 } })
                    {
                        EXPECT_GT(InkAt(outside, along), 0.6f);
                        EXPECT_GT(InkAt(along, outside), 0.6f);
                        EXPECT_LT(InkAt(inside, along), 0.02f);
                        EXPECT_LT(InkAt(along, inside), 0.02f);
                        EXPECT_LT(InkAt(farAway, along), 0.02f);
                        EXPECT_LT(InkAt(along, farAway), 0.02f);
                    }
                // Four sides, each 128 pixels long and 2 thick
                EXPECT_NEAR(SumInk(), 4 * 128 * 2, 200);
            }
        // Up to the borders of the picture
        Draw(FlatView(), [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, glm::scale(glm::mat4(1.0f), { 1, 4, 1 })); });
        for (const int y : { 0, 1, 2, 3, 128, 252, 253, 254, 255 })
        {
            EXPECT_GT(InkAt(62, y), 0.6f) << y;
        }
        Lines->SetIntensity(0.0f);
        Draw(far, [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, glm::mat4(1.0f)); });
        EXPECT_EQ(SumInk(), 0.0f);

        // Thick lines look farther.
        Lines->SetIntensity(1.0f);
        Resize(1024);
        SetPixels(6.0f);
        Draw(far, [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, glm::mat4(1.0f)); });
        for (const int along : { 300, 512, 700 })
        {
            EXPECT_GT(InkAt(252, along), 0.9f);
            EXPECT_LT(InkAt(246, along), 0.02f);
            EXPECT_LT(InkAt(258, along), 0.02f);
        }
        EXPECT_NEAR(SumInk(), 4 * 512 * 6, 1500);
    }

    // However flat the angle, and even if several pixels share one depth.
    TEST_P(InkLinesTest, FlatGroundGetsNoLines)
    {
        const auto ground = Mesh::Create(MeshData::CreatePlane());
        const auto paper = Plain(Paper);
        Lines->SetFolds(1.0f);
        const glm::mat4 large = glm::scale(glm::mat4(1.0f), glm::vec3(5000.0f));
        for (const float tilt : { 0.0f, 0.4f })
            for (const auto& [resolution, samples] : { std::pair(1.0f, 4u), std::pair(1.0f, 1u), std::pair(0.5f, 4u), std::pair(0.7f, 1u) })
            {
                Renderer3D::GetOptions().Resolution = resolution;
                Renderer3D::GetOptions().Samples = samples;
                const SceneView view{ glm::lookAt(glm::vec3(0, 1.5f, 0), glm::vec3(0, 1.5f, -1), glm::vec3(std::sin(tilt), std::cos(tilt), 0)),
                                      PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
                Draw(view, [&] { Renderer3D::DrawMesh(*ground, 0, *paper, large); });
                float below = 0.0f;
                for (int y = 0; y < 256; ++y)
                    for (int x = 0; x < 256; ++x)
                        if ((y - 127.5f) * std::cos(tilt) - (x - 127.5f) * std::sin(tilt) < -6.0f) // Under the horizon
                            below += InkAt(x, y);
                EXPECT_EQ(below, 0.0f) << "resolution " << resolution << ", " << samples << " samples, tilt " << tilt;
            }
        // The same without perspective
        const SceneView flat{ glm::lookAt(glm::vec3(0, 1, 0), glm::vec3(0, 0.9f, -1), glm::vec3(0, 1, 0)), OrthographicProjection(-1, 1, -1, 1, -100, 100) };
        Renderer3D::GetOptions() = {};
        Draw(flat, [&] { Renderer3D::DrawMesh(*ground, 0, *paper, large); });
        EXPECT_EQ(SumInk(0, 0, 256, 100), 0.0f);
    }

    TEST_P(InkLinesTest, FoldsGetLinesAndRidgesDont)
    {
        const auto paper = Plain(Paper);
        // Two squares that meet in the middle. Above 0, their outer sides are nearer.
        const auto bent = [&](float height) {
            const glm::vec3 up(0, 0, 1);
            return Mesh::Create(MeshData::Pack({ { { -2, -2, 2 * height }, up, { 0, 0 } }, { { 0, -2, 0 }, up, { 1, 0 } }, { { 0, 2, 0 }, up, { 1, 1 } }, { { -2, 2, 2 * height }, up, { 0, 1 } },
                                                 { { 2, -2, 2 * height }, up, { 0, 0 } }, { { 2, 2, 2 * height }, up, { 1, 1 } } },
                                               { 0, 1, 2, 2, 3, 0, 1, 4, 5, 5, 2, 1 }));
        };
        const auto ink = [&](float height, float folds) {
            const auto mesh = bent(height);
            Lines->SetFolds(folds);
            Draw(PerspectiveView(4.0f), [&] { Renderer3D::DrawMesh(*mesh, 0, *paper, glm::mat4(1.0f)); });
            return SumInk(100, 60, 156, 196) / 136.0f; // For each row of pixels
        };
        EXPECT_GT(ink(1.0f, 1.0f), 1.0f);
        EXPECT_GT(ink(1.0f, 0.6f), 0.7f);
        EXPECT_LT(ink(0.2f, 0.6f), 0.1f); // Too shallow
        EXPECT_GT(ink(0.5f, 1.0f), ink(0.5f, 0.5f) + 0.1f);
        EXPECT_EQ(ink(-1.0f, 1.0f), 0.0f);
        EXPECT_EQ(ink(-0.2f, 1.0f), 0.0f);
    }

    TEST_P(InkLinesTest, LinesAreThinnerFarAway)
    {
        const auto paper = Plain(Paper);
        Lines->SetHalfDistance(10.0f);
        const auto ink = [&](float distance) {
            // As large in the picture from any distance
            const glm::mat4 place = glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -distance }), glm::vec3(distance * 0.5f));
            Draw({ glm::mat4(1.0f), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) }, [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, place); });
            return SumInk();
        };
        const float near = ink(1.0f), middle = ink(10.0f), far = ink(100.0f);
        EXPECT_NEAR(middle / near, 0.55f, 0.12f);
        EXPECT_LT(far, 0.3f * middle);
        EXPECT_GT(far, 0.0f);
    }

    // Slow movement changes each pixel little by little.
    TEST_P(InkLinesTest, LinesDontFlickerWhenTheCameraMovesSlowly)
    {
        const auto paper = Plain(Paper);
        Lines->SetUnevenness(0.35f);
        const auto ball = Mesh::Create(MeshData::CreateSphere(64, 32));
        const glm::mat4 cube = glm::rotate(glm::translate(glm::mat4(1.0f), { 0.6f, 0.2f, 0 }), 0.6f, glm::normalize(glm::vec3(1, 2, 0.5f)));
        const float eighth = 2.0f * std::tan(glm::radians(30.0f)) * 3.0f / 256 / 8.0f; // Of a pixel
        std::vector<Color> before;
        float least = 1e9f, most = 0.0f;
        for (int step = 0; step <= 16; ++step)
        {
            const SceneView view{ glm::translate(glm::mat4(1.0f), { -eighth * step, -eighth * 0.4f * step, -3 }), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
            Draw(view, [&] {
                Renderer3D::DrawMesh(*Cube, 0, *paper, cube);
                Renderer3D::DrawMesh(*ball, 0, *paper, glm::translate(glm::mat4(1.0f), { -0.5f, -0.2f, 0 }));
            });
            int jumps = 0;
            std::vector<Color> now;
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                {
                    now.push_back(At(x, y));
                    if (step > 0 && std::abs(int(now.back()[0]) - int(before[now.size() - 1][0])) > 130)
                        ++jumps;
                }
            EXPECT_LT(jumps, 12) << "step " << step;
            before = now;
            least = std::min(least, SumInk());
            most = std::max(most, SumInk());
        }
        EXPECT_GT(least, 500.0f);
        EXPECT_LT(most, least * 1.04f);
    }

    TEST_P(InkLinesTest, LinesAreAsUnevenAsWanted)
    {
        const auto paper = Plain(Paper);
        const auto spread = [&](float amount) {
            Lines->SetUnevenness(amount);
            Draw(PerspectiveView(4.0f), [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, glm::scale(glm::mat4(1.0f), glm::vec3(4.0f, 2.0f, 1.0f))); });
            float least = 1e9f, most = 0.0f;
            for (int x = 20; x < 236; ++x)
            {
                const float width = SumInk(x, 185, x + 1, 210);
                least = std::min(least, width);
                most = std::max(most, width);
            }
            return most - least;
        };
        EXPECT_LT(spread(0.0f), 0.05f);
        EXPECT_GT(spread(0.5f), 0.5f);
    }

    TEST_P(InkLinesTest, SeeThroughThingsCanCountAsSolid)
    {
        const auto inside = Plain(Paper);
        MaterialData skin;
        skin.Shading = MaterialShading::Unlit;
        skin.Surface = MaterialSurface::SeeThrough;
        skin.BaseColor = glm::vec4(glm::vec3(Paper), 0.5f);
        const auto draw = [&](bool solid) {
            skin.SolidDepth = solid;
            const auto membrane = Material::Create(skin);
            Draw(PerspectiveView(), [&] {
                Renderer3D::DrawMesh(*Quad, 0, *inside, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -0.5f }), glm::vec3(0.7f)));
                Renderer3D::DrawMesh(*Quad, 0, *membrane, glm::scale(glm::mat4(1.0f), glm::vec3(2.0f)));
            });
            return std::pair(SumInk(60, 60, 196, 196), SumInk());
        };
        const auto [aroundTheInside, all] = draw(false);
        EXPECT_GT(aroundTheInside, 200.0f);
        EXPECT_EQ(aroundTheInside, all);
        const auto [hidden, aroundTheMembrane] = draw(true);
        EXPECT_EQ(hidden, 0.0f);
        EXPECT_GT(aroundTheMembrane, 800.0f);
    }

    TEST_P(InkLinesTest, TheStackHandsOverTheDepthOfItsPicture)
    {
        const auto paper = Plain(Paper);
        const auto draw = [&] { Draw(FlatView(), [&] { Renderer3D::DrawMesh(*Quad, 0, *paper, glm::mat4(1.0f)); }); };
        draw();
        const float before = SumInk();
        // Also after an effect that draws into an image without this depth
        Stack.ClearEffects();
        const auto nothing = std::make_shared<GrayscaleEffect>();
        nothing->SetIntensity(0.0f);
        Stack.AddEffect(nothing);
        Stack.AddEffect(Lines);
        draw();
        EXPECT_NEAR(SumInk(), before, 1.0f);
        // Without any depth, the picture stays as it is.
        FramebufferSpecification spec{ Size, Size };
        spec.Attachments.DepthStencil = RenderFormat::None;
        Picture = Framebuffer::Create(spec);
        Print(Stack, { 0.4f, 0.6f, 0.2f, 1.0f });
        EXPECT_EQ(At(100, 100), (Color{ 102, 153, 51, 255 }));
    }

    INSTANTIATE_TEST_SUITE_P(Backends, InkLinesTest, ::testing::ValuesIn(Backends()), BackendName);

    class StippleTest : public PrintEffectTest
    {
    protected:
        PostProcessStack Stack;
        std::shared_ptr<StippleEffect> Effect = std::make_shared<StippleEffect>();

        void SetUp() override
        {
            PrintEffectTest::SetUp();
            Stack.Init(Size, Size);
            Stack.AddEffect(Effect);
        }
        void TearDown() override
        {
            Effect.reset();
            Stack.Shutdown();
            PrintEffectTest::TearDown();
        }

        // The average of the whole picture
        glm::vec3 Average(const glm::vec3& source, const StippleLook& look)
        {
            Effect->SetLook(look);
            Print(Stack, glm::vec4(source, 1.0f));
            glm::vec3 sum(0.0f);
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                    sum += glm::vec3(At(x, y)[0], At(x, y)[1], At(x, y)[2]);
            return sum / 65536.0f;
        }
        static StippleLook Flat()
        {
            StippleLook look = StippleLook::Sundown();
            look.Dots = look.Contrast = 0.0f;
            return look;
        }
        static void ExpectClose(const glm::vec3& actual, const glm::vec3& expected, float tolerance)
        {
            EXPECT_NEAR(actual.r, expected.r, tolerance);
            EXPECT_NEAR(actual.g, expected.g, tolerance);
            EXPECT_NEAR(actual.b, expected.b, tolerance);
        }
    };

    TEST_P(StippleTest, EachBrightnessGetsItsInks)
    {
        const StippleLook look = Flat();
        for (const auto& ink : look.Inks)
        {
            ExpectClose(Average(glm::vec3(ink.Brightness), look), 255.0f * glm::mix(ink.Neutral, ink.Cool, 0.0f), 14.0f); // Grey is not quite the middle.
            // Without a spread between cool and warm, everything is one or the other.
            StippleLook cool = look, warm = look;
            cool.Cool = cool.Warm = 0.5f;
            warm.Cool = warm.Warm = -0.5f;
            ExpectClose(Average(glm::vec3(ink.Brightness), cool), 255.0f * ink.Cool, 4.0f);
            ExpectClose(Average(glm::vec3(ink.Brightness), warm), 255.0f * ink.Warm, 4.0f);
        }
    }

    TEST_P(StippleTest, ColoursDecideBetweenCoolAndWarm)
    {
        StippleLook look = Flat();
        look.Cool = -0.5f;
        for (auto& ink : look.Inks)
            ink = { ink.Brightness, { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 } };
        ExpectClose(Average({ 0.1f, 0.3f, 0.8f }, look), { 0, 0, 255 }, 1.0f);
        ExpectClose(Average({ 0.4f, 0.4f, 0.4f }, look), { 0, 255, 0 }, 2.0f);
        ExpectClose(Average({ 0.8f, 0.4f, 0.1f }, look), { 255, 0, 0 }, 1.0f);
        ExpectClose(Average({ 0.4f, 0.3f, 0.3f }, look), { 127, 127, 0 }, 4.0f); // A quarter: half way from grey to warm
    }

    TEST_P(StippleTest, ExposureAndContrast)
    {
        StippleLook look = Flat();
        look.Inks[0] = { 0.0f, glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) };
        for (size_t i = 1; i < look.Inks.size(); ++i) // Shows the brightness as it is
            look.Inks[i] = { 1.0f, glm::vec3(1.0f), glm::vec3(1.0f), glm::vec3(1.0f) };
        const auto shows = [&](float brightness) { return Average(glm::vec3(brightness), look).g / 255.0f; };
        EXPECT_NEAR(shows(0.2f), 0.2f, 0.01f);
        EXPECT_NEAR(shows(0.7f), 0.7f, 0.01f);
        look.Exposure = 0.5f;
        EXPECT_NEAR(shows(0.6f), 0.3f, 0.01f);
        look.Exposure = 3.0f;
        EXPECT_NEAR(shows(0.8f), 1.0f, 0.01f);
        look.Exposure = 1.0f;
        look.Contrast = 1.0f;
        EXPECT_LT(shows(0.15f), 0.08f);
        EXPECT_NEAR(shows(0.35f), 0.35f, 0.02f);
        EXPECT_GT(shows(0.7f), 0.75f);
        EXPECT_NEAR(shows(1.0f), 1.0f, 0.01f);
    }

    TEST_P(StippleTest, DotsAreEvenlySpreadAndStayStill)
    {
        for (const float brightness : { 0.1f, 0.35f, 0.5f, 0.75f })
        {
            const glm::vec3 without = Average(glm::vec3(brightness), Flat());
            StippleLook look = Flat();
            look.Dots = 1.0f;
            const glm::vec3 with = Average(glm::vec3(brightness), look);
            ExpectClose(with, without, 16.0f); // The average stays.

            const auto first = Result;
            const auto light = [&](int x, int y) { return 0.2126f * At(x & 255, y & 255)[0] + 0.7152f * At(x & 255, y & 255)[1] + 0.0722f * At(x & 255, y & 255)[2]; };
            const float mean = glm::dot(with, glm::vec3(0.2126f, 0.7152f, 0.0722f));
            float squares = 0.0f, next = 0.0f, farther = 0.0f, blocks = 0.0f;
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                {
                    const float here = light(x, y) - mean;
                    squares += here * here;
                    next += here * (light(x + 1, y) - mean);
                    farther += here * (light(x + 3, y) - mean);
                }
            for (int y = 0; y < 256; y += 16)
                for (int x = 0; x < 256; x += 16)
                {
                    float sum = 0.0f;
                    for (int i = 0; i < 256; ++i)
                        sum += light(x + i % 16, y + i / 16) - mean;
                    blocks += sum * sum / 65536.0f;
                }
            EXPECT_GT(std::sqrt(squares / 65536), 4.0f) << brightness;
            EXPECT_GT(next / squares, 0.4f);     // Dots are wider than a pixel,
            EXPECT_LT(farther / squares, 0.05f); // and there are gaps between them.
            EXPECT_LT(blocks / 256, 0.004f * squares / 65536); // White noise would have 1 / 256.

            Average(glm::vec3(brightness), look);
            EXPECT_EQ(first->Data, Result->Data);
        }
    }

    TEST_P(StippleTest, LightsHaveFewBrightDots)
    {
        StippleLook look = StippleLook::Sundown();
        Average({ 0.8f, 0.6f, 0.4f }, look);
        std::vector<int> lights;
        for (int i = 0; i < 65536; ++i)
            lights.push_back(At(i & 255, i >> 8)[1]);
        std::sort(lights.begin(), lights.end());
        const float mean = std::accumulate(lights.begin(), lights.end(), 0.0f) / lights.size();
        EXPECT_GT(mean, lights[32768] + 3.0f); // More than half of the pixels are darker than the average.
        EXPECT_GT(lights[64000] - lights[32768], 1.5f * (lights[32768] - lights[1500]));
    }

    TEST_P(StippleTest, DotSizeAndStrength)
    {
        const auto changes = [&](float size) {
            StippleLook look = StippleLook::Sundown();
            look.DotSize = size * 1080 / Size;
            const float middle = Average(glm::vec3(0.45f), look).g;
            int count = 0;
            for (int y = 0; y < 256; ++y)
                for (int x = 1; x < 256; ++x)
                    count += (At(x, y)[1] > middle) != (At(x - 1, y)[1] > middle);
            return count;
        };
        const int small = changes(1.0f), large = changes(3.0f);
        EXPECT_GT(small, 5000);
        EXPECT_NEAR(float(small) / large, 3.0f, 0.5f);
        EXPECT_EQ(changes(0.1f), small); // Never smaller than in the pattern
    }

    TEST_P(StippleTest, KeepsAlphaAndMixesWithThePicture)
    {
        Effect->SetLook(Flat());
        Effect->SetIntensity(0.0f);
        Print(Stack, { 0.4f, 0.4f, 0.4f, 0.4f });
        EXPECT_EQ(At(3, 5), (Color{ 102, 102, 102, 102 }));
        Effect->SetIntensity(1.0f);
        Print(Stack, { 0.0f, 0.0f, 0.0f, 0.5f });
        const glm::vec3 ink = StippleLook::Sundown().Inks[0].Neutral * 0.5f * 255.0f;
        ExpectClose({ At(3, 5)[0], At(3, 5)[1], At(3, 5)[2] }, ink, 2.0f);
        EXPECT_NEAR(At(3, 5)[3], 127, 1);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, StippleTest, ::testing::ValuesIn(Backends()), BackendName);

}
