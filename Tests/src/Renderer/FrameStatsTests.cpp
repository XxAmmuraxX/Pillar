// Frame timings and counters, and the GPU request they depend on.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/FrameProfiler.h"
#include "Pillar/Renderer/GpuPreference.h"
#include "Pillar/Renderer/Pipeline.h"

using namespace Pillar;
using namespace BackendTests;

namespace {

    // Runs before main, so PILLAR_GPU also applies to the tests.
    const bool s_GpuPreferenceApplied = (ApplyGpuPreference(), true);

    extern "C" __declspec(dllimport) void* __stdcall GetModuleHandleA(const char* name);
    extern "C" __declspec(dllimport) void* __stdcall GetProcAddress(void* module, const char* name);

    TEST(GpuPreferenceTests, ExecutableExportsTheRequestDriversLookFor)
    {
        const auto* nvidia = static_cast<unsigned long*>(GetProcAddress(GetModuleHandleA(nullptr), "NvOptimusEnablement"));
        const auto* amd = static_cast<int*>(GetProcAddress(GetModuleHandleA(nullptr), "AmdPowerXpressRequestHighPerformance"));
        ASSERT_TRUE(nvidia && amd);
        const int expected = GraphicsDevice::PrefersIntegratedGpu() ? 0 : 1;
        EXPECT_EQ(static_cast<int>(*nvidia), expected);
        EXPECT_EQ(*amd, expected);
    }

    FrameStats FrameWithPass(uint64_t frame)
    {
        FrameStats stats;
        stats.Frame = frame;
        stats.Passes.push_back({ "First" });
        stats.Passes.push_back({ "Second" });
        return stats;
    }

    TEST(FrameProfilerTests, PairsLateGpuResultsWithTheirFrame)
    {
        FrameProfiler profiler;
        for (uint64_t frame = 1; frame <= 3; ++frame)
        {
            profiler.Current = FrameWithPass(frame);
            profiler.Close();
        }
        EXPECT_EQ(profiler.Latest().Frame, 0u);

        // Frame 1 never reported, so frame 2 is next.
        profiler.Resolve({ 2, { 0.0, 1.5, 2.0, 4.0 } });
        EXPECT_EQ(profiler.Latest().Frame, 2u);
        EXPECT_TRUE(profiler.Latest().HasGpuTimes);
        EXPECT_FLOAT_EQ(profiler.Latest().GpuMs, 4.0f);
        EXPECT_FLOAT_EQ(profiler.Latest().Passes[0].GpuMs, 1.5f);
        EXPECT_FLOAT_EQ(profiler.Latest().Passes[1].GpuMs, 2.0f);
    }

    TEST(FrameProfilerTests, StillReportsWhenTheGpuCannotBeTimed)
    {
        FrameProfiler profiler;
        for (uint64_t frame = 1; frame <= 20; ++frame)
        {
            profiler.Current = FrameWithPass(frame);
            profiler.Current.DrawCalls = 7;
            profiler.Close();
        }
        EXPECT_GT(profiler.Latest().Frame, 0u);
        EXPECT_EQ(profiler.Latest().DrawCalls, 7u);
        EXPECT_FALSE(profiler.Latest().HasGpuTimes);
    }

