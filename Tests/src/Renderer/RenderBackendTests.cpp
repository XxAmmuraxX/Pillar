#include <gtest/gtest.h>
// RenderBackendTests: GPU integration tests that render with a real OpenGL
// context and read pixels back to verify Lighting2D and post-processing output.

#include "Pillar/Window.h"
#include "Platform/Windows/WindowsWindow.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Lighting2D.h"
#include "Pillar/Renderer/PostProcessing.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/ShaderLibrary.h"
#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Renderer/BatchRenderer2D.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Systems/SpriteRenderSystem.h"
#include "Platform/OpenGL/OpenGLBuffer.h"
#include "Platform/OpenGL/OpenGLFramebuffer.h"

#include <glm/gtc/constants.hpp>

#include "Platform/ImGuiBackend.h"
#include <glad/gl.h>
#include <imgui.h>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

using namespace Pillar;

namespace {

    constexpr uint32_t kSize = 64;

    struct Pixel { int R, G, B, A; };

    Pixel ReadFramebufferPixel(const Framebuffer& fb, uint32_t x, uint32_t y)
    {
        std::vector<uint8_t> data(fb.GetWidth() * fb.GetHeight() * 4);
        glGetTextureImage(static_cast<const OpenGLFramebuffer&>(fb).GetOpenGLColorAttachmentID(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
            static_cast<GLsizei>(data.size()), data.data());
        const size_t i = (static_cast<size_t>(y) * fb.GetWidth() + x) * 4;
        return { data[i], data[i + 1], data[i + 2], data[i + 3] };
    }

    // World [-4, 4] maps onto [0, kSize) pixels in both axes.
    uint32_t WorldToPixel(float w)
    {
        return static_cast<uint32_t>((w + 4.0f) / 8.0f * kSize);
    }

    // Use real GPU resources but control when the drawable is temporarily unavailable.
    class TestWindow final : public WindowsWindow
    {
    public:
        using WindowsWindow::WindowsWindow;
        bool Suspended = false;
        Extent2D GetFramebufferSize() const override
        {
            return Suspended ? Extent2D{} : WindowsWindow::GetFramebufferSize();
        }
    };

    class RenderBackendTest : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            s_Window = std::make_unique<TestWindow>(WindowProps("RenderBackendTests", kSize, kSize, false));
            ASSERT_TRUE(Renderer::Init(*s_Window));
        }

        static void TearDownTestSuite()
        {
            Renderer::Shutdown();
            s_Window.reset();
        }

        static std::shared_ptr<Framebuffer> CreateTarget()
        {
            FramebufferSpecification spec;
            spec.Width = kSize;
            spec.Height = kSize;
            return Framebuffer::Create(spec);
        }

        static void ClearTarget(Framebuffer& target, const glm::vec4& color)
        {
            auto commands = CommandList::Create();
            commands->Begin();
            RenderPassInfo pass;
            pass.Target = &target;
            pass.ClearColor = true;
            pass.ClearColorValue = color;
            commands->BeginRenderPass(pass);
            commands->EndRenderPass();
            commands->End();
            ASSERT_TRUE(Renderer::Submit(*commands));
        }

        // Renders a white backdrop lit by one point light at (-2, 0) with a
        // vertical wall at x = -1 that shadows the point (0, 0).
        static void RenderLitScene(const std::shared_ptr<Framebuffer>& target, float shadowStrength)
        {
            OrthographicCamera camera(-4.0f, 4.0f, -4.0f, 4.0f);

            Lighting2DSettings settings;
            settings.AmbientColor = { 1.0f, 1.0f, 1.0f };
            settings.AmbientIntensity = 0.1f;
            settings.EnableShadows = true;

            ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            Lighting2D::BeginScene(camera, target, settings);
            Renderer2D::DrawQuad(glm::vec2{ 0.0f, 0.0f }, glm::vec2{ 8.0f, 8.0f }, glm::vec4{ 1.0f });

            Light2DSubmit light;
            light.Position = { -2.0f, 0.0f };
            light.Color = { 1.0f, 1.0f, 1.0f };
            light.Intensity = 1.0f;
            light.Radius = 4.0f;
            light.ShadowStrength = shadowStrength;
            Lighting2D::SubmitLight(light);

            ShadowCaster2DSubmit wall;
            wall.WorldPoints = { { -1.1f, -1.0f }, { -0.9f, -1.0f }, { -0.9f, 1.0f }, { -1.1f, 1.0f } };
            Lighting2D::SubmitShadowCaster(wall);

            Lighting2D::EndScene();
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        void TearDown() override
        {
            s_Window->Suspended = false;
            if (Renderer::IsFrameActive())
                EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            Renderer::GetOptions() = {};
        }

        static inline std::unique_ptr<TestWindow> s_Window;
    };

}

TEST_F(RenderBackendTest, Lighting2D_LightsShadowsAndAmbientComposite)
{
    auto target = CreateTarget();
    RenderLitScene(target, 1.0f);

    // Light center: full light plus ambient saturates.
    Pixel center = ReadFramebufferPixel(*target, WorldToPixel(-2.0f), WorldToPixel(0.0f));
    EXPECT_GE(center.R, 250);

    // Behind the wall: only ambient (0.1) survives.
    Pixel shadowed = ReadFramebufferPixel(*target, WorldToPixel(0.0f), WorldToPixel(0.0f));
    EXPECT_NEAR(shadowed.R, 26, 6);

    // Unoccluded at distance 2.5: smoothstep falloff (~0.316) plus ambient.
    Pixel lit = ReadFramebufferPixel(*target, WorldToPixel(-2.0f), WorldToPixel(2.5f));
    EXPECT_NEAR(lit.R, 106, 10);

    // Outside the light radius: ambient only.
    Pixel far = ReadFramebufferPixel(*target, WorldToPixel(3.5f), WorldToPixel(3.5f));
    EXPECT_NEAR(far.R, 26, 6);
    EXPECT_EQ(far.R, far.G);
    EXPECT_EQ(far.R, far.B);
}

TEST_F(RenderBackendTest, Lighting2D_PartialShadowStrengthLetsLightThrough)
{
    auto target = CreateTarget();
    RenderLitScene(target, 0.5f);

    // Distance 2 from the light: falloff 0.5, halved by shadow strength, plus ambient.
    Pixel shadowed = ReadFramebufferPixel(*target, WorldToPixel(0.0f), WorldToPixel(0.0f));
    EXPECT_NEAR(shadowed.R, 89, 10);
}

TEST_F(RenderBackendTest, PostProcessStack_AppliesEffectToDefaultFramebuffer)
{
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    auto input = CreateTarget();
    ClearTarget(*input, { 1.0f, 0.0f, 0.0f, 1.0f });

    PostProcessStack stack;
    stack.Init(kSize, kSize);
    auto grayscale = std::make_shared<GrayscaleEffect>();
    grayscale->SetIntensity(1.0f);
    stack.AddEffect(grayscale);

    stack.Process(input);

    std::array<uint8_t, 4> pixel{};
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glReadPixels(kSize / 2, kSize / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());

    // Rec. 601 luma of pure red is 0.299.
    EXPECT_NEAR(pixel[0], 76, 3);
    EXPECT_NEAR(pixel[1], 76, 3);
    EXPECT_NEAR(pixel[2], 76, 3);

    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
    stack.Shutdown();
}

TEST_F(RenderBackendTest, RendererFrameLifecycleClearsTheExplicitMainTarget)
{
    auto target = CreateTarget();
    RenderPassInfo mainPass;
    mainPass.Target = target.get();
    mainPass.ClearColor = true;
    mainPass.ClearColorValue = { 0.2f, 0.4f, 0.6f, 1.0f };
    mainPass.ClearDepth = true;

    ASSERT_EQ(Renderer::BeginFrame(mainPass), FrameResult::Success);
    EXPECT_TRUE(Renderer::IsFrameActive());
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
    EXPECT_FALSE(Renderer::IsFrameActive());

    Pixel pixel = ReadFramebufferPixel(*target, kSize / 2, kSize / 2);
    EXPECT_NEAR(pixel.R, 51, 2);
    EXPECT_NEAR(pixel.G, 102, 2);
    EXPECT_NEAR(pixel.B, 153, 2);
}

