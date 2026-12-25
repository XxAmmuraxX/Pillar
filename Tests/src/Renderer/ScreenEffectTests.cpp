#include "BackendFixture.h"
#include "MatriarchDemoLayer.h"

#include <set>

using namespace Pillar;
using namespace BackendTests;

namespace {

    class ScreenEffectTest : public BackendTest
    {
    protected:
        std::shared_ptr<const PixelReadback> Finish(const Framebuffer& target)
        {
            auto commands = CommandList::Create();
            EXPECT_TRUE(commands->Begin());
            auto image = commands->ReadPixels(target, 0, 0, target.GetWidth(), target.GetHeight());
            commands->End();
            EXPECT_TRUE(Renderer::Submit(*commands));
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            Renderer::GetDevice()->WaitIdle();
            return image;
        }

        void ClearSource(Framebuffer& source, float brightness)
        {
            auto commands = CommandList::Create();
            ASSERT_TRUE(commands->Begin());
            RenderPassInfo pass;
            pass.Target = &source;
            pass.ClearColor = true;
            pass.ClearColorValue = { brightness, brightness, brightness, 0.4f };
            commands->BeginRenderPass(pass);
            commands->EndRenderPass();
            commands->End();
            ASSERT_TRUE(Renderer::Submit(*commands));
        }
    };

    INSTANTIATE_TEST_SUITE_P(Backends, ScreenEffectTest, ::testing::ValuesIn(Backends()), BackendName);

    TEST_P(ScreenEffectTest, PreservesAlphaAndKeepsGrainStill)
    {
        auto source = Framebuffer::Create({ 64, 32 });
        auto target = Framebuffer::Create({ 64, 32 });
        auto effect = std::make_shared<GrainGradientEffect>();
        PostProcessStack stack;
        stack.Init(64, 32);
        stack.AddEffect(effect);

        auto draw = [&](float intensity, float grain, float brightness)
        {
            EXPECT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            ClearSource(*source, brightness);
            effect->SetIntensity(intensity);
            effect->SetGrain(grain);
            stack.Process(source);
            return Finish(*target);
        };

        auto original = draw(0, 1, 0.4f);
        auto blue = draw(1, 0, 0.35f);
        auto gold = draw(1, 0, 0.68f);
        auto first = draw(1, 0.8f, 0.4f);
        auto second = draw(1, 0.8f, 0.4f);
        for (auto& frame : { original, blue, gold, first, second })
            ASSERT_TRUE(frame && frame->IsReady());
        EXPECT_EQ(original->At<Color>(3, 5), (Color{ 102, 102, 102, 102 }));
        auto dark = blue->At<Color>(3, 5);
        auto bright = gold->At<Color>(3, 5);
        EXPECT_GT(dark[2], dark[0] + 100);
        EXPECT_GT(bright[0], bright[2] + 150);
        EXPECT_EQ(dark, blue->At<Color>(42, 16));
        EXPECT_EQ(first->Data, second->Data);
        int low = 255, high = 0;
        for (size_t i = 0; i < first->Data.size(); i += 4)
        {
            EXPECT_EQ(first->Data[i + 3], 102);
            low = std::min(low, int(first->Data[i]));
            high = std::max(high, int(first->Data[i]));
        }
        EXPECT_GT(high - low, 100);
    }

    // For a film or a window inside the picture. With effects and without them.
    TEST_P(ScreenEffectTest, TheFinishedPictureCanGoSomewhereElse)
    {
        auto source = Framebuffer::Create({ 32, 32 });
        auto target = Framebuffer::Create({ 32, 32 });
        auto elsewhere = Framebuffer::Create({ 32, 32 });
        auto effect = std::make_shared<ThresholdEffect>();
        PostProcessStack stack;
        stack.Init(32, 32);
        stack.AddEffect(effect);
        for (const bool isOn : { true, false })
        {
            effect->SetEnabled(isOn);
            EXPECT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            ClearSource(*target, 0.0f);
            ClearSource(*source, 0.6f);
            stack.Process(source, elsewhere);
            const auto image = Finish(*elsewhere);
            ASSERT_TRUE(image && image->IsReady());
            EXPECT_EQ(image->At<Color>(5, 5), (isOn ? Color{ 255, 181, 43, 102 } : Color{ 153, 153, 153, 102 }));
            EXPECT_EQ(ReadPixel(*target, 5, 5), (Color{ 0, 0, 0, 102 })) << "the frame's own target stays as it was";
        }
    }

