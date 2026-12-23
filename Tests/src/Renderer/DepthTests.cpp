// Reversed depth: 1 is nearest, 0 is farthest, on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/PerspectiveCamera.h"
#include "Pillar/Renderer/Pipeline.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr Color kNear{ 0, 255, 0, 255 };
    constexpr Color kFar{ 255, 0, 0, 255 };

    class DepthTest : public BackendTest
    {
    protected:
        struct Push
        {
            glm::mat4 Transform;
            glm::vec4 Tint;
        };

        struct Quad
        {
            float Z;
            float HalfSize;
            Color Tint;
        };

        static PipelineSpecification QuadSpec(RenderFormat depth)
        {
            PipelineSpecification spec;
            spec.DebugName = "DepthTest";
            spec.ShaderProgram = Shader::Create(R"(#version 450
                layout(location=0) in vec2 a_Position;
                PIL_PUSH_CONSTANTS Quad { mat4 u_Transform; vec4 u_Tint; };
                void main() { gl_Position = u_Transform * vec4(a_Position, 0.0, 1.0); })",
                R"(#version 450
                PIL_PUSH_CONSTANTS Quad { mat4 u_Transform; vec4 u_Tint; };
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = u_Tint; })");
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.PushConstants = { sizeof(Push), ShaderStage::AllGraphics };
            spec.DepthTest = spec.DepthWrite = true;
            spec.Attachments.DepthStencil = depth;
            return spec;
        }

        // Centre pixel after drawing the quads in the given order.
        Color Draw(const glm::mat4& viewProjection, const std::vector<Quad>& quads, RenderFormat depth)
        {
            const float corners[] = { -1, -1, 1, -1, 1, 1, -1, 1 };
            const uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };
            auto vertexBuffer = VertexBuffer::Create(corners, sizeof(corners));
            auto indexBuffer = IndexBuffer::Create(indices, 6);
            auto pipeline = Pipeline::Create(QuadSpec(depth));
            FramebufferSpecification targetSpec{ 32, 32 };
            targetSpec.Attachments.DepthStencil = depth;
            auto target = Framebuffer::Create(targetSpec);
            EXPECT_TRUE(pipeline && target);
            if (!pipeline || !target)
                return {};

            RenderPassInfo pass;
            pass.Target = target.get();
            pass.ClearColor = pass.ClearDepth = true;
            EXPECT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
            auto commands = CommandList::Create();
            EXPECT_TRUE(commands->Begin());
            commands->BeginRenderPass({});
            commands->BindPipeline(*pipeline);
            commands->BindVertexBuffer(*vertexBuffer);
            commands->BindIndexBuffer(*indexBuffer);
            for (const Quad& quad : quads)
            {
                const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, quad.Z }), glm::vec3(quad.HalfSize));
                const glm::vec4 tint(quad.Tint[0], quad.Tint[1], quad.Tint[2], quad.Tint[3]);
                EXPECT_TRUE(commands->SetPushConstants(Push{ viewProjection * model, tint / 255.0f }));
                commands->DrawIndexed(6);
            }
            commands->End();
            EXPECT_TRUE(Renderer::Submit(*commands));
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return ReadPixel(*target, 16, 16);
        }

        void ExpectNearWinsInEitherOrder(const glm::mat4& viewProjection, std::vector<Quad> quads, RenderFormat depth)
        {
            EXPECT_EQ(Draw(viewProjection, quads, depth), kNear);
            std::reverse(quads.begin(), quads.end());
            EXPECT_EQ(Draw(viewProjection, quads, depth), kNear);
        }
    };

    // 24-bit depth has steps about 15 units apart at this distance, so most of these pairs would
    // share one depth value and draw order would decide. Several pairs, as one could straddle a step.
    TEST_P(DepthTest, SeparatesSurfacesOneUnitApartAtFiveThousandUnits)
    {
        const PerspectiveCamera camera(glm::half_pi<float>(), 1.0f, 0.1f);
        for (auto depth : { RenderFormat::DepthStencil, RenderFormat::Depth })
            for (float z = -5000.0f; z > -5010.0f; z -= 2.0f)
                ExpectNearWinsInEitherOrder(camera.GetViewProjectionMatrix(),
                    { { z, 10000.0f, kNear }, { z - 1.0f, 10000.0f, kFar } }, depth);
    }

    TEST_P(DepthTest, OrthographicCameraPutsHigherZInFront)
    {
        const OrthographicCamera camera(-1, 1, -1, 1);
        ExpectNearWinsInEitherOrder(camera.GetViewProjectionMatrix(),
            { { 10.0f, 1.0f, kNear }, { -10.0f, 1.0f, kFar } }, RenderFormat::DepthStencil);
    }

    TEST_P(DepthTest, ShowsSurfacesAtAnyDistance)
    {
        const PerspectiveCamera camera(glm::half_pi<float>(), 1.0f, 0.1f);
        EXPECT_EQ(Draw(camera.GetViewProjectionMatrix(), { { -1e6f, 2e6f, kNear } }, RenderFormat::DepthStencil), kNear);
    }

    TEST_P(DepthTest, RejectsStencilOnDepthOnlyTargets)
    {
        auto spec = QuadSpec(RenderFormat::Depth);
        spec.Stencil.Enabled = true;
        EXPECT_FALSE(Pipeline::Create(spec));
    }

    INSTANTIATE_TEST_SUITE_P(Backends, DepthTest, ::testing::ValuesIn(Backends()), BackendName);

}