TEST_F(RenderBackendTest, ZeroExtentSkipsAcquisitionAndResumesWithTheDrawableSize)
{
    const auto index = Renderer::GetFrameIndex();
    s_Window->Suspended = true;
    EXPECT_EQ(Renderer::BeginFrame({}), FrameResult::Skipped);
    EXPECT_FALSE(Renderer::IsFrameActive());
    EXPECT_EQ(Renderer::GetFrameIndex(), index);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);

    s_Window->Suspended = false;
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    EXPECT_EQ(Renderer::GetFrameWidth(), s_Window->GetFramebufferSize().Width);
    EXPECT_EQ(Renderer::GetFrameHeight(), s_Window->GetFramebufferSize().Height);
    EXPECT_EQ(Renderer::GetFrameIndex(), index + 1);
    EXPECT_EQ(Renderer::BeginFrame({}), FrameResult::Error);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
    EXPECT_EQ(Renderer::GetFrameWidth(), 0u);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);
}

TEST_F(RenderBackendTest, SurfaceChangeDuringPresentationClosesFrameAndAllowsRetry)
{
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    s_Window->Suspended = true;
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Skipped);
    EXPECT_FALSE(Renderer::IsFrameActive());
    s_Window->Suspended = false;
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
}

TEST_F(RenderBackendTest, OffscreenFrameDoesNotAcquireOrPresentEvenWhenWindowIsSuspended)
{
    s_Window->Suspended = true;
    auto target = CreateTarget();
    target->Resize(32, 24);
    ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
    EXPECT_EQ(Renderer::GetFrameWidth(), 32u);
    EXPECT_EQ(Renderer::GetFrameHeight(), 24u);
    OrthographicCamera camera(-4, 4, -4, 4);
    Renderer2D::BeginScene(camera, glm::vec4{ 0.0f, 1.0f, 0.0f, 1.0f });
    Renderer2D::EndScene();
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
    EXPECT_EQ(ReadFramebufferPixel(*target, 16, 12).G, 255);
}

TEST_F(RenderBackendTest, SubmissionRequiresAnEndedListFromTheCurrentFrame)
{
    auto commands = CommandList::Create();
    EXPECT_FALSE(Renderer::Submit(*commands));
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    EXPECT_FALSE(Renderer::Submit(*commands));
    commands->Begin();
    EXPECT_FALSE(Renderer::Submit(*commands));
    commands->End();
    EXPECT_TRUE(Renderer::Submit(*commands));
    EXPECT_FALSE(Renderer::Submit(*commands));

    ASSERT_TRUE(commands->Begin());
    commands->End();
    EXPECT_FALSE(commands->Begin());
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    EXPECT_FALSE(Renderer::Submit(*commands));
    commands->Begin();
    commands->End();
    EXPECT_TRUE(Renderer::Submit(*commands));
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
}

TEST_F(RenderBackendTest, CommandListsMustBeSubmittedInRecordingOrder)
{
    auto first = CommandList::Create();
    auto second = CommandList::Create();
    ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
    ASSERT_TRUE(first->Begin());
    first->End();
    ASSERT_TRUE(second->Begin());
    second->End();
    EXPECT_FALSE(Renderer::Submit(*second));
    EXPECT_TRUE(Renderer::Submit(*first));
    EXPECT_TRUE(Renderer::Submit(*second));
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
}

TEST_F(RenderBackendTest, ImGuiTextureHandleDoesNotExposeTheFramebufferRendererIDType)
{
    auto target = CreateTarget();
    const auto& openGLTarget = static_cast<const OpenGLFramebuffer&>(*target);

    EXPECT_EQ(target->GetColorAttachmentImGuiTextureID(),
        static_cast<std::uintptr_t>(openGLTarget.GetOpenGLColorAttachmentID()));
}

namespace {

    RenderPassInfo FramePass(Framebuffer& target)
    {
        RenderPassInfo pass;
        pass.Target = &target;
        return pass;
    }

    float ReadBufferFloat(const VertexBuffer& buffer, uint32_t offset)
    {
        float value = 0.0f;
        const auto& vertices = static_cast<const OpenGLVertexBuffer&>(buffer);
        glGetNamedBufferSubData(vertices.GetRendererID(), vertices.GetOffset() + offset, sizeof(float), &value);
        return value;
    }

}

TEST_F(RenderBackendTest, DynamicBufferWritesAreAppendOnlyWithinAFrame)
{
    auto target = CreateTarget();
    auto buffer = VertexBuffer::Create(64);
    const float first = 1.0f, overwrite = 2.0f, appended = 3.0f;

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*target)), FrameResult::Success);
    buffer->SetData(&first, sizeof(float), 0);
    buffer->SetData(&overwrite, sizeof(float), 0);
    buffer->SetData(&appended, sizeof(float), sizeof(float));
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(ReadBufferFloat(*buffer, 0), first) << "Rewriting a range already written this frame must be rejected";
    EXPECT_EQ(ReadBufferFloat(*buffer, sizeof(float)), appended);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*target)), FrameResult::Success);
    buffer->SetData(&overwrite, sizeof(float), 0);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(ReadBufferFloat(*buffer, 0), overwrite) << "A new frame may reuse the buffer from the start";
}

TEST_F(RenderBackendTest, BuffersCreatedWithDataAreImmutable)
{
    float vertices[] = { 1.0f };
    auto buffer = VertexBuffer::Create(vertices, sizeof(vertices));
    const float replacement = 5.0f;

    buffer->SetData(&replacement, sizeof(float));

    EXPECT_FALSE(buffer->IsDynamic());
    EXPECT_EQ(ReadBufferFloat(*buffer, 0), 1.0f);
}

TEST_F(RenderBackendTest, FrameVertexStreamAppendsWithinAFrameAndRewindsEachFrame)
{
    auto target = CreateTarget();
    FrameVertexStream stream(sizeof(float), 2);
    const float vertices[3] = { 1.0f, 2.0f, 3.0f };

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*target)), FrameResult::Success);
    EXPECT_EQ(stream.Upload(vertices, 1), 0u);
    EXPECT_EQ(stream.Upload(vertices, 1), 1u);
    EXPECT_EQ(stream.Upload(vertices, 3), 0u) << "Overflow moves to a fresh, larger buffer";
    EXPECT_GE(stream.GetVertexCapacity(), 5u);
    EXPECT_EQ(ReadBufferFloat(stream.GetBuffer(), 2 * sizeof(float)), 3.0f);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*target)), FrameResult::Success);
    EXPECT_EQ(stream.Upload(vertices, 1), 0u);
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
}

TEST_F(RenderBackendTest, Renderer2DScenesInOneFrameKeepTheirOwnVertices)
{
    auto target = CreateTarget();
    OrthographicCamera camera(-4.0f, 4.0f, -4.0f, 4.0f);
    const glm::vec4 black{ 0.0f, 0.0f, 0.0f, 1.0f };

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*target)), FrameResult::Success);
    Renderer2D::BeginScene(camera, *target, &black);
    Renderer2D::DrawQuad(glm::vec2{ -2.0f, 0.0f }, glm::vec2{ 2.0f, 2.0f }, glm::vec4{ 1.0f, 0.0f, 0.0f, 1.0f });
    Renderer2D::EndScene();
    Renderer2D::BeginScene(camera, *target);
    Renderer2D::DrawQuad(glm::vec2{ 2.0f, 0.0f }, glm::vec2{ 2.0f, 2.0f }, glm::vec4{ 0.0f, 1.0f, 0.0f, 1.0f });
    Renderer2D::EndScene();
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);

    Pixel left = ReadFramebufferPixel(*target, WorldToPixel(-2.0f), WorldToPixel(0.0f));
    Pixel right = ReadFramebufferPixel(*target, WorldToPixel(2.0f), WorldToPixel(0.0f));
    EXPECT_EQ(left.R, 255);
    EXPECT_EQ(left.G, 0);
    EXPECT_EQ(right.R, 0);
    EXPECT_EQ(right.G, 255);
}

