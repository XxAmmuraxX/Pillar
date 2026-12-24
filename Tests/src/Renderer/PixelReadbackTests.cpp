// Pixels copied to the CPU while the GPU keeps working, on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Pipeline.h"

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>

#include <functional>

using namespace Pillar;
using namespace BackendTests;

namespace {

    using Readback = std::shared_ptr<const PixelReadback>;

    class PixelReadbackTest : public BackendTest
    {
    protected:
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

        static std::shared_ptr<Framebuffer> CreateTarget(RenderFormat color)
        {
            FramebufferSpecification spec{ 32, 24 };
            spec.Attachments = { color, RenderFormat::None };
            return Framebuffer::Create(spec);
        }

        // Fills the target. The shader sees x and y, the pixel's position from the bottom left, and value.
        static std::shared_ptr<Pipeline> CreatePipeline(RenderFormat color, const std::string& output, const std::string& value)
        {
            PipelineSpecification spec;
            spec.DebugName = "Readback test";
            spec.ShaderProgram = Shader::Create(R"(#version 450
                layout(location=0) in vec2 a_Position;
                void main() { gl_Position = vec4(a_Position, 0.0, 1.0); })", R"(#version 450
                PIL_PUSH_CONSTANTS Params { uvec4 u_Params; };
                layout(location=0) out )" + output + R"( o_Value;
                void main() { uint x = uint(gl_FragCoord.x), y = uint(gl_FragCoord.y), value = u_Params.x; o_Value = )" + value + "; }");
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.PushConstants = { sizeof(glm::uvec4), ShaderStage::Fragment };
            spec.Attachments = { color, RenderFormat::None };
            return Pipeline::Create(spec);
        }

        void Draw(const std::shared_ptr<Framebuffer>& target, const Pipeline& pipeline, uint32_t value = 0)
        {
            RenderPassInfo pass;
            pass.Target = target.get();
            Commands->BeginRenderPass(pass);
            Commands->BindPipeline(pipeline);
            Commands->BindVertexBuffer(*Everything);
            Commands->SetPushConstants(glm::uvec4(value));
            Commands->Draw(3);
            Commands->EndRenderPass();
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

        // One frame that fills the target and copies a rectangle that is not square and not in a corner.
        Readback DrawAndRead(RenderFormat format, const std::string& output, const std::string& value)
        {
            auto target = CreateTarget(format);
            auto pipeline = CreatePipeline(format, output, value);
            EXPECT_TRUE(target && pipeline);
            if (!target || !pipeline)
                return nullptr;
            Readback pixels;
            Frame(target, [&] {
                Draw(target, *pipeline);
                pixels = Commands->ReadPixels(*target, 5, 9, 3, 2);
            });
            Renderer::GetDevice()->WaitIdle();
            EXPECT_TRUE(pixels && pixels->IsReady());
            return pixels;
        }
    };

    TEST_P(PixelReadbackTest, CopiesTheRectangleInEveryFormat)
    {
        const auto bytes = DrawAndRead(RenderFormat::RGBA8, "vec4", "vec4(x, y, 7, 255) / 255.0");
        const auto halves = DrawAndRead(RenderFormat::RGBA16F, "vec4", "vec4(x, y, -3.5, 100)");
        const auto small = DrawAndRead(RenderFormat::R11G11B10F, "vec4", "vec4(x, y, 40, 1)");
        const auto ids = DrawAndRead(RenderFormat::R32UInt, "uint", "0xfffff000u + y * 32u + x");
        ASSERT_TRUE(bytes && halves && small && ids);
        EXPECT_EQ(bytes->Data.size(), 3u * 2 * 4);
        EXPECT_EQ(halves->Data.size(), 3u * 2 * 8);
        for (uint32_t row = 0; row < 2; ++row)
        {
            for (uint32_t column = 0; column < 3; ++column)
            {
                const uint32_t x = 5 + column, y = 9 + row;
                SCOPED_TRACE(::testing::Message() << x << ", " << y);
                EXPECT_EQ(bytes->At<Color>(column, row), (Color{ static_cast<uint8_t>(x), static_cast<uint8_t>(y), 7, 255 }));
                EXPECT_EQ(glm::unpackHalf4x16(halves->At<uint64_t>(column, row)), glm::vec4(x, y, -3.5f, 100));
                EXPECT_EQ(glm::unpackF2x11_1x10(small->At<uint32_t>(column, row)), glm::vec3(x, y, 40));
                EXPECT_EQ(ids->At<uint32_t>(column, row), 0xfffff000u + y * 32 + x);
            }
        }
    }

    TEST_P(PixelReadbackTest, ObjectIdsStartAtTheClearValue)
    {
        auto target = CreateTarget(RenderFormat::R32UInt);
        auto pipeline = CreatePipeline(RenderFormat::R32UInt, "uint", "value");
        for (uint32_t background : { 0u, 4000000001u })
        {
            Readback pixels;
            Frame(target, [&] {
                RenderPassInfo pass;
                pass.Target = target.get();
                pass.ClearColor = true;
                pass.ClearIntegerValue = background;
                Commands->BeginRenderPass(pass);
                Commands->BindPipeline(*pipeline);
                Commands->BindVertexBuffer(*Everything);
                Commands->SetPushConstants(glm::uvec4(16777217)); // One more than a float can count to.
                Commands->SetScissor(16, 0, 16, 24);
                Commands->Draw(3);
                Commands->EndRenderPass();
                pixels = Commands->ReadPixels(*target, 15, 3, 2, 1);
            });
            Renderer::GetDevice()->WaitIdle();
            ASSERT_TRUE(pixels && pixels->IsReady());
            EXPECT_EQ(pixels->At<uint32_t>(0, 0), background);
            EXPECT_EQ(pixels->At<uint32_t>(1, 0), 16777217u);
        }
    }

