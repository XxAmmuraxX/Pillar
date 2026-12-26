// Light on its way through dust and fog. For a bulb in even dust one can work out how bright each pixel has to be.

#include "Renderer3DFixture.h"

#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/Renderer.h"

#include <cmath>

namespace BackendTests {

    namespace {

        constexpr uint32_t kWide = 96;
        constexpr float kFar = 5.0f, kHalf = 3.0f; // The camera is 5 metres in front of the middle, where it sees 6 metres.

        class BeamTest : public Renderer3DTest
        {
        protected:
            SceneView View;
            SceneLight Light;
            SceneLamp Bulb;
            SceneFog Fog;
            bool IsFlat = false;
            std::shared_ptr<Material> Black;

            void SetUp() override
            {
                Renderer3DTest::SetUp();
                Target = Framebuffer::Create({ kWide, kWide });
                Black = Paint({ 0, 0, 0, 1 });
                Light.Intensity = Light.AmbientIntensity = 0.0f;
                Bulb.Intensity = 2.0f;
                Bulb.Range = 60.0f;
                Bulb.Size = 0.1f;
                Fog.Density = 0.0f;
                Fog.Color = glm::vec3(0.0f);
                Look();
            }
            void TearDown() override
            {
                Black.reset();
                Renderer3DTest::TearDown();
            }

            void Look()
            {
                const LightBeams beams = View.Beams.IsOn() ? View.Beams : Even();
                View = { glm::translate(glm::mat4(1.0f), { 0, 0, -kFar }), IsFlat ? OrthographicProjection(-kHalf, kHalf, -kHalf, kHalf, 0, 100) :
                                                                                PerspectiveProjection(2.0f * std::atan(kHalf / kFar), 1.0f, 0.1f) };
                View.Beams = beams;
            }
            static LightBeams Even()
            {
                LightBeams beams;
                beams.Strength = 1.0f;
                beams.Dust = 0.1f;
                beams.Forward = beams.Uneven = 0.0f;
                return beams;
            }
            // Always as bright as this
            static std::shared_ptr<Material> Paint(const glm::vec4& color, MaterialSurface surface = MaterialSurface::Solid)
            {
                MaterialData data;
                data.Shading = MaterialShading::Unlit;
                data.BaseColor = color;
                data.Surface = surface;
                return Material::Create(data);
            }
            static glm::mat4 Block(const glm::vec3& middle, const glm::vec3& size) { return glm::scale(glm::translate(glm::mat4(1.0f), middle), size); }
            void DrawWall(float z) { Renderer3D::DrawMesh(*Cube, 0, *Black, Block({ 0, 0, z - 0.5f }, { 40, 40, 1 })); }

            // How bright each pixel is, as light
            std::vector<float> Draw(const std::function<void()>& draw)
            {
                std::shared_ptr<const PixelReadback> pixels;
                Frame([&] {
                    Renderer3D::BeginScene(View, Light);
                    Renderer3D::AddLamp(Bulb);
                    if (Fog.Density > 0.0f)
                        Renderer3D::SetFog(Fog);
                    draw();
                    Renderer3D::EndScene(*Commands, { kWide, kWide });
                    RenderPassInfo pass;
                    pass.Target = Target.get();
                    pass.ClearColor = pass.ClearDepth = true;
                    Commands->BeginRenderPass(pass);
                    Renderer3D::Composite(*Commands);
                    Commands->EndRenderPass();
                    pixels = Commands->ReadPixels(*Target, 0, 0, kWide, kWide);
                });
                Renderer::GetDevice()->WaitIdle();
                std::vector<float> result(kWide * kWide);
                if (!pixels || !pixels->IsReady())
                    ADD_FAILURE() << "No picture came back.";
                else
                    for (size_t i = 0; i < result.size(); ++i)
                        result[i] = SrgbToLinear(glm::vec3(static_cast<float>(pixels->Data[i * 4]) / 255.0f)).r;
                return result;
            }
            // At this place of the plane through the middle, in metres. The average of rows that may go up or down is the same.
            static float At(const std::vector<float>& picture, float x, float y = 0.0f)
            {
                const auto pixel = [](float at) { return std::clamp(int((at / (2.0f * kHalf) + 0.5f) * kWide), 0, int(kWide) - 1); };
                return picture[pixel(y) * kWide + pixel(x)];
            }