TEST_F(RenderBackendTest, Lighting2DScenesInOneFrameUseTheirOwnCamera)
{
    auto first = CreateTarget();
    auto second = CreateTarget();
    Lighting2DSettings settings;
    settings.AmbientIntensity = 0.0f;
    settings.EnableShadows = false;

    auto renderLight = [&](const std::shared_ptr<Framebuffer>& target, const glm::vec3& cameraPosition)
    {
        OrthographicCamera camera(-4.0f, 4.0f, -4.0f, 4.0f);
        camera.SetPosition(cameraPosition);
        Lighting2D::BeginScene(camera, target, settings);
        Renderer2D::DrawQuad(glm::vec2{ 0.0f, 0.0f }, glm::vec2{ 64.0f, 64.0f }, glm::vec4{ 1.0f });
        Light2DSubmit light;
        light.Position = { 0.0f, 0.0f };
        light.Radius = 1.0f;
        Lighting2D::SubmitLight(light);
        Lighting2D::EndScene();
    };

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*first)), FrameResult::Success);
    renderLight(first, { 0.0f, 0.0f, 0.0f });
    renderLight(second, { 2.0f, 0.0f, 0.0f });
    EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);

    // The second camera is shifted right, so the light at the origin appears left of center.
    EXPECT_GE(ReadFramebufferPixel(*first, WorldToPixel(0.0f), WorldToPixel(0.0f)).R, 200);
    EXPECT_GE(ReadFramebufferPixel(*second, WorldToPixel(-2.0f), WorldToPixel(0.0f)).R, 200);
    EXPECT_LE(ReadFramebufferPixel(*first, WorldToPixel(-2.0f), WorldToPixel(0.0f)).R, 5);
}

namespace {

    const char* s_SolidVertexSrc = R"(
#version 450 core
layout(location = 0) in vec2 a_Position;
void main() { gl_Position = vec4(a_Position, 0.0, 1.0); }
)";

    const char* s_SolidFragmentSrc = R"(
#version 450 core
PIL_PUSH_CONSTANTS Params { vec4 u_Color; };
layout(location = 0) out vec4 o_Color;
void main() { o_Color = u_Color; }
)";

    struct SolidColorParams { glm::vec4 Color; };

    class CommandListTest : public RenderBackendTest
    {
    protected:
        void SetUp() override
        {
            m_Shader = Shader::Create(s_SolidVertexSrc, s_SolidFragmentSrc);

            float fullscreen[] = { -1, -1,  1, -1,  1, 1,  -1, 1 };
            float leftHalf[] = { -1, -1,  0, -1,  0, 1,  -1, 1 };
            uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };
            m_Fullscreen = VertexBuffer::Create(fullscreen, sizeof(fullscreen));
            m_LeftHalf = VertexBuffer::Create(leftHalf, sizeof(leftHalf));
            m_Indices = IndexBuffer::Create(indices, 6);
            m_Target = CreateTarget();
            m_Cmd = CommandList::Create();
        }

        PipelineSpecification SolidSpec() const
        {
            PipelineSpecification spec;
            spec.ShaderProgram = m_Shader;
            spec.Layout.PushConstants = { sizeof(SolidColorParams), ShaderStage::Fragment };
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            return spec;
        }

        void BeginClearedPass(const glm::vec4& clear)
        {
            RenderPassInfo pass;
            pass.Target = m_Target.get();
            pass.ClearColor = true;
            pass.ClearColorValue = clear;
            pass.ClearStencil = true;
            m_Cmd->BeginRenderPass(pass);
            m_Cmd->BindIndexBuffer(*m_Indices);
        }

        std::shared_ptr<Shader> m_Shader;
        std::shared_ptr<VertexBuffer> m_Fullscreen;
        std::shared_ptr<VertexBuffer> m_LeftHalf;
        std::shared_ptr<IndexBuffer> m_Indices;
        std::shared_ptr<Framebuffer> m_Target;
        std::unique_ptr<CommandList> m_Cmd;
    };

}

TEST(GraphicsDeviceTest, FactoriesAndCachesFollowRendererLifetime)
{
    WindowProps props("No graphics", kSize, kSize);
    props.API = RendererAPI::None;
    auto noAPI = Window::Create(props);
    EXPECT_FALSE(Renderer::Init(*noAPI));
    EXPECT_EQ(Renderer::GetDevice(), nullptr);
    EXPECT_EQ(VertexBuffer::Create(64), nullptr);
    EXPECT_EQ(CommandList::Create(), nullptr);
    EXPECT_EQ(Texture2D::Create(1, 1), nullptr);

    auto window = Window::Create(WindowProps("GraphicsDeviceTests", kSize, kSize));
    ASSERT_TRUE(Renderer::Init(*window));
    ASSERT_NE(Renderer::GetDevice(), nullptr);
    EXPECT_EQ(Renderer::GetDevice()->GetAPI(), Renderer::GetAPI());
    std::weak_ptr<Texture2D> missing = Texture2D::Create("nonexistent-graphics-device-test.png");
    std::weak_ptr<Shader> cached = ShaderLibrary::GetInstance().LoadFromSource(
        "DeviceTest", s_SolidVertexSrc, s_SolidFragmentSrc);
    EXPECT_FALSE(missing.expired());
    EXPECT_FALSE(cached.expired());
    Renderer::Shutdown();

    EXPECT_TRUE(missing.expired());
    EXPECT_TRUE(cached.expired());
    EXPECT_EQ(Renderer::GetDevice(), nullptr);
    EXPECT_EQ(UniformBuffer::Create(64), nullptr);
    EXPECT_EQ(Framebuffer::Create({}), nullptr);
    EXPECT_EQ(Shader::Create(s_SolidVertexSrc, s_SolidFragmentSrc), nullptr);
    EXPECT_EQ(Pipeline::Create({}), nullptr);
}

TEST_F(RenderBackendTest, DeviceRejectsInvalidShaderAndPipeline)
{
    auto* device = Renderer::GetDevice();
    ASSERT_NE(device, nullptr);
    EXPECT_EQ(device->CreateShader("#version 450 core\ninvalid", s_SolidFragmentSrc), nullptr);
    EXPECT_EQ(Shader::Create(s_SolidVertexSrc, "#version 450 core\ninvalid"), nullptr);
    EXPECT_EQ(device->CreatePipeline({}), nullptr);
}

TEST_F(CommandListTest, OneUniformBufferCanSupplyTwoBindings)
{
    auto* device = Renderer::GetDevice();
    ASSERT_NE(device, nullptr);
    auto spec = SolidSpec();
    spec.ShaderProgram = device->CreateShader(s_SolidVertexSrc, R"(
#version 450 core
PIL_UNIFORM_BUFFER(0, 2) First { vec4 u_First; };
PIL_UNIFORM_BUFFER(0, 3) Second { vec4 u_Second; };
layout(location = 0) out vec4 o_Color;
void main() { o_Color = u_First + u_Second; }
)");
    spec.Layout.PushConstants = {};
    spec.Layout.Sets = { {
        { 2, DescriptorType::UniformBuffer, ShaderStage::Fragment },
        { 3, DescriptorType::UniformBuffer, ShaderStage::Fragment }
    } };
    auto pipeline = device->CreatePipeline(spec);
    ASSERT_NE(pipeline, nullptr);

    constexpr uint32_t stride = UniformBuffer::OffsetAlignment;
    auto colors = UniformBuffer::Create(2 * stride);
    const glm::vec4 red(1, 0, 0, 1), green(0, 1, 0, 0);
    colors->SetData(&red, sizeof(red));
    colors->SetData(&green, sizeof(green), stride);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0, 0, 0, 1 });
    m_Cmd->BindPipeline(*pipeline);
    auto set = device->CreateDescriptorSet(spec.Layout.Sets[0], {
        DescriptorWrite::Uniform(3, colors, stride, sizeof(green)),
        DescriptorWrite::Uniform(2, colors, 0, sizeof(red))
    });
    ASSERT_TRUE(m_Cmd->BindDescriptorSet(0, set));
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->DrawIndexed(6);
    m_Cmd->EndRenderPass();
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    Pixel pixel = ReadFramebufferPixel(*m_Target, kSize / 2, kSize / 2);
    EXPECT_EQ(pixel.R, 255);
    EXPECT_EQ(pixel.G, 255);
    EXPECT_EQ(pixel.B, 0);
}

TEST_F(CommandListTest, AdditivePushConstantDrawsRespectScissor)
{
    auto spec = SolidSpec();
    spec.Blend = BlendMode::Additive;
    auto pipeline = Pipeline::Create(spec);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0.25f, 0.0f, 0.0f, 1.0f });
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->SetScissor(0, 0, kSize / 2, kSize);
    m_Cmd->SetPushConstants(SolidColorParams{ { 0.25f, 0.0f, 0.0f, 0.0f } });
    m_Cmd->DrawIndexed(6);
    m_Cmd->SetPushConstants(SolidColorParams{ { 0.25f, 0.5f, 0.0f, 0.0f } });
    m_Cmd->DrawIndexed(6);
    m_Cmd->EndRenderPass();
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    Pixel left = ReadFramebufferPixel(*m_Target, kSize / 4, kSize / 2);
    Pixel right = ReadFramebufferPixel(*m_Target, 3 * kSize / 4, kSize / 2);
    EXPECT_NEAR(left.R, 191, 2);
    EXPECT_NEAR(left.G, 128, 2);
    EXPECT_NEAR(right.R, 64, 2);
    EXPECT_EQ(right.G, 0);
}

