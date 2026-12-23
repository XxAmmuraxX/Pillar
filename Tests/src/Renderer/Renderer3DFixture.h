// For tests of what Renderer3D puts on the screen.

#pragma once

#include "BackendFixture.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/Texture.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace BackendTests {

    using namespace Pillar;

    constexpr uint32_t kSize = 64;
    constexpr int kMiddle = kSize / 2;

    class Renderer3DTest : public BackendTest
    {
    protected:
        std::shared_ptr<Mesh> Cube, Quad;
        std::shared_ptr<Framebuffer> Target;
        std::unique_ptr<CommandList> Commands;
        glm::vec4 Background{ 0.0f, 0.0f, 0.0f, 1.0f };

        void SetUp() override
        {
            BackendTest::SetUp();
            Cube = Mesh::Create(MeshData::CreateCube());
            // Faces the camera, which looks along -Z. Texture coordinates run right and up.
            const glm::vec3 normal(0, 0, 1);
            Quad = Mesh::Create(MeshData::Pack({ { { -0.5f, -0.5f, 0 }, normal, { 0, 0 } }, { { 0.5f, -0.5f, 0 }, normal, { 1, 0 } },
                                                 { { 0.5f, 0.5f, 0 }, normal, { 1, 1 } }, { { -0.5f, 0.5f, 0 }, normal, { 0, 1 } } },
                                               { 0, 1, 2, 2, 3, 0 }));
            Target = Framebuffer::Create({ kSize, kSize });
            Commands = CommandList::Create();
            Renderer3D::GetOptions() = {};
        }

        void TearDown() override
        {
            Renderer3D::GetOptions() = {};
            Commands.reset();
            Target.reset();
            Cube.reset();
            Quad.reset();
            BackendTest::TearDown();
        }

        // Shows x and y from -1 to 1 at any distance.
        static SceneView FlatView()
        {
            return { glm::translate(glm::mat4(1.0f), { 0, 0, -10 }), OrthographicProjection(-1, 1, -1, 1, 0, 20) };
        }
        static SceneView PerspectiveView(float distance = 3.0f)
        {
            return { glm::translate(glm::mat4(1.0f), { 0, 0, -distance }), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
        }
        // Shines straight at what the camera sees and nowhere else.
        static SceneLight Headlight()
        {
            SceneLight light;
            light.Direction = { 0, 0, -1 };
            light.AmbientIntensity = 0.0f;
            return light;
        }

        static std::shared_ptr<Material> Plain(const glm::vec4& color, MaterialSurface surface = MaterialSurface::Solid)
        {
            MaterialData data;
            data.Shading = MaterialShading::Unlit;
            data.Surface = surface;
            data.BaseColor = color;
            return Material::Create(data);
        }

        void Frame(const std::function<void()>& record)
        {
            ASSERT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            ASSERT_TRUE(Commands->Begin());
            record();
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        void Render(const SceneView& view, const SceneLight& light, const std::function<void()>& draw)
        {
            Frame([&] {
                Renderer3D::BeginScene(view, light);
                draw();
                Renderer3D::EndScene(*Commands, { kSize, kSize });
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = pass.ClearDepth = true;
                pass.ClearColorValue = Background;
                Commands->BeginRenderPass(pass);
                Renderer3D::Composite(*Commands);
                Commands->EndRenderPass();
            });
        }

        Color DrawQuad(const std::shared_ptr<Material>& material, const SceneLight& light = Headlight(), const glm::mat4& transform = glm::mat4(1.0f))
        {
            Render(FlatView(), light, [&] { Renderer3D::DrawMesh(*Quad, 0, *material, transform); });
            return Read(kMiddle, kMiddle);
        }

        Color Read(int x, int y) { return ReadPixel(*Target, x, y); }

        static void ExpectColor(const Color& actual, const Color& expected, int tolerance = 2)
        {
            for (int i = 0; i < 4; ++i)
                EXPECT_NEAR(actual[i], expected[i], tolerance) << "channel " << i;
        }
    };

}