            // What the air must throw back to the camera on the way through this place, up to a wall at z
            float WorkOut(float x, float y, float z) const
            {
                const glm::vec3 from = IsFlat ? glm::vec3(x, y, kFar) : glm::vec3(0, 0, kFar);
                const glm::vec3 way = glm::normalize(glm::vec3(x, y, 0) - from);
                const float far = (z - kFar) / way.z;
                constexpr int steps = 20000;
                float sum = 0.0f;
                for (int i = 0; i < steps; ++i)
                {
                    const float distance = (i + 0.5f) / steps * far;
                    const glm::vec3 place = from + way * distance, out = place - Bulb.Position;
                    const float squared = glm::dot(out, out), away = std::sqrt(squared);
                    const float window = std::clamp(1.0f - squared * squared / std::pow(Bulb.Range, 4.0f), 0.0f, 1.0f);
                    float beam = 1.0f;
                    if (Bulb.OuterAngle > 0.0f)
                        beam = std::clamp((glm::dot(out / away, glm::normalize(Bulb.Direction)) - std::cos(Bulb.OuterAngle)) / (std::cos(Bulb.InnerAngle) - std::cos(Bulb.OuterAngle)), 0.0f, 1.0f);
                    const float g = View.Beams.Forward, straight = -glm::dot(out / away, way);
                    const float turned = 0.35f + 0.65f * (1.0f - g * g) / std::pow(1.0f + g * g - 2.0f * g * straight, 1.5f);
                    sum += window * window * beam * beam * turned * (View.Beams.Dust + Fog.Density) * std::exp(-Fog.Density * distance) / (squared + Bulb.Size * Bulb.Size);
                }
                return Bulb.Intensity * View.Beams.Strength * 0.25f * sum * far / steps;
            }
        };

    }

    TEST_P(BeamTest, ClearAirShowsNothing)
    {
        const auto grey = Paint({ 0.4f, 0.4f, 0.4f, 1 });
        const auto draw = [&] { Renderer3D::DrawMesh(*Cube, 0, *grey, Block({ 1.5f, 0, -1 }, { 3, 3, 1 })); };
        View.Beams.Dust = 0.0f;
        const auto clear = Draw(draw);
        View.Beams.Strength = 0.0f;
        const auto off = Draw(draw);
        EXPECT_EQ(Renderer3D::GetStats().Beams, 0u);
        for (size_t i = 0; i < off.size(); ++i)
            ASSERT_NEAR(clear[i], off[i], 0.004f) << i;
    }

    TEST_P(BeamTest, ABulbInDustGlowsAsMuchAsItShould)
    {
        for (const bool isFlat : { false, true })
            for (const uint32_t samples : { 1u, 4u })
                for (const float wall : { -4.0f, 1.0f }) // Behind the bulb and in front of it
                    for (const float forward : { 0.0f, 0.5f })
                    {
                        Renderer3D::GetOptions().Samples = samples;
                        IsFlat = isFlat;
                        View.Beams.Forward = forward;
                        Look();
                        const auto picture = Draw([&] { DrawWall(wall); });
                        EXPECT_EQ(Renderer3D::GetStats().Beams, 1u);
                        for (const glm::vec2 at : { glm::vec2(0.53f, 0.0f), glm::vec2(1.03f, 0.0f), glm::vec2(-1.47f, 1.47f), glm::vec2(2.5f, 0.0f) })
                        {
                            const float expected = WorkOut(at.x, at.y, wall);
                            EXPECT_NEAR(At(picture, at.x, at.y), expected, 0.05f * expected + 0.003f)
                                << "flat " << isFlat << ", samples " << samples << ", wall " << wall << ", forward " << forward << ", at " << at.x << " " << at.y;
                        }
                    }
    }

