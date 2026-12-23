// What render passes keep, clear and discard, on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Pipeline.h"

#include <glm/glm.hpp>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr Color kBlack{ 0, 0, 0, 255 };
    constexpr Color kRed{ 255, 0, 0, 255 };
    constexpr Color kGreen{ 0, 255, 0, 255 };

    enum class StencilUse { None, WriteOne, OnlyWhereOne };

    class RenderPassTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;
        std::shared_ptr<VertexBuffer> Left, Everything;
        std::shared_ptr<Pipeline> Plain, WriteStencil, TestStencil;
        std::unique_ptr<CommandList> Commands;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ 32, 32 });
            const float left[] = { -1, -1, 0, -1, 0, 1, 0, 1, -1, 1, -1, -1 };
            const float everything[] = { -1, -1, 3, -1, -1, 3 };
            Left = VertexBuffer::Create(left, sizeof(left));
            Everything = VertexBuffer::Create(everything, sizeof(everything));
            Plain = CreatePipeline(StencilUse::None);
            WriteStencil = CreatePipeline(StencilUse::WriteOne);
            TestStencil = CreatePipeline(StencilUse::OnlyWhereOne);
            Commands = CommandList::Create();
        }

        void TearDown() override
        {
            Commands.reset();
            Plain.reset();
            WriteStencil.reset();
            TestStencil.reset();
            Left.reset();
            Everything.reset();
            Target.reset();
            BackendTest::TearDown();
        }

        struct Params
        {
            glm::vec4 Color;
            glm::vec4 Depth;
        };

        static std::shared_ptr<Pipeline> CreatePipeline(StencilUse stencil)
        {
            PipelineSpecification spec;
            spec.DebugName = "Render pass test";
            spec.ShaderProgram = Shader::Create(R"(#version 450
                layout(location=0) in vec2 a_Position;
                PIL_PUSH_CONSTANTS Params { vec4 u_Color; vec4 u_Depth; };
                void main() { gl_Position = vec4(a_Position, u_Depth.x, 1.0); })",
                R"(#version 450
                PIL_PUSH_CONSTANTS Params { vec4 u_Color; vec4 u_Depth; };
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = u_Color; })");
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.PushConstants = { sizeof(Params), ShaderStage::AllGraphics };
            spec.DepthTest = spec.DepthWrite = true;
            if (stencil != StencilUse::None)
            {
                spec.Stencil.Enabled = true;
                spec.Stencil.Compare = stencil == StencilUse::WriteOne ? CompareOp::Always : CompareOp::Equal;
                spec.Stencil.PassOp = stencil == StencilUse::WriteOne ? StencilOp::Replace : StencilOp::Keep;
            }
            return Pipeline::Create(spec);
        }

        // Depth 1 is nearest.
        void Draw(const Pipeline& pipeline, const VertexBuffer& shape, uint32_t vertices, const glm::vec4& color, float depth)
        {
            Commands->BindPipeline(pipeline);
            Commands->SetStencilReference(1);
            Commands->BindVertexBuffer(shape);
            Commands->SetPushConstants(Params{ color, glm::vec4(depth) });
            Commands->Draw(vertices);
        }

        void DrawLeft(const Pipeline& pipeline, const glm::vec4& color, float depth) { Draw(pipeline, *Left, 6, color, depth); }
        void DrawEverything(const Pipeline& pipeline, const glm::vec4& color, float depth) { Draw(pipeline, *Everything, 3, color, depth); }

        RenderPassInfo PassTo(Framebuffer* target, bool clear)
        {
            RenderPassInfo pass;
            pass.Target = target;
            pass.ClearColor = pass.ClearDepth = pass.ClearStencil = clear;
            return pass;
        }

        void BeginFrame()
        {
            ASSERT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            ASSERT_TRUE(Commands->Begin());
        }

        void EndFrame()
        {
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        Color LeftPixel() { return ReadPixel(*Target, 8, 16); }
        Color RightPixel() { return ReadPixel(*Target, 24, 16); }
    };

    const glm::vec4 kRedF(1, 0, 0, 1), kGreenF(0, 1, 0, 1);

    TEST_P(RenderPassTest, NothingIsLostUnlessAPassSaysSo)
    {
        // Colour, depth and stencil from one pass all matter to the next.
        BeginFrame();
        Commands->BeginRenderPass(PassTo(Target.get(), true));
        DrawLeft(*WriteStencil, kRedF, 0.8f);
        Commands->BeginRenderPass(PassTo(Target.get(), false));
        DrawEverything(*Plain, kGreenF, 0.4f);
        EndFrame();
        EXPECT_EQ(LeftPixel(), kRed);
        EXPECT_EQ(RightPixel(), kGreen);

        // And to the next frame.
        BeginFrame();
        Commands->BeginRenderPass(PassTo(Target.get(), false));
        DrawEverything(*TestStencil, { 0, 0, 1, 1 }, 0.9f);
        EndFrame();
        EXPECT_EQ(LeftPixel(), (Color{ 0, 0, 255, 255 }));
        EXPECT_EQ(RightPixel(), kGreen);
    }

    TEST_P(RenderPassTest, ClearingOneOfDepthAndStencilKeepsTheOther)
    {
        for (bool clearDepth : { true, false })
        {
            SCOPED_TRACE(clearDepth ? "clear depth" : "clear stencil");
            BeginFrame();
            Commands->BeginRenderPass(PassTo(Target.get(), true));
            DrawLeft(*WriteStencil, kRedF, 0.8f);
            RenderPassInfo pass = PassTo(Target.get(), false);
            pass.ClearColor = true;
            pass.ClearDepth = clearDepth;
            pass.ClearStencil = !clearDepth;
            Commands->BeginRenderPass(pass);
            // Behind the first shape, which only matters while its depth is still there.
            DrawEverything(clearDepth ? *TestStencil : *Plain, kGreenF, 0.4f);
            EndFrame();
            EXPECT_EQ(LeftPixel(), clearDepth ? kGreen : kBlack);
            EXPECT_EQ(RightPixel(), clearDepth ? kBlack : kGreen);
        }
    }

    TEST_P(RenderPassTest, DiscardedDepthLeavesColorAndCanBeUsedAgain)
    {
        for (int frame = 0; frame < 4; ++frame)
        {
            BeginFrame();
            RenderPassInfo first = PassTo(Target.get(), true);
            first.DiscardDepth = true;
            Commands->BeginRenderPass(first);
            DrawLeft(*WriteStencil, kRedF, 0.8f);
            // The nearer shape wins inside the pass even though its depth is thrown away afterwards.
            DrawEverything(*Plain, kGreenF, 0.4f);
            EndFrame();
            EXPECT_EQ(LeftPixel(), kRed);
            EXPECT_EQ(RightPixel(), kGreen);

            BeginFrame();
            RenderPassInfo second = PassTo(Target.get(), true);
            second.ClearColor = false;
            Commands->BeginRenderPass(second);
            DrawLeft(*Plain, kGreenF, 0.1f);
            DrawEverything(*TestStencil, kRedF, 0.9f);
            EndFrame();
            EXPECT_EQ(LeftPixel(), kGreen) << "leftover depth would hide it, leftover stencil would turn it red";
            EXPECT_EQ(RightPixel(), kGreen);
        }
    }

    TEST_P(RenderPassTest, WindowKeepsColorAndDepthBetweenPasses)
    {
        // More frames than the window has images, so that every image is reused.
        for (int frame = 0; frame < 6; ++frame)
        {
            RenderPassInfo opening = PassTo(nullptr, true);
            ASSERT_EQ(Renderer::BeginFrame(opening), FrameResult::Success);
            ASSERT_TRUE(Commands->Begin());
            Commands->BeginRenderPass({});
            DrawLeft(*Plain, kRedF, 0.8f);
            // Drawing somewhere else in between must not disturb the window.
            Commands->BeginRenderPass(PassTo(Target.get(), true));
            DrawEverything(*Plain, kRedF, 0.5f);
            RenderPassInfo last;
            last.DiscardDepth = true;
            Commands->BeginRenderPass(last);
            DrawEverything(*Plain, kGreenF, 0.4f);
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            // OpenGL has executed the draws, so the back buffer can be checked before presentation.
            if (GetParam() == RendererAPI::OpenGL)
            {
                const auto read = [](uint32_t x) {
                    Color pixel{};
                    glBindFramebuffer(GL_FRAMEBUFFER, 0);
                    glReadBuffer(GL_BACK);
                    glReadPixels(static_cast<GLint>(x), 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
                    return pixel;
                };
                EXPECT_EQ(read(8), kRed);
                EXPECT_EQ(read(Renderer::GetFrameWidth() - 8), kGreen);
            }
            ASSERT_NE(Renderer::EndFrame(), FrameResult::Error);
            EXPECT_EQ(LeftPixel(), kRed);
        }
    }

    TEST_P(RenderPassTest, DepthOnlyTargetsCanDiscardToo)
    {
        FramebufferSpecification spec{ 16, 16 };
        spec.Attachments = { RenderFormat::RGBA8, RenderFormat::Depth };
        auto depthOnly = Framebuffer::Create(spec);
        ASSERT_TRUE(depthOnly);
        for (int frame = 0; frame < 3; ++frame)
        {
            BeginFrame();
            RenderPassInfo pass = PassTo(depthOnly.get(), true);
            pass.ClearColorValue = kGreenF;
            pass.DiscardDepth = true;
            Commands->BeginRenderPass(pass);
            EndFrame();
            EXPECT_EQ(ReadPixel(*depthOnly, 8, 8), kGreen);
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, RenderPassTest, ::testing::ValuesIn(Backends()), BackendName);

}