    class FrameStatsTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ 512, 512 });
        }

        void TearDown() override
        {
            Target.reset();
            BackendTest::TearDown();
        }

        RenderPassInfo Pass(const char* name) const
        {
            RenderPassInfo pass;
            pass.Name = name;
            pass.Target = Target.get();
            pass.ClearColor = pass.ClearDepth = true;
            return pass;
        }

        // Results arrive a few frames late. Runs empty frames until the wanted one is reported.
        // Waits first, because a backend that finds several frames ready reports only the newest.
        FrameStats WaitForStats(uint64_t frame)
        {
            Renderer::GetDevice()->WaitIdle();
            for (int i = 0; i < 100 && Renderer::GetStats().Frame < frame; ++i)
            {
                EXPECT_EQ(Renderer::BeginFrame(Pass("Empty")), FrameResult::Success);
                EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            }
            return Renderer::GetStats();
        }
    };

    TEST_P(FrameStatsTest, CountsWorkAndTimesEachPass)
    {
        PipelineSpecification spec;
        spec.ShaderProgram = Shader::Create(R"(#version 450
            layout(location=0) in vec2 a_Position;
            void main() { gl_Position = vec4(a_Position, 0.5, 1.0); })",
            R"(#version 450
            layout(location=0) out vec4 o_Color;
            void main() { o_Color = vec4(1.0); })");
        spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
        auto triangles = Pipeline::Create(spec);
        spec.Topology = PrimitiveTopology::TriangleStrip;
        auto strip = Pipeline::Create(spec);
        ASSERT_TRUE(triangles && strip);

        const float corners[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
        const uint32_t indices[] = { 0, 1, 2, 2, 1, 3 };
        auto vertices = VertexBuffer::Create(sizeof(corners));
        auto indexBuffer = IndexBuffer::Create(indices, 6);
        WaitForStats(Renderer::GetFrameIndex() + 1); // Move the setup uploads into an earlier frame.

        ASSERT_EQ(Renderer::BeginFrame(Pass("Opening")), FrameResult::Success);
        const uint64_t frame = Renderer::GetFrameIndex();
        vertices->SetData(corners, sizeof(corners));
        auto commands = CommandList::Create();
        ASSERT_TRUE(commands->Begin());
        commands->BeginRenderPass(Pass("Quads"));
        commands->BindPipeline(*triangles);
        commands->BindVertexBuffer(*vertices);
        commands->BindIndexBuffer(*indexBuffer);
        commands->DrawIndexed(6);
        commands->DrawIndexed(6);
        commands->BeginRenderPass(Pass("Strip"));
        commands->BindPipeline(*strip);
        commands->BindVertexBuffer(*vertices);
        commands->Draw(4);
        commands->End();
        ASSERT_TRUE(Renderer::Submit(*commands));
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

        const FrameStats stats = WaitForStats(frame);
        ASSERT_EQ(stats.Frame, frame);
        EXPECT_EQ(stats.DrawCalls, 3u);
        EXPECT_EQ(stats.Triangles, 6u);
        EXPECT_EQ(stats.PipelineBinds, 2u);
        EXPECT_EQ(stats.DescriptorBinds, 0u);
        EXPECT_EQ(stats.UploadedBytes, sizeof(corners));
        EXPECT_GT(stats.FrameMs, 0.0f);
        EXPECT_GT(stats.CpuMs, 0.0f);

        ASSERT_EQ(stats.Passes.size(), 3u);
        EXPECT_EQ(stats.Passes[0].Name, "Opening");
        EXPECT_EQ(stats.Passes[1].Name, "Quads");
        EXPECT_EQ(stats.Passes[2].Name, "Strip");
        ASSERT_TRUE(stats.HasGpuTimes);
        EXPECT_GT(stats.GpuMs, 0.0f);
        EXPECT_LT(stats.GpuMs, 1000.0f);
        float sum = 0.0f;
        for (const auto& pass : stats.Passes)
        {
            EXPECT_GE(pass.GpuMs, 0.0f) << pass.Name;
            sum += pass.GpuMs;
        }
        EXPECT_LE(sum, stats.GpuMs + 0.01f);
    }

    TEST_P(FrameStatsTest, FailedFramesAreNotReported)
    {
        ASSERT_EQ(Renderer::BeginFrame(Pass("Broken")), FrameResult::Success);
        const uint64_t broken = Renderer::GetFrameIndex();
        auto commands = CommandList::Create();
        ASSERT_TRUE(commands->Begin());
        commands->BeginRenderPass(Pass("Never submitted"));
        commands->End();
        EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);

        const FrameStats stats = WaitForStats(broken);
        EXPECT_GT(stats.Frame, broken);
        ASSERT_EQ(stats.Passes.size(), 1u);
        EXPECT_EQ(stats.Passes[0].Name, "Empty");
    }

    TEST_P(FrameStatsTest, FramesWithMorePassesThanTimersStillWork)
    {
        constexpr uint32_t passes = GraphicsDevice::MaxTimestamps;
        ASSERT_EQ(Renderer::BeginFrame(Pass("Opening")), FrameResult::Success);
        const uint64_t frame = Renderer::GetFrameIndex();
        auto commands = CommandList::Create();
        ASSERT_TRUE(commands->Begin());
        for (uint32_t i = 0; i < passes; ++i)
            commands->BeginRenderPass(Pass("Many"));
        commands->End();
        ASSERT_TRUE(Renderer::Submit(*commands));
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

        const FrameStats stats = WaitForStats(frame);
        ASSERT_EQ(stats.Frame, frame);
        EXPECT_EQ(stats.Passes.size(), passes + 1);
        EXPECT_TRUE(stats.HasGpuTimes);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, FrameStatsTest, ::testing::ValuesIn(Backends()), BackendName);

}