TEST_F(CommandListTest, RendersIntoHalfFloatTargetWithoutDepthStencil)
{
    FramebufferSpecification targetSpec;
    targetSpec.Width = kSize;
    targetSpec.Height = kSize;
    targetSpec.Attachments = { RenderFormat::RGBA16F, RenderFormat::None };
    m_Target = Framebuffer::Create(targetSpec);

    auto spec = SolidSpec();
    spec.Attachments = targetSpec.Attachments;
    auto pipeline = Pipeline::Create(spec);
    ASSERT_NE(pipeline, nullptr);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0.0f, 0.0f, 0.0f, 1.0f });
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->SetPushConstants(SolidColorParams{ { 2.5f, 0.5f, 0.0f, 1.0f } });
    m_Cmd->DrawIndexed(6);
    m_Cmd->EndRenderPass();
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    std::vector<float> data(kSize * kSize * 4);
    glGetTextureImage(static_cast<const OpenGLFramebuffer&>(*m_Target).GetOpenGLColorAttachmentID(), 0, GL_RGBA, GL_FLOAT,
        static_cast<GLsizei>(data.size() * sizeof(float)), data.data());
    EXPECT_FLOAT_EQ(data[0], 2.5f) << "RGBA16F targets must keep values above 1.0";
    EXPECT_FLOAT_EQ(data[1], 0.5f);
}

TEST_F(CommandListTest, PipelineIsNotBoundInAPassWithDifferentAttachmentFormats)
{
    auto spec = SolidSpec();
    spec.Attachments.Color = RenderFormat::RGBA16F;
    auto pipeline = Pipeline::Create(spec);
    ASSERT_NE(pipeline, nullptr);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0.0f, 0.0f, 1.0f, 1.0f });
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->SetPushConstants(SolidColorParams{ { 1.0f, 0.0f, 0.0f, 1.0f } });
    m_Cmd->DrawIndexed(6);
    m_Cmd->EndRenderPass();
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    Pixel p = ReadFramebufferPixel(*m_Target, kSize / 2, kSize / 2);
    EXPECT_EQ(p.R, 0);
    EXPECT_EQ(p.B, 255);
}

TEST_F(CommandListTest, PipelineCreationRequiresADepthStencilAttachmentForStencilState)
{
    auto spec = SolidSpec();
    spec.Stencil.Enabled = true;
    spec.Attachments.DepthStencil = RenderFormat::None;

    EXPECT_EQ(Pipeline::Create(spec), nullptr);
}

TEST_F(CommandListTest, StencilPipelineMasksLaterDraws)
{
    auto markSpec = SolidSpec();
    markSpec.ColorWrite = false;
    markSpec.Stencil.Enabled = true;
    markSpec.Stencil.Compare = CompareOp::Always;
    markSpec.Stencil.PassOp = StencilOp::Replace;
    auto mark = Pipeline::Create(markSpec);

    auto fillSpec = SolidSpec();
    fillSpec.Stencil.Enabled = true;
    fillSpec.Stencil.Compare = CompareOp::Equal;
    fillSpec.Stencil.WriteMask = 0x00;
    auto fill = Pipeline::Create(fillSpec);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0.0f, 0.0f, 0.0f, 1.0f });

    m_Cmd->BindPipeline(*mark);
    m_Cmd->SetPushConstants(SolidColorParams{ glm::vec4{ 0.0f } });
    m_Cmd->SetStencilReference(1);
    m_Cmd->BindVertexBuffer(*m_LeftHalf);
    m_Cmd->DrawIndexed(6);

    m_Cmd->BindPipeline(*fill);
    m_Cmd->SetStencilReference(0);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->SetPushConstants(SolidColorParams{ { 0.0f, 1.0f, 0.0f, 1.0f } });
    m_Cmd->DrawIndexed(6);

    m_Cmd->EndRenderPass();
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    // Left half was stenciled out (and the mark pass wrote no color).
    EXPECT_EQ(ReadFramebufferPixel(*m_Target, kSize / 4, kSize / 2).G, 0);
    EXPECT_EQ(ReadFramebufferPixel(*m_Target, 3 * kSize / 4, kSize / 2).G, 255);
}

TEST_F(CommandListTest, OtherOpenGLCallsBetweenListsDoNoHarm)
{
    auto pipeline = Pipeline::Create(SolidSpec());
    const auto draw = [&](const VertexBuffer& vertices, const glm::vec4& color) {
        m_Cmd->BindPipeline(*pipeline);
        m_Cmd->BindIndexBuffer(*m_Indices);
        m_Cmd->BindVertexBuffer(vertices);
        m_Cmd->SetPushConstants(SolidColorParams{ color });
        m_Cmd->DrawIndexed(6);
        m_Cmd->End();
        ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    };
    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0.0f, 0.0f, 0.0f, 1.0f });
    draw(*m_Fullscreen, { 1.0f, 0.0f, 0.0f, 1.0f });

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, 1, 1);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 1, 1);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT_AND_BACK);
    glUseProgram(0);
    glBindVertexArray(0);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, 0);

    m_Cmd->Begin();
    RenderPassInfo pass;
    pass.Target = m_Target.get();
    m_Cmd->BeginRenderPass(pass);
    draw(*m_LeftHalf, { 0.0f, 1.0f, 0.0f, 1.0f });
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(ReadFramebufferPixel(*m_Target, kSize / 4, kSize / 2).G, 255);
    EXPECT_EQ(ReadFramebufferPixel(*m_Target, 3 * kSize / 4, kSize / 2).R, 255);
}

TEST_F(CommandListTest, DearImGuiAndTheEngineDoNotDisturbEachOther)
{
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    {
        auto imgui = ImGuiRendererBackend::Create(*s_Window);
        imgui->NewFrame();
        ImGui::NewFrame();
        ImGui::GetForegroundDrawList()->AddRectFilled({ 0, 0 }, { kSize / 4, 1000 }, IM_COL32(255, 0, 0, 255));
        ImGui::Render();

        auto spec = SolidSpec();
        auto visible = Pipeline::Create(spec);
        spec.ColorWrite = false;
        auto invisible = Pipeline::Create(spec);

        ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
        m_Cmd->Begin();
        BeginClearedPass({ 0.0f, 0.0f, 0.0f, 1.0f });
        m_Cmd->BindVertexBuffer(*m_LeftHalf);
        for (const auto& [pipeline, color] : { std::pair(visible, glm::vec4(0, 0, 1, 1)), std::pair(invisible, glm::vec4(1)) })
        {
            m_Cmd->BindPipeline(*pipeline);
            m_Cmd->SetPushConstants(SolidColorParams{ color });
            m_Cmd->DrawIndexed(6);
        }
        RenderPassInfo pass;
        pass.Target = m_Target.get();
        m_Cmd->BeginRenderPass(pass);
        imgui->RenderDrawData(*m_Cmd, ImGui::GetDrawData());
        m_Cmd->BeginRenderPass(pass);
        m_Cmd->SetScissor(kSize / 2, 0, kSize / 2, kSize);
        m_Cmd->BindPipeline(*visible);
        m_Cmd->BindVertexBuffer(*m_Fullscreen);
        m_Cmd->SetPushConstants(SolidColorParams{ { 0, 1, 0, 1 } });
        m_Cmd->DrawIndexed(6);
        m_Cmd->End();
        ASSERT_TRUE(Renderer::Submit(*m_Cmd));
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

        EXPECT_EQ(ReadFramebufferPixel(*m_Target, kSize / 8, kSize / 2).R, 255);
        EXPECT_EQ(ReadFramebufferPixel(*m_Target, 3 * kSize / 8, kSize / 2).B, 255);
        EXPECT_EQ(ReadFramebufferPixel(*m_Target, 3 * kSize / 4, kSize / 2).G, 255);
    }
    ImGui::DestroyContext();
}