    TEST_P(ScreenEffectTest, ThresholdUsesBothCutoffsAndItsOwnPalette)
    {
        auto source = Framebuffer::Create({ 32, 32 });
        auto target = Framebuffer::Create({ 32, 32 });
        auto effect = std::make_shared<ThresholdEffect>();
        PostProcessStack stack;
        stack.Init(32, 32);
        stack.AddEffect(effect);

        auto draw = [&](float value)
        {
            EXPECT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            ClearSource(*source, value);
            stack.Process(source);
            auto image = Finish(*target);
            EXPECT_TRUE(image && image->IsReady());
            return image && image->IsReady() ? image->At<Color>(0, 0) : Color{};
        };

        const Color navy{ 16, 12, 49, 102 }, blue{ 13, 83, 179, 102 }, amber{ 255, 181, 43, 102 };
        EXPECT_EQ(draw(0.1f), navy);
        EXPECT_EQ(draw(0.3f), blue);
        EXPECT_EQ(draw(0.6f), amber);
        effect->SetThresholds(0.35f, 0.7f);
        EXPECT_EQ(draw(0.3f), navy);
        EXPECT_EQ(draw(0.6f), blue);
        effect->SetThresholds(0.5f, 0.5f);
        EXPECT_EQ(draw(0.4f), navy);
        EXPECT_EQ(draw(0.6f), amber);

        effect->SetThresholds(0.3f, 0.7f);
        effect->SetPalette({ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } });
        EXPECT_EQ(draw(0.2f), (Color{ 255, 0, 0, 102 }));
        EXPECT_EQ(draw(0.5f), (Color{ 0, 255, 0, 102 }));
        EXPECT_EQ(draw(0.8f), (Color{ 0, 0, 255, 102 }));
        effect->SetIntensity(0.5f);
        const auto mixed = draw(0.4f);
        EXPECT_EQ(mixed[0], 51);
        EXPECT_NEAR(mixed[1], 178.5f, 1.0f);
        EXPECT_EQ(mixed[2], 51);
        EXPECT_EQ(mixed[3], 102);
    }

    TEST_P(ScreenEffectTest, GradientAndThresholdToggleIndependently)
    {
        auto source = Framebuffer::Create({ 32, 32 });
        auto target = Framebuffer::Create({ 32, 32 });
        auto gradient = std::make_shared<GrainGradientEffect>();
        auto threshold = std::make_shared<ThresholdEffect>();
        PostProcessStack stack;
        stack.Init(32, 32);
        stack.AddEffect(gradient);
        stack.AddEffect(threshold);
        gradient->SetGrain(0.0f);
        GrainGradientPalette palette;
        palette.Stops.front() = { 1, 0, 1 };
        palette.Stops.back() = { 0, 1, 1 };
        gradient->SetPalette(palette);
        auto draw = [&](float brightness)
        {
            EXPECT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            ClearSource(*source, brightness);
            stack.Process(source);
            auto image = Finish(*target);
            EXPECT_TRUE(image && image->IsReady());
            return image && image->IsReady() ? image->At<Color>(0, 0) : Color{};
        };

        threshold->SetEnabled(false);
        EXPECT_EQ(draw(0.0f), (Color{ 255, 0, 255, 102 }));
        EXPECT_EQ(draw(1.0f), (Color{ 0, 255, 255, 102 }));
        threshold->SetEnabled(true);
        // The magenta endpoint is a midtone. The original black input is a shadow.
        EXPECT_EQ(draw(0.0f), (Color{ 13, 83, 179, 102 }));
        gradient->SetEnabled(false);
        EXPECT_EQ(draw(0.0f), (Color{ 16, 12, 49, 102 }));
        gradient->SetEnabled(true);
        threshold->SetEnabled(false);
        EXPECT_EQ(draw(0.0f), (Color{ 255, 0, 255, 102 }));
    }

    TEST_P(ScreenEffectTest, WithEveryEffectOffThePictureArrivesUnchanged)
    {
        auto source = Framebuffer::Create({ 32, 32 });
        auto target = Framebuffer::Create({ 32, 32 });
        PostProcessStack stack;
        stack.Init(32, 32);
        const auto draw = [&] {
            EXPECT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
            ClearSource(*source, 0.4f);
            stack.Process(source);
            const auto image = Finish(*target);
            return image && image->IsReady() ? image->At<Color>(9, 20) : Color{};
        };
        EXPECT_EQ(draw(), (Color{ 102, 102, 102, 102 })) << "no effects at all";
        auto threshold = std::make_shared<ThresholdEffect>();
        stack.AddEffect(threshold);
        EXPECT_NE(draw()[2], 102);
        threshold->SetEnabled(false);
        EXPECT_EQ(draw(), (Color{ 102, 102, 102, 102 }));
    }

    TEST_P(ScreenEffectTest, StackTakesTheSizeOfThePicture)
    {
        PostProcessStack stack;
        stack.Init(8, 8);
        // Two, so that the picture passes through one of the stack's own images.
        auto gradient = std::make_shared<GrainGradientEffect>();
        gradient->SetGrain(1.0f);
        stack.AddEffect(gradient);
        auto nothing = std::make_shared<GrayscaleEffect>();
        nothing->SetIntensity(0.0f);
        stack.AddEffect(nothing);
        for (const uint32_t size : { 64u, 96u })
        {
            auto source = Framebuffer::Create({ size, size });
            auto target = Framebuffer::Create({ size, size });
            ASSERT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
            ClearSource(*source, 0.4f);
            stack.Process(source);
            const auto image = Finish(*target);
            ASSERT_TRUE(image && image->IsReady());
            // An image of 8 by 8 pixels would be stretched into large, even squares.
            int changes = 0;
            for (int x = 1; x < int(size); ++x)
                changes += image->At<Color>(x, 5) != image->At<Color>(x - 1, 5);
            EXPECT_GT(changes, int(size) / 2) << size;
        }
    }

    // The demo: models of the project, the sunset behind them and the effects over them.
    class MatriarchTest : public ScreenEffectTest
    {
    protected:
        Scene World{ "Matriarch" };
        MatriarchStreet Street;
        ScreenEffects Effects;
        std::shared_ptr<Framebuffer> Target;

        void SetUp() override
        {
            ScreenEffectTest::SetUp();
            Renderer3D::GetOptions() = {};
            const auto prefab = AssetManager::GetAssetPath("models/Matriarch-Street/Matriarch-Street.prefab.json");
            ASSERT_TRUE(std::filesystem::is_regular_file(std::filesystem::u8path(prefab))) << prefab;
            ASSERT_TRUE(AssetRegistry::Get().Open(std::filesystem::u8path(AssetManager::GetAssetsDirectory())));
            ASSERT_TRUE(Street.Load(World));
            Effects.Init();
            Effects.Backdrop->SetEnabled(true);
            Target = Framebuffer::Create({ 480, 320 });
        }

        void TearDown() override
        {
            Renderer3D::GetOptions() = {};
            Target.reset();
            Effects.~ScreenEffects(); // Its images must go before the renderer does.
            new (&Effects) ScreenEffects();
            World.~Scene();
            new (&World) Scene("Empty");
            AssetRegistry::Get().Close();
            ScreenEffectTest::TearDown();
        }

        std::shared_ptr<const PixelReadback> Draw()
        {
            const SceneView view = MatriarchDemoLayer::GetView(0.0f, MatriarchDemoLayer::StartPitch, MatriarchDemoLayer::StartDistance, 1.5f);
            EXPECT_EQ(Renderer::BeginFrame({ Target.get(), true }), FrameResult::Success);
            Effects.Backdrop->SetView(view, true);
            Effects.Render(World, view, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            auto image = Finish(*Target);
            EXPECT_TRUE(image && image->IsReady());
            return image;
        }

        static int GetBrightness(const Color& color) { return color[0] + color[1] + color[2]; }
    };

    INSTANTIATE_TEST_SUITE_P(Backends, MatriarchTest, ::testing::ValuesIn(Backends()), BackendName);

    TEST_P(MatriarchTest, TheSunCastsShadowsOnTheWetRoad)
    {
        const auto with = Draw();
        EXPECT_GT(Renderer3D::GetStats().Meshes, 200u);
        EXPECT_GT(Renderer3D::GetStats().ShadowDrawCalls, 0u);
        EXPECT_GT(Renderer3D::GetStats().Lamps, 0u);
        Renderer3D::GetOptions().Shadows = false;
        const auto without = Draw();
        int darker = 0, brighter = 0;
        for (int y = 5; y < 50; ++y) // The road between the hands
            for (int x = 130; x < 330; ++x)
            {
                const int change = GetBrightness(with->At<Color>(x, y)) - GetBrightness(without->At<Color>(x, y));
                darker += change < -10;
                brighter += change > 10;
            }
        EXPECT_GT(darker, 500);
        EXPECT_EQ(brighter, 0);
        // The sky is behind everything, and has no shadows.
        EXPECT_EQ(with->At<Color>(240, 310), without->At<Color>(240, 310));
        EXPECT_GT(GetBrightness(with->At<Color>(240, 310)), 20);
    }

    TEST_P(MatriarchTest, ThreeColoursLeaveExactlyThree)
    {
        Effects.Gradient->SetEnabled(true);
        const auto print = Draw();
        Effects.Threshold->SetEnabled(true);
        const auto three = Draw();
        std::set<Color> colors, inks;
        for (int y = 0; y < 320; ++y)
            for (int x = 0; x < 480; ++x)
            {
                colors.insert(three->At<Color>(x, y));
                inks.insert(print->At<Color>(x, y));
            }
        EXPECT_EQ(colors, (std::set<Color>{ { 16, 12, 49, 255 }, { 13, 83, 179, 255 }, { 255, 181, 43, 255 } }));
        EXPECT_GT(inks.size(), 100u);
    }

    TEST_P(MatriarchTest, TheStreetCanBeHidden)
    {
        Draw();
        const uint32_t all = Renderer3D::GetStats().Meshes;
        Street.ShowStreet(false);
        Draw();
        EXPECT_LT(Renderer3D::GetStats().Meshes, all);
        EXPECT_GT(Renderer3D::GetStats().Meshes, 100u);
        Street.ShowStreet(true);
        Draw();
        EXPECT_EQ(Renderer3D::GetStats().Meshes, all);
    }
}
