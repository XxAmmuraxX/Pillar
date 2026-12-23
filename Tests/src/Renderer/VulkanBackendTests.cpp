#include <gtest/gtest.h>
#include "Pillar/Application.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Lighting2D.h"
#include "Pillar/Renderer/PostProcessing.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Platform/Vulkan/VulkanResources.h"
#include <imgui.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>

namespace {
    using namespace Pillar;

    WindowProps VulkanProps()
    {
        WindowProps props("Pillar Vulkan test", 160, 128, false);
        props.API = RendererAPI::Vulkan;
        return props;
    }

    class VulkanBackend : public ::testing::Test
    {
    protected:
        std::unique_ptr<Window> Host;

        void SetUp() override
        {
            VK::Device::ValidationErrors = 0;
            ASSERT_TRUE(GraphicsDevice::IsBackendBuilt(RendererAPI::Vulkan));
            Host = Window::Create(VulkanProps());
            ASSERT_TRUE(Host);
            ASSERT_TRUE(Renderer::Init(*Host));
        }

        void TearDown() override
        {
            Renderer::Shutdown();
            Host.reset();
            EXPECT_EQ(VK::Device::ValidationErrors.load(), 0u);
        }
    };

    using Pixel = std::array<uint8_t, 4>;

    // Copy an RGBA8 texel after frame completion. Coordinates use the engine's bottom-left origin.
    Pixel ReadPixel(Framebuffer& target, int x, int y)
    {
        auto& image = *static_cast<VK::Target&>(target).Color;
        auto& gpu = image.GPU;
        VK::Buffer readback(gpu, VK_BUFFER_USAGE_TRANSFER_DST_BIT, sizeof(Pixel));
        {
            auto cmd = gpu.UploadCommands();
            VK::Transition(cmd, image.Handle, VK_IMAGE_ASPECT_COLOR_BIT,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            VkBufferImageCopy copy{};
            copy.imageOffset = { x, y, 0 };
            copy.imageExtent = { 1, 1, 1 };
            copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            vkCmdCopyImageToBuffer(cmd, image.Handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.Handle, 1, &copy);
            VK::Transition(cmd, image.Handle, VK_IMAGE_ASPECT_COLOR_BIT,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        gpu.WaitIdle();
        Pixel pixel;
        readback.Read(pixel.data(), sizeof(Pixel));
        return pixel;
    }

    TEST(VulkanDepthFormats, UsesTheMostPreciseFormatEachGpuOffers)
    {
        auto choose = [](std::initializer_list<VkFormat> offered) {
            return VK::ChooseDepthFormats([offered](VkFormat format) {
                return std::find(offered.begin(), offered.end(), format) != offered.end();
            });
        };
        const auto all = choose({ VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32,
                                  VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT });
        EXPECT_EQ(all.Depth, VK_FORMAT_D32_SFLOAT);
        EXPECT_EQ(all.DepthStencil, VK_FORMAT_D32_SFLOAT_S8_UINT);

        // AMD on Windows has no 24-bit formats.
        const auto amd = choose({ VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT });
        EXPECT_EQ(amd.Depth, VK_FORMAT_D32_SFLOAT);
        EXPECT_EQ(amd.DepthStencil, VK_FORMAT_D32_SFLOAT_S8_UINT);

        const auto fixed = choose({ VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D24_UNORM_S8_UINT });
        EXPECT_EQ(fixed.Depth, VK_FORMAT_X8_D24_UNORM_PACK32);
        EXPECT_EQ(fixed.DepthStencil, VK_FORMAT_D24_UNORM_S8_UINT);

        EXPECT_EQ(choose({}).DepthStencil, VK_FORMAT_UNDEFINED);
    }

    TEST_F(VulkanBackend, AllocatorPoolsSmallResourcesAndReclaimsUploadPages)
    {
        auto& gpu = static_cast<VK::Device&>(*Renderer::GetDevice());
        gpu.WaitIdle();
        auto baseline = gpu.GetMemoryStats();
        {
            std::vector<std::shared_ptr<Texture2D>> textures;
            std::vector<std::shared_ptr<UniformBuffer>> buffers;
            constexpr uint32_t count = 64;
            for (uint32_t i = 0; i < count; ++i)
            {
                auto& image = textures.emplace_back(Texture2D::Create(1, 1));
                image->SetData(&i, sizeof(i));
                buffers.push_back(UniformBuffer::Create(256));
            }
            auto queued = gpu.GetMemoryStats();
            // The tiny copies share one staging page and the allocator packs many
            // live resources into fewer physical memory blocks.
            EXPECT_EQ(queued.Allocations, baseline.Allocations + count * 2 + 1);
            EXPECT_LT(queued.Blocks, baseline.Blocks + count);
        }
        // Even resources dropped before submission remain valid for the queued copies.
        EXPECT_GT(gpu.GetMemoryStats().Allocations, baseline.Allocations);
        gpu.WaitIdle();
        EXPECT_EQ(gpu.GetMemoryStats().Allocations, baseline.Allocations);
    }

    TEST_F(VulkanBackend, ReusesOnlyCompletedFrameSlotsAndPreservesEarlierTextureUploads)
    {
        auto& gpu = static_cast<VK::Device&>(*Renderer::GetDevice());
        auto completed = std::make_shared<uint32_t>(0);
        auto texture = Texture2D::Create(1, 1);
        constexpr uint32_t count = VK::FramesInFlight * 3;
        std::array<std::shared_ptr<Framebuffer>, count> targets;
        for (auto& target : targets)
            target = Framebuffer::Create({ 16, 16 });

        const OrthographicCamera camera(-1, 1, -1, 1);
        for (uint32_t i = 0; i < count; ++i)
        {
            Pixel source{ static_cast<uint8_t>(i + 1), 128, 64, 255 };
            texture->SetData(source.data(), sizeof(source));
            source.fill(0); // Client memory is reusable immediately.
            ASSERT_EQ(Renderer::BeginFrame({ targets[i].get(), true }), FrameResult::Success);
            EXPECT_EQ(gpu.FrameIndex(), i % VK::FramesInFlight);
            EXPECT_EQ(*completed, i < VK::FramesInFlight ? 0u : i - VK::FramesInFlight + 1);
            Renderer2D::BeginScene(camera);
            Renderer2D::DrawQuad(glm::vec2(i % 2 ? 0.5f : -0.5f, 0), { 1, 2 }, glm::vec4(1), texture);
            Renderer2D::EndScene();
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
            gpu.Retire([completed] { ++*completed; });
        }
        texture.reset();
        EXPECT_EQ(*completed, count - VK::FramesInFlight);
        gpu.WaitIdle();
        EXPECT_EQ(*completed, count);
        for (uint32_t i = 0; i < count; ++i)
        {
            EXPECT_EQ(ReadPixel(*targets[i], i % 2 ? 12 : 4, 8),
                      (Pixel{ static_cast<uint8_t>(i + 1), 128, 64, 255 }));
            EXPECT_EQ(ReadPixel(*targets[i], i % 2 ? 4 : 12, 8), (Pixel{ 0, 0, 0, 255 }));
        }
    }

    TEST_F(VulkanBackend, UploadSurvivesAbortedFrameAndRebindingPreservesPreviousDraw)
    {
        auto target = Framebuffer::Create({ 16, 16 });
        auto texture = Texture2D::Create(1, 1);
        const Pixel red{ 255, 0, 0, 255 }, green{ 0, 255, 0, 255 };
        ASSERT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
        texture->SetData(red.data(), sizeof(red));
        auto abandoned = CommandList::Create();
        ASSERT_TRUE(abandoned->Begin());
        abandoned->End();
        EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);

        const OrthographicCamera camera(-1, 1, -1, 1);
        ASSERT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
        Renderer2D::BeginScene(camera);
        Renderer2D::DrawQuad(glm::vec2(-0.5f, 0), { 1, 2 }, glm::vec4(1), texture);
        Renderer2D::EndScene();
        texture->SetData(green.data(), sizeof(green));
        Renderer2D::BeginScene(camera);
        Renderer2D::DrawQuad(glm::vec2(0.5f, 0), { 1, 2 }, glm::vec4(1), texture);
        Renderer2D::EndScene();
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        EXPECT_EQ(ReadPixel(*target, 4, 8), red);
        EXPECT_EQ(ReadPixel(*target, 12, 8), green);
    }

    TEST_F(VulkanBackend, UniformRangesAndVertexDataRotateWithoutIntermediateReadback)
    {
        const DescriptorSetLayout set{ { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment } };
        PipelineSpecification spec;
        spec.Layout.Sets = { set };
        spec.VertexLayout = { { ShaderDataType::Float2, "position" } };
        spec.ShaderProgram = Shader::Create(R"(#version 450
            layout(location=0) in vec2 position;
            void main() { gl_Position = vec4(position, 0, 1); })",
            R"(#version 450
            PIL_UNIFORM_BUFFER(0,0) Params { vec4 color; };
            layout(location=0) out vec4 result;
            void main() { result = color; })");
        auto pipeline = Pipeline::Create(spec);
        ASSERT_TRUE(pipeline);
        constexpr uint32_t offset = UniformBuffer::OffsetAlignment;
        auto params = UniformBuffer::Create(offset + 16);
        auto colors = DescriptorSet::Create(set, { DescriptorWrite::Uniform(0, params, offset, 16) });
        auto vertices = VertexBuffer::Create(6 * sizeof(float));
        std::array<std::shared_ptr<Framebuffer>, 4> targets;
        const Pixel expected[] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 255, 255, 0, 255 } };
        for (uint32_t i = 0; i < targets.size(); ++i)
        {
            targets[i] = Framebuffer::Create({ 16, 16 });
            ASSERT_EQ(Renderer::BeginFrame({ targets[i].get(), true }), FrameResult::Success);
            glm::vec4 color(expected[i][0], expected[i][1], expected[i][2], expected[i][3]);
            color /= 255.0f;
            params->SetData(&color, sizeof(color), offset);
            float sign = i % 2 ? -1.0f : 1.0f;
            const float triangle[] = { -sign, -1, 0, -1, -sign, 1 };
            vertices->SetData(triangle, sizeof(triangle));
            auto cmd = CommandList::Create();
            ASSERT_TRUE(cmd->Begin());
            cmd->BeginRenderPass({});
            cmd->BindPipeline(*pipeline);
            ASSERT_TRUE(cmd->BindDescriptorSet(0, colors));
            cmd->BindVertexBuffer(*vertices);
            cmd->Draw(3);
            cmd->End();
            ASSERT_TRUE(Renderer::Submit(*cmd));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }
        vertices.reset();
        colors.reset();
        params.reset();
        for (uint32_t i = 0; i < targets.size(); ++i)
            EXPECT_EQ(ReadPixel(*targets[i], i % 2 ? 14 : 1, 2), expected[i]);
    }

    TEST_F(VulkanBackend, PresentsResizesAndRecoversAfterAbandonedSubmission)
    {
        auto* native = static_cast<GLFWwindow*>(Host->GetNativeWindow());
        EXPECT_EQ(glfwGetWindowAttrib(native, GLFW_CLIENT_API), GLFW_NO_API);
        EXPECT_EQ(Renderer::GetDevice()->GetAPI(), RendererAPI::Vulkan);
        ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
        auto commands = CommandList::Create();
        ASSERT_TRUE(commands->Begin());
        commands->End();
        EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);

        for (int i = 0; i < 3; ++i)
        {
            Host->SetVSync(i == 1);
            glfwSetWindowSize(native, 180 + i * 20, 140);
            Host->PollEvents();
            ASSERT_EQ(Renderer::BeginFrame({ nullptr, true }), FrameResult::Success);
            EXPECT_EQ(Renderer::GetDevice()->GetSwapchain().GetExtent().Width, Host->GetFramebufferSize().Width);
            Renderer2D::BeginScene(OrthographicCamera(-1, 1, -1, 1));
            Renderer2D::DrawQuad(glm::vec2(0), glm::vec2(1), glm::vec4(1));
            Renderer2D::EndScene();
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }
    }

    TEST_F(VulkanBackend, TexturedBatchesPreserveBottomLeftOriginAndEarlierDraws)
    {
        auto target = Framebuffer::Create({ 32, 32 });
        auto texture = Texture2D::Create(1, 2);
        Pixel pixels[] = { { 255, 0, 0, 255 }, { 0, 0, 255, 255 } };
        texture->SetData(pixels, sizeof(pixels));
        OrthographicCamera camera(-1, 1, -1, 1);
        ASSERT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
        Renderer2D::BeginScene(camera);
        Renderer2D::DrawQuad(glm::vec2(-0.5f, 0), { 1, 2 }, glm::vec4(1), texture);
        Renderer2D::EndScene();
        texture.reset();
        Renderer2D::BeginScene(camera);
        Renderer2D::DrawQuad(glm::vec2(0.5f, 0), { 1, 2 }, { 0, 1, 0, 1 });
        Renderer2D::EndScene();
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        EXPECT_EQ(ReadPixel(*target, 8, 8), pixels[0]);
        EXPECT_EQ(ReadPixel(*target, 8, 24), pixels[1]);
        EXPECT_EQ(ReadPixel(*target, 24, 24), (Pixel{ 0, 255, 0, 255 }));
    }

    TEST_F(VulkanBackend, OverlappingQuadsKeepSubmissionOrderInOneDraw)
    {
        auto red = Texture2D::Create(1, 1), green = Texture2D::Create(1, 1);
        Pixel redTexel{ 255, 0, 0, 255 }, greenTexel{ 0, 255, 0, 255 };
        red->SetData(redTexel.data(), sizeof(redTexel));
        green->SetData(greenTexel.data(), sizeof(greenTexel));

        auto target = Framebuffer::Create({ 64, 64 });
        ASSERT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
        Renderer2D::BeginScene(OrthographicCamera(-4, 4, -4, 4));
        Renderer2D::DrawQuad(glm::vec3(0, 0, 0), glm::vec2(4, 4), red);
        Renderer2D::DrawQuad(glm::vec3(1, 0, 0), glm::vec2(4, 4), green);
        Renderer2D::DrawQuad(glm::vec3(2, 0, 0), glm::vec2(2, 4), red);
        Renderer2D::EndScene();
        const auto drawCalls = Renderer2D::GetDrawCallCount();
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);

        EXPECT_EQ(ReadPixel(*target, 32, 32), greenTexel);
        EXPECT_EQ(ReadPixel(*target, 48, 32), redTexel);
        EXPECT_EQ(drawCalls, 1u);
    }

    TEST_F(VulkanBackend, IndexedDrawHonorsDepthCullingAndScissoredStencilClear)
    {
        PipelineSpecification spec;
        spec.VertexLayout = { { ShaderDataType::Float3, "position" } };
        spec.DepthTest = spec.DepthWrite = true;
        spec.Cull = CullMode::Back;
        spec.Stencil.Enabled = true;
        spec.Stencil.Compare = CompareOp::Equal;
        spec.Layout.PushConstants = { 16, ShaderStage::Fragment };
        spec.ShaderProgram = Shader::Create(R"(#version 450
            layout(location=0) in vec3 position;
            void main() { gl_Position = vec4(position,1); })",
            R"(#version 450
            layout(location=0) out vec4 result;
            PIL_PUSH_CONSTANTS Params { vec4 color; };
            void main() { result = color; })");
        auto pipeline = Pipeline::Create(spec);
        ASSERT_TRUE(pipeline);
        // The red triangle is nearer (greater depth), so the green one behind it stays hidden.
        const float xyz[] = { -1,-1,0.8f, 3,-1,0.8f, -1,3,0.8f, -1,-1,0.2f, 3,-1,0.2f, -1,3,0.2f };
        const uint32_t indices[] = { 0, 1, 2 };
        auto vb = VertexBuffer::Create(xyz, sizeof(xyz));
        auto ib = IndexBuffer::Create(indices, 3);
        auto target = Framebuffer::Create({ 32, 32 });
        RenderPassInfo pass{ target.get(), true };
        pass.ClearDepth = pass.ClearStencil = true;
        ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
        auto cmd = CommandList::Create();
        ASSERT_TRUE(cmd->Begin());
        cmd->BeginRenderPass({});
        cmd->BindPipeline(*pipeline);
        cmd->SetScissor(-2, -2, 34, 18);
        cmd->ClearStencil(1);
        cmd->ResetScissor();
        cmd->SetStencilReference(1);
        cmd->BindVertexBuffer(*vb);
        cmd->BindIndexBuffer(*ib);
        ASSERT_TRUE(cmd->SetPushConstants(glm::vec4(1, 0, 0, 1)));
        cmd->DrawIndexed(3);
        ASSERT_TRUE(cmd->SetPushConstants(glm::vec4(0, 1, 0, 1)));
        cmd->DrawIndexed(3, 0, 3);
        cmd->End();
        ASSERT_TRUE(Renderer::Submit(*cmd));
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        EXPECT_EQ(ReadPixel(*target, 16, 8), (Pixel{ 255, 0, 0, 255 }));
        EXPECT_EQ(ReadPixel(*target, 16, 24), (Pixel{ 0, 0, 0, 255 }));
    }

    TEST_F(VulkanBackend, RejectsInvalidShaderAndIncompatibleDescriptorLayout)
    {
        EXPECT_FALSE(Shader::Create("#version 450\ninvalid", "#version 450\nvoid main(){}"));
        PipelineSpecification spec;
        spec.ShaderProgram = Shader::Create(R"(#version 450
            void main(){gl_Position=vec4(0,0,0,1);})",
            R"(#version 450
            PIL_TEXTURE(0,1) sampler2D tex;
            layout(location=0) out vec4 result;
            void main(){result=texture(tex,vec2(0.5));})");
        ASSERT_TRUE(spec.ShaderProgram);
        spec.Layout.Sets = { { { 1, DescriptorType::UniformBuffer, ShaderStage::Fragment } } };
        EXPECT_FALSE(Pipeline::Create(spec));
        spec.Layout.Sets = { { { 1, DescriptorType::SampledTexture, ShaderStage::Fragment } } };
        EXPECT_TRUE(Pipeline::Create(spec));
        spec.Layout.Sets = { { { 1, DescriptorType::SampledTexture, ShaderStage::Fragment, UINT32_MAX } } };
        EXPECT_FALSE(Pipeline::Create(spec));
    }

    TEST_F(VulkanBackend, DescriptorSetsUseIndependentUniformRangesAndKeepSubmittedResourcesAlive)
    {
        const DescriptorSetLayout set{ { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment } };
        PipelineSpecification spec;
        spec.Layout.Sets = { set, set };
        spec.ShaderProgram = Shader::Create(R"(#version 450
            void main() {
                vec2 positions[3] = vec2[](vec2(-1,-1), vec2(3,-1), vec2(-1,3));
                gl_Position = vec4(positions[gl_VertexIndex], 0, 1);
            })", R"(#version 450
            PIL_UNIFORM_BUFFER(0,0) First { vec4 red; };
            PIL_UNIFORM_BUFFER(1,0) Second { vec4 green; };
            layout(location=0) out vec4 result;
            void main() { result = red + green; })");
        auto pipeline = Pipeline::Create(spec);
        ASSERT_TRUE(pipeline);
        auto target = Framebuffer::Create({ 16, 16 });
        ASSERT_EQ(Renderer::BeginFrame({ target.get(), true }), FrameResult::Success);
        {
            constexpr uint32_t offset = UniformBuffer::OffsetAlignment;
            auto data = UniformBuffer::Create(offset + 16);
            const glm::vec4 red(1, 0, 0, 1), green(0, 1, 0, 0);
            data->SetData(&red, 16, 0);
            data->SetData(&green, 16, offset);
            auto commands = CommandList::Create();
            ASSERT_TRUE(commands->Begin());
            commands->BeginRenderPass({});
            commands->BindPipeline(*pipeline);
            EXPECT_FALSE(commands->BindDescriptorSet(0,
                DescriptorSet::Create(set, { DescriptorWrite::Uniform(0, data, 0, 4) })));
            ASSERT_TRUE(commands->BindDescriptorSet(0,
                DescriptorSet::Create(set, { DescriptorWrite::Uniform(0, data, 0, 16) })));
            ASSERT_TRUE(commands->BindDescriptorSet(1,
                DescriptorSet::Create(set, { DescriptorWrite::Uniform(0, data, offset, 16) })));
            commands->Draw(3);
            commands->End();
            ASSERT_TRUE(Renderer::Submit(*commands));
        }
        pipeline.reset();
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        EXPECT_EQ(ReadPixel(*target, 8, 8), (Pixel{ 255, 255, 0, 255 }));
    }

    TEST_F(VulkanBackend, LightingAndPostProcessingSampleResizedTargets)
    {
        auto input = Framebuffer::Create({ 32, 32 });
        auto output = Framebuffer::Create({ 32, 32 });
        PostProcessStack effects;
        effects.Init(32, 32);
        effects.AddEffect(std::make_shared<GrayscaleEffect>());
        for (uint32_t size : { 32u, 48u })
        {
            input->Resize(size, size);
            output->Resize(size, size);
            ASSERT_EQ(Renderer::BeginFrame({ output.get(), true }), FrameResult::Success);
            Lighting2D::BeginScene(OrthographicCamera(-1, 1, -1, 1), input);
            Renderer2D::DrawQuad(glm::vec2(0), glm::vec2(2), glm::vec4(1, 0, 0, 1));
            Light2DSubmit light;
            light.Radius = 0.75f;
            Lighting2D::SubmitLight(light);
            Lighting2D::EndScene();
            effects.Process(input);
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
            auto center = ReadPixel(*output, size / 2, size / 2);
            EXPECT_EQ(center[0], center[1]);
            EXPECT_EQ(center[1], center[2]);
            EXPECT_GT(center[0], ReadPixel(*output, 1, 1)[0]);
        }
        effects.Shutdown();
    }

    TEST(VulkanApplication, SubmitsImGuiWithTextureAndFramebuffer)
    {
        struct Overlay final : Layer
        {
            int Frames = 0;
            std::shared_ptr<Texture2D> Texture = Texture2D::Create(1, 1);
            std::shared_ptr<Framebuffer> Target = Framebuffer::Create({ 32, 32 });

            void OnUpdate(float) override
            {
                Target->Resize(32 + Frames * 4, 32);
                if (++Frames == 6)
                    Application::Get().Close();
                const glm::vec4 clear(1);
                Renderer2D::BeginScene(OrthographicCamera(-1, 1, -1, 1), *Target, &clear);
                Renderer2D::EndScene();
            }

            void OnImGuiRender() override
            {
                auto id = Texture->GetImGuiTextureID();
                auto target = Target->GetColorAttachmentImGuiTextureID();
                EXPECT_NE(id, 0u);
                EXPECT_NE(target, 0u);
                EXPECT_EQ(id, Texture->GetImGuiTextureID());
                ImGui::GetForegroundDrawList()->AddImage(id, { 0, 0 }, { 32, 32 });
                ImGui::GetForegroundDrawList()->AddImage(target, { 32, 0 }, { 64, 32 });
            }
        };
        VK::Device::ValidationErrors = 0;
        {
            Application app(VulkanProps());
            app.GetImGuiLayer()->SetViewportsEnabled(true);
            auto* layer = new Overlay();
            app.PushLayer(layer);
            app.Run();
            EXPECT_EQ(layer->Frames, 6);
        }
        EXPECT_EQ(VK::Device::ValidationErrors.load(), 0u);
    }
}