TEST_F(CommandListTest, EndRestoresPreviousGLState)
{
    Renderer::GetOptions().StateCache = false;
    GLint framebufferBefore = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebufferBefore);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);

    auto pipeline = Pipeline::Create(SolidSpec());
    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    m_Cmd->Begin();
    BeginClearedPass({ 0.0f, 0.0f, 0.0f, 1.0f });
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->SetScissor(0, 0, 1, 1);
    m_Cmd->SetPushConstants(SolidColorParams{ glm::vec4{ 1.0f } });
    m_Cmd->DrawIndexed(6);
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    GLint framebufferAfter = 0, blendSrc = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebufferAfter);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrc);
    EXPECT_EQ(framebufferAfter, framebufferBefore);
    EXPECT_TRUE(glIsEnabled(GL_BLEND));
    EXPECT_EQ(blendSrc, GL_SRC_ALPHA);
    EXPECT_TRUE(glIsEnabled(GL_DEPTH_TEST));
    EXPECT_FALSE(glIsEnabled(GL_SCISSOR_TEST));
    EXPECT_FALSE(m_Cmd->IsRecording());

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

namespace {

    std::shared_ptr<Texture2D> CreateSolidTexture(const std::vector<uint32_t>& rgbaPixels, uint32_t width)
    {
        auto texture = Texture2D::Create(width, static_cast<uint32_t>(rgbaPixels.size()) / width);
        texture->SetData(const_cast<uint32_t*>(rgbaPixels.data()), static_cast<uint32_t>(rgbaPixels.size() * sizeof(uint32_t)));
        return texture;
    }

    constexpr uint32_t PackRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
    {
        return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24);
    }

    class Renderer2DBackendTest : public RenderBackendTest
    {
    protected:
        void SetUp() override
        {
            m_Target = CreateTarget();
            ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
            RenderBackendTest::ClearTarget(*m_Target, { 0.0f, 0.0f, 1.0f, 1.0f });
        }

        Pixel At(float worldX, float worldY) const
        {
            return ReadFramebufferPixel(*m_Target, WorldToPixel(worldX), WorldToPixel(worldY));
        }

        OrthographicCamera m_Camera{ -4.0f, 4.0f, -4.0f, 4.0f };
        std::shared_ptr<Framebuffer> m_Target;
    };

    // The state of the program around the engine survives only without the engine's own memory of it.
    class RestoredStateTest : public Renderer2DBackendTest
    {
    protected:
        void SetUp() override
        {
            Renderer::GetOptions().StateCache = false;
            Renderer2DBackendTest::SetUp();
        }
    };

}

TEST_F(Renderer2DBackendTest, DrawsColoredTexturedAndBlendedQuadsIntoBoundFramebuffer)
{
    auto green = CreateSolidTexture({ PackRGBA(0, 255, 0) }, 1);

    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawQuad(glm::vec2{ -2.0f, 0.0f }, glm::vec2{ 4.0f, 8.0f }, glm::vec4{ 1.0f, 0.0f, 0.0f, 1.0f });
    Renderer2D::DrawQuad(glm::vec3{ 2.0f, 2.0f, 0.0f }, glm::vec2{ 4.0f, 4.0f }, green);
    Renderer2D::DrawQuad(glm::vec2{ 2.0f, -2.0f }, glm::vec2{ 4.0f, 4.0f }, glm::vec4{ 1.0f, 1.0f, 1.0f, 0.5f });
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    Pixel red = At(-2.0f, 0.0f);
    EXPECT_EQ(red.R, 255); EXPECT_EQ(red.G, 0); EXPECT_EQ(red.B, 0);

    Pixel textured = At(2.0f, 2.0f);
    EXPECT_EQ(textured.R, 0); EXPECT_EQ(textured.G, 255); EXPECT_EQ(textured.B, 0);

    // Half-transparent white alpha-blended over the blue clear color.
    Pixel blended = At(2.0f, -2.0f);
    EXPECT_NEAR(blended.R, 128, 2); EXPECT_NEAR(blended.G, 128, 2); EXPECT_EQ(blended.B, 255);
}

TEST_F(Renderer2DBackendTest, DrawsQuadsAcrossTheWholeCameraDepthRange)
{
    // OrthographicCamera spans z in [-200, 200]; with [0, 1] clip depth both ends must stay visible.
    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawQuad(glm::vec3{ -2.0f, 0.0f, 150.0f }, glm::vec2{ 4.0f, 8.0f }, glm::vec4{ 1.0f, 0.0f, 0.0f, 1.0f });
    Renderer2D::DrawQuad(glm::vec3{ 2.0f, 0.0f, -150.0f }, glm::vec2{ 4.0f, 8.0f }, glm::vec4{ 0.0f, 1.0f, 0.0f, 1.0f });
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    Pixel front = At(-2.0f, 0.0f);
    EXPECT_EQ(front.R, 255); EXPECT_EQ(front.B, 0);
    Pixel back = At(2.0f, 0.0f);
    EXPECT_EQ(back.G, 255); EXPECT_EQ(back.B, 0);
}

TEST_F(Renderer2DBackendTest, AppliesTintRotationFlipAndSubTextureUVs)
{
    auto redGreen = CreateSolidTexture({ PackRGBA(255, 0, 0), PackRGBA(0, 255, 0) }, 2);

    Renderer2D::BeginScene(m_Camera, *m_Target);
    // Flipped horizontally: the green texel ends up on the left.
    Renderer2D::DrawQuad(glm::vec3{ -2.0f, 2.0f, 0.0f }, glm::vec2{ 4.0f, 4.0f }, glm::vec4{ 1.0f }, redGreen,
        glm::vec2{ 0.0f }, glm::vec2{ 1.0f }, true, false);
    // Sub-rect covering only the red texel, tinted to half brightness.
    Renderer2D::DrawQuad(glm::vec3{ 2.0f, 2.0f, 0.0f }, glm::vec2{ 4.0f, 4.0f }, glm::vec4{ 0.5f, 0.5f, 0.5f, 1.0f }, redGreen,
        glm::vec2{ 0.0f }, glm::vec2{ 0.5f, 1.0f });
    // A 90-degree rotated 4x1 bar becomes 1x4 (vertical).
    Renderer2D::DrawRotatedQuad(glm::vec2{ 0.0f, -2.0f }, glm::vec2{ 4.0f, 1.0f }, glm::half_pi<float>(), glm::vec4{ 1.0f });
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(At(-3.0f, 2.0f).G, 255);
    EXPECT_EQ(At(-3.0f, 2.0f).R, 0);
    EXPECT_EQ(At(-1.0f, 2.0f).R, 255);

    Pixel tinted = At(3.0f, 2.0f);
    EXPECT_NEAR(tinted.R, 128, 2); EXPECT_EQ(tinted.G, 0);

    EXPECT_EQ(At(0.0f, -3.5f).R, 255);   // inside the vertical bar
    EXPECT_EQ(At(1.5f, -2.0f).R, 0);     // where the unrotated bar would have been
}

TEST_F(Renderer2DBackendTest, OverlappingQuadsKeepSubmissionOrderAcrossTextures)
{
    auto red = CreateSolidTexture({ PackRGBA(255, 0, 0) }, 1);
    auto green = CreateSolidTexture({ PackRGBA(0, 255, 0) }, 1);

    // Red, green, red: grouping by texture gets one of the two overlaps wrong
    // whichever group is drawn first.
    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawQuad(glm::vec3{ 0.0f, 0.0f, 0.0f }, glm::vec2{ 4.0f, 4.0f }, red);
    Renderer2D::DrawQuad(glm::vec3{ 1.0f, 0.0f, 0.0f }, glm::vec2{ 4.0f, 4.0f }, green);
    Renderer2D::DrawQuad(glm::vec3{ 2.0f, 0.0f, 0.0f }, glm::vec2{ 2.0f, 4.0f }, red);
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(At(0.0f, 0.0f).G, 255) << "green was submitted after the first red quad";
    EXPECT_EQ(At(0.0f, 0.0f).R, 0);
    EXPECT_EQ(At(2.0f, 0.0f).R, 255) << "the second red quad was submitted last";
    EXPECT_EQ(At(2.0f, 0.0f).G, 0);
}

