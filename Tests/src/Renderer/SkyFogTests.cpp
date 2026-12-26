// The sky, fog, and how much light the camera takes in.

#include "Renderer3DFixture.h"

#include "Pillar.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/ComponentRegistry.h"

#include <cmath>

using namespace Pillar;

namespace BackendTests {

    class SkyFogTest : public Renderer3DTest
    {
    protected:
        static SceneSky PlainSky()
        {
            SceneSky sky;
            sky.ZenithColor = { 0.0f, 0.0f, 0.8f };
            sky.HorizonColor = { 0.0f, 0.8f, 0.0f };
            sky.GroundColor = { 0.8f, 0.0f, 0.0f };
            sky.SunSize = sky.SunGlow = 0.0f;
            return sky;
        }
        // Up: 1 looks straight up and 0 ahead.
        static SceneView Looking(const glm::vec3& way, const glm::vec3& up = { 0, 1, 0 })
        {
            return { glm::lookAt(glm::vec3(0.0f, 5.0f, 0.0f), glm::vec3(0.0f, 5.0f, 0.0f) + way, up), PerspectiveProjection(glm::radians(40.0f), 1.0f, 0.1f) };
        }
    };

    TEST_P(SkyFogTest, SkyFillsWhatTheMeshesLeave)
    {
        const auto white = Plain({ 0.8f, 0.8f, 0.8f, 1.0f });
        for (const uint32_t samples : { 1u, 4u })
            for (const bool small : { false, true })
                for (const float resolution : { 1.0f, 0.5f })
                {
                    Renderer3D::GetOptions().Samples = samples;
                    Renderer3D::GetOptions().SmallTarget = small;
                    Renderer3D::GetOptions().Resolution = resolution;
                    Render(Looking({ 0, 1, 0 }, { 0, 0, 1 }), Headlight(), [&] {
                        Renderer3D::SetSky(PlainSky());
                        Renderer3D::DrawMesh(*Cube, 0, *white, glm::translate(glm::mat4(1.0f), { 0.0f, 10.0f, 0.0f }));
                    });
                    ExpectColor(Read(kMiddle, kMiddle), { 204, 204, 204, 255 }, 3);
                    const Color corner = Read(2, 2);
                    EXPECT_GT(corner[2], 170) << samples << small << resolution; // Blue above
                    EXPECT_LT(corner[1], 90);
                }
    }

    TEST_P(SkyFogTest, SkyNeedsNoMesh)
    {
        Render(Looking({ 0, 0, -1 }), Headlight(), [] { Renderer3D::SetSky(PlainSky()); });
        EXPECT_GT(Read(kMiddle, kMiddle + 1)[1], 170); // Green at the horizon
        ExpectColor(Read(kMiddle, 2), { 204, 0, 0, 255 }, 3); // Red below
        // It is only for one scene.
        Render(Looking({ 0, 0, -1 }), Headlight(), [] {});
        ExpectColor(Read(kMiddle, kMiddle), { 0, 0, 0, 255 });
        // Without a perspective, every pixel looks the same way.
        Render(FlatView(), Headlight(), [] { Renderer3D::SetSky(PlainSky()); });
        ExpectColor(Read(2, 2), Read(60, 60));
    }

    TEST_P(SkyFogTest, SunIsWhereTheLightComesFrom)
    {
        SceneLight light;
        light.Direction = { 0.0f, -0.2f, 1.0f }; // From ahead, and a little above
        SceneSky sky = PlainSky();
        sky.ZenithColor = sky.HorizonColor = sky.GroundColor = glm::vec3(0.0f);
        sky.SunSize = 0.05f;
        SceneView view = Looking({ 0.0f, 0.0f, -1.0f });
        Render(view, light, [&] { Renderer3D::SetSky(sky); });
        const glm::vec4 clip = view.GetViewProjection() * glm::vec4(0.0f, 0.2f, -1.0f, 0.0f);
        const int x = static_cast<int>((clip.x / clip.w * 0.5f + 0.5f) * kSize), y = static_cast<int>((clip.y / clip.w * 0.5f + 0.5f) * kSize);
        EXPECT_GT(Read(x, y)[0], 240);
        EXPECT_EQ(Read(x, y - 10)[0], 0);
        EXPECT_EQ(Read(x + 10, y)[0], 0);
    }

