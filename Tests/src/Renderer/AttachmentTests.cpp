// What pipelines write into each kind of attachment and what later passes read from it, on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Pipeline.h"

#include <glm/glm.hpp>

#include <functional>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr uint32_t kSize = 32;

    const DescriptorSetLayout kOneTexture{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } };

    void ExpectColor(const Color& actual, const Color& expected)
    {
        for (int i = 0; i < 4; ++i)
            EXPECT_NEAR(actual[i], expected[i], 1) << "channel " << i;
    }

    class AttachmentTest : public BackendTest
    {
    protected:
        struct Params
        {
            glm::vec4 Color{ 1.0f };
            float Depth = 0.5f;
        };

        std::shared_ptr<VertexBuffer> Everything;
        std::unique_ptr<CommandList> Commands;

        void SetUp() override
        {
            BackendTest::SetUp();
            const float everything[] = { -1, -1, 3, -1, -1, 3 };
            Everything = VertexBuffer::Create(everything, sizeof(everything));
            Commands = CommandList::Create();
        }

        void TearDown() override
        {
            Commands.reset();
            Everything.reset();
            BackendTest::TearDown();
        }

        static std::shared_ptr<Framebuffer> CreateTarget(RenderFormat color, RenderFormat depth = RenderFormat::None)
        {
            FramebufferSpecification spec{ kSize, kSize };
            spec.Attachments = { color, depth };
            return Framebuffer::Create(spec);
        }

        // Covers the whole target. The fragment shader sees u_Color, u_Depth and its own declarations.
        static PipelineSpecification FullscreenSpec(const std::string& fragment, const AttachmentFormats& formats)
        {
            const std::string params = "PIL_PUSH_CONSTANTS Params { vec4 u_Color; float u_Depth; };\n";
            PipelineSpecification spec;
            spec.DebugName = "Attachment test";
            spec.ShaderProgram = Shader::Create("#version 450\n" + params + R"(
                layout(location=0) in vec2 a_Position;
                void main() { gl_Position = vec4(a_Position, u_Depth, 1.0); })", "#version 450\n" + params + fragment);
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.PushConstants = { sizeof(Params), ShaderStage::AllGraphics };
            spec.Attachments = formats;
            spec.DepthTest = spec.DepthWrite = formats.DepthStencil != RenderFormat::None;
            return spec;
        }

        static std::shared_ptr<Pipeline> PlainPipeline(const AttachmentFormats& formats, BlendMode blend = BlendMode::None)
        {
            auto spec = FullscreenSpec("layout(location=0) out vec4 o_Color; void main() { o_Color = u_Color; }", formats);
            spec.Blend = blend;
            return Pipeline::Create(spec);
        }

        // Shows the first texture multiplied by u_Color.
        static std::shared_ptr<Pipeline> CopyPipeline()
        {
            auto spec = FullscreenSpec(R"(
                PIL_TEXTURE(0, 0) sampler2D u_Source;
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = texture(u_Source, gl_FragCoord.xy / 32.0) * u_Color; })",
                { RenderFormat::RGBA8, RenderFormat::None });
            spec.Layout.Sets = { kOneTexture };
            return Pipeline::Create(spec);
        }

        static RenderPassInfo PassTo(const std::shared_ptr<Framebuffer>& target, bool clear = true)
        {
            RenderPassInfo pass;
            pass.Target = target.get();
            pass.ClearColor = pass.ClearDepth = pass.ClearStencil = clear;
            return pass;
        }

        void Frame(const std::shared_ptr<Framebuffer>& target, const std::function<void()>& record)
        {
            ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            ASSERT_TRUE(Commands->Begin());
            record();
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        void Draw(const Pipeline& pipeline, const Params& params, const std::shared_ptr<const DescriptorSet>& textures = nullptr)
        {
            Commands->BindPipeline(pipeline);
            Commands->BindVertexBuffer(*Everything);
            Commands->SetPushConstants(params);
            if (textures)
                Commands->BindDescriptorSet(0, textures);
            Commands->Draw(3);
        }

        // Draws the left half at one depth and the right half at another.
        void DrawTwoDepths(const Pipeline& pipeline, float left, float right)
        {
            Commands->SetScissor(0, 0, kSize / 2, kSize);
            Draw(pipeline, { glm::vec4(1.0f), left });
            Commands->SetScissor(kSize / 2, 0, kSize / 2, kSize);
            Draw(pipeline, { glm::vec4(1.0f), right });
            Commands->ResetScissor();
        }
    };

    TEST_P(AttachmentTest, AlphaCollectsTheAreaCovered)
    {
        auto target = CreateTarget(RenderFormat::RGBA8);
        const AttachmentFormats formats = target->GetSpecification().Attachments;
        const struct { BlendMode Mode; glm::vec4 HalfRed; } cases[] = {
            { BlendMode::Alpha, { 1, 0, 0, 0.5f } },
            { BlendMode::Premultiplied, { 0.5f, 0, 0, 0.5f } }
        };
        for (const auto& [mode, halfRed] : cases)
        {
            SCOPED_TRACE(static_cast<int>(mode));
            auto pipeline = PlainPipeline(formats, mode);
            ASSERT_TRUE(pipeline);
            const auto drawOver = [&](const glm::vec4& background, int times) {
                Frame(target, [&] {
                    auto pass = PassTo(target);
                    pass.ClearColorValue = background;
                    Commands->BeginRenderPass(pass);
                    for (int i = 0; i < times; ++i)
                        Draw(*pipeline, { halfRed });
                });
                return ReadPixel(*target, 8, 8);
            };
            ExpectColor(drawOver({ 0, 0, 0, 0 }, 1), { 128, 0, 0, 128 });
            ExpectColor(drawOver({ 0, 0, 0, 0 }, 2), { 191, 0, 0, 191 });
            ExpectColor(drawOver({ 0, 0, 1, 1 }, 1), { 128, 0, 128, 255 });
        }
    }

    TEST_P(AttachmentTest, SmallHdrFormatKeepsBrightColors)
    {
        auto bright = CreateTarget(RenderFormat::R11G11B10F);
        auto shown = CreateTarget(RenderFormat::RGBA8);
        auto draw = PlainPipeline(bright->GetSpecification().Attachments, BlendMode::Additive);
        auto copy = CopyPipeline();
        ASSERT_TRUE(bright && draw && copy);
        Frame(bright, [&] {
            auto pass = PassTo(bright);
            pass.ClearColorValue = { 1, 0, 0, 1 };
            Commands->BeginRenderPass(pass);
            Draw(*draw, { { 3, 2, 0.5f, 0 } });
            Commands->BeginRenderPass(PassTo(shown));
            Draw(*copy, { glm::vec4(0.125f, 0.125f, 0.125f, 1.0f) },
                DescriptorSet::Create(kOneTexture, { DescriptorWrite::ColorAttachment(0, bright) }));
        });
        ExpectColor(ReadPixel(*shown, 8, 8), { 128, 64, 16, 255 });
    }

    TEST_P(AttachmentTest, ImagesAreSmoothAndEndAtTheirEdges)
    {
        auto dots = CreateTarget(RenderFormat::RGBA8), target = CreateTarget(RenderFormat::RGBA8);
        auto plain = PlainPipeline({ RenderFormat::RGBA8, RenderFormat::None });
        auto spec = FullscreenSpec(R"(
            PIL_TEXTURE(0, 0) sampler2D u_Source;
            layout(location=0) out vec4 o_Color;
            // The left half of the target shows the middle of the source, the right half what lies beyond its left edge.
            void main() { o_Color = texture(u_Source, vec2(gl_FragCoord.x < 16.0 ? 0.5 : -0.1, 0.5)); })",
            { RenderFormat::RGBA8, RenderFormat::None });
        spec.Layout.Sets = { kOneTexture };
        auto sample = Pipeline::Create(spec);
        ASSERT_TRUE(dots && target && plain && sample);
        Frame(target, [&] {
            Commands->BeginRenderPass(PassTo(dots));
            Commands->SetScissor(kSize / 2, 0, kSize / 2, kSize);
            Draw(*plain, {});
            Commands->BeginRenderPass(PassTo(target));
            Draw(*sample, {}, DescriptorSet::Create(kOneTexture, { DescriptorWrite::ColorAttachment(0, dots) }));
        });
        EXPECT_NEAR(ReadPixel(*target, 5, 5)[0], 128, 2); // Between a black and a white pixel
        EXPECT_EQ(ReadPixel(*target, 25, 5)[0], 0);
    }

    TEST_P(AttachmentTest, ImpossibleFramebuffersAreRejected)
    {
        const auto create = [](uint32_t width, uint32_t height, RenderFormat color, RenderFormat depth) {
            FramebufferSpecification spec{ width, height };
            spec.Attachments = { color, depth };
            return Framebuffer::Create(spec);
        };
        EXPECT_FALSE(create(0, 8, RenderFormat::RGBA8, RenderFormat::None));
        EXPECT_FALSE(create(8, Framebuffer::MaxSize + 1, RenderFormat::RGBA8, RenderFormat::None));
        EXPECT_FALSE(create(8, 8, RenderFormat::None, RenderFormat::None));
        EXPECT_FALSE(create(8, 8, RenderFormat::Depth, RenderFormat::None));
        EXPECT_FALSE(create(8, 8, RenderFormat::RGBA8, RenderFormat::RGBA8));
        EXPECT_TRUE(create(8, 8, RenderFormat::None, RenderFormat::Depth));
    }

    TEST_P(AttachmentTest, SeveralSamplesAreOnlyForShaders)
    {
        FramebufferSpecification spec{ kSize, kSize };
        spec.Attachments = { RenderFormat::RGBA8, RenderFormat::Depth, 3 };
        EXPECT_FALSE(Framebuffer::Create(spec));
        spec.Attachments.Samples = 4;
        const auto target = Framebuffer::Create(spec);
        ASSERT_TRUE(target);
        EXPECT_EQ(target->GetColorAttachmentImGuiTextureID(), 0u);

        ASSERT_EQ(Renderer::BeginFrame({ nullptr }), FrameResult::Success);
        ASSERT_TRUE(Commands->Begin());
        RenderPassInfo pass;
        pass.Target = target.get();
        pass.ClearColor = pass.ClearDepth = true;
        Commands->BeginRenderPass(pass);
        Commands->EndRenderPass();
        EXPECT_FALSE(Commands->ReadPixels(*target, 0, 0, 1, 1));
        Commands->End();
        ASSERT_TRUE(Renderer::Submit(*Commands));
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        EXPECT_FALSE(DescriptorSet::Create(kOneTexture, { DescriptorWrite::ShadowMap(0, target) }));
    }

    TEST_P(AttachmentTest, WholeNumbersCannotBeBlendedOrSampled)
    {
        const AttachmentFormats formats{ RenderFormat::R32UInt, RenderFormat::None };
        auto spec = FullscreenSpec("layout(location=0) out uint o_Id; void main() { o_Id = 7u; }", formats);
        EXPECT_TRUE(Pipeline::Create(spec));
        spec.Blend = BlendMode::Alpha;
        EXPECT_FALSE(Pipeline::Create(spec));

        auto ids = CreateTarget(RenderFormat::R32UInt);
        ASSERT_TRUE(ids);
        EXPECT_FALSE(DescriptorSet::Create(kOneTexture, { DescriptorWrite::ColorAttachment(0, ids) }));
    }

    TEST_P(AttachmentTest, PassesInOneListSeeWhatEarlierOnesDid)
    {
        auto target = CreateTarget(RenderFormat::RGBA8, RenderFormat::Depth), copy = CreateTarget(RenderFormat::RGBA8);
        auto plain = PlainPipeline(target->GetSpecification().Attachments);
        auto show = CopyPipeline();
        ASSERT_TRUE(target && copy && plain && show);
        auto source = DescriptorSet::Create(kOneTexture, { DescriptorWrite::ColorAttachment(0, target) });
        const glm::vec4 red(1, 0, 0, 1), green(0, 1, 0, 1), blue(0, 0, 1, 1), white(1.0f);
        std::shared_ptr<const PixelReadback> before, after;
        Frame(target, [&] {
            // Three times the same target, without anything that reads it in between.
            Commands->BeginRenderPass(PassTo(target));
            Draw(*plain, { red, 0.3f });
            Commands->BeginRenderPass(PassTo(target, false));
            Commands->SetScissor(0, 0, kSize / 2, kSize);
            Draw(*plain, { green, 0.5f });
            Commands->BeginRenderPass(PassTo(target, false));
            Draw(*plain, { blue, 0.4f }); // Behind the green half
            Commands->EndRenderPass();
            before = Commands->ReadPixels(*target, 0, 0, kSize, kSize);
            Commands->BeginRenderPass(PassTo(copy));
            Draw(*show, { white }, source);

            // What was drawn is worthless now.
            auto again = PassTo(target);
            again.DiscardDepth = true;
            Commands->BeginRenderPass(again);
            Commands->EndRenderPass();
            again.ClearColorValue = red;
            Commands->BeginRenderPass(again);
            Draw(*plain, { green, 0.1f });
            Commands->EndRenderPass();
            after = Commands->ReadPixels(*target, 0, 0, kSize, kSize);
        });
        Renderer::GetDevice()->WaitIdle();
        ASSERT_TRUE(before->IsReady() && after->IsReady());
        EXPECT_EQ(before->At<Color>(5, 5), (Color{ 0, 255, 0, 255 }));
        EXPECT_EQ(before->At<Color>(25, 5), (Color{ 0, 0, 255, 255 }));
        EXPECT_EQ(ReadPixel(*copy, 5, 5), (Color{ 0, 255, 0, 255 }));
        EXPECT_EQ(ReadPixel(*copy, 25, 5), (Color{ 0, 0, 255, 255 }));
        EXPECT_EQ(after->At<Color>(5, 5), (Color{ 0, 255, 0, 255 }));
    }

    TEST_P(AttachmentTest, LaterPassesReadDepth)
    {
        for (RenderFormat format : { RenderFormat::Depth, RenderFormat::DepthStencil })
        {
            SCOPED_TRACE(static_cast<int>(format));
            auto scene = CreateTarget(RenderFormat::RGBA8, format);
            auto shown = CreateTarget(RenderFormat::RGBA8);
            auto draw = PlainPipeline(scene->GetSpecification().Attachments);
            auto copy = CopyPipeline();
            auto depth = DescriptorSet::Create(kOneTexture, { DescriptorWrite::DepthAttachment(0, scene) });
            ASSERT_TRUE(scene && draw && copy && depth);
            const auto show = [&] {
                Commands->BeginRenderPass(PassTo(shown));
                Draw(*copy, {}, depth);
            };

            Frame(scene, [&] {
                Commands->BeginRenderPass(PassTo(scene));
                DrawTwoDepths(*draw, 0.25f, 0.75f);
                show();
            });
            // Halves meet without a blend between them.
            ExpectColor(ReadPixel(*shown, 15, 8), { 64, 0, 0, 255 });
            ExpectColor(ReadPixel(*shown, 16, 8), { 191, 0, 0, 255 });

            // Being read does not cost the depth its contents, in this frame or the next.
            Frame(scene, [&] {
                show();
                Commands->BeginRenderPass(PassTo(scene, false));
                Draw(*draw, { glm::vec4(1.0f), 0.5f });
                show();
            });
            ExpectColor(ReadPixel(*shown, 15, 8), { 128, 0, 0, 255 });
            ExpectColor(ReadPixel(*shown, 16, 8), { 191, 0, 0, 255 });
        }
    }

    TEST_P(AttachmentTest, DepthFollowsAResizedFramebuffer)
    {
        auto scene = CreateTarget(RenderFormat::RGBA8, RenderFormat::Depth);
        auto shown = CreateTarget(RenderFormat::RGBA8);
        auto draw = PlainPipeline(scene->GetSpecification().Attachments);
        auto copy = CopyPipeline();
        auto depth = DescriptorSet::Create(kOneTexture, { DescriptorWrite::DepthAttachment(0, scene) });
        for (uint32_t size : { 32u, 64u, 16u })
        {
            scene->Resize(size, size);
            const float value = static_cast<float>(size) / 255.0f;
            Frame(scene, [&] {
                Commands->BeginRenderPass(PassTo(scene));
                Draw(*draw, { glm::vec4(1.0f), value });
                Commands->BeginRenderPass(PassTo(shown));
                Draw(*copy, {}, depth);
            });
            ExpectColor(ReadPixel(*shown, 8, 8), { static_cast<uint8_t>(size), 0, 0, 255 });
        }
    }

    TEST_P(AttachmentTest, DepthWithoutContentsIsRejected)
    {
        auto scene = CreateTarget(RenderFormat::RGBA8, RenderFormat::Depth);
        auto shown = CreateTarget(RenderFormat::RGBA8);
        auto copy = CopyPipeline();
        auto depth = DescriptorSet::Create(kOneTexture, { DescriptorWrite::DepthAttachment(0, scene) });
        ASSERT_TRUE(copy && depth);
        EXPECT_FALSE(DescriptorSet::Create(kOneTexture, { DescriptorWrite::DepthAttachment(0, shown) })) << "it has no depth";

        const auto canRead = [&](const std::shared_ptr<Framebuffer>& target) {
            Commands->BeginRenderPass(PassTo(target));
            Commands->BindPipeline(*copy);
            return Commands->BindDescriptorSet(0, depth);
        };
        Frame(shown, [&] {
            EXPECT_FALSE(canRead(shown)) << "nothing drawn yet";
            auto pass = PassTo(scene);
            pass.DiscardDepth = true;
            Commands->BeginRenderPass(pass);
            EXPECT_FALSE(canRead(shown)) << "discarded";
            Commands->BeginRenderPass(PassTo(scene));
            EXPECT_TRUE(canRead(shown));
        });
        scene->Resize(16, 16);
        Frame(shown, [&] { EXPECT_FALSE(canRead(shown)) << "resized"; });
    }

    TEST_P(AttachmentTest, DepthOfTheCurrentTargetIsRejected)
    {
        auto scene = CreateTarget(RenderFormat::RGBA8, RenderFormat::Depth);
        auto spec = FullscreenSpec(R"(
            PIL_TEXTURE(0, 0) sampler2D u_Source;
            layout(location=0) out vec4 o_Color;
            void main() { o_Color = texture(u_Source, vec2(0.5)); })", scene->GetSpecification().Attachments);
        spec.Layout.Sets = { kOneTexture };
        auto pipeline = Pipeline::Create(spec);
        auto depth = DescriptorSet::Create(kOneTexture, { DescriptorWrite::DepthAttachment(0, scene) });
        ASSERT_TRUE(pipeline && depth);
        Frame(scene, [&] {
            Commands->BeginRenderPass(PassTo(scene));
            Commands->BeginRenderPass(PassTo(scene, false));
            Commands->BindPipeline(*pipeline);
            EXPECT_FALSE(Commands->BindDescriptorSet(0, depth));
        });
    }

    TEST_P(AttachmentTest, ShadersCanChooseTheirDepth)
    {
        auto scene = CreateTarget(RenderFormat::RGBA8, RenderFormat::Depth);
        auto shown = CreateTarget(RenderFormat::RGBA8);
        const AttachmentFormats formats = scene->GetSpecification().Attachments;
        // Nearer towards the right, whatever depth the triangle has.
        auto slope = Pipeline::Create(FullscreenSpec(R"(
            layout(location=0) out vec4 o_Color;
            void main() { o_Color = u_Color; gl_FragDepth = gl_FragCoord.x / 32.0; })", formats));
        auto flat = PlainPipeline(formats);
        auto copy = CopyPipeline();
        ASSERT_TRUE(slope && flat && copy);
        Frame(scene, [&] {
            Commands->BeginRenderPass(PassTo(scene));
            Draw(*slope, { { 1, 0, 0, 1 }, 0.9f });
            Draw(*flat, { { 0, 1, 0, 1 }, 0.5f });
            Commands->BeginRenderPass(PassTo(shown));
            Draw(*copy, {}, DescriptorSet::Create(kOneTexture, { DescriptorWrite::DepthAttachment(0, scene) }));
        });
        EXPECT_EQ(ReadPixel(*scene, 8, 8), (Color{ 0, 255, 0, 255 }));
        EXPECT_EQ(ReadPixel(*scene, 24, 8), (Color{ 255, 0, 0, 255 }));
        ExpectColor(ReadPixel(*shown, 8, 8), { 128, 0, 0, 255 });
        ExpectColor(ReadPixel(*shown, 24, 8), { 195, 0, 0, 255 });
    }

    INSTANTIATE_TEST_SUITE_P(Backends, AttachmentTest, ::testing::ValuesIn(Backends()), BackendName);

}