TEST_F(Renderer2DBackendTest, SpriteRenderSystemOrdersByZIndexAcrossTextures)
{
    auto red = CreateSolidTexture({ PackRGBA(255, 0, 0) }, 1);
    auto green = CreateSolidTexture({ PackRGBA(0, 255, 0) }, 1);

    Scene scene;
    auto addSprite = [&](float x, float width, float z, const std::shared_ptr<Texture2D>& texture)
    {
        auto entity = scene.CreateEntity("Sprite");
        entity.GetComponent<TransformComponent>().SetPosition(x, 0.0f);
        auto& sprite = entity.AddComponent<SpriteComponent>(texture);
        sprite.Size = { width, 4.0f };
        sprite.ZIndex = z;
    };
    // Created out of order so only the Z sort can produce the right picture.
    addSprite(2.0f, 2.0f, 2.0f, red);
    addSprite(1.0f, 4.0f, 1.0f, green);
    addSprite(0.0f, 4.0f, 0.0f, red);

    SpriteRenderSystem system;
    system.OnAttach(&scene);
    Renderer2D::BeginScene(m_Camera, *m_Target);
    system.OnUpdate(0.0f);
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(At(0.0f, 0.0f).G, 255);
    EXPECT_EQ(At(0.0f, 0.0f).R, 0);
    EXPECT_EQ(At(2.0f, 0.0f).R, 255);
    EXPECT_EQ(At(2.0f, 0.0f).G, 0);
}

TEST_F(Renderer2DBackendTest, SpriteDepthComesFromPositionNotZIndex)
{
    auto white = CreateSolidTexture({ PackRGBA(255, 255, 255) }, 1);
    const float outsideCamera = 500.0f; // 2D cameras see depths from -200 to 200.

    TransformComponent near(glm::vec2(-2.0f, 0.0f)), far(glm::vec3(2.0f, 0.0f, outsideCamera));
    SpriteComponent highIndex(white), sprite(white);
    highIndex.ZIndex = outsideCamera;

    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawSprite(near, highIndex);
    Renderer2D::DrawSprite(far, sprite);
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(At(-2.0f, 0.0f).R, 255) << "ZIndex only sorts, so it must not push a sprite out of view";
    EXPECT_EQ(At(2.0f, 0.0f).R, 0) << "Position.z is the real depth";
}

TEST_F(Renderer2DBackendTest, SpritesFollowTheirParentsAndTilt)
{
    auto redGreen = CreateSolidTexture({ PackRGBA(255, 0, 0), PackRGBA(0, 255, 0) }, 2);
    auto white = CreateSolidTexture({ PackRGBA(255, 255, 255) }, 1);

    Scene scene;
    auto addSprite = [&](Entity parent, glm::vec2 position, float degrees, glm::vec2 size, const std::shared_ptr<Texture2D>& texture)
    {
        Entity entity = scene.CreateEntity("Sprite");
        auto& transform = entity.GetComponent<TransformComponent>();
        transform.SetPosition(position);
        transform.SetRotationZDegrees(degrees);
        entity.AddComponent<SpriteComponent>(texture).Size = size;
        entity.SetParent(parent, false);
        return entity;
    };

    Entity turned = scene.CreateEntity("Turned");
    turned.GetComponent<TransformComponent>().SetRotationZDegrees(90.0f);
    addSprite(turned, { 2.0f, 0.0f }, 0.0f, { 2.0f, 1.0f }, redGreen);

    Entity stretched = scene.CreateEntity("Stretched");
    stretched.GetComponent<TransformComponent>().SetPosition(0.0f, -2.0f);
    stretched.GetComponent<TransformComponent>().SetScale(3.0f, 1.0f);
    addSprite(stretched, { 0.0f, 0.0f }, 45.0f, { 1.0f, 1.0f }, white);

    // Tilted 60 degrees away from the camera, which halves its width on screen.
    addSprite({}, { -2.5f, 2.0f }, 0.0f, { 2.0f, 2.0f }, white)
        .GetComponent<TransformComponent>().Rotation = glm::angleAxis(glm::radians(60.0f), glm::vec3(0.0f, 1.0f, 0.0f));

    SpriteRenderSystem system;
    system.OnAttach(&scene);
    Renderer2D::BeginScene(m_Camera, *m_Target);
    system.OnUpdate(0.0f);
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    // The child's left half now points down and its right half up.
    EXPECT_EQ(At(0.0f, 1.5f).R, 255);
    EXPECT_EQ(At(0.0f, 1.5f).G, 0);
    EXPECT_EQ(At(0.0f, 2.5f).G, 255);
    EXPECT_EQ(At(0.0f, 2.5f).R, 0);
    EXPECT_EQ(At(2.0f, 0.0f).R, 0) << "Drawn as if it had no parent";

    // A diamond stretched sideways, not a turned rectangle.
    EXPECT_EQ(At(1.75f, -2.0f).G, 255);
    EXPECT_EQ(At(-1.75f, -2.0f).G, 255);
    EXPECT_EQ(At(1.25f, -2.5f).G, 0);
    EXPECT_EQ(At(-1.25f, -2.5f).G, 0);

    EXPECT_EQ(At(-2.5f, 2.0f).G, 255);
    EXPECT_EQ(At(-1.75f, 2.0f).G, 0);
}

TEST_F(Renderer2DBackendTest, MixedTexturesShareOneDrawCall)
{
    // 31 textures plus the white slot fill the array exactly.
    constexpr int kTextures = BatchRenderer2D::MaxTextureSlots - 1;
    std::vector<std::shared_ptr<Texture2D>> textures;
    for (int i = 0; i < kTextures; ++i)
        textures.push_back(CreateSolidTexture({ PackRGBA(uint8_t(i * 8), uint8_t(255 - i * 8), 128) }, 1));

    Renderer2D::BeginScene(m_Camera, *m_Target);
    for (int i = 0; i < kTextures; ++i)
        Renderer2D::DrawQuad(glm::vec3{ -3.5f + float(i % 8), -3.5f + float(i / 8), 0.0f }, glm::vec2{ 1.0f }, textures[i]);
    Renderer2D::DrawQuad(glm::vec2{ 0.0f, 2.0f }, glm::vec2{ 1.0f }, glm::vec4{ 1.0f });
    Renderer2D::EndScene();
    const auto stats = Renderer2D::GetStats();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(stats.DrawCalls, 1u);
    EXPECT_EQ(stats.QuadCount, uint32_t(kTextures + 1));
    for (int i = 0; i < kTextures; ++i)
    {
        Pixel p = At(-3.5f + float(i % 8), -3.5f + float(i / 8));
        EXPECT_EQ(p.R, i * 8) << "texture " << i;
        EXPECT_EQ(p.G, 255 - i * 8) << "texture " << i;
    }
    EXPECT_EQ(At(0.0f, 2.0f).R, 255);
}

TEST_F(Renderer2DBackendTest, StatsCoverEveryFlushInTheScene)
{
    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawQuad(glm::vec2{ -2.0f, 0.0f }, glm::vec2{ 1.0f }, glm::vec4{ 1.0f });
    Renderer2D::Flush();
    Renderer2D::DrawQuad(glm::vec2{ 2.0f, 0.0f }, glm::vec2{ 1.0f }, glm::vec4{ 1.0f });
    Renderer2D::EndScene();
    const auto stats = Renderer2D::GetStats();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(stats.FlushCount, 2u);
    EXPECT_EQ(stats.DrawCalls, 2u);
    EXPECT_EQ(stats.QuadCount, 2u);
}

TEST_F(Renderer2DBackendTest, FlushesMidSceneWhenTextureSlotsOverflow)
{
    constexpr int kTextures = 40;
    std::vector<std::shared_ptr<Texture2D>> textures;
    for (int i = 0; i < kTextures; ++i)
        textures.push_back(CreateSolidTexture({ PackRGBA(uint8_t(i * 6), uint8_t(255 - i * 6), 128) }, 1));

    Renderer2D::BeginScene(m_Camera, *m_Target);
    for (int i = 0; i < kTextures; ++i)
    {
        const float x = -3.5f + float(i % 8);
        const float y = -3.5f + float(i / 8);
        Renderer2D::DrawQuad(glm::vec3{ x, y, 0.0f }, glm::vec2{ 1.0f, 1.0f }, textures[i]);
    }
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    for (int i = 0; i < kTextures; ++i)
    {
        Pixel p = At(-3.5f + float(i % 8), -3.5f + float(i / 8));
        EXPECT_EQ(p.R, i * 6) << "texture " << i;
        EXPECT_EQ(p.G, 255 - i * 6) << "texture " << i;
        EXPECT_EQ(p.B, 128) << "texture " << i;
    }
}