    TEST_P(SkyFogTest, FogHidesWhatIsFarAway)
    {
        const auto black = Plain({ 0.0f, 0.0f, 0.0f, 1.0f });
        SceneFog fog;
        fog.Color = glm::vec3(1.0f);
        fog.Density = 0.1f;
        const auto look = [&](float distance, MaterialSurface surface = MaterialSurface::Solid) {
            const auto material = surface == MaterialSurface::Solid ? black : Plain({ 0.0f, 0.0f, 0.0f, 0.5f }, surface);
            Render(PerspectiveView(0.0f), Headlight(), [&] {
                Renderer3D::SetFog(fog);
                Renderer3D::DrawMesh(*Quad, 0, *material, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -distance }), glm::vec3(distance * 3.0f)));
            });
            return SrgbToLinear(glm::vec3(Read(kMiddle, kMiddle)[0] / 255.0f)).x;
        };
        // White fog up to 0.8 is shown as it is. So this is exactly the share that got lost.
        EXPECT_NEAR(look(1.0f), 1.0f - std::exp(-0.1f), 0.01f);
        EXPECT_NEAR(look(10.0f), 1.0f - std::exp(-1.0f), 0.01f);
        // A see-through thing covers half of what is behind it, with half of what it would look like itself.
        look(10.0f);
        const int solid = Read(kMiddle, kMiddle)[0];
        look(10.0f, MaterialSurface::SeeThrough);
        EXPECT_NEAR(Read(kMiddle, kMiddle)[0], solid / 2, 2);
        fog.Start = 5.0f;
        EXPECT_NEAR(look(4.0f), 0.0f, 0.001f);
        EXPECT_NEAR(look(10.0f), 1.0f - std::exp(-0.5f), 0.01f);
        fog.Start = 0.0f;
        fog.Most = 0.25f;
        EXPECT_NEAR(look(100.0f), 0.25f, 0.01f);
    }

    TEST_P(SkyFogTest, FogGetsThinnerAbove)
    {
        const auto black = Plain({ 0.0f, 0.0f, 0.0f, 1.0f });
        SceneFog fog;
        fog.Color = glm::vec3(1.0f);
        fog.Density = 0.1f;
        fog.Falloff = 0.5f;
        fog.Height = 2.0f;
        // Straight ahead at a height, and then up from there: the sum of all thicknesses along the way
        const auto look = [&](const glm::vec3& eye, const glm::vec3& way) {
            const glm::vec3 up = std::abs(way.y) > 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
            const SceneView view(glm::lookAt(eye, eye + way, up), PerspectiveProjection(glm::radians(5.0f), 1.0f, 0.1f));
            Render(view, Headlight(), [&] {
                Renderer3D::SetFog(fog);
                Renderer3D::DrawMesh(*Quad, 0, *black, glm::inverse(glm::lookAt(eye + 6.0f * way, eye + 7.0f * way, up)) * glm::scale(glm::mat4(1.0f), glm::vec3(9.0f)));
            });
            return SrgbToLinear(glm::vec3(Read(kMiddle, kMiddle)[0] / 255.0f)).x;
        };
        const auto share = [&](float from, float rise) {
            float sum = 0.0f;
            for (int i = 0; i < 6000; ++i)
                sum += 0.001f * 0.1f * std::exp(-0.5f * (from + rise * (i + 0.5f) * 0.001f - 2.0f));
            return 1.0f - std::exp(-sum);
        };
        Renderer3D::GetOptions().Culling = false;
        for (const float height : { 2.0f, 5.0f, 1.0f })
            for (const float rise : { 0.0f, 1.0f, -1.0f, 0.6f })
            {
                const glm::vec3 way(0.0f, rise, -std::sqrt(1.0f - rise * rise));
                const float seen = look({ 0.0f, height, 0.0f }, way);
                if (share(height, rise) < 0.8f) // Above that the picture squeezes bright light.
                    EXPECT_NEAR(seen, share(height, rise), 0.012f) << height << " m, " << rise;
            }
    }

    TEST_P(SkyFogTest, ExposureCountsForEverything)
    {
        const auto gray = Plain({ 0.5f, 0.5f, 0.5f, 1.0f });
        SceneView view = PerspectiveView();
        const auto look = [&](float exposure, bool sky) {
            view.Exposure = exposure;
            Render(view, Headlight(), [&] {
                SceneSky plain = PlainSky();
                plain.ZenithColor = plain.HorizonColor = plain.GroundColor = glm::vec3(0.5f);
                Renderer3D::SetSky(plain);
                if (!sky)
                    Renderer3D::DrawMesh(*Quad, 0, *gray, glm::scale(glm::mat4(1.0f), glm::vec3(20.0f)));
            });
            return SrgbToLinear(glm::vec3(Read(kMiddle, kMiddle)[0] / 255.0f)).x;
        };
        const float once = SrgbToLinear(glm::vec3(0.5f)).x;
        for (const bool sky : { false, true })
        {
            EXPECT_NEAR(look(1.0f, sky), once, 0.01f);
            EXPECT_NEAR(look(2.0f, sky), 2.0f * once, 0.01f);
            EXPECT_NEAR(look(0.25f, sky), 0.25f * once, 0.01f);
        }
    }

    TEST_P(SkyFogTest, ScenesHaveBoth)
    {
        Scene scene("Air");
        Entity air = scene.CreateEntity("Air");
        air.GetComponent<TransformComponent>().Position = { 3.0f, 7.0f, 0.0f };
        auto& sky = air.AddComponent<SkyComponent>();
        sky.ZenithColor = sky.HorizonColor = sky.GroundColor = { 0.8f, 0.0f, 0.0f };
        sky.SunSize = sky.SunGlow = 0.0f;
        Entity camera = scene.CreateEntity("Camera");
        auto& lens = camera.AddComponent<CameraComponent>();
        lens.Projection = CameraProjection::Perspective;
        const auto look = [&] {
            EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            EXPECT_TRUE(SceneRenderer::Render(scene, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)));
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return Read(kMiddle, kMiddle);
        };
        ExpectColor(look(), { 204, 0, 0, 255 }, 3);
        lens.Exposure = 0.0f;
        ExpectColor(look(), { 0, 0, 0, 255 });
        lens.Exposure = 1.0f;
        auto& fog = air.AddComponent<FogComponent>();
        fog.Color = { 0.0f, 0.5f, 0.0f };
        ExpectColor(look(), { 0, 128, 0, 255 }, 3); // Thick enough to hide the whole sky
    }

    TEST(AirComponentTests, SettingsAreSavedAndCopied)
    {
        Scene scene("Air");
        Entity original = scene.CreateEntity("Air");
        auto& sky = original.AddComponent<SkyComponent>();
        sky.ZenithColor = { 0.1f, 0.2f, 0.3f };
        sky.Clouds = 0.4f;
        sky.SunSize = 0.02f;
        auto& fog = original.AddComponent<FogComponent>();
        fog.Color = { 0.5f, 0.6f, 0.7f };
        fog.Density = 0.07f;
        fog.Falloff = 0.2f;
        fog.SunGlow = 0.9f;
        auto& camera = original.AddComponent<CameraComponent>();
        camera.Exposure = 1.7f;

        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        Entity loaded = scene.CreateEntity("Loaded");
        for (const char* name : { "sky", "fog", "camera" })
        {
            const auto* registration = ComponentRegistry::Get().GetRegistration(name);
            ASSERT_NE(registration, nullptr);
            registration->Deserialize(loaded, registration->Serialize(original));
        }
        for (Entity entity : { scene.DuplicateEntity(original), loaded })
        {
            EXPECT_EQ(entity.GetComponent<SkyComponent>().ZenithColor, glm::vec3(0.1f, 0.2f, 0.3f));
            EXPECT_FLOAT_EQ(entity.GetComponent<SkyComponent>().Clouds, 0.4f);
            EXPECT_FLOAT_EQ(entity.GetComponent<SkyComponent>().SunSize, 0.02f);
            EXPECT_EQ(entity.GetComponent<FogComponent>().Color, glm::vec3(0.5f, 0.6f, 0.7f));
            EXPECT_FLOAT_EQ(entity.GetComponent<FogComponent>().Density, 0.07f);
            EXPECT_FLOAT_EQ(entity.GetComponent<FogComponent>().Falloff, 0.2f);
            EXPECT_FLOAT_EQ(entity.GetComponent<FogComponent>().SunGlow, 0.9f);
            EXPECT_FLOAT_EQ(entity.GetComponent<CameraComponent>().Exposure, 1.7f);
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SkyFogTest, ::testing::ValuesIn(Backends()), BackendName);

}
