// What a full screen of lit surfaces costs the GPU. Not part of a normal run:
//   PillarTests.exe --gtest_also_run_disabled_tests --gtest_filter=*MeshSpeed*

#include "Renderer3DFixture.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Swapchain.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <string>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr Extent2D kScreen{ 1920, 1080 };

    class MeshSpeed : public Renderer3DTest
    {
    protected:
        void SetUp() override
        {
            Renderer3DTest::SetUp();
            Target = Framebuffer::Create({ kScreen.Width, kScreen.Height });
            Renderer::GetDevice()->GetSwapchain().SetUncapped(true);
        }

        // The middle one of many times, in milliseconds, for each pass of the picture
        std::map<std::string, float> Measure(const std::function<void()>& frame, int times = 150)
        {
            std::map<std::string, std::vector<float>> all;
            uint64_t last = 0;
            for (int i = 0; i < times + 50; ++i)
            {
                frame();
                const FrameStats& stats = Renderer::GetStats();
                if (i < 50 || !stats.HasGpuTimes || stats.Frame == last)
                    continue;
                last = stats.Frame;
                std::map<std::string, float> sums;
                for (const PassStats& pass : stats.Passes)
                    sums[pass.Name] += pass.GpuMs;
                for (const auto& [name, time] : sums)
                    all[name].push_back(time);
            }
            std::map<std::string, float> result;
            for (auto& [name, list] : all)
            {
                std::nth_element(list.begin(), list.begin() + list.size() / 2, list.end());
                result[name] = list[list.size() / 2];
            }
            return result;
        }

        static std::shared_ptr<Texture2D> Noise(uint32_t seed)
        {
            constexpr uint32_t size = 512;
            std::vector<uint32_t> pixels(size * size);
            for (uint32_t& pixel : pixels)
                pixel = 0x60606060u + ((seed = seed * 1664525u + 1013904223u) >> 4 & 0x3f3f3f3fu);
            auto texture = Texture2D::Create(size, size);
            texture->SetData(pixels.data(), size * size * 4);
            return texture;
        }

        // A floor and a wall of large balls, so that there are lit sides, dark sides and shadows
        void Draw(Mesh& ball, Material& material, uint32_t lamps)
        {
            const SceneView view{ glm::lookAt(glm::vec3(0, 4, 14), glm::vec3(0, 2, 0), glm::vec3(0, 1, 0)),
                                  PerspectiveProjection(glm::radians(50.0f), 16.0f / 9.0f, 0.1f) };
            SceneLight light;
            light.Direction = { 0.6f, -0.5f, 0.35f };
            Frame([&] {
                Renderer3D::BeginScene(view, light);
                for (uint32_t i = 0; i < lamps; ++i)
                {
                    SceneLamp lamp;
                    lamp.Position = { (i % 8) * 2.4f - 8.4f, 1.0f + (i / 8) * 1.5f, 3.0f };
                    lamp.Range = 6.0f;
                    lamp.Color = { 1.0f, 0.6f, 0.3f };
                    Renderer3D::AddLamp(lamp);
                }
                for (int i = 0; i < 40; ++i)
                    Renderer3D::DrawMesh(ball, 0, material, glm::scale(glm::translate(glm::mat4(1.0f), { (i % 8) * 2.4f - 8.4f, 1.0f + (i / 8) * 2.4f, 0.0f }), glm::vec3(2.6f)));
                Renderer3D::DrawMesh(*Cube, 0, material, glm::scale(glm::translate(glm::mat4(1.0f), { 0, -0.5f, 0 }), { 60, 1, 60 }));
                Renderer3D::EndScene(*Commands, kScreen);
                RenderPassInfo pass;
                pass.Name = "Composite";
                pass.Target = Target.get();
                pass.ClearColor = pass.ClearDepth = true;
                Commands->BeginRenderPass(pass);
                Renderer3D::Composite(*Commands);
                Commands->EndRenderPass();
            });
        }
    };

    TEST_P(MeshSpeed, DISABLED_LitSurfaces)
    {
        const auto ball = Mesh::Create(MeshData::CreateSphere(64, 32));
        auto& registry = AssetRegistry::Get();
        MaterialData data;
        data.BaseColorTexture = registry.Add(Noise(1));
        data.MetallicRoughnessTexture = registry.Add(Noise(2));
        data.NormalTexture = registry.Add(Noise(3));
        data.TexCoordScale = { 4, 4 };
        const auto material = Material::Create(data);
        const auto measure = [&](const char* name) {
            material->SetData(data);
            for (const uint32_t lamps : { 0u, 32u })
                std::cout << BackendName({ GetParam(), 0 }) << ", " << name << ", " << lamps << " lamps: "
                          << Measure([&] { Draw(*ball, *material, lamps); })["3D meshes"] << " ms" << std::endl;
        };
        measure("plain");
        data.OcclusionStrength = 1.0f;
        measure("occlusion");
        data.OcclusionStrength = 0.0f;
        data.Translucency = 0.5f;
        measure("translucency");
        data.OcclusionStrength = 1.0f;
        data.DetailNormalTexture = data.NormalTexture;
        measure("everything of skin");
        measure("everything of skin");
        data = {};
        measure("nothing at all");
    }

    INSTANTIATE_TEST_SUITE_P(Backends, MeshSpeed, ::testing::ValuesIn(Backends()), BackendName);

}