TEST_F(Renderer2DBackendTest, FlushesMidSceneWhenBatchIsFull)
{
    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawQuad(glm::vec2{ -2.0f, 0.0f }, glm::vec2{ 2.0f, 2.0f }, glm::vec4{ 0.0f, 1.0f, 0.0f, 1.0f });
    for (uint32_t i = 0; i < BatchRenderer2D::MaxQuadsPerBatch; ++i)
        Renderer2D::DrawQuad(glm::vec2{ 100.0f, 100.0f }, glm::vec2{ 1.0f, 1.0f }, glm::vec4{ 1.0f });
    Renderer2D::DrawQuad(glm::vec2{ 2.0f, 0.0f }, glm::vec2{ 2.0f, 2.0f }, glm::vec4{ 1.0f, 0.0f, 0.0f, 1.0f });
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(At(-2.0f, 0.0f).G, 255);
    EXPECT_EQ(At(2.0f, 0.0f).R, 255);
}

TEST_F(RestoredStateTest, EndSceneRestoresCallerRenderState)
{
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    Renderer2D::BeginScene(m_Camera, *m_Target);
    Renderer2D::DrawQuad(glm::vec2{ 0.0f, 0.0f }, glm::vec2{ 2.0f, 2.0f }, glm::vec4{ 1.0f, 1.0f, 1.0f, 0.5f });
    Renderer2D::EndScene();
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    // Batches always alpha-blend, regardless of the caller's blend state.
    EXPECT_NEAR(At(0.0f, 0.0f).R, 128, 2);

    GLboolean depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    EXPECT_FALSE(glIsEnabled(GL_DEPTH_TEST));
    EXPECT_EQ(depthMask, GL_FALSE);
    EXPECT_FALSE(glIsEnabled(GL_BLEND));

    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);
}

TEST_F(Renderer2DBackendTest, RecordsIntoExternalCommandListPass)
{
    auto passTarget = CreateTarget();
    auto cmd = CommandList::Create();

    cmd->Begin();
    RenderPassInfo pass;
    pass.Target = passTarget.get();
    pass.ClearColor = true;
    pass.ClearColorValue = { 0.0f, 0.0f, 0.0f, 1.0f };
    cmd->BeginRenderPass(pass);

    Renderer2D::BeginScene(m_Camera, *cmd);
    Renderer2D::DrawQuad(glm::vec2{ 0.0f, 0.0f }, glm::vec2{ 2.0f, 2.0f }, glm::vec4{ 0.0f, 1.0f, 0.0f, 1.0f });
    Renderer2D::EndScene();
    EXPECT_TRUE(cmd->IsRecording()) << "EndScene must not close a caller-owned command list";

    cmd->EndRenderPass();
    cmd->End();
    ASSERT_TRUE(Renderer::Submit(*cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

    EXPECT_EQ(ReadFramebufferPixel(*passTarget, kSize / 2, kSize / 2).G, 255);
    // The framebuffer bound before Begin() was restored and left untouched.
    EXPECT_EQ(At(0.0f, 0.0f).B, 255);
    EXPECT_EQ(At(0.0f, 0.0f).G, 0);
}

TEST(DescriptorLayoutTest, ValidatesBindingsStagesArraysAndPushConstantRange)
{
    const DescriptorBinding camera{ 3, DescriptorType::UniformBuffer, ShaderStage::Vertex };
    const DescriptorBinding images{ 1, DescriptorType::SampledTexture, ShaderStage::Fragment, 4 };
    const DescriptorSetLayout layout{ camera, images };
    EXPECT_TRUE(layout.IsValid());
    EXPECT_EQ(layout, (DescriptorSetLayout{ images, camera }));
    EXPECT_FALSE((DescriptorSetLayout{ camera, camera }).IsValid());
    EXPECT_FALSE((DescriptorSetLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::None } }).IsValid());
    EXPECT_FALSE((DescriptorSetLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment, 0 } }).IsValid());

    PipelineLayout pipeline;
    pipeline.Sets = { {}, layout };
    EXPECT_TRUE(pipeline.IsValid());
    pipeline.PushConstants = { 6, ShaderStage::Vertex };
    EXPECT_FALSE(pipeline.IsValid());
    pipeline.PushConstants = { 132, ShaderStage::AllGraphics };
    EXPECT_FALSE(pipeline.IsValid());
    pipeline.PushConstants = { 16, ShaderStage::None };
    EXPECT_FALSE(pipeline.IsValid());
    pipeline.PushConstants = {};
    pipeline.Sets.resize(PipelineLayout::MaxSets + 1);
    EXPECT_FALSE(pipeline.IsValid());
}

TEST_F(RenderBackendTest, DescriptorWritesMustExactlyPopulateTheLayout)
{
    const DescriptorSetLayout images{ { 2, DescriptorType::SampledTexture, ShaderStage::Fragment, 2 } };
    auto texture = Texture2D::Create(1, 1);
    auto first = DescriptorWrite::Sampled(2, texture, 0);
    auto second = DescriptorWrite::Sampled(2, texture, 1);
    EXPECT_NE(DescriptorSet::Create(images, { second, first }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(images, { first }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(images, { first, first }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(images, { first, second, second }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(images, { first, DescriptorWrite::Sampled(2, nullptr, 1) }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(images, { first, DescriptorWrite::Sampled(2, texture, 2) }), nullptr);

    const DescriptorSetLayout layout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics } };
    auto buffer = UniformBuffer::Create(512);
    EXPECT_EQ(DescriptorSet::Create(layout, { DescriptorWrite::Sampled(0, texture) }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(layout, { DescriptorWrite::Uniform(1, buffer) }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, buffer, 1) }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, buffer, 512) }), nullptr);
    EXPECT_EQ(DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, buffer, 256, UINT32_MAX) }), nullptr);
    auto set = DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, buffer, 256) });
    ASSERT_NE(set, nullptr);
    EXPECT_EQ(set->GetWrites()[0].Size, 256u);
}

TEST_F(CommandListTest, ReflectedResourcesMustMatchPipelineLayout)
{
    auto spec = SolidSpec();
    spec.Layout = {};
    EXPECT_EQ(Pipeline::Create(spec), nullptr); // Missing push constants
    spec.Layout.PushConstants = { 16, ShaderStage::Vertex };
    EXPECT_EQ(Pipeline::Create(spec), nullptr);
    spec.Layout = {};
    spec.ShaderProgram = Shader::Create(s_SolidVertexSrc, R"(
#version 450 core
PIL_TEXTURE(1, 2) sampler2D u_Images[2];
layout(location = 0) out vec4 o_Color;
void main() { o_Color = texture(u_Images[1], vec2(0.5)); }
)");
    ASSERT_NE(spec.ShaderProgram, nullptr);
    EXPECT_EQ(Pipeline::Create(spec), nullptr);
    spec.Layout.Sets = { {}, { { 2, DescriptorType::UniformBuffer, ShaderStage::Fragment } } };
    EXPECT_EQ(Pipeline::Create(spec), nullptr);
    spec.Layout.Sets[1] = { { 2, DescriptorType::SampledTexture, ShaderStage::Vertex, 2 } };
    EXPECT_EQ(Pipeline::Create(spec), nullptr);
    spec.Layout.Sets[1] = { { 2, DescriptorType::SampledTexture, ShaderStage::Fragment, 1 } };
    EXPECT_EQ(Pipeline::Create(spec), nullptr);
    spec.Layout.Sets[1] = { { 2, DescriptorType::SampledTexture, ShaderStage::Fragment, 2 } };
    EXPECT_NE(Pipeline::Create(spec), nullptr);
}