    TEST_P(BeamTest, ABeamStaysInItsCone)
    {
        Bulb.Position = { 0, 2.8f, 0 };
        Bulb.Direction = { 0, -1, 0 };
        Bulb.OuterAngle = 0.5f;
        Bulb.InnerAngle = 0.4f;
        Bulb.Intensity = 20.0f;
        // From the side, from inside of the beam, and from above the lamp, where only the other half of the cone would be
        const auto picture = Draw([&] { DrawWall(-4.0f); });
        const bool isUp = At(picture, 0, 1.5f) > At(picture, 0, 2.95f) && At(picture, 1.6f, -2.5f) > 0.01f;
        const auto see = [&](float x, float y) { return At(picture, x, isUp ? y : -y); };
        for (const glm::vec2 at : { glm::vec2(0.03f, 1.53f), glm::vec2(0.03f, 0.03f), glm::vec2(0.72f, 0.03f), glm::vec2(0.03f, -2.03f), glm::vec2(1.6f, -2.03f) })
        {
            const float expected = WorkOut(at.x, at.y, -4.0f);
            EXPECT_NEAR(see(at.x, at.y), expected, 0.06f * expected + 0.004f) << at.x << " " << at.y;
        }
        EXPECT_LT(see(2.5f, 0.5f), 0.002f);
        EXPECT_LT(see(-2.0f, 1.0f), 0.002f);
        Bulb.Position = { 0, 0, kFar + 1.0f };
        Bulb.Direction = { 0, 0, -1 };
        EXPECT_NEAR(At(Draw([&] { DrawWall(-4.0f); }), 0.03f, 0.03f), WorkOut(0.03f, 0.03f, -4.0f), 0.02f);
        Bulb.Direction = { 0, 0, 1 };
        EXPECT_LT(At(Draw([&] { DrawWall(-4.0f); }), 0.03f, 0.03f), 0.002f);
    }

    TEST_P(BeamTest, ThingsThrowShadowsThroughTheAir)
    {
        Bulb.CastsShadows = true;
        Bulb.Intensity = 6.0f;
        IsFlat = true; // So the board only hides itself.
        Look();
        const auto draw = [&] {
            DrawWall(-4.0f);
            Renderer3D::DrawMesh(*Cube, 0, *Black, Block({ 0.8f, 0, 0 }, { 0.1f, 1.0f, 6.0f }));
        };
        for (const BulbShadows way : { BulbShadows::SixPictures, BulbShadows::TwoBowls, BulbShadows::Rays })
        {
            if (!Renderer3D::Supports(way))
                continue;
            Renderer3D::GetOptions().Bulbs = way;
            const auto picture = Draw(draw);
            // To the right of the board there is only shadow, up to where its light passes above it.
            const float dark = At(picture, 1.8f), lit = At(picture, -1.8f), above = At(picture, 1.8f, 2.5f);
            EXPECT_NEAR(lit, WorkOut(-1.8f, 0.0f, -4.0f), 0.05f * lit) << int(way);
            EXPECT_LT(dark, 0.35f * lit) << int(way);
            EXPECT_GT(above, 0.4f * lit) << int(way);
            Bulb.CastsShadows = false;
            EXPECT_NEAR(At(Draw(draw), 1.8f), lit, 0.1f * lit) << int(way);
            Bulb.CastsShadows = true;
        }
    }

    TEST_P(BeamTest, TheSunShinesThroughAHole)
    {
        Bulb.Intensity = 0.0f;
        Light.Direction = { 0, -1, 0 };
        Light.Intensity = 2.0f;
        Light.Color = glm::vec3(1.0f);
        const auto draw = [&] {
            DrawWall(-4.0f);
            for (const float side : { -1.0f, 1.0f })
                Renderer3D::DrawMesh(*Cube, 0, *Black, Block({ side * 10.5f, 4.5f, 0 }, { 20.0f, 0.2f, 40.0f }));
        };
        const auto picture = Draw(draw);
        EXPECT_EQ(Renderer3D::GetStats().Beams, 1u);
        // The hole is one metre wide and as long as everything. The camera is below it, so in the middle all the way is lit.
        const float middle = At(picture, 0.03f);
        EXPECT_NEAR(middle, 2.0f * 0.25f * 0.1f * 9.0f, 0.03f);
        EXPECT_LT(At(picture, 2.0f), 0.4f * middle); // This way leaves the light soon.
        View.Beams.Sun = 0.5f;
        EXPECT_NEAR(At(Draw(draw), 0.03f), 0.5f * middle, 0.02f);
        Light.CastsShadows = false; // It would only make everything paler.
        EXPECT_LT(At(Draw(draw), 0.03f), 0.002f);
    }

