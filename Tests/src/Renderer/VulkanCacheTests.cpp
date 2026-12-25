// What the Vulkan backend prepares or remembers instead of doing it again: engine shaders compiled
// during the build, compiled pipelines on disk and descriptor sets in memory.

#include "BackendFixture.h"
#include "CubeScene.h"
#include "../Motions/BendingBar.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EngineShaders.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/PostProcessing.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Platform/Environment.h"
#include "Platform/Vulkan/VulkanShaderCompiler.h"

#include <glm/gtc/constants.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <process.h>

using namespace Pillar;
using namespace BackendTests;
using VK::PipelineCache;

namespace {

    namespace fs = std::filesystem;

    // No test may write to the user's own cache.
    const bool s_Redirected = [] {
        if (ReadEnvironmentVariable("PILLAR_CACHE_DIR").empty())
            _putenv_s("PILLAR_CACHE_DIR", (fs::temp_directory_path() / "PillarTests" / "cache").string().c_str());
        return true;
    }();

    std::vector<uint8_t> ReadAll(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(file), {} };
    }

    void WriteAll(const fs::path& path, const std::vector<uint8_t>& bytes)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }

    VK::Device& Gpu() { return static_cast<VK::Device&>(*Renderer::GetDevice()); }

    std::shared_ptr<Texture2D> SolidTexture(const Color& color)
    {
        auto texture = Texture2D::Create(1, 1);
        texture->SetData(color.data(), sizeof(color));
        return texture;
    }

    // One frame into the target with a clear at the start.
    void RenderFrame(Framebuffer& target, const std::function<void()>& draw)
    {
        RenderPassInfo pass;
        pass.Target = &target;
        pass.ClearColor = pass.ClearDepth = true;
        ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
        draw();
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
    }

    // A square of the given texture over the whole target, in a batch of its own.
    void DrawFullSize(const std::shared_ptr<Texture2D>& texture)
    {
        Renderer2D::BeginScene(OrthographicCamera(-1, 1, -1, 1));
        Renderer2D::DrawQuad(glm::vec2(0.0f), glm::vec2(2.0f), glm::vec4(1.0f), texture);
        Renderer2D::EndScene();
    }

    // Points the cache at an empty folder and removes it afterwards.
    class PipelineCacheTest : public ::testing::Test
    {
    protected:
        fs::path Folder = fs::temp_directory_path() / "PillarTests" / ("cache-" + std::to_string(_getpid()));
        std::string Previous = ReadEnvironmentVariable("PILLAR_CACHE_DIR");
        VkPhysicalDeviceProperties Properties{};
        fs::path File;

        void SetUp() override
        {
            fs::remove_all(Folder);
            UseFolder(Folder);
        }

        void TearDown() override
        {
            UseFolder(Previous);
            std::error_code ignored;
            fs::remove_all(Folder, ignored);
        }

        static void UseFolder(const fs::path& folder) { _putenv_s("PILLAR_CACHE_DIR", folder.string().c_str()); }

        // Starts the renderer, draws a cube and shuts down. Returns how much was loaded from disk.
        size_t Run()
        {
            VK::Device::ValidationErrors = 0;
            WindowProps props("Pillar cache test", 160, 128, false);
            props.API = RendererAPI::Vulkan;
            auto host = Window::Create(props);
            EXPECT_TRUE(host && Renderer::Init(*host));
            vkGetPhysicalDeviceProperties(Gpu().Physical, &Properties);
            File = PipelineCache::FilePath(Properties);
            const size_t loaded = Gpu().Pipelines.GetLoadedBytes();
            {
                CubeScene scene;
                EXPECT_TRUE(scene.Init());
                auto target = Framebuffer::Create({ 64, 64 });
                RenderFrame(*target, [&] {
                    PerspectiveCamera camera(glm::half_pi<float>(), 1.0f);
                    camera.LookAt({ 0, 0, 2 }, { 0, 0, 0 });
                    auto commands = CommandList::Create();
                    commands->Begin();
                    commands->BeginRenderPass({});
                    scene.Draw(*commands, 0, camera, { {} }, { { 0, 0, 1 }, 0.25f });
                    commands->End();
                    Renderer::Submit(*commands);
                });
                EXPECT_EQ(ReadPixel(*target, 28, 28), CubeScene::MaterialColors[0][0]);
            }
            Renderer::Shutdown();
            host.reset();
            EXPECT_EQ(VK::Device::ValidationErrors.load(), 0u);
            return loaded;
        }
    };

    TEST_F(PipelineCacheTest, TheNextRunLoadsWhatTheFirstSaved)
    {
        EXPECT_EQ(Run(), 0u) << "there is no file yet";
        ASSERT_TRUE(fs::exists(File));
        EXPECT_EQ(File.parent_path(), Folder);
        const auto saved = PipelineCache::Unwrap(ReadAll(File), Properties);
        ASSERT_FALSE(saved.empty());

        EXPECT_EQ(Run(), saved.size());
        // The same pipelines again add nothing.
        EXPECT_EQ(PipelineCache::Unwrap(ReadAll(File), Properties).size(), saved.size());
        // No temporary files stay behind.
        EXPECT_EQ(std::distance(fs::directory_iterator(Folder), fs::directory_iterator()), 1);
    }

    TEST_F(PipelineCacheTest, UnusableFilesAreIgnoredAndReplaced)
    {
        Run();
        const auto good = ReadAll(File);
        const auto data = PipelineCache::Unwrap(good, Properties);
        ASSERT_FALSE(data.empty());

        auto cut = good;
        cut.resize(good.size() / 2);
        auto changed = good;
        changed[good.size() - 5] ^= 1;
        // Intact, but written by another GPU: only the driver's own header tells.
        auto foreign = data;
        reinterpret_cast<VkPipelineCacheHeaderVersionOne*>(foreign.data())->deviceID ^= 1;

        for (const auto& bytes : { std::vector<uint8_t>{}, cut, changed, PipelineCache::Wrap(foreign) })
        {
            SCOPED_TRACE(bytes.size());
            WriteAll(File, bytes);
            EXPECT_EQ(Run(), 0u);
            EXPECT_FALSE(PipelineCache::Unwrap(ReadAll(File), Properties).empty());
        }
    }

    TEST_F(PipelineCacheTest, WorksWithoutAPlaceToSave)
    {
        // A file where the folder should be.
        fs::create_directories(Folder);
        WriteAll(Folder / "taken", { 1 });
        UseFolder(Folder / "taken");
        EXPECT_EQ(Run(), 0u);
        EXPECT_EQ(ReadAll(Folder / "taken").size(), 1u);
    }

    TEST(PipelineCacheFile, OnlyIntactDataForThisGpuAndDriverIsAccepted)
    {
        VkPhysicalDeviceProperties gpu{};
        gpu.vendorID = 0x10de;
        gpu.deviceID = 0x28a1;
        gpu.pipelineCacheUUID[3] = 7;
        VkPipelineCacheHeaderVersionOne header{ sizeof(header), VK_PIPELINE_CACHE_HEADER_VERSION_ONE, gpu.vendorID, gpu.deviceID, {} };
        header.pipelineCacheUUID[3] = 7;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&header);
        std::vector<uint8_t> data(bytes, bytes + sizeof(header));
        data.insert(data.end(), { 1, 2, 3, 4, 5 });

        const auto file = PipelineCache::Wrap(data);
        EXPECT_EQ(PipelineCache::Unwrap(file, gpu), data);

        for (size_t length = 0; length < file.size(); ++length)
            EXPECT_TRUE(PipelineCache::Unwrap({ file.begin(), file.begin() + length }, gpu).empty()) << length;
        for (size_t at = 0; at < file.size(); ++at)
        {
            auto changed = file;
            changed[at] ^= 0x10;
            EXPECT_TRUE(PipelineCache::Unwrap(changed, gpu).empty()) << at;
        }
        auto longer = file;
        longer.push_back(0);
        EXPECT_TRUE(PipelineCache::Unwrap(longer, gpu).empty());

        for (int difference = 0; difference < 3; ++difference)
        {
            auto other = gpu;
            (difference == 0 ? other.vendorID : other.deviceID) += difference < 2;
            other.pipelineCacheUUID[0] += difference == 2; // What a driver update changes.
            EXPECT_TRUE(PipelineCache::Unwrap(file, other).empty()) << difference;
        }
    }

    class EngineShaderTest : public BackendTest {};

    TEST_P(EngineShaderTest, EveryListedShaderWasCompiledDuringTheBuild)
    {
        for (const auto& [name, stage, source] : EngineShaders)
        {
            const std::string prepared = VK::PrepareShader(source);
            const auto* shader = VK::FindPrecompiledShader(VK::ShaderKey(prepared, stage));
            ASSERT_TRUE(shader) << name;
            std::string error;
            EXPECT_EQ(std::vector<uint32_t>(shader->Code, shader->Code + shader->WordCount),
                      VK::CompileShader(prepared, stage, error)) << name << " " << error;
        }
    }

    // Create everything in the engine that has shaders here.
    TEST_P(EngineShaderTest, EngineCompilesNothingAtRunTime)
    {
        GrayscaleEffect().Init();
        GrainGradientEffect().Init();
        InkLinesEffect().Init();
        StippleEffect().Init();
        ThresholdEffect().Init();
        VignetteEffect().Init();
        ChromaticAberrationEffect().Init();
        EXPECT_EQ(Gpu().ShadersCompiled, 0u) << "list the new shader in EngineShaders.h";
    }

    // Every kind of surface, stiff and with bones, and with and without lamps that cast shadows.
    TEST_P(EngineShaderTest, MeshesCompileNothingAtRunTime)
    {
        std::vector<std::shared_ptr<Material>> looks;
        for (const MaterialSurface surface : { MaterialSurface::Solid, MaterialSurface::Cutout, MaterialSurface::SeeThrough })
            for (const float translucency : { 0.0f, 0.5f })
            {
                MaterialData data;
                data.Surface = surface;
                data.SolidDepth = true; // Then see-through ones are drawn once more, only into the depth.
                data.Translucency = translucency;
                looks.push_back(Material::Create(data));
            }
        const auto bar = Mesh::Create(MotionTests::PackBar(MotionTests::MakeBar()));
        const std::vector<Renderer3D::Transform> bones(2, Renderer3D::Transform(1.0f));
        const SceneView view{ glm::translate(glm::mat4(1.0f), { 0, 0, -10 }), OrthographicProjection(-3, 3, -3, 3, 0, 20) };
        auto commands = CommandList::Create();
        ASSERT_EQ(Renderer::BeginFrame({}), FrameResult::Success);
        commands->Begin();
        for (const bool shadows : { false, true })
        {
            Renderer3D::BeginScene(view);
            SceneLamp torch;
            torch.Position = { 0, 0, 5 };
            torch.OuterAngle = 0.5f;
            torch.CastsShadows = shadows;
            Renderer3D::AddLamp(torch);
            for (const auto& look : looks)
            {
                Renderer3D::DrawMesh(*bar, 0, *look, glm::mat4(1.0f));
                Renderer3D::DrawMesh(*bar, 0, *look, bones);
            }
            Renderer3D::EndScene(*commands, { 64, 64 });
            EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 16u);
            EXPECT_EQ(Renderer3D::GetStats().LampShadows, uint32_t(shadows));
        }
        commands->End();
        Renderer::Submit(*commands);
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        EXPECT_EQ(Gpu().ShadersCompiled, 0u) << "list the new shader in EngineShaders.h";
    }

    TEST_P(EngineShaderTest, OtherShadersAreCompiledAtRunTime)
    {
        EXPECT_TRUE(Shader::Create(std::string(EmbeddedShaders::FullscreenVertex) + "// edited", EmbeddedShaders::GrayscaleFragment));
        EXPECT_EQ(Gpu().ShadersCompiled, 1u);
        EXPECT_FALSE(Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::FullscreenVertex)) << "wrong stage";
        EXPECT_EQ(Gpu().ShadersCompiled, 2u);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, EngineShaderTest, ::testing::Values(RendererAPI::Vulkan), BackendName);

    class DescriptorCacheTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ 16, 16 });
        }

        void TearDown() override
        {
            Target.reset();
            BackendTest::TearDown();
        }
    };

    TEST_P(DescriptorCacheTest, RepeatedContentsFillNoNewSets)
    {
        CubeScene scene;
        ASSERT_TRUE(scene.Init());
        auto texture = SolidTexture({ 200, 100, 50, 255 });
        const auto frame = [&] {
            RenderFrame(*Target, [&] {
                // Uniform ranges move with the frame slot, and the batch builds a new DescriptorSet every time.
                auto commands = CommandList::Create();
                commands->Begin();
                commands->BeginRenderPass({});
                scene.Draw(*commands, 0, PerspectiveCamera(glm::half_pi<float>(), 1.0f), { {}, { glm::mat4(1.0f), 1 } });
                commands->End();
                Renderer::Submit(*commands);
                DrawFullSize(texture);
            });
        };
        for (uint32_t i = 0; i < VK::FramesInFlight; ++i)
            frame();
        const auto filled = Gpu().Descriptors.FillCount;
        for (int i = 0; i < 20; ++i)
            frame();
        EXPECT_EQ(Gpu().Descriptors.FillCount, filled);
        EXPECT_EQ(ReadPixel(*Target, 8, 8), (Color{ 200, 100, 50, 255 }));
    }

    TEST_P(DescriptorCacheTest, NewTexturesNeverShowDestroyedOnes)
    {
        const auto before = Gpu().Descriptors.SetCount;
        for (int i = 0; i < 60; ++i)
        {
            const Color color{ static_cast<uint8_t>(i * 4), static_cast<uint8_t>(255 - i * 3), 17, 255 };
            RenderFrame(*Target, [&] { DrawFullSize(SolidTexture(color)); });
            // Reading waits for the GPU, so the texture is gone and Vulkan can hand out its handles
            // again. It never does with the validation layer on, so run this without it too.
            ASSERT_EQ(ReadPixel(*Target, 8, 8), color) << i;
        }
        // Sets of destroyed textures are refilled instead of piling up.
        EXPECT_LE(Gpu().Descriptors.SetCount - before, 10u);
    }

    TEST_P(DescriptorCacheTest, NewPixelsInABoundTextureAreShown)
    {
        // Replacing pixels after a draw in the same frame moves the texture to a new image.
        auto texture = SolidTexture({ 255, 0, 0, 255 });
        auto second = Framebuffer::Create({ 16, 16 });
        RenderFrame(*Target, [&] {
            DrawFullSize(texture);
            const Color green{ 0, 255, 0, 255 };
            texture->SetData(green.data(), sizeof(green));
            Renderer2D::BeginScene(OrthographicCamera(-1, 1, -1, 1), *second);
            Renderer2D::DrawQuad(glm::vec2(0.0f), glm::vec2(2.0f), glm::vec4(1.0f), texture);
            Renderer2D::EndScene();
        });
        EXPECT_EQ(ReadPixel(*Target, 8, 8), (Color{ 255, 0, 0, 255 }));
        EXPECT_EQ(ReadPixel(*second, 8, 8), (Color{ 0, 255, 0, 255 }));
    }

    TEST_P(DescriptorCacheTest, OneFrameCanUseMoreSetsThanAPoolHolds)
    {
        std::vector<std::shared_ptr<Texture2D>> textures;
        for (int i = 0; i < 300; ++i)
            textures.push_back(SolidTexture({ static_cast<uint8_t>(i), static_cast<uint8_t>(i / 256), 0, 255 }));
        const auto frame = [&] {
            RenderFrame(*Target, [&] {
                for (const auto& texture : textures)
                    DrawFullSize(texture);
            });
        };
        frame();
        EXPECT_EQ(ReadPixel(*Target, 8, 8), (Color{ 43, 1, 0, 255 }));
        const auto filled = Gpu().Descriptors.FillCount;
        frame();
        EXPECT_EQ(Gpu().Descriptors.FillCount, filled);
    }

    TEST_P(DescriptorCacheTest, DiscardedFramesDoNotFreeSetsInUse)
    {
        RenderPassInfo pass;
        pass.Target = Target.get();
        for (int round = 0; round < 3; ++round)
        {
            RenderFrame(*Target, [&] { DrawFullSize(SolidTexture({ 9, 9, 9, 255 })); });
            // Many discarded frames in a row while the GPU may still draw the last good one.
            for (int i = 0; i < 12; ++i)
            {
                ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
                DrawFullSize(SolidTexture({ 1, 2, 3, 255 }));
                auto unfinished = CommandList::Create();
                ASSERT_TRUE(unfinished->Begin());
                EXPECT_EQ(Renderer::EndFrame(), FrameResult::Error);
            }
            const Color color{ static_cast<uint8_t>(round), 80, 90, 255 };
            RenderFrame(*Target, [&] { DrawFullSize(SolidTexture(color)); });
            EXPECT_EQ(ReadPixel(*Target, 8, 8), color);
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, DescriptorCacheTest, ::testing::Values(RendererAPI::Vulkan), BackendName);

}