TEST_F(CommandListTest, EqualBindingNumbersInDifferentSetsSelectIndependentUniforms)
{
    auto spec = SolidSpec();
    spec.Layout = {};
    const DescriptorSetLayout layout{ { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment } };
    spec.Layout.Sets = { layout, layout };
    spec.ShaderProgram = Shader::Create(s_SolidVertexSrc, R"(
#version 450 core
PIL_UNIFORM_BUFFER(0, 0) Scene { vec4 u_First; };
PIL_UNIFORM_BUFFER(1, 0) Material { vec4 u_Second; };
layout(location = 0) out vec4 o_Color;
void main() { o_Color = u_First + u_Second; }
)");
    auto pipeline = Pipeline::Create(spec);
    ASSERT_NE(pipeline, nullptr);

    const glm::vec4 red(1, 0, 0, 1), green(0, 1, 0, 0);
    auto colors = UniformBuffer::Create(512);
    colors->SetData(&red, sizeof(red));
    colors->SetData(&green, sizeof(green), 256);
    auto first = DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, colors, 0, 16) });
    auto second = DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, colors, 256, 16) });
    auto tooShort = DescriptorSet::Create(layout, { DescriptorWrite::Uniform(0, colors, 0, 4) });
    std::weak_ptr<UniformBuffer> retained = colors;

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    ASSERT_TRUE(m_Cmd->Begin());
    BeginClearedPass({ 0, 0, 1, 1 });
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    ASSERT_TRUE(m_Cmd->BindDescriptorSet(0, first));
    ASSERT_TRUE(m_Cmd->BindDescriptorSet(1, second));
    m_Cmd->SetScissor(0, 0, kSize / 2, kSize);
    m_Cmd->DrawIndexed(6);
    m_Cmd->ResetScissor();
    EXPECT_FALSE(m_Cmd->BindDescriptorSet(1, tooShort));
    m_Cmd->DrawIndexed(6); // Cannot fall back to the previous valid set.
    m_Cmd->BindPipeline(*pipeline);
    ASSERT_TRUE(m_Cmd->BindDescriptorSet(1, second));
    m_Cmd->DrawIndexed(6); // Pipeline rebinding invalidated set zero.
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    colors.reset();
    first.reset();
    second.reset();
    tooShort.reset();
    EXPECT_FALSE(retained.expired());
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
    EXPECT_TRUE(retained.expired());

    const Pixel left = ReadFramebufferPixel(*m_Target, kSize / 4, kSize / 2);
    EXPECT_EQ(left.R, 255);
    EXPECT_EQ(left.G, 255);
    EXPECT_EQ(left.B, 0);
    EXPECT_EQ(ReadFramebufferPixel(*m_Target, 3 * kSize / 4, kSize / 2).B, 255);
}

TEST_F(CommandListTest, SamplerArrayDoesNotAliasOtherBindingsOrSets)
{
    auto spec = SolidSpec();
    spec.Layout = {};
    const DescriptorBinding image{ 0, DescriptorType::SampledTexture, ShaderStage::Fragment };
    spec.Layout.Sets = { {
        { 0, DescriptorType::SampledTexture, ShaderStage::Fragment, 2 },
        { 1, DescriptorType::SampledTexture, ShaderStage::Fragment }
    }, { image } };
    spec.ShaderProgram = Shader::Create(s_SolidVertexSrc, R"(
#version 450 core
PIL_TEXTURE(0, 0) sampler2D u_Images[2];
PIL_TEXTURE(0, 1) sampler2D u_Other;
PIL_TEXTURE(1, 0) sampler2D u_Last;
layout(location = 0) out vec4 o_Color;
void main() {
    vec2 p = vec2(0.5);
    o_Color = vec4(texture(u_Images[1],p).r, texture(u_Other,p).g, texture(u_Last,p).b, 1);
}
)");
    auto pipeline = Pipeline::Create(spec);
    ASSERT_NE(pipeline, nullptr);
    auto pixel = [](uint32_t color) {
        auto texture = Texture2D::Create(1, 1);
        texture->SetData(&color, sizeof(color));
        return texture;
    };
    auto images = DescriptorSet::Create(spec.Layout.Sets[0], {
        DescriptorWrite::Sampled(0, pixel(0xff000000)),
        DescriptorWrite::Sampled(0, pixel(0xff0000ff), 1),
        DescriptorWrite::Sampled(1, pixel(0xff00ff00))
    });
    auto target = CreateTarget();
    auto attachment = DescriptorSet::Create(spec.Layout.Sets[1], { DescriptorWrite::ColorAttachment(0, target) });
    auto feedback = DescriptorSet::Create(spec.Layout.Sets[1], { DescriptorWrite::ColorAttachment(0, m_Target) });
    target->Resize(32, 32);

    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    ClearTarget(*target, { 0, 0, 1, 1 });
    ASSERT_TRUE(m_Cmd->Begin());
    BeginClearedPass({ 0, 0, 0, 1 });
    EXPECT_FALSE(m_Cmd->BindDescriptorSet(0, images));
    m_Cmd->BindPipeline(*pipeline);
    EXPECT_FALSE(m_Cmd->BindDescriptorSet(0, attachment));
    EXPECT_FALSE(m_Cmd->BindDescriptorSet(1, feedback));
    ASSERT_TRUE(m_Cmd->BindDescriptorSet(1, attachment));
    ASSERT_TRUE(m_Cmd->BindDescriptorSet(0, images));
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    m_Cmd->DrawIndexed(6);
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
    const Pixel result = ReadFramebufferPixel(*m_Target, 32, 32);
    EXPECT_EQ(result.R, 255);
    EXPECT_EQ(result.G, 255);
    EXPECT_EQ(result.B, 255);
}

TEST_F(CommandListTest, PushConstantsMustMatchCurrentPipelineAndDoNotSurviveRebind)
{
    auto pipeline = Pipeline::Create(SolidSpec());
    ASSERT_NE(pipeline, nullptr);
    ASSERT_EQ(Renderer::BeginFrame(FramePass(*m_Target)), FrameResult::Success);
    ASSERT_TRUE(m_Cmd->Begin());
    BeginClearedPass({ 0, 0, 1, 1 });
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->BindVertexBuffer(*m_Fullscreen);
    EXPECT_FALSE(m_Cmd->SetPushConstants(1.0f));
    EXPECT_TRUE(m_Cmd->SetPushConstants(SolidColorParams{ { 1, 0, 0, 1 } }));
    m_Cmd->SetScissor(0, 0, kSize / 2, kSize);
    m_Cmd->DrawIndexed(6);
    m_Cmd->ResetScissor();
    m_Cmd->BindPipeline(*pipeline);
    m_Cmd->DrawIndexed(6);
    m_Cmd->End();
    ASSERT_TRUE(Renderer::Submit(*m_Cmd));
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
    EXPECT_EQ(ReadFramebufferPixel(*m_Target, kSize / 4, kSize / 2).R, 255);
    EXPECT_EQ(ReadFramebufferPixel(*m_Target, 3 * kSize / 4, kSize / 2).B, 255);
}

TEST_F(RestoredStateTest, SpriteDescriptorsRetainTemporaryTexturesAndRestoreHostBindings)
{
    GLuint texture = 0, sampler = 0, buffer = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    glCreateSamplers(1, &sampler);
    glCreateBuffers(1, &buffer);
    glNamedBufferData(buffer, 512, nullptr, GL_DYNAMIC_DRAW);
    glBindBufferRange(GL_UNIFORM_BUFFER, 0, buffer, 256, 64);
    glBindSampler(17, sampler);
    glBindTextureUnit(17, texture);

    std::weak_ptr<Texture2D> retained;
    Renderer2D::BeginScene(m_Camera, *m_Target);
    {
        auto sprite = CreateSolidTexture({ PackRGBA(255, 0, 0) }, 1);
        retained = sprite;
        Renderer2D::DrawQuad(glm::vec3{ 0.0f }, glm::vec2{ 2.0f }, sprite);
    }
    EXPECT_FALSE(retained.expired());
    Renderer2D::EndScene();
    EXPECT_FALSE(retained.expired());
    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
    EXPECT_TRUE(retained.expired());

    GLint boundTexture = 0, boundSampler = 0, boundBuffer = 0;
    GLint64 offset = 0, size = 0;
    glGetIntegeri_v(GL_TEXTURE_BINDING_2D, 17, &boundTexture);
    glGetIntegeri_v(GL_SAMPLER_BINDING, 17, &boundSampler);
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &boundBuffer);
    glGetInteger64i_v(GL_UNIFORM_BUFFER_START, 0, &offset);
    glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE, 0, &size);
    EXPECT_EQ(boundTexture, texture);
    EXPECT_EQ(boundSampler, sampler);
    EXPECT_EQ(boundBuffer, buffer);
    EXPECT_EQ(offset, 256);
    EXPECT_EQ(size, 64);
    EXPECT_EQ(At(0, 0).R, 255);
    glDeleteTextures(1, &texture);
    glDeleteSamplers(1, &sampler);
    glDeleteBuffers(1, &buffer);
}
