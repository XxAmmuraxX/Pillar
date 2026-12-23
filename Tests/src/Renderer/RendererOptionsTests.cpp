// The speed-ups in RendererOptions never change what is drawn, and can be switched between frames.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <glm/glm.hpp>

using namespace Pillar;
using namespace BackendTests;

namespace {

    class RendererOptionsTest : public BackendTest
    {
    protected:
        static constexpr uint32_t Width = 32, Height = 24;

        struct Placement
        {
            glm::vec4 Offset;
            glm::vec4 Tint{ 1.0f };
        };

        std::shared_ptr<Framebuffer> Target;
        std::shared_ptr<Pipeline> Colored; // Moved and tinted by push constants, coloured by a uniform buffer.
        std::unique_ptr<CommandList> Commands;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ Width, Height });
            Commands = CommandList::Create();

            PipelineSpecification spec;
            spec.DebugName = "Options test";
            spec.ShaderProgram = Shader::Create(R"(#version 450
                layout(location=0) in vec2 a_Position;
                layout(location=0) out vec4 v_Tint;
                PIL_PUSH_CONSTANTS Placement { vec4 u_Offset; vec4 u_Tint; };
                void main() { v_Tint = u_Tint; gl_Position = vec4(a_Position + u_Offset.xy, 0.0, 1.0); })", R"(#version 450
                layout(location=0) in vec4 v_Tint;
                PIL_UNIFORM_BUFFER(0, 0) Look { vec4 u_Color; };
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = u_Color * v_Tint; })");
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.Sets = { { { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment } } };
            spec.Layout.PushConstants = { sizeof(Placement), ShaderStage::Vertex };
            Colored = Pipeline::Create(spec);
            ASSERT_TRUE(Target && Commands && Colored);
        }

        void TearDown() override
        {
            Renderer::GetOptions() = {};
            Commands.reset();
            Colored.reset();
            Target.reset();
            BackendTest::TearDown();
        }

        static std::array<glm::vec2, 6> Rectangle(glm::vec2 from, glm::vec2 to)
        {
            return { from, { to.x, from.y }, to, to, { from.x, to.y }, from };
        }

        std::shared_ptr<const DescriptorSet> Look(const std::shared_ptr<UniformBuffer>& colors, uint32_t offset = 0)
        {
            return DescriptorSet::Create(Colored->GetSpecification().Layout.Sets[0],
                                         { DescriptorWrite::Uniform(0, colors, offset, sizeof(glm::vec4)) });
        }

        // Records into a pass that starts black. Returns the finished picture, which arrives later.
        template<typename Record>
        std::shared_ptr<const PixelReadback> Frame(const Record& record)
        {
            EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            Commands->Begin();
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            Commands->BeginRenderPass(pass);
            record();
            Commands->EndRenderPass();
            auto picture = Commands->ReadPixels(*Target, 0, 0, Width, Height);
            Commands->End();
            EXPECT_TRUE(Renderer::Submit(*Commands));
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return picture;
        }

        static Color ToColor(const glm::vec4& color)
        {
            Color result;
            for (int i = 0; i < 4; ++i)
                result[i] = static_cast<uint8_t>(color[i] * 255.0f + 0.5f);
            return result;
        }

        // Goes through every combination, three frames each.
        static constexpr uint32_t Combinations = 4;
        static void SetOptions(uint32_t frame)
        {
            Renderer::GetOptions().MappedBuffers = frame / 3 % 2 == 0;
            Renderer::GetOptions().StateCache = frame / 6 % 2 == 0;
        }
    };

    INSTANTIATE_TEST_SUITE_P(Backends, RendererOptionsTest, ::testing::ValuesIn(Backends()), BackendName);

    TEST_P(RendererOptionsTest, EveryFrameDrawsItsOwnData)
    {
        constexpr uint32_t frames = 24, columns = 4;
        // Room for one rectangle only, so the first frame needs larger buffers halfway through.
        FrameVertexStream stream(sizeof(glm::vec2), 6);
        auto colors = UniformBuffer::Create(columns * UniformBuffer::OffsetAlignment);
        const auto colorOf = [](uint32_t frame, uint32_t column) { return glm::vec4(frame * 10, column * 60, 255 - frame * 10, 255) / 255.0f; };

        std::vector<std::shared_ptr<const PixelReadback>> pictures;
        for (uint32_t frame = 0; frame < frames; ++frame)
        {
            SetOptions(frame);
            pictures.push_back(Frame([&] {
                Commands->BindPipeline(*Colored);
                for (uint32_t column = 0; column < columns; ++column)
                {
                    const glm::vec4 color = colorOf(frame, column);
                    colors->SetData(&color, sizeof(color), column * UniformBuffer::OffsetAlignment);
                    Commands->BindDescriptorSet(0, Look(colors, column * UniformBuffer::OffsetAlignment));
                    // Even frames fill the lower half, odd ones the upper half.
                    const float bottom = frame % 2 ? 0.0f : -1.0f;
                    const auto corners = Rectangle({ -1.0f, bottom }, { -0.5f, bottom + 1.0f });
                    const uint32_t first = stream.Upload(corners.data(), 6);
                    Commands->BindVertexBuffer(stream.GetBuffer());
                    Commands->SetPushConstants(Placement{ { column * 0.5f, 0, 0, 0 } });
                    Commands->Draw(6, first);
                }
            }));
        }
        Renderer::GetDevice()->WaitIdle();
        for (uint32_t frame = 0; frame < frames; ++frame)
        {
            for (uint32_t column = 0; column < columns; ++column)
            {
                SCOPED_TRACE(::testing::Message() << "frame " << frame << ", column " << column);
                const uint32_t x = column * Width / columns + 3, lower = 5, upper = 17;
                EXPECT_EQ(pictures[frame]->At<Color>(x, frame % 2 ? upper : lower), ToColor(colorOf(frame, column)));
                EXPECT_EQ(pictures[frame]->At<Color>(x, frame % 2 ? lower : upper), (Color{ 0, 0, 0, 255 }));
            }
        }
    }

    TEST_P(RendererOptionsTest, OneFrameCanDrawAnyNumberOfTimes)
    {
        auto colors = UniformBuffer::Create(sizeof(glm::vec4));
        const glm::vec4 white(1.0f);
        const auto corners = Rectangle({ -1.0f, -1.0f }, { -1.0f + 2.0f / Width, -1.0f + 2.0f / Height });
        auto pixel = VertexBuffer::Create(corners.data(), sizeof(corners));
        const auto tintOf = [](uint32_t i) { return glm::vec4(i % 256, i / 256 * 50, 90, 255) / 255.0f; };

        for (uint32_t combination = 0; combination < Combinations; ++combination)
        {
            SetOptions(combination * 3);
            const auto picture = Frame([&] {
                colors->SetData(&white, sizeof(white));
                Commands->BindPipeline(*Colored);
                Commands->BindDescriptorSet(0, Look(colors));
                Commands->BindVertexBuffer(*pixel);
                for (uint32_t i = 0; i < Width * Height; ++i)
                {
                    Commands->SetPushConstants(Placement{ { i % Width * 2.0f / Width, i / Width * 2.0f / Height, 0, 0 }, tintOf(i) });
                    Commands->Draw(6);
                }
            });
            Renderer::GetDevice()->WaitIdle();
            uint32_t wrong = 0;
            for (uint32_t i = 0; i < Width * Height; ++i)
                wrong += picture->At<Color>(i % Width, i / Width) != ToColor(tintOf(i));
            EXPECT_EQ(wrong, 0u) << "combination " << combination;
        }
    }

    // OpenGL gives the names of deleted objects to new ones, which must not be mistaken for the old ones.
    TEST_P(RendererOptionsTest, ObjectsCanBeReplacedWhileRecording)
    {
        PipelineSpecification spec = Colored->GetSpecification();
        spec.ShaderProgram = Shader::Create(R"(#version 450
            layout(location=0) in vec2 a_Position;
            layout(location=0) out vec4 v_Tint;
            PIL_PUSH_CONSTANTS Placement { vec4 u_Offset; vec4 u_Tint; };
            void main() { v_Tint = u_Tint; gl_Position = vec4(a_Position + u_Offset.xy, 0.0, 1.0); })", R"(#version 450
            layout(location=0) in vec4 v_Tint;
            PIL_TEXTURE(0, 0) sampler2D u_Image;
            layout(location=0) out vec4 o_Color;
            void main() { o_Color = texture(u_Image, vec2(0.5)) * v_Tint; })");
        spec.Layout.Sets = { { { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } } };
        auto show = Pipeline::Create(spec);
        ASSERT_TRUE(show);

        constexpr uint32_t columns = 8;
        const auto colorOf = [](uint32_t column) { return glm::vec4(column * 30, 255 - column * 30, 50, 255) / 255.0f; };
        for (uint32_t combination = 0; combination < Combinations; ++combination)
        {
            SetOptions(combination * 3);
            auto image = Framebuffer::Create({ 2, 2 });
            const auto picture = Frame([&] {
                for (uint32_t column = 0; column < columns; ++column)
                {
                    RenderPassInfo pass;
                    pass.Target = image.get();
                    pass.ClearColor = true;
                    pass.ClearColorValue = colorOf(column);
                    Commands->BeginRenderPass(pass);
                    pass.Target = Target.get();
                    pass.ClearColor = false;
                    Commands->BeginRenderPass(pass);

                    const float left = column * 2.0f / columns - 1.0f;
                    const auto corners = Rectangle({ left, -1.0f }, { left + 2.0f / columns, 1.0f });
                    auto vertices = VertexBuffer::Create(corners.data(), sizeof(corners));
                    Commands->BindPipeline(*show);
                    Commands->BindDescriptorSet(0, DescriptorSet::Create(spec.Layout.Sets[0], { DescriptorWrite::ColorAttachment(0, image) }));
                    Commands->BindVertexBuffer(*vertices);
                    Commands->SetPushConstants(Placement{});
                    Commands->Draw(6);
                    image->Resize(3 + column, 2);
                }
            });
            Renderer::GetDevice()->WaitIdle();
            for (uint32_t column = 0; column < columns; ++column)
                EXPECT_EQ(picture->At<Color>(column * Width / columns + 2, 12), ToColor(colorOf(column)))
                    << "combination " << combination << ", column " << column;
        }
    }

    TEST_P(RendererOptionsTest, DataWrittenBetweenFramesStays)
    {
        auto colors = UniformBuffer::Create(sizeof(glm::vec4));
        auto vertices = VertexBuffer::Create(6 * sizeof(glm::vec2));
        const auto corners = Rectangle({ -1.0f, -1.0f }, { 1.0f, 1.0f });
        vertices->SetData(corners.data(), sizeof(corners));

        std::vector<std::shared_ptr<const PixelReadback>> pictures;
        for (uint32_t frame = 0; frame < 12; ++frame)
        {
            SetOptions(frame);
            const glm::vec4 color(frame / 255.0f, 0, 0, 1);
            if (frame % 4 == 0)
                colors->SetData(&color, sizeof(color));
            pictures.push_back(Frame([&] {
                Commands->BindPipeline(*Colored);
                Commands->BindDescriptorSet(0, Look(colors));
                Commands->BindVertexBuffer(*vertices);
                Commands->SetPushConstants(Placement{});
                Commands->Draw(6);
            }));
        }
        Renderer::GetDevice()->WaitIdle();
        for (uint32_t frame = 0; frame < 12; ++frame)
            EXPECT_EQ(pictures[frame]->At<Color>(16, 12), (Color{ static_cast<uint8_t>(frame / 4 * 4), 0, 0, 255 })) << "frame " << frame;
    }

}