    TEST_P(PixelReadbackTest, ArrivesInALaterFrameWithoutWaiting)
    {
        auto target = CreateTarget(RenderFormat::R32UInt);
        auto pipeline = CreatePipeline(RenderFormat::R32UInt, "uint", "value");
        std::vector<Readback> pixels;
        const auto frame = [&] {
            Frame(target, [&] {
                Draw(target, *pipeline, static_cast<uint32_t>(pixels.size()));
                pixels.push_back(Commands->ReadPixels(*target, 0, 0));
            });
        };
        for (int i = 0; i < 10; ++i)
        {
            frame();
            ASSERT_TRUE(pixels.back());
            EXPECT_FALSE(pixels.back()->IsReady()) << "nothing arrives before the next frame begins";
        }
        // The GPU needs no more than a moment for the first one, but a very fast loop may outrun it.
        while (!pixels.front()->IsReady() && pixels.size() < 100000)
            frame();
        EXPECT_TRUE(pixels.front()->IsReady());

        Renderer::GetDevice()->WaitIdle();
        for (uint32_t i = 0; i < pixels.size(); ++i)
        {
            ASSERT_TRUE(pixels[i]->IsReady());
            ASSERT_EQ(pixels[i]->At<uint32_t>(0, 0), i) << "each copy keeps what its own frame drew";
        }
    }

    TEST_P(PixelReadbackTest, TheFramebufferMayDisappear)
    {
        auto main = CreateTarget(RenderFormat::RGBA8);
        auto target = CreateTarget(RenderFormat::R32UInt);
        auto pipeline = CreatePipeline(RenderFormat::R32UInt, "uint", "value");
        Readback beforeResize, beforeDestruction;
        Frame(main, [&] {
            Draw(target, *pipeline, 11);
            beforeResize = Commands->ReadPixels(*target, 20, 20);
            target->Resize(8, 8);
            Draw(target, *pipeline, 22);
            beforeDestruction = Commands->ReadPixels(*target, 7, 7);
        });
        target.reset();
        Renderer::GetDevice()->WaitIdle();
        ASSERT_TRUE(beforeResize && beforeResize->IsReady());
        ASSERT_TRUE(beforeDestruction && beforeDestruction->IsReady());
        EXPECT_EQ(beforeResize->At<uint32_t>(0, 0), 11u);
        EXPECT_EQ(beforeDestruction->At<uint32_t>(0, 0), 22u);
    }

    TEST_P(PixelReadbackTest, DiscardedFramesDeliverNothing)
    {
        auto target = CreateTarget(RenderFormat::R32UInt);
        auto pipeline = CreatePipeline(RenderFormat::R32UInt, "uint", "value");
        ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
        ASSERT_TRUE(Commands->Begin());
        Draw(target, *pipeline, 1);
        const auto lost = Commands->ReadPixels(*target, 0, 0);
        Commands->End();
        EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error) << "the list was never submitted";

        Readback pixels;
        Frame(target, [&] {
            Draw(target, *pipeline, 2);
            pixels = Commands->ReadPixels(*target, 0, 0);
        });
        Renderer::GetDevice()->WaitIdle();
        EXPECT_FALSE(lost->IsReady());
        ASSERT_TRUE(pixels->IsReady());
        EXPECT_EQ(pixels->At<uint32_t>(0, 0), 2u);
    }

    TEST_P(PixelReadbackTest, ShutdownDeliversWhatIsLeft)
    {
        auto target = CreateTarget(RenderFormat::R32UInt);
        auto pipeline = CreatePipeline(RenderFormat::R32UInt, "uint", "value");
        Readback pixels;
        Frame(target, [&] {
            Draw(target, *pipeline, 5);
            pixels = Commands->ReadPixels(*target, 0, 0);
        });
        target.reset();
        pipeline.reset();
        Commands.reset();
        Everything.reset();
        Renderer::Shutdown();
        ASSERT_TRUE(pixels->IsReady());
        EXPECT_EQ(pixels->At<uint32_t>(0, 0), 5u);
    }

    TEST_P(PixelReadbackTest, RejectsWhatItCannotCopy)
    {
        auto target = CreateTarget(RenderFormat::RGBA8);
        FramebufferSpecification depthOnly{ 32, 24 };
        depthOnly.Attachments = { RenderFormat::None, RenderFormat::Depth };
        auto noColor = Framebuffer::Create(depthOnly);
        EXPECT_FALSE(Commands->ReadPixels(*target, 0, 0)) << "not recording";
        Frame(target, [&] {
            EXPECT_TRUE(Commands->ReadPixels(*target, 0, 0, 32, 24));
            EXPECT_TRUE(Commands->ReadPixels(*target, 31, 23));
            EXPECT_FALSE(Commands->ReadPixels(*target, 32, 0));
            EXPECT_FALSE(Commands->ReadPixels(*target, 30, 0, 3, 1));
            EXPECT_FALSE(Commands->ReadPixels(*target, 0, 0xffffffffu, 1, 2));
            EXPECT_FALSE(Commands->ReadPixels(*target, 0, 0, 0, 1));
            EXPECT_FALSE(Commands->ReadPixels(*noColor, 0, 0));
            Commands->BeginRenderPass({});
            EXPECT_FALSE(Commands->ReadPixels(*target, 0, 0)) << "inside a pass";
        });
    }

    INSTANTIATE_TEST_SUITE_P(Backends, PixelReadbackTest, ::testing::ValuesIn(Backends()), BackendName);

}
