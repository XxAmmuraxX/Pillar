// Renders the sandbox's textured cube scene on every built backend and checks pixels.

#include "BackendFixture.h"
#include "CubeScene.h"
#include "Pillar/Renderer/CommandList.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr uint32_t kSize = 128;

    enum Quadrant { BottomLeft, BottomRight, TopLeft, TopRight };

    Color Albedo(uint32_t material, Quadrant quadrant) { return CubeScene::MaterialColors[material][quadrant]; }

    void ExpectColor(const Color& actual, const Color& expected)
    {
        for (int channel = 0; channel < 4; ++channel)
            EXPECT_NEAR(actual[channel], expected[channel], 2) << "channel " << channel;
    }

    // Pixel of a world point seen by a camera on +Z with a 90 degree vertical field of view.
    // Worked out by hand, not through the camera matrices, so it also checks the aspect ratio.
    glm::ivec2 Project(const glm::vec3& point, uint32_t width, uint32_t height, float cameraZ = 4.0f)
    {
        const float scale = height * 0.5f / (cameraZ - point.z);
        return { static_cast<int>(width * 0.5f + point.x * scale), static_cast<int>(height * 0.5f + point.y * scale) };
    }

    PerspectiveCamera FrontCamera(float aspect)
    {
        PerspectiveCamera camera(glm::half_pi<float>(), aspect);
        camera.LookAt({ 0, 0, 4 }, { 0, 0, 0 });
        return camera;
    }

    // A large cube with a smaller one in front of its right half.
    const CubeScene::Cube kLarge{ glm::scale(glm::mat4(1.0f), glm::vec3(2.0f)), 0 };
    const CubeScene::Cube kSmall{ glm::translate(glm::mat4(1.0f), { 0.5f, 0.0f, 1.75f }), 1 };

    // Lights the faces pointing at the front camera fully and all others with the ambient share only.
    const CubeScene::Light kFrontLight{ { 0.0f, 0.0f, 1.0f }, 0.25f };

    class CubeSceneTest : public BackendTest
    {
    protected:
        CubeScene Scene;

        void SetUp() override
        {
            BackendTest::SetUp();
            ASSERT_TRUE(Scene.Init());
        }

        void TearDown() override
        {
            Scene = {};
            BackendTest::TearDown();
        }

        void DrawPass(CommandList& commands, Framebuffer* target, uint32_t view, const PerspectiveCamera& camera,
                      const std::vector<CubeScene::Cube>& cubes, const CubeScene::Light& light)
        {
            RenderPassInfo pass;
            pass.Target = target;
            pass.ClearColor = pass.ClearDepth = true;
            commands.BeginRenderPass(pass);
            EXPECT_TRUE(Scene.Draw(commands, view, camera, cubes, light));
            commands.EndRenderPass();
        }

        void Render(const std::shared_ptr<Framebuffer>& target, const PerspectiveCamera& camera,
                    const std::vector<CubeScene::Cube>& cubes, const CubeScene::Light& light = kFrontLight)
        {
            ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
            auto commands = CommandList::Create();
            ASSERT_TRUE(commands->Begin());
            DrawPass(*commands, target.get(), 0, camera, cubes, light);
            commands->End();
            ASSERT_TRUE(Renderer::Submit(*commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        // The large cube fills the view from -1 to 1 on its front face at z = 1.
        static void ExpectLargeCubeQuadrants(Framebuffer& target)
        {
            const std::array<glm::vec3, 4> centres{ { { -0.5f, -0.5f, 1 }, { 0.5f, -0.5f, 1 },
                                                      { -0.5f, 0.5f, 1 }, { 0.5f, 0.5f, 1 } } };
            for (int quadrant = 0; quadrant < 4; ++quadrant)
            {
                SCOPED_TRACE(quadrant);
                const auto at = Project(centres[quadrant], target.GetWidth(), target.GetHeight());
                ExpectColor(ReadPixel(target, at.x, at.y), Albedo(0, static_cast<Quadrant>(quadrant)));
            }
        }
    };

    TEST_P(CubeSceneTest, ShowsUprightFrontFaces)
    {
        auto target = Framebuffer::Create({ kSize, kSize });
        Render(target, FrontCamera(1.0f), { kLarge });
        ExpectLargeCubeQuadrants(*target);
        ExpectColor(ReadPixel(*target, 4, 4), { 0, 0, 0, 255 });
    }

    TEST_P(CubeSceneTest, NearCubeOccludesFarCubeInEitherDrawOrder)
    {
        auto target = Framebuffer::Create({ kSize, kSize });
        const std::vector<CubeScene::Cube> orders[] = { { kLarge, kSmall }, { kSmall, kLarge } };
        for (const auto& cubes : orders)
        {
            Render(target, FrontCamera(1.0f), cubes);
            // Both points are inside the large cube's silhouette, behind the small cube.
            auto at = Project({ 0.25f, 0.25f, 2.25f }, kSize, kSize);
            ExpectColor(ReadPixel(*target, at.x, at.y), Albedo(1, TopLeft));
            at = Project({ 0.25f, -0.25f, 2.25f }, kSize, kSize);
            ExpectColor(ReadPixel(*target, at.x, at.y), Albedo(1, BottomLeft));
            // The large cube stays visible where nothing covers it.
            at = Project({ -0.5f, 0.5f, 1.0f }, kSize, kSize);
            ExpectColor(ReadPixel(*target, at.x, at.y), Albedo(0, TopLeft));
        }
    }

    TEST_P(CubeSceneTest, KeepsProportionsAfterViewportResize)
    {
        auto target = Framebuffer::Create({ kSize, kSize });
        auto camera = FrontCamera(1.0f);
        Render(target, camera, { kLarge });

        target->Resize(192, kSize);
        camera.SetAspectRatio(192.0f / kSize);
        Render(target, camera, { kLarge });
        ExpectLargeCubeQuadrants(*target);
        // The face is about 21 pixels from the centre to each edge, horizontally and vertically.
        ExpectColor(ReadPixel(*target, 96 + 19, 64 + 10), Albedo(0, TopRight));
        ExpectColor(ReadPixel(*target, 96 + 24, 64 + 10), { 0, 0, 0, 255 });
        ExpectColor(ReadPixel(*target, 96 + 10, 64 + 19), Albedo(0, TopRight));
        ExpectColor(ReadPixel(*target, 96 + 10, 64 + 24), { 0, 0, 0, 255 });
    }

    TEST_P(CubeSceneTest, MovedCameraSeesAnotherFaceWithItsOwnLighting)
    {
        auto target = Framebuffer::Create({ kSize, kSize });
        PerspectiveCamera camera(glm::half_pi<float>(), 1.0f);
        camera.LookAt({ 4, 0, 0 }, { 0, 0, 0 });
        // Seen from +X, the screen layout matches the front view.
        Render(target, camera, { kLarge }, { { 1.0f, 0.0f, 0.0f }, 0.25f });
        ExpectLargeCubeQuadrants(*target);

        // With the light behind the face only the ambient quarter remains.
        Render(target, camera, { kLarge }, { { -1.0f, 0.0f, 0.0f }, 0.25f });
        const auto at = Project({ -0.5f, 0.5f, 1.0f }, kSize, kSize);
        const Color lit = Albedo(0, TopLeft);
        ExpectColor(ReadPixel(*target, at.x, at.y), { static_cast<uint8_t>(lit[0] / 4),
            static_cast<uint8_t>(lit[1] / 4), static_cast<uint8_t>(lit[2] / 4), 255 });
    }

    TEST_P(CubeSceneTest, DrawsWindowAndOffscreenViewsInOneFrame)
    {
        auto target = Framebuffer::Create({ kSize, kSize });
        ASSERT_EQ(Renderer::BeginFrame({ nullptr, true }), FrameResult::Success);
        const uint32_t width = Renderer::GetFrameWidth(), height = Renderer::GetFrameHeight();
        auto commands = CommandList::Create();
        ASSERT_TRUE(commands->Begin());
        DrawPass(*commands, target.get(), 0, FrontCamera(1.0f), { kLarge }, kFrontLight);
        // A second camera in the same frame must not disturb the first view.
        DrawPass(*commands, nullptr, 1, FrontCamera(static_cast<float>(width) / height), { kSmall }, kFrontLight);
        commands->End();
        ASSERT_TRUE(Renderer::Submit(*commands));

        // OpenGL has executed the draws, so the back buffer can be checked before presentation.
        if (GetParam() == RendererAPI::OpenGL)
        {
            Color pixel{};
            const auto at = Project({ 0.25f, 0.25f, 2.25f }, width, height);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glReadBuffer(GL_BACK);
            glReadPixels(at.x, at.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
            ExpectColor(pixel, Albedo(1, TopLeft));
        }
        ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        ExpectLargeCubeQuadrants(*target);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, CubeSceneTest, ::testing::ValuesIn(Backends()), BackendName);

}
