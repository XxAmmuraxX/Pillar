// Dark corners, and the depth that is drawn first for them. In a corner of two walls one can work out how much light arrives.

#include "Renderer3DFixture.h"
#include "../Motions/BendingBar.h"

#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/Renderer.h"

#include <cmath>

namespace BackendTests {

    using namespace MotionTests;

    namespace {

        constexpr uint32_t kWide = 160;

        glm::mat4 Block(const glm::vec3& middle, const glm::vec3& size, float turn = 0.0f)
        {
            return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), middle), glm::radians(turn), { 0, 1, 0 }), size);
        }

        class CornerShadeTest : public Renderer3DTest
        {
        protected:
            SceneView View;
            SceneLight Light;
            std::shared_ptr<Material> White;
            std::vector<Color> Shown; // The last picture

            void SetUp() override
            {
                Renderer3DTest::SetUp();
                Target = Framebuffer::Create({ kWide, kWide });
                MaterialData data;
                data.Roughness = 1.0f;
                White = Material::Create(data);
                Light.Intensity = 0.0f;
                Light.AmbientIntensity = 0.5f;
                Light.AmbientColor = glm::vec3(1.0f);
                View = Look(4.0f);
                View.Corners = On();
            }
            void TearDown() override
            {
                White.reset();
                Renderer3DTest::TearDown();
            }

            static CornerShade On(float radius = 1.0f, float thickness = 0.5f)
            {
                CornerShade corners;
                corners.Strength = 1.0f;
                corners.Radius = radius;
                corners.Thickness = thickness;
                return corners;
            }

            // From the front, 4 metres high and wide at this distance
            static SceneView Look(float distance, bool isFlat = false, float right = 0.0f)
            {
                return { glm::translate(glm::mat4(1.0f), { -right, 0, -distance }),
                         isFlat ? OrthographicProjection(-2, 2, -2, 2, 0, 100) : PerspectiveProjection(2.0f * std::atan(2.0f / distance), 1.0f, 0.1f) };
            }

            const std::vector<Color>& Draw(const std::function<void()>& draw, Extent2D size = { kWide, kWide })
            {
                std::shared_ptr<const PixelReadback> pixels;
                Frame([&] {
                    Renderer3D::BeginScene(View, Light);
                    draw();
                    Renderer3D::EndScene(*Commands, size);
                    RenderPassInfo pass;
                    pass.Target = Target.get();
                    pass.ClearColor = pass.ClearDepth = true;
                    Commands->BeginRenderPass(pass);
                    Renderer3D::Composite(*Commands);
                    Commands->EndRenderPass();
                    pixels = Commands->ReadPixels(*Target, 0, 0, kWide, kWide);
                });
                Renderer::GetDevice()->WaitIdle();
                Shown.assign(kWide * kWide, Color{});
                if (pixels && pixels->IsReady())
                    std::memcpy(Shown.data(), pixels->Data.data(), Shown.size() * sizeof(Color));
                else
                    ADD_FAILURE() << "No picture came back.";
                return Shown;
            }
            const Color& At(uint32_t x, uint32_t y) const { return Shown[y * kWide + x]; }
            // The most that two of them differ anywhere
            static int Difference(const std::vector<Color>& a, const std::vector<Color>& b)
            {
                int most = 0;
                for (size_t i = 0; i < a.size(); ++i)
                    for (int channel = 0; channel < 3; ++channel)
                        most = std::max(most, std::abs(int(a[i][channel]) - int(b[i][channel])));
                return most;
            }

            // How much of the light arrives at this place of the picture, in metres from its middle. Needs Shows == Corners.
            float Open(float x, float y = 0.0f)
            {
                const auto pixel = [](float at) { return std::clamp(int((at / 4.0f + 0.5f) * kWide), 0, int(kWide) - 1); };
                return SrgbToLinear(glm::vec3(At(pixel(x), pixel(y))[0] / 255.0f)).r;
            }

            // Two walls that meet at x = 0, with the corner away from the camera
            void DrawCorner(Material& look)
            {
                Renderer3D::DrawMesh(*Cube, 0, look, Block(glm::vec3(-5.05f, 0, 4.95f) * std::sqrt(0.5f), { 14.0f, 20.0f, 0.1f }, 45.0f));
                Renderer3D::DrawMesh(*Cube, 0, look, Block(glm::vec3(5.05f, 0, 4.95f) * std::sqrt(0.5f), { 14.0f, 20.0f, 0.1f }, -45.0f));
            }
        };

    }

    TEST_P(CornerShadeTest, ACornerGetsHalfOfTheLight)
    {
        View.Xray.Shows = LightXray::Light::Corners;
        for (const bool isFlat : { false, true })
            for (const uint32_t samples : { 1u, 4u })
            {
                Renderer3D::GetOptions().Samples = samples;
                View = Look(6.0f, isFlat);
                View.Corners = On();
                View.Xray.Shows = LightXray::Light::Corners;
                Draw([&] { DrawCorner(*White); });
                const float white = Open(-1.8f);
                EXPECT_GT(white, 0.85f);
                for (const float side : { -1.0f, 1.0f })
                {
                    // Of the light that would reach a wall, half comes from where the other one is.
                    EXPECT_NEAR(Open(side * 0.04f), 0.5f, 0.08f) << "flat " << isFlat << ", samples " << samples << ", side " << side;
                    float last = 0.0f;
                    for (const float x : { 0.05f, 0.2f, 0.4f, 0.6f, 0.9f })
                    {
                        EXPECT_GE(Open(side * x), last - 0.01f) << x;
                        last = Open(side * x);
                    }
                    EXPECT_NEAR(Open(side * 0.9f), white, 0.02f) << "Farther away than the radius";
                }
            }
    }

    TEST_P(CornerShadeTest, FlatCamerasAlsoSeeWhatIsBehindThem)
    {
        std::vector<Color> pictures[2];
        for (const bool isBehind : { false, true })
        {
            View = { glm::translate(glm::mat4(1.0f), { 0, 0, isBehind ? 30.0f : -30.0f }), OrthographicProjection(-2, 2, -2, 2, -100, 100) };
            View.Corners = On(2.5f); // Wide enough to look at the smallest pictures
            View.Xray.Shows = LightXray::Light::Corners;
            pictures[isBehind] = Draw([&] { DrawCorner(*White); });
            EXPECT_NEAR(Open(0.04f), 0.5f, 0.08f);
            EXPECT_GT(Open(-1.95f), 0.85f);
        }
        EXPECT_LE(Difference(pictures[0], pictures[1]), 2);
    }

    TEST_P(CornerShadeTest, FlatSurfacesStayAsTheyAre)
    {
        // One wall, turned more and more away from the camera, and as large as it gets
        for (const bool isFlat : { false, true })
            for (const float turn : { 0.0f, 30.0f, -60.0f, 80.0f })
            {
                const auto draw = [&] { Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, 0, -3.0f }, { 60.0f, 60.0f, 0.1f }, turn)); };
                View = Look(6.0f, isFlat);
                const auto before = Draw(draw);
                View.Corners = On();
                EXPECT_LE(Difference(before, Draw(draw)), 1) << "turned by " << turn << ", flat " << isFlat;
            }
        // The ground up to the horizon
        View = SceneView(glm::translate(glm::mat4(1.0f), { 0, -1.7f, 0 }), PerspectiveProjection(1.0f, 1.0f, 0.1f));
        const auto ground = [&] { Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, -0.5f, 0 }, { 4000.0f, 1.0f, 4000.0f })); };
        const auto before = Draw(ground);
        View.Corners = On();
        EXPECT_LE(Difference(before, Draw(ground)), 1);
    }

    TEST_P(CornerShadeTest, OnlyLightFromAllAroundGetsDarker)
    {
        const auto draw = [&] {
            SceneLamp lamp;
            lamp.Position = { 0, 0, 4.0f };
            lamp.Intensity = 8.0f;
            lamp.Range = 20.0f;
            Renderer3D::AddLamp(lamp);
            DrawCorner(*White);
        };
        Light.Intensity = 0.4f;
        Light.Direction = { 0, 0, -1 };
        Light.AmbientIntensity = 0.0f;
        const CornerShade on = On();
        View.Corners = {};
        EXPECT_FALSE(View.Corners.IsOn()) << "Nobody gets it without asking for it.";
        const auto without = Draw(draw);
        EXPECT_GT(without[80 * kWide + 82][0], 60);
        View.Corners = on;
        EXPECT_LE(Difference(without, Draw(draw)), 1);
        View.Corners.Lamps = 1.0f;
        const auto all = Draw(draw);
        EXPECT_LT(all[80 * kWide + 82][0], without[80 * kWide + 82][0] - 20) << "In the corner";
        EXPECT_NEAR(all[80 * kWide + 4][0], without[80 * kWide + 4][0], 1) << "Far from it";
    }

    TEST_P(CornerShadeTest, StrengthMakesThemDarker)
    {
        View.Xray.Shows = LightXray::Light::Corners;
        float last = 1.0f;
        for (const float strength : { 0.5f, 1.0f, 2.0f, 3.0f })
        {
            View.Corners.Strength = strength;
            Draw([&] { DrawCorner(*White); });
            EXPECT_LT(Open(0.05f), last - 0.05f) << strength;
            EXPECT_NEAR(Open(0.05f), std::pow(0.52f, strength), 0.08f) << strength;
            last = Open(0.05f);
        }
    }

    TEST_P(CornerShadeTest, LightGetsPastBehindThinThings)
    {
        // A board 60 cm in front of a wall. One can't see how thick it is.
        View.Xray.Shows = LightXray::Light::Corners;
        const auto draw = [&] {
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, 0, -0.05f }, { 20.0f, 20.0f, 0.1f }));
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, 0, 0.6f }, { 0.12f, 20.0f, 0.02f }));
        };
        View = Look(8.0f);
        View.Xray.Shows = LightXray::Light::Corners;
        View.Corners = On(1.5f, 0.05f);
        Draw(draw);
        const float thin = Open(0.2f), white = Open(1.9f);
        View.Corners.Thickness = 3.0f;
        Draw(draw);
        const float thick = Open(0.2f);
        EXPECT_GT(thin, white - 0.12f);
        EXPECT_LT(thick, thin - 0.05f);
    }

    TEST_P(CornerShadeTest, EdgesInFrontOfSomethingFarAwayStayClean)
    {
        // Nothing here is close to anything else. So nothing may change, above all not where four samples show two things.
        const auto draw = [&] {
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, 0, -30.0f }, { 200.0f, 200.0f, 1.0f }));
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0.3f, 0.1f, 0 }, glm::vec3(1.3f), 33.0f));
            Renderer3D::DrawMesh(*Cube, 0, *White, glm::rotate(Block({ -1.4f, 0, 0 }, { 0.03f, 5.0f, 0.03f }), 0.1f, { 0, 0, 1 }));
        };
        for (const uint32_t samples : { 1u, 4u })
            for (const float resolution : { 1.0f, 0.6f })
            {
                Renderer3D::GetOptions().Samples = samples;
                Renderer3D::GetOptions().Resolution = resolution;
                View.Corners = {};
                const auto before = Draw(draw);
                View.Corners = On();
                EXPECT_LE(Difference(before, Draw(draw)), 3) << samples << " samples, resolution " << resolution;
            }
    }

    TEST_P(CornerShadeTest, ACreaseThatIsPaintedOnIsNotDarkenedTwice)
    {
        const auto texture = Texture2D::Create(1, 1);
        Color pixel{ 77, 255, 255, 255 }; // 0.3 of the light gets there.
        texture->SetData(&pixel, sizeof(pixel));
        MaterialData data;
        data.Roughness = 1.0f;
        data.MetallicRoughnessTexture = AssetRegistry::Get().Add(texture);
        data.OcclusionStrength = 1.0f;
        data.Metallic = 0.0f;
        const auto painted = Material::Create(data);
        const auto draw = [&] { DrawCorner(*painted); };
        const auto both = Draw(draw);
        View.Corners = {};
        EXPECT_LE(Difference(both, Draw(draw)), 2) << "The corner only takes half, and the paint takes more.";
    }

    TEST_P(CornerShadeTest, NothingJumpsWhenTheCameraMoves)
    {
        // A corner and a post in front of it. The camera goes a tenth of a pixel to the side each time.
        const auto draw = [&] {
            DrawCorner(*White);
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0.7f, 0, 1.2f }, { 0.3f, 6.0f, 0.3f }));
        };
        std::vector<Color> last;
        for (int step = 0; step < 8; ++step)
        {
            View = Look(6.0f, true, step * 0.1f * 4.0f / kWide);
            View.Corners = On();
            View.Xray.Shows = LightXray::Light::Corners;
            const auto now = Draw(draw);
            int most = 0, mostBeside = 0;
            for (size_t i = 0; i < now.size() && step > 0; ++i)
            {
                // An edge of the post itself moves through the pixels here. Right beside it, one more pixel shows the wall now.
                const int x = int(i % kWide), away = std::min(std::abs(x - 102), std::abs(x - 114));
                const int off = std::abs(int(now[i][0]) - int(last[i][0]));
                if (away > 4)
                    most = std::max(most, off);
                else if (away > 1)
                    mostBeside = std::max(mostBeside, off);
            }
            EXPECT_LE(most, 9) << "step " << step;
            EXPECT_LE(mostBeside, 16) << "step " << step;
            // The same camera shows the same picture.
            EXPECT_EQ(Difference(now, Draw(draw)), 0);
            last = now;
        }
    }

    TEST_P(CornerShadeTest, TheyFadeWhereTheyWouldBeTooSmallToSee)
    {
        View.Xray.Shows = LightXray::Light::Corners;
        View.Corners = On(0.02f); // Less than a pixel
        Draw([&] { DrawCorner(*White); });
        EXPECT_NEAR(Open(0.02f), Open(-1.8f), 0.01f);
    }

    TEST_P(CornerShadeTest, PicturesOfAnySizeWork)
    {
        View.Finish.Glow = 0.1f;
        for (const Extent2D size : { Extent2D{ 1, 1 }, Extent2D{ 3, 2 }, Extent2D{ 7, 33 }, Extent2D{ 40, 5 }, Extent2D{ 131, 67 } })
        {
            Draw([&] { DrawCorner(*White); }, size);
            const Color shown = At(kWide / 2, kWide / 2);
            EXPECT_GT(shown[0], 90) << size.Width << " x " << size.Height;
            EXPECT_LT(shown[0], 200) << size.Width << " x " << size.Height;
        }
    }

    TEST_P(CornerShadeTest, SeeThroughThingsNeitherDarkenNorGetDarker)
    {
        MaterialData data;
        data.Roughness = 1.0f;
        data.BaseColor.a = 0.5f;
        data.Surface = MaterialSurface::SeeThrough;
        const auto glass = Material::Create(data);
        const auto draw = [&](bool isBehind) {
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, 0, -0.05f }, { 20.0f, 20.0f, 0.1f }));
            if (isBehind)
                Renderer3D::DrawMesh(*Cube, 0, *glass, Block({ 0, 0, 0.5f }, { 1.0f, 1.0f, 1.0f }));
        };
        const auto with = Draw([&] { draw(true); });
        View.Corners = {};
        EXPECT_LE(Difference(with, Draw([&] { draw(true); })), 1);
    }

    TEST_P(CornerShadeTest, DrawingTheDepthFirstChangesNothing)
    {
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        ASSERT_TRUE(bar && bar->GetSkin());
        const auto holes = Texture2D::Create(8, 8);
        std::vector<Color> pixels(64);
        for (int i = 0; i < 64; ++i)
            pixels[i] = { uint8_t(80 + i * 2), 200, uint8_t(255 - i * 2), uint8_t((i / 8 + i) % 3 == 0 ? 0 : 255) };
        holes->SetData(pixels.data(), 64 * sizeof(Color));
        MaterialData data;
        data.Roughness = 0.4f;
        data.TwoSided = true;
        data.BaseColorTexture = AssetRegistry::Get().Add(holes);
        data.Surface = MaterialSurface::Cutout;
        const auto cutout = Material::Create(data);
        data.TexCoordScale = { 3.0f, 2.0f };
        const auto finer = Material::Create(data);
        data.Surface = MaterialSurface::Solid;
        data.Translucency = 0.6f;
        const auto skin = Material::Create(data);
        data = {};
        data.Surface = MaterialSurface::SeeThrough;
        data.BaseColor = { 0.2f, 0.4f, 0.9f, 0.4f };
        const auto glass = Material::Create(data);

        Light.Intensity = 1.0f;
        Light.Direction = { -0.4f, -0.7f, -1.0f };
        const auto draw = [&] {
            SceneLamp lamp;
            lamp.Position = { 1.5f, 1.0f, 2.5f };
            Renderer3D::AddLamp(lamp);
            Renderer3D::DrawMesh(*Cube, 0, *White, Block({ 0, 0, -2.0f }, { 9.0f, 9.0f, 0.1f }, 10.0f));
            for (int i = 0; i < 12; ++i)
                Renderer3D::DrawMesh(*Cube, 0, i % 3 ? *White : *skin, Block({ -1.5f + 0.27f * i, 1.2f - 0.1f * i, -0.1f * i }, glm::vec3(0.3f), 25.0f * i));
            for (int i = 0; i < 6; ++i)
                Renderer3D::DrawMesh(*Quad, 0, i % 2 ? *cutout : *finer, Block({ -1.2f + 0.45f * i, -1.0f, 0.1f * i }, glm::vec3(0.9f, 1.4f, 1.0f), 15.0f * i));
            for (const auto& look : { skin, cutout })
            {
                const glm::mat4 lower = Block({ look == skin ? 0.9f : -0.9f, -0.3f, 0.6f }, glm::vec3(0.6f), 20.0f);
                const glm::mat4 upper = lower * glm::rotate(glm::translate(glm::mat4(1.0f), { 0, 1, 0 }), 0.7f, { 0, 0, 1 });
                Renderer3D::DrawMesh(*bar, 0, *look, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)), Renderer3D::Transform(glm::transpose(upper)) });
            }
            Renderer3D::DrawMesh(*Cube, 0, *glass, Block({ 0.3f, 0.2f, 1.4f }, glm::vec3(0.7f), 40.0f));
        };
        View.Corners = {};
        for (const uint32_t samples : { 1u, 4u })
            for (const bool instancing : { true, false })
            {
                auto& options = Renderer3D::GetOptions();
                options.Samples = samples;
                options.Instancing = instancing;
                options.DepthFirst = false;
                const auto before = Draw(draw);
                const auto stats = Renderer3D::GetStats();
                EXPECT_EQ(stats.DepthDrawCalls, 0u);
                options.DepthFirst = true;
                EXPECT_LE(Difference(before, Draw(draw)), 1) << samples << " samples, instancing " << instancing;
                EXPECT_EQ(Renderer3D::GetStats().DrawCalls, stats.DrawCalls);
                EXPECT_GT(Renderer3D::GetStats().DepthDrawCalls, 0u);
                EXPECT_LT(Renderer3D::GetStats().DepthDrawCalls, stats.DrawCalls) << "Glass isn't in it.";
            }
    }

    TEST_P(CornerShadeTest, CamerasOfAScenePassItOn)
    {
        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        Scene scene("Corners");
        Entity camera = scene.CreateEntity("Camera");
        camera.AddComponent<CameraComponent>().Corners = { 1.5f, 0.8f, 0.3f, 0.2f };
        const auto* registration = ComponentRegistry::Get().GetRegistration("camera");
        ASSERT_TRUE(registration);
        const auto saved = registration->Serialize(camera);
        scene.DestroyEntity(camera);
        registration->Deserialize(scene.CreateEntity("Same"), saved);
        const auto view = SceneRenderer::FindCamera(scene, 1.0f);
        ASSERT_TRUE(view);
        EXPECT_FLOAT_EQ(view->Corners.Strength, 1.5f);
        EXPECT_FLOAT_EQ(view->Corners.Radius, 0.8f);
        EXPECT_FLOAT_EQ(view->Corners.Thickness, 0.3f);
        EXPECT_FLOAT_EQ(view->Corners.Lamps, 0.2f);

        // Files from before say nothing about it.
        auto old = saved;
        old.erase("corners");
        Scene other("Before");
        Entity from = other.CreateEntity("Old");
        registration->Deserialize(from, old);
        EXPECT_FALSE(from.GetComponent<CameraComponent>().Corners.IsOn());
    }

    INSTANTIATE_TEST_SUITE_P(Backends, CornerShadeTest, ::testing::ValuesIn(Backends()), BackendName);

}
