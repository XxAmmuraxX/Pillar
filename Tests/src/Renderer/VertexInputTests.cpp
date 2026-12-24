// Packed vertex types, several vertex buffers per pipeline and per-instance data on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Pipeline.h"

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>

#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr Color kBlack{ 0, 0, 0, 255 };
    constexpr Color kRed{ 255, 0, 0, 255 };
    constexpr Color kGreen{ 0, 255, 0, 255 };
    constexpr Color kBlue{ 0, 0, 255, 255 };

    constexpr uint32_t kQuadIndices[] = { 0, 1, 2, 2, 3, 0 };

    template<typename T>
    std::vector<uint8_t> Bytes(const T& value)
    {
        std::vector<uint8_t> bytes(sizeof(T));
        std::memcpy(bytes.data(), &value, sizeof(T));
        return bytes;
    }

    // One vertex element, how the shader declares it and what it must read.
    struct TypeCase
    {
        const char* Name;
        ShaderDataType Type;
        bool Normalized;
        std::vector<uint8_t> Data;
        const char* Input;
        const char* Expected;
    };

    std::vector<TypeCase> TypeCases()
    {
        return {
            { "Byte4 normalized", ShaderDataType::Byte4, true, Bytes(glm::packSnorm4x8({ 1.0f, -1.0f, 0.5f, 0.0f })),
              "vec4", "vec4(1.0, -1.0, 0.504, 0.0)" },
            { "Int4", ShaderDataType::Int4, false, Bytes(glm::ivec4(-70000, 127, -1, 5)), "ivec4", "ivec4(-70000, 127, -1, 5)" },
            { "Byte4", ShaderDataType::Byte4, false, Bytes(glm::i8vec4(-128, 127, -1, 5)), "ivec4", "ivec4(-128, 127, -1, 5)" },
            { "UByte4 normalized", ShaderDataType::UByte4, true, Bytes(glm::packUnorm4x8({ 0.0f, 0.2f, 0.6f, 1.0f })),
              "vec4", "vec4(0.0, 0.2, 0.6, 1.0)" },
            { "UByte4", ShaderDataType::UByte4, false, Bytes(glm::u8vec4(0, 1, 200, 255)), "uvec4", "uvec4(0, 1, 200, 255)" },
            { "Short4 normalized", ShaderDataType::Short4, true, Bytes(glm::packSnorm4x16({ 1.0f, -1.0f, 0.25f, -0.75f })),
              "vec4", "vec4(1.0, -1.0, 0.25, -0.75)" },
            { "Short4", ShaderDataType::Short4, false, Bytes(glm::i16vec4(-32768, 32767, -300, 7)),
              "ivec4", "ivec4(-32768, 32767, -300, 7)" },
            { "UShort2 normalized", ShaderDataType::UShort2, true, Bytes(glm::packUnorm2x16({ 0.25f, 1.0f })), "vec2", "vec2(0.25, 1.0)" },
            { "UShort2", ShaderDataType::UShort2, false, Bytes(glm::u16vec2(40000, 3)), "uvec2", "uvec2(40000, 3)" },
            { "UShort4 normalized", ShaderDataType::UShort4, true, Bytes(glm::packUnorm4x16({ 0.0f, 0.25f, 0.75f, 1.0f })),
              "vec4", "vec4(0.0, 0.25, 0.75, 1.0)" },
            { "UShort4", ShaderDataType::UShort4, false, Bytes(glm::u16vec4(0, 1, 40000, 65535)), "uvec4", "uvec4(0, 1, 40000, 65535)" },
            { "Half2", ShaderDataType::Half2, false, Bytes(glm::packHalf2x16({ -2.25f, 1000.0f })), "vec2", "vec2(-2.25, 1000.0)" },
            { "Half4", ShaderDataType::Half4, false, Bytes(glm::packHalf4x16({ 0.5f, -2.25f, 1000.0f, 0.0f })),
              "vec4", "vec4(0.5, -2.25, 1000.0, 0.0)" },
            { "Packed10_10_10_2", ShaderDataType::Packed10_10_10_2, false, Bytes(glm::packSnorm3x10_1x2({ 1.0f, -1.0f, 0.25f, -1.0f })),
              "vec4", "vec4(1.0, -1.0, 0.25, -1.0)" },
        };
    }

    class VertexInputTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;
        std::shared_ptr<IndexBuffer> Indices;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ 64, 64 });
            Indices = IndexBuffer::Create(kQuadIndices, 6);
        }

        void TearDown() override
        {
            Target.reset();
            Indices.reset();
            BackendTest::TearDown();
        }

        // Clears the target to black and records the draws inside one pass. Returns the frame's number.
        uint64_t Render(const std::function<void(CommandList&)>& draw)
        {
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            EXPECT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
            const uint64_t frame = Renderer::GetFrameIndex();
            auto commands = CommandList::Create();
            EXPECT_TRUE(commands->Begin());
            commands->BeginRenderPass({});
            commands->BindIndexBuffer(*Indices);
            draw(*commands);
            commands->End();
            EXPECT_TRUE(Renderer::Submit(*commands));
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return frame;
        }

        // Finished stats arrive a few frames late, so run empty frames until this one is reported.
        FrameStats StatsOf(uint64_t frame)
        {
            Renderer::GetDevice()->WaitIdle();
            for (int i = 0; i < 100 && Renderer::GetStats().Frame < frame; ++i)
            {
                EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
                EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            }
            EXPECT_EQ(Renderer::GetStats().Frame, frame);
            return Renderer::GetStats();
        }

        // Quads placed and coloured by a second, per-instance vertex buffer.
        static std::shared_ptr<Pipeline> CreateInstancePipeline()
        {
            PipelineSpecification spec;
            spec.DebugName = "Instances";
            spec.ShaderProgram = Shader::Create(R"(#version 450
                layout(location=0) in vec2 a_Position;
                layout(location=1) in vec2 i_Centre;
                layout(location=2) in vec4 i_Color;
                layout(location=0) out vec4 v_Color;
                void main() { v_Color = i_Color; gl_Position = vec4(a_Position + i_Centre, 0.5, 1.0); })",
                R"(#version 450
                layout(location=0) in vec4 v_Color;
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = v_Color; })");
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.ExtraVertexLayouts = { BufferLayout({ { ShaderDataType::Half2, "i_Centre" },
                                                       { ShaderDataType::UByte4, "i_Color", true } }, VertexRate::PerInstance) };
            return Pipeline::Create(spec);
        }

        struct Instance
        {
            uint32_t Centre;
            Color Tint;
        };

        static Instance At(float x, float y, const Color& tint) { return { glm::packHalf2x16({ x, y }), tint }; }

        // Half as wide and high as the quadrant around each instance's centre.
        static std::shared_ptr<VertexBuffer> CreateQuad()
        {
            const float corners[] = { -0.25f, -0.25f, 0.25f, -0.25f, 0.25f, 0.25f, -0.25f, 0.25f };
            return VertexBuffer::Create(corners, sizeof(corners));
        }

        Color BottomLeft() { return ReadPixel(*Target, 16, 16); }
        Color BottomRight() { return ReadPixel(*Target, 48, 16); }
        Color TopLeft() { return ReadPixel(*Target, 16, 48); }
        Color TopRight() { return ReadPixel(*Target, 48, 48); }
    };

    TEST(VertexTypes, HaveTheSizesTheirDataNeeds)
    {
        for (const auto& test : TypeCases())
            EXPECT_EQ(ShaderDataTypeSize(test.Type), test.Data.size()) << test.Name;
    }

    TEST_P(VertexInputTest, ValuesReachTheShaderUnchanged)
    {
        const float corners[] = { -1, -1, 1, -1, 1, 1, -1, 1 };
        for (const auto& test : TypeCases())
        {
            SCOPED_TRACE(test.Name);
            // Both development GPUs read every type. A GPU without 10-10-10-2 must refuse the pipeline.
            const bool supported = Renderer::GetDevice()->SupportsVertexType(test.Type);

            const std::string input = test.Input, expected = test.Expected;
            const bool integer = input[0] != 'v';
            PipelineSpecification spec;
            spec.DebugName = test.Name;
            spec.ShaderProgram = Shader::Create("#version 450\n"
                "layout(location=0) in vec2 a_Position;\n"
                "layout(location=1) in " + input + " a_Value;\n"
                "layout(location=0) flat out int v_Matches;\n"
                "void main() {\n"
                "    v_Matches = " + (integer ? "int(a_Value == " + expected + ")"
                                             : "int(all(lessThan(abs(a_Value - " + expected + "), " + input + "(0.002))))") + ";\n"
                "    gl_Position = vec4(a_Position, 0.5, 1.0);\n"
                "}",
                R"(#version 450
                layout(location=0) flat in int v_Matches;
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = v_Matches == 1 ? vec4(0, 1, 0, 1) : vec4(1, 0, 0, 1); })");
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" }, { test.Type, "a_Value", test.Normalized } };
            auto pipeline = Pipeline::Create(spec);
            ASSERT_EQ(pipeline != nullptr, supported);
            if (!supported)
                continue;

            std::vector<uint8_t> vertices;
            for (int corner = 0; corner < 4; ++corner)
            {
                const auto* position = reinterpret_cast<const uint8_t*>(corners + corner * 2);
                vertices.insert(vertices.end(), position, position + 8);
                vertices.insert(vertices.end(), test.Data.begin(), test.Data.end());
            }
            auto buffer = VertexBuffer::Create(vertices.data(), static_cast<uint32_t>(vertices.size()));
            Render([&](CommandList& commands) {
                commands.BindPipeline(*pipeline);
                commands.BindVertexBuffer(*buffer);
                commands.DrawIndexed(6);
            });
            EXPECT_EQ(ReadPixel(*Target, 32, 32), kGreen);
        }
    }

    TEST_P(VertexInputTest, SeparateStreamsFollowTheSameVertexOffset)
    {
        PipelineSpecification spec;
        spec.ShaderProgram = Shader::Create(R"(#version 450
            layout(location=0) in vec2 a_Position;
            layout(location=1) in vec4 a_Color;
            layout(location=0) out vec4 v_Color;
            void main() { v_Color = a_Color; gl_Position = vec4(a_Position, 0.5, 1.0); })",
            R"(#version 450
            layout(location=0) in vec4 v_Color;
            layout(location=0) out vec4 o_Color;
            void main() { o_Color = v_Color; })");
        spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
        spec.ExtraVertexLayouts = { { { ShaderDataType::UByte4, "a_Color", true } } };
        auto pipeline = Pipeline::Create(spec);
        ASSERT_TRUE(pipeline);

        // A red quad on the left and a green one on the right.
        const float positions[] = { -1, -1, 0, -1, 0, 1, -1, 1,   0, -1, 1, -1, 1, 1, 0, 1 };
        const Color colors[] = { kRed, kRed, kRed, kRed, kGreen, kGreen, kGreen, kGreen };
        auto positionBuffer = VertexBuffer::Create(positions, sizeof(positions));
        auto colorBuffer = VertexBuffer::Create(colors, sizeof(colors));
        Render([&](CommandList& commands) {
            commands.BindPipeline(*pipeline);
            commands.BindVertexBuffer(*positionBuffer, 0);
            commands.BindVertexBuffer(*colorBuffer, 1);
            commands.DrawIndexed(6);
            commands.DrawIndexed(6, 0, 4);
        });
        EXPECT_EQ(BottomLeft(), kRed);
        EXPECT_EQ(TopRight(), kGreen);
    }

    TEST_P(VertexInputTest, EachInstanceReadsItsOwnEntry)
    {
        auto pipeline = CreateInstancePipeline();
        ASSERT_TRUE(pipeline);
        auto quad = CreateQuad();
        const Instance instances[] = { At(-0.5f, -0.5f, kRed), At(0.5f, -0.5f, kGreen), At(-0.5f, 0.5f, kBlue), At(0.5f, 0.5f, kRed) };
        auto instanceBuffer = VertexBuffer::Create(instances, sizeof(instances));

        // The middle two of four, so both the count and the first instance matter.
        const uint64_t frame = Render([&](CommandList& commands) {
            commands.BindPipeline(*pipeline);
            commands.BindVertexBuffer(*quad, 0);
            commands.BindVertexBuffer(*instanceBuffer, 1);
            commands.DrawIndexed(6, 0, 0, 2, 1);
        });
        EXPECT_EQ(BottomLeft(), kBlack);
        EXPECT_EQ(BottomRight(), kGreen);
        EXPECT_EQ(TopLeft(), kBlue);
        EXPECT_EQ(TopRight(), kBlack);
        // The gap between two quads belongs to neither.
        EXPECT_EQ(ReadPixel(*Target, 32, 16), kBlack);

        const FrameStats stats = StatsOf(frame);
        EXPECT_EQ(stats.DrawCalls, 1u);
        EXPECT_EQ(stats.Triangles, 4u);
    }

    TEST_P(VertexInputTest, InstanceDataAppendedDuringAFrameKeepsEarlierDraws)
    {
        auto pipeline = CreateInstancePipeline();
        ASSERT_TRUE(pipeline);
        auto quad = CreateQuad();
        FrameVertexStream stream(sizeof(Instance), 4);
        // The second round starts from a different frame slot on Vulkan.
        for (const Color& tint : { kRed, kBlue })
        {
            Render([&](CommandList& commands) {
                commands.BindPipeline(*pipeline);
                commands.BindVertexBuffer(*quad, 0);
                const Instance bottom[] = { At(-0.5f, -0.5f, tint), At(0.5f, -0.5f, kGreen) };
                uint32_t first = stream.Upload(bottom, 2);
                commands.BindVertexBuffer(stream.GetBuffer(), 1);
                commands.DrawIndexed(6, 0, 0, 2, first);
                const Instance top[] = { At(-0.5f, 0.5f, kGreen), At(0.5f, 0.5f, tint) };
                first = stream.Upload(top, 2);
                commands.BindVertexBuffer(stream.GetBuffer(), 1);
                commands.DrawIndexed(6, 0, 0, 2, first);
            });
            EXPECT_EQ(BottomLeft(), tint);
            EXPECT_EQ(BottomRight(), kGreen);
            EXPECT_EQ(TopLeft(), kGreen);
            EXPECT_EQ(TopRight(), tint);
        }
    }

    TEST_P(VertexInputTest, DrawsNeedABufferInEverySlot)
    {
        auto pipeline = CreateInstancePipeline();
        ASSERT_TRUE(pipeline);
        auto quad = CreateQuad();
        const uint64_t frame = Render([&](CommandList& commands) {
            commands.BindPipeline(*pipeline);
            commands.BindVertexBuffer(*quad, 0);
            commands.DrawIndexed(6);
        });
        EXPECT_EQ(StatsOf(frame).DrawCalls, 0u);

        PipelineSpecification spec = pipeline->GetSpecification();
        spec.ExtraVertexLayouts.resize(PipelineSpecification::MaxVertexBuffers, spec.ExtraVertexLayouts[0]);
        EXPECT_FALSE(Pipeline::Create(spec));
    }

    INSTANTIATE_TEST_SUITE_P(Backends, VertexInputTest, ::testing::ValuesIn(Backends()), BackendName);

}