    TEST_P(BeamTest, FogShowsLightAndHidesIt)
    {
        View.Beams.Dust = 0.0f;
        Fog.Density = 0.2f;
        const auto picture = Draw([&] { DrawWall(-4.0f); });
        for (const float x : { 0.53f, 1.03f, -2.03f })
        {
            const float expected = WorkOut(x, 0.0f, -4.0f);
            EXPECT_NEAR(At(picture, x), expected, 0.05f * expected + 0.003f) << x;
        }
    }

    TEST_P(BeamTest, NothingHasAnEdgeOfLight)
    {
        // A board close to the camera, in front of a glow. Its pixels only see the air in front of it, right up to its edge.
        Bulb.Position.x = 1.0f;
        for (const uint32_t samples : { 1u, 4u })
        {
            Renderer3D::GetOptions().Samples = samples;
            IsFlat = true;
            Look();
            const auto picture = Draw([&] {
                DrawWall(-4.0f);
                Renderer3D::DrawMesh(*Cube, 0, *Black, Block({ -1.5f, 0, 3.0f }, { 3.0f, 6.5f, 0.1f }));
            });
            const uint32_t row = kWide / 2 * kWide, edge = kWide / 2;
            for (uint32_t x = edge - 6; x < edge + 6; ++x)
            {
                const float at = ((x + 0.5f) / kWide - 0.5f) * 2.0f * kHalf, expected = WorkOut(at, 0.03f, x < edge ? 3.0f : -4.0f);
                if (x + 1 != edge && x != edge) // Those two may show both.
                    EXPECT_NEAR(picture[row + x], expected, 0.15f * expected + 0.004f) << samples << " samples, " << at;
            }
        }
    }

    TEST_P(BeamTest, GlassOnlyGetsWhatIsInFrontOfIt)
    {
        const auto glass = Paint({ 0, 0, 0, 1 }, MaterialSurface::SeeThrough);
        const auto see = [&](float z) {
            return At(Draw([&] {
                DrawWall(-4.0f);
                Renderer3D::DrawMesh(*Cube, 0, *glass, Block({ 0, 0, z }, { 6, 6, 0.02f }));
            }), 0.53f);
        };
        const float all = WorkOut(0.53f, 0, -4.0f);
        EXPECT_NEAR(see(-3.5f), all, 0.2f * all);
        EXPECT_NEAR(see(0.0f), 0.5f * all, 0.15f * all);
        EXPECT_LT(see(4.0f), 0.2f * all);
    }

    TEST_P(BeamTest, OneLampCanShowMoreThanOthers)
    {
        const auto see = [&](float inAir) {
            Bulb.InAir = inAir;
            return At(Draw([&] { DrawWall(-4.0f); }), 1.03f);
        };
        const float one = see(1.0f);
        EXPECT_NEAR(see(3.0f), 3.0f * one, 0.05f * one + 0.005f);
        EXPECT_LT(see(0.0f), 0.002f);
        EXPECT_EQ(Renderer3D::GetStats().Beams, 0u);
        Bulb.InAir = 1.0f;
        Bulb.Position = { 0, 100, 0 }; // Out of sight, with all its light
        see(1.0f);
        EXPECT_EQ(Renderer3D::GetStats().Beams, 0u);
    }

    TEST_P(BeamTest, UnevenAirIsAsBrightOnAverage)
    {
        const auto average = [](const std::vector<float>& picture) {
            float sum = 0.0f;
            for (const float one : picture)
                sum += one;
            return sum / picture.size();
        };
        const auto even = Draw([&] { DrawWall(-4.0f); });
        View.Beams.Uneven = 0.8f;
        const auto uneven = Draw([&] { DrawWall(-4.0f); });
        EXPECT_NEAR(average(uneven), average(even), 0.2f * average(even));
        float most = 0.0f;
        for (size_t i = 0; i < even.size(); ++i)
            most = std::max(most, std::abs(even[i] - uneven[i]));
        EXPECT_GT(most, 0.01f);
        View.Beams.Time = 20.0f; // It drifts.
        EXPECT_NE(Draw([&] { DrawWall(-4.0f); }), uneven);
    }

    TEST_P(BeamTest, NothingNeedsToBeBehindThem)
    {
        // No sky, no wall, nothing at all
        for (const uint32_t samples : { 1u, 4u })
            for (const bool isSmall : { false, true })
            {
                Renderer3D::GetOptions().Samples = samples;
                Renderer3D::GetOptions().SmallTarget = isSmall;
                const auto picture = Draw([] {});
                for (const float x : { 0.53f, 1.03f, -2.03f })
                {
                    const float expected = WorkOut(x, 0.0f, -70.0f);
                    EXPECT_NEAR(At(picture, x), expected, 0.06f * expected + 0.004f) << samples << " samples, small " << isSmall << ", at " << x;
                }
                // The same in a smaller picture, and with a glow that takes nothing away
                Renderer3D::GetOptions().Resolution = 0.75f;
                EXPECT_NEAR(At(Draw([] {}), 1.03f), At(picture, 1.03f), 0.02f) << samples;
                Renderer3D::GetOptions().Resolution = 1.0f;
                View.Finish.Glow = 0.02f;
                EXPECT_NEAR(At(Draw([] {}), 1.03f), At(picture, 1.03f), 0.02f) << samples;
                View.Finish.Glow = 0.0f;
            }
        // A board above the picture still throws its shadow into it.
        Bulb.Position = { 0, 9, 0 };
        Bulb.Direction = { 0, -1, 0 };
        Bulb.OuterAngle = 0.3f;
        Bulb.InnerAngle = 0.2f;
        Bulb.Intensity = 200.0f;
        Bulb.CastsShadows = true;
        const float lit = At(Draw([] {}), 0.03f), dark = At(Draw([&] { Renderer3D::DrawMesh(*Cube, 0, *Black, Block({ 0, 7.5f, 0 }, { 1.5f, 0.1f, 1.5f })); }), 0.03f);
        EXPECT_EQ(Renderer3D::GetStats().Culled, Renderer3D::GetStats().Meshes);
        EXPECT_GT(lit, 0.05f);
        EXPECT_LT(dark, 0.1f * lit);
    }

    TEST_P(BeamTest, TheXrayShowsOnlyThem)
    {
        const auto white = Paint({ 1, 1, 1, 1 });
        View.Xray.Shows = LightXray::Light::Air;
        const auto picture = Draw([&] { Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0, 0, -4.5f }, { 40, 40, 1 })); });
        const float expected = WorkOut(1.03f, 0.0f, -4.0f);
        EXPECT_NEAR(At(picture, 1.03f), expected, 0.05f * expected + 0.003f);
    }

    TEST_P(BeamTest, SettingsAreSavedAndUsed)
    {
        Scene scene("Dust");
        Entity camera = scene.CreateEntity("Camera");
        auto& lens = camera.AddComponent<CameraComponent>();
        lens.Projection = CameraProjection::Perspective;
        lens.Beams = { 0.8f, 0.03f, 0.4f, 0.2f, 33.0f, 0.7f, 12, 5.0f };
        const auto view = SceneRenderer::FindCamera(scene, 1.0f);
        ASSERT_TRUE(view.has_value());
        EXPECT_FLOAT_EQ(view->Beams.Dust, 0.03f);
        EXPECT_FLOAT_EQ(view->Beams.Time, 5.0f);
        Entity lamp = scene.CreateEntity("Lamp");
        lamp.AddComponent<LampComponent>().InAir = 2.5f;

        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        Entity loaded = scene.CreateEntity("Loaded");
        for (const auto& [name, from] : { std::pair("camera", camera), std::pair("lamp", lamp) })
        {
            const auto* registration = ComponentRegistry::Get().GetRegistration(name);
            ASSERT_NE(registration, nullptr);
            registration->Deserialize(loaded, registration->Serialize(from));
        }
        const LightBeams& beams = loaded.GetComponent<CameraComponent>().Beams;
        EXPECT_FLOAT_EQ(beams.Strength, 0.8f);
        EXPECT_FLOAT_EQ(beams.Dust, 0.03f);
        EXPECT_FLOAT_EQ(beams.Forward, 0.4f);
        EXPECT_FLOAT_EQ(beams.Uneven, 0.2f);
        EXPECT_FLOAT_EQ(beams.Reach, 33.0f);
        EXPECT_FLOAT_EQ(beams.Sun, 0.7f);
        EXPECT_EQ(beams.Steps, 12u);
        EXPECT_FLOAT_EQ(loaded.GetComponent<LampComponent>().InAir, 2.5f);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, BeamTest, ::testing::ValuesIn(Backends()), BackendName);

}
