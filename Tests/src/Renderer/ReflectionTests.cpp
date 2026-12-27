// Mirrors and shiny floors. What one sees in a perfect mirror is the same scene again, turned around behind it. So one can draw that
// as well, and compare.

#include "Renderer3DFixture.h"
#include "../Motions/BendingBar.h"

#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/BounceLight.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/RayScene.h"
#include "Pillar/Renderer/Renderer.h"

#include <cmath>

namespace BackendTests {

    using namespace MotionTests;

    namespace {

        constexpr uint32_t kWide = 128;

        glm::mat4 Block(const glm::vec3& middle, const glm::vec3& size, float turn = 0.0f)
        {
            return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), middle), glm::radians(turn), { 0, 1, 0 }), size);
        }

        class ReflectionTest : public Renderer3DTest
        {
        protected:
            using Picture = std::vector<Color>;
            // Everything behind a mirror at z = -3
            const glm::mat4 Behind = glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -6.0f }), { 1, 1, -1 });
            SceneView View;
            SceneLight Light;
            bool NeedsRays = true;

            void SetUp() override
            {
                Renderer3DTest::SetUp();
                if (!IsSkipped() && NeedsRays && !RayScene::IsSupported())
                    GTEST_SKIP() << "This graphics card can't send rays.";
                Target = Framebuffer::Create({ kWide, kWide });
                View = { glm::mat4(1.0f), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.05f) };
                View.Mirrors.Strength = 1.0f;
                Light.Intensity = Light.AmbientIntensity = 0.0f;
                Light.AmbientColor = glm::vec3(1.0f);
            }

            void TearDown() override
            {
                m_Looks.clear();
                Mirrors().reset();
                Renderer3DTest::TearDown();
            }

            static std::shared_ptr<Material> Mirror(float roughness = 0.0f, const glm::vec3& color = glm::vec3(1.0f))
            {
                MaterialData data;
                data.Metallic = 1.0f;
                data.Roughness = roughness;
                data.BaseColor = glm::vec4(color, 1.0f);
                return Material::Create(data);
            }
            static std::shared_ptr<Material> Paint(const glm::vec3& color, const glm::vec3& glow = glm::vec3(0.0f))
            {
                MaterialData data;
                data.Roughness = 1.0f;
                data.BaseColor = glm::vec4(color, 1.0f);
                data.Emissive = glow;
                return Material::Create(data);
            }

            Picture Draw(const std::function<void()>& draw)
            {
                std::shared_ptr<const PixelReadback> pixels;
                Frame([&] {
                    Renderer3D::BeginScene(View, Light);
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
                Picture result(kWide * kWide);
                if (pixels && pixels->IsReady())
                    std::memcpy(result.data(), pixels->Data.data(), result.size() * sizeof(Color));
                else
                    ADD_FAILURE() << "No picture came back.";
                return result;
            }
            static const Color& At(const Picture& picture, uint32_t x, uint32_t y) { return picture[y * kWide + x]; }
            // Which part of the pixels differs by more than that, and by how much all differ on average
            static std::pair<float, float> Compare(const Picture& a, const Picture& b, int allowed)
            {
                int wrong = 0;
                float sum = 0.0f;
                for (size_t i = 0; i < a.size(); ++i)
                {
                    int most = 0;
                    for (int channel = 0; channel < 3; ++channel)
                        most = std::max(most, std::abs(int(a[i][channel]) - int(b[i][channel])));
                    wrong += most > allowed;
                    sum += most;
                }
                return { float(wrong) / a.size(), sum / a.size() };
            }
            static void DrawMirror(Material& look, float z = -3.0f) { Renderer3D::DrawMesh(*Mirrors(), 0, look, Block({ 0, 0, z }, { 12, 12, 1 }), Renderer3D::NoObject, false); }
            static std::shared_ptr<Mesh>& Mirrors() { static std::shared_ptr<Mesh> quad; return quad; }

            // The scene seen in the mirror, and then the scene behind it. Draw gets where everything is, and the way the light goes.
            void ExpectSame(const std::function<void(const glm::mat4&)>& draw, int allowed, float mostWrong, const char* what)
            {
                Mirrors() = Quad;
                const auto mirror = Mirror();
                const auto seen = Draw([&] {
                    draw(glm::mat4(1.0f));
                    DrawMirror(*mirror);
                });
                const SceneLight light = Light;
                const Reflections mirrors = std::exchange(View.Mirrors, Reflections());
                Light.Direction = glm::mat3(Behind) * Light.Direction;
                const auto expected = Draw([&] { draw(Behind); });
                Light = light;
                View.Mirrors = mirrors;
                Mirrors().reset();
                const auto [wrong, average] = Compare(seen, expected, allowed);
                EXPECT_LT(wrong, mostWrong) << what;
                EXPECT_LT(average, 5.0f) << what;
                int brightest = 0;
                for (const Color& one : expected)
                    brightest = std::max<int>(brightest, std::max({ one[0], one[1], one[2] }));
                EXPECT_GT(brightest, 60) << what << ": there has to be something to see.";
            }

            // Things of several colours in front of the mirror, beside and behind the camera
            void DrawThings(const glm::mat4& where)
            {
                const auto red = Paint({ 0.9f, 0.2f, 0.1f }), green = Paint({ 0.2f, 0.8f, 0.3f }), white = Paint(glm::vec3(0.85f));
                m_Looks = { red, green, white };
                Renderer3D::DrawMesh(*Cube, 0, *white, where * Block({ 0, 0, 4.0f }, { 14.0f, 14.0f, 0.2f }));
                Renderer3D::DrawMesh(*Cube, 0, *red, where * Block({ -1.5f, 0.6f, 1.5f }, { 0.8f, 1.2f, 0.8f }, 30.0f));
                Renderer3D::DrawMesh(*Cube, 0, *green, where * Block({ 1.4f, -0.8f, -0.8f }, { 0.7f, 0.5f, 0.9f }, 60.0f));
            }
            std::vector<std::shared_ptr<Material>> m_Looks; // They have to live until the picture is done.
        };

    }

    TEST_P(ReflectionTest, AMirrorShowsTheSceneTurnedAround)
    {
        Light.AmbientIntensity = 0.6f;
        ExpectSame([&](const glm::mat4& where) { DrawThings(where); }, 12, 0.03f, "Light from everywhere");

        Light.AmbientIntensity = 0.05f;
        Light.Intensity = 0.8f;
        Light.Direction = { 0.5f, -0.6f, 0.9f };
        ExpectSame([&](const glm::mat4& where) { DrawThings(where); }, 14, 0.05f, "A sun, with shadows");
    }

    TEST_P(ReflectionTest, LampsAndTheirShadowsAreInTheMirror)
    {
        for (const auto bulbs : { BulbShadows::SixPictures, BulbShadows::TwoBowls, BulbShadows::Rays })
        {
            Renderer3D::GetOptions().Bulbs = bulbs;
            ExpectSame([&](const glm::mat4& where) {
                SceneLamp lamp;
                lamp.Position = where * glm::vec4(0.4f, 1.2f, -0.6f, 1.0f);
                lamp.Range = 12.0f;
                lamp.Intensity = 6.0f;
                Renderer3D::AddLamp(lamp);
                SceneLamp beam;
                beam.Position = where * glm::vec4(-2.2f, 2.0f, 1.0f, 1.0f);
                beam.Direction = glm::mat3(where) * glm::vec3(1.0f, -0.6f, 1.2f);
                beam.OuterAngle = 0.7f;
                beam.InnerAngle = 0.4f;
                beam.Color = { 0.3f, 0.5f, 1.0f };
                beam.Intensity = 9.0f;
                Renderer3D::AddLamp(beam);
                DrawThings(where);
            }, 14, 0.06f, bulbs == BulbShadows::Rays ? "Rays" : bulbs == BulbShadows::TwoBowls ? "Two pictures" : "Six pictures");
        }
    }

    TEST_P(ReflectionTest, FogAndSkyAreInTheMirror)
    {
        Light.AmbientIntensity = 0.7f;
        ExpectSame([&](const glm::mat4& where) {
            SceneFog fog;
            fog.Density = 0.12f;
            fog.Color = { 0.3f, 0.5f, 0.7f };
            Renderer3D::SetFog(fog);
            DrawThings(where);
        }, 12, 0.03f, "Fog");
        Light.AmbientIntensity = 0.4f;
        ExpectSame([&](const glm::mat4& where) {
            SceneSky sky;
            sky.SunSize = sky.SunGlow = 0.0f;
            sky.ZenithColor = { 0.1f, 0.3f, 0.9f };
            sky.HorizonColor = { 0.9f, 0.6f, 0.3f };
            Renderer3D::SetSky(sky);
            const auto red = Paint({ 0.9f, 0.2f, 0.1f });
            m_Looks = { red };
            Renderer3D::DrawMesh(*Cube, 0, *red, where * Block({ -0.8f, 0.0f, 2.0f }, glm::vec3(0.8f), 30.0f));
        }, 12, 0.03f, "Sky");
    }

    TEST_P(ReflectionTest, PicturesAndHolesAreInTheMirror)
    {
        // Four fields of different colours, and one of them is a hole.
        const auto picture = Texture2D::Create(4, 4);
        Color pixels[16];
        for (int i = 0; i < 16; ++i)
            pixels[i] = i % 4 < 2 ? (i < 8 ? Color{ 255, 30, 30, 255 } : Color{ 30, 255, 30, 255 }) : i < 8 ? Color{ 40, 60, 255, 255 } : Color{ 255, 255, 255, 0 };
        picture->SetData(pixels, sizeof(pixels));
        MaterialData data;
        data.Roughness = 1.0f;
        data.Surface = MaterialSurface::Cutout;
        data.TwoSided = true;
        data.BaseColorTexture = AssetRegistry::Get().Add(picture);
        const auto holes = Material::Create(data);
        data = {};
        data.BaseColor = { 0, 0, 0, 1 };
        data.Roughness = 1.0f;
        data.Emissive = glm::vec3(1.0f);
        data.EmissiveTexture = AssetRegistry::Get().Add(picture);
        const auto screen = Material::Create(data);
        Light.AmbientIntensity = 0.8f;
        ExpectSame([&](const glm::mat4& where) {
            const auto grey = Paint(glm::vec3(0.4f));
            m_Looks = { grey };
            Renderer3D::DrawMesh(*Cube, 0, *grey, where * Block({ 0, 0, 5.0f }, { 14.0f, 14.0f, 0.2f }));
            Renderer3D::DrawMesh(*Quad, 0, *holes, where * Block({ -1.2f, 0, 1.0f }, glm::vec3(2.0f), 20.0f));
            Renderer3D::DrawMesh(*Cube, 0, *screen, where * Block({ 1.4f, 0, 1.0f }, { 1.6f, 1.6f, 0.1f }, -20.0f));
        }, 14, 0.06f, "Pictures");
    }

    TEST_P(ReflectionTest, GlassIsInTheMirrorInFrontOfWhatIsBehindIt)
    {
        MaterialData data;
        data.Surface = MaterialSurface::SeeThrough;
        data.BaseColor = { 0.2f, 0.4f, 1.0f, 0.5f };
        data.Roughness = 1.0f;
        const auto glass = Material::Create(data);
        Light.AmbientIntensity = 0.7f;
        ExpectSame([&](const glm::mat4& where) {
            DrawThings(where);
            Renderer3D::DrawMesh(*Cube, 0, *glass, where * Block({ -0.6f, 0.0f, 0.6f }, { 2.2f, 2.0f, 0.1f }));
        }, 14, 0.05f, "Glass");
        Light.CastsShadows = false;
        Light.AmbientIntensity = 0.1f;
        Light.Intensity = 0.8f;
        Light.Direction = { 0.5f, -0.6f, 0.9f };
        ExpectSame([&](const glm::mat4& where) { DrawThings(where); }, 14, 0.05f, "A sun without shadows");
    }

    TEST_P(ReflectionTest, WhatBendsIsInTheMirrorWhereItIs)
    {
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        Light.AmbientIntensity = 0.5f;
        ExpectSame([&](const glm::mat4& where) {
            const auto red = Paint({ 0.9f, 0.3f, 0.2f });
            m_Looks = { red, Paint(glm::vec3(0.3f)) };
            Renderer3D::DrawMesh(*Cube, 0, *m_Looks[1], where * Block({ 0, 0, 4.0f }, { 14.0f, 14.0f, 0.2f }));
            const glm::mat4 lower = where * Block({ 0.2f, -0.8f, 0.8f }, glm::vec3(0.9f), 20.0f);
            const glm::mat4 upper = lower * glm::rotate(glm::translate(glm::mat4(1.0f), { 0, 1, 0 }), 0.9f, { 0, 0, 1 });
            Renderer3D::DrawMesh(*bar, 0, *red, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)), Renderer3D::Transform(glm::transpose(upper)) });
        }, 16, 0.03f, "A bar");
    }

    TEST_P(ReflectionTest, LightThatBouncedIsInTheMirror)
    {
        if (!BounceLight::IsSupported())
            GTEST_SKIP();
        Mirrors() = Quad;
        const auto mirror = Mirror(), glows = Paint(glm::vec3(0.0f), glm::vec3(1.0f)), white = Paint(glm::vec3(0.8f));
        const auto see = [&](bool bounces) {
            BounceLight light;
            light.Use.Spacing = 0.5f;
            View.Bounces = bounces ? &light : nullptr;
            Picture last;
            for (int i = 0; i < (bounces ? 40 : 1); ++i)
                last = Draw([&] {
                    // The only light comes from a plate that one doesn't see. It lights a wall behind the camera.
                    Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0, 0, 3.0f }, { 12.0f, 12.0f, 0.2f }));
                    Renderer3D::DrawMesh(*Cube, 0, *glows, Block({ 0, 3.5f, 1.5f }, { 3.0f, 0.1f, 1.0f }));
                    DrawMirror(*mirror);
                });
            View.Bounces = nullptr;
            return At(last, kWide / 2, kWide / 2)[0];
        };
        EXPECT_EQ(see(false), 0);
        EXPECT_GT(see(true), 25);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, RoughSurfacesBlurMoreWhatIsFartherAway)
    {
        // A wall that is half white. How many pixels its edge takes in a mirror
        Mirrors() = Quad;
        const auto glows = Paint(glm::vec3(0.0f), glm::vec3(1.0f));
        const auto edge = [&](float roughness, float distance, float spread = 1.0f) {
            const auto mirror = Mirror(roughness);
            View.Mirrors.Spread = spread;
            const auto picture = Draw([&] {
                Renderer3D::DrawMesh(*Cube, 0, *glows, Block({ 10.0f, 0, distance - 3.0f }, { 20.0f, 20.0f, 0.01f }));
                DrawMirror(*mirror);
            });
            const auto light = [&](uint32_t x) { return SrgbToLinear(glm::vec3(At(picture, x, kWide / 2)[0] / 255.0f)).r; };
            int count = 0;
            for (uint32_t x = 0; x < kWide; ++x)
                count += light(x) > 0.08f * light(kWide - 1) && light(x) < 0.92f * light(kWide - 1);
            return count;
        };
        const int sharp = edge(0.0f, 5.0f), near = edge(0.3f, 0.3f), far = edge(0.3f, 5.0f), rougher = edge(0.4f, 5.0f);
        EXPECT_LE(sharp, 2);
        EXPECT_LT(near, far / 2);
        EXPECT_GT(far, 8);
        EXPECT_GT(rougher, far);
        EXPECT_LE(edge(0.3f, 5.0f, 0.0f), 2) << "Without any spread, everything is a perfect mirror.";
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, GlassMirrorsAndSolidThingsHideIt)
    {
        MaterialData data;
        data.Surface = MaterialSurface::SeeThrough;
        data.BaseColor = { 0.0f, 0.0f, 0.0f, 1.0f };
        data.Metallic = 0.0f;
        data.Roughness = 0.02f;
        const auto glass = Material::Create(data), glows = Paint(glm::vec3(0.0f), glm::vec3(1.0f)), black = Paint(glm::vec3(0.0f));
        const auto see = [&](bool hasLight) {
            return Draw([&] {
                if (hasLight)
                    Renderer3D::DrawMesh(*Cube, 0, *glows, Block({ 0, 0, 3.0f }, { 20.0f, 20.0f, 0.1f }));
                Renderer3D::DrawMesh(*Quad, 0, *glass, Block({ 0, 0, -3.0f }, { 12.0f, 12.0f, 1.0f }));
                Renderer3D::DrawMesh(*Cube, 0, *black, Block({ 1.0f, 0, -2.0f }, { 2.0f, 9.0f, 0.1f }));
            });
        };
        const auto lit = see(true), dark = see(false);
        // Glass gives back 4 % of what comes straight at it. As a colour, that is 56.
        EXPECT_NEAR(At(lit, kWide / 4, kWide / 2)[0], 56, 8);
        EXPECT_EQ(At(dark, kWide / 4, kWide / 2)[0], 0);
        EXPECT_LE(At(lit, kWide * 3 / 4, kWide / 2)[0], 2) << "Something solid is in front of it.";
        EXPECT_GT(Renderer3D::GetStats().MirrorDrawCalls, 0u);
    }

    TEST_P(ReflectionTest, ALampIsInAMirrorOnlyOnce)
    {
        // The bulb is there as a thing that glows, and as a lamp. A mirror shows the thing, and a rough surface the highlight of the lamp.
        MaterialData data;
        data.BaseColor = { 0, 0, 0, 1 };
        data.Emissive = glm::vec3(1.0f);
        data.EmissiveStrength = 0.5f;
        data.GivesLight = false;
        const auto bulb = Material::Create(data);
        Mirrors() = Quad;
        const auto see = [&](Material& mirror, bool hasBulb, bool hasLamp) {
            const auto picture = Draw([&] {
                if (hasLamp)
                {
                    SceneLamp lamp;
                    lamp.Position = { 0, 0, 1.0f };
                    lamp.Range = 20.0f;
                    lamp.CastsShadows = false;
                    lamp.Intensity = 0.2f;
                    Renderer3D::AddLamp(lamp);
                }
                if (hasBulb)
                    Renderer3D::DrawMesh(*Cube, 0, *bulb, Block({ 0, 0, 1.0f }, glm::vec3(0.6f)), Renderer3D::NoObject, false);
                DrawMirror(mirror);
            });
            return int(At(picture, kWide / 2, kWide / 2)[0]);
        };
        const auto smooth = Mirror(0.0f), rough = Mirror(0.3f);
        EXPECT_GT(see(*smooth, true, true), 150);
        EXPECT_NEAR(see(*smooth, true, true), see(*smooth, true, false), 3);
        EXPECT_LE(see(*smooth, false, true), 3);
        EXPECT_GT(see(*rough, false, true), 20);
        EXPECT_NEAR(see(*rough, true, true), see(*rough, false, true), 3);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, ABulbDrawsStreaksWhereItsBeamDoesntGo)
    {
        // A street lamp shines down. Wet ground outside of its beam still shows the bulb, but not twice inside of it.
        MaterialData data;
        data.BaseColor = { 0, 0, 0, 1 };
        data.Emissive = glm::vec3(1.0f);
        data.EmissiveStrength = 0.5f;
        data.GivesLight = false;
        const auto bulb = Material::Create(data), rough = Mirror(0.22f);
        Mirrors() = Quad;
        const auto see = [&](const glm::vec3& way, bool hasBulb) {
            const auto picture = Draw([&] {
                SceneLamp lamp;
                lamp.Position = { 0, 0, 1.0f };
                lamp.Direction = way;
                lamp.OuterAngle = 0.9f;
                lamp.InnerAngle = 0.8f;
                lamp.Range = 40.0f;
                lamp.CastsShadows = false;
                lamp.Intensity = 0.2f;
                Renderer3D::AddLamp(lamp);
                if (hasBulb)
                    Renderer3D::DrawMesh(*Cube, 0, *bulb, Block({ 0, 0, 1.0f }, glm::vec3(1.0f)), Renderer3D::NoObject, false);
                DrawMirror(*rough);
            });
            return int(At(picture, kWide / 2, kWide / 2)[0]);
        };
        const glm::vec3 down(0, -1, 0), here(0, 0, -1);
        EXPECT_LE(see(down, false), 1);
        EXPECT_GT(see(down, true), 60);
        EXPECT_NEAR(see(here, true), see(here, false), 6);
    }

    // A small bulb far away, as over a wet street, and its lamp a little below it. Left is what covers the left half of the wall, or null.
    static const glm::vec3 kBulb(0.0f, 1.0f, 1.5f);
    static MaterialData GlowingBulb(float strength)
    {
        MaterialData data;
        data.BaseColor = { 0, 0, 0, 1 };
        data.Emissive = glm::vec3(1.0f);
        data.EmissiveStrength = strength;
        data.GivesLight = false;
        return data;
    }
    static SceneLamp LampThatLooksAway(float intensity = 0.2f)
    {
        SceneLamp lamp;
        lamp.Position = kBulb - glm::vec3(0, 0.15f, 0);
        lamp.Direction = { 0, 1, 0 };
        lamp.OuterAngle = 0.5f;
        lamp.InnerAngle = 0.4f;
        lamp.Range = 40.0f;
        lamp.CastsShadows = false;
        lamp.Intensity = intensity;
        return lamp;
    }

    TEST_P(ReflectionTest, ASmallBulbMakesAsMuchLightAsRaysWouldFind)
    {
        // Without a lamp that stands for the bulb, rays find it and what they find gets blurred. That works well for a surface that isn't
        // too rough. With the lamp, it is worked out for each pixel. Both must be about as bright.
        const auto rough = Mirror(0.2f);
        Mirrors() = Quad;
        const auto see = [&](bool hasLamp) {
            MaterialData data = GlowingBulb(12.0f);
            data.GivesLight = !hasLamp;
            const auto bulb = Material::Create(data);
            const auto picture = Draw([&] {
                if (hasLamp)
                    Renderer3D::AddLamp(LampThatLooksAway());
                Renderer3D::DrawMesh(*Cube, 0, *bulb, Block(kBulb, glm::vec3(0.16f)), Renderer3D::NoObject, false);
                DrawMirror(*rough);
            });
            float sum = 0.0f;
            for (const Color& pixel : picture)
                sum += SrgbToLinear(glm::vec3(pixel[0] / 255.0f)).r;
            return sum;
        };
        const float found = see(false), workedOut = see(true);
        EXPECT_GT(found, 5.0f);
        EXPECT_GT(workedOut, found * 0.6f);
        EXPECT_LT(workedOut, found * 1.7f);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, ABulbInAPuddleDoesntShineOnTheGroundAroundIt)
    {
        // The left half of a rough wall is a mirror in which one sees the bulb, or it isn't. For the right half, that must not matter.
        const auto bulb = Material::Create(GlowingBulb(30.0f)), rough = Mirror(0.3f), smooth = Mirror(0.0f);
        Mirrors() = Quad;
        const auto see = [&](bool hasPuddle) {
            return Draw([&] {
                Renderer3D::AddLamp(LampThatLooksAway());
                Renderer3D::DrawMesh(*Cube, 0, *bulb, Block(kBulb - glm::vec3(0.25f, 0, 0), glm::vec3(0.16f)), Renderer3D::NoObject, false);
                Renderer3D::DrawMesh(*Quad, 0, hasPuddle ? *smooth : *rough, Block({ -3, 0, -3 }, { 6, 12, 1 }), Renderer3D::NoObject, false);
                Renderer3D::DrawMesh(*Quad, 0, *rough, Block({ 3, 0, -3 }, { 6, 12, 1 }), Renderer3D::NoObject, false);
            });
        };
        const auto with = see(true), without = see(false);
        int most = 0, brightest = 0, bulbPixels = 0;
        for (uint32_t y = 0; y < kWide; ++y)
        {
            for (uint32_t x = kWide / 2 + 1; x < kWide; ++x)
            {
                most = std::max(most, std::abs(int(At(with, x, y)[0]) - int(At(without, x, y)[0])));
                brightest = std::max(brightest, int(At(with, x, y)[0]));
            }
            for (uint32_t x = 0; x < kWide / 2; ++x)
                bulbPixels += At(with, x, y)[0] == 255;
        }
        EXPECT_GT(bulbPixels, 4) << "One must see the bulb in the left half.";
        EXPECT_GT(brightest, 40) << "The rough half has a streak of its own.";
        EXPECT_LE(most, 3);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, SomethingInBetweenHidesABulb)
    {
        const auto bulb = Material::Create(GlowingBulb(30.0f)), rough = Mirror(0.3f), black = Paint(glm::vec3(0.0f));
        Mirrors() = Quad;
        const auto see = [&](bool isHidden) {
            const auto picture = Draw([&] {
                Renderer3D::AddLamp(LampThatLooksAway());
                Renderer3D::DrawMesh(*Cube, 0, *bulb, Block(kBulb, glm::vec3(0.16f)), Renderer3D::NoObject, false);
                if (isHidden)
                    Renderer3D::DrawMesh(*Cube, 0, *black, Block({ 0, 0, 0.6f }, { 12, 12, 0.1f }), Renderer3D::NoObject, false);
                DrawMirror(*rough);
            });
            int brightest = 0;
            for (const Color& pixel : picture)
                brightest = std::max(brightest, int(pixel[0]));
            return brightest;
        };
        EXPECT_GT(see(false), 60);
        EXPECT_LE(see(true), 1);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, LightInTheAirIsInTheMirror)
    {
        View.Beams.Strength = 1.0f;
        View.Beams.Dust = 0.05f;
        View.Beams.Uneven = 0.0f;
        // Its light stays behind the camera, so that one only sees it in the mirror.
        ExpectSame([&](const glm::mat4& where) {
            SceneLamp beam;
            beam.Position = where * glm::vec4(0.3f, 1.6f, 1.6f, 1.0f);
            beam.Direction = glm::mat3(where) * glm::vec3(0.0f, -1.0f, 0.1f);
            beam.OuterAngle = 0.45f;
            beam.InnerAngle = 0.3f;
            beam.Intensity = 30.0f;
            beam.Range = 12.0f;
            Renderer3D::AddLamp(beam);
        }, 16, 0.05f, "A beam");
    }

    TEST_P(ReflectionTest, RoughThingsAloneCostNothing)
    {
        Light.AmbientIntensity = 0.5f;
        Light.Intensity = 0.7f;
        const auto draw = [&] { DrawThings(Behind); };
        const auto with = Draw(draw);
        EXPECT_EQ(Renderer3D::GetStats().MirrorDrawCalls, 0u);
        EXPECT_EQ(Renderer3D::GetStats().RayThings, 0u);
        View.Mirrors = {};
        EXPECT_EQ(Compare(with, Draw(draw), 0).first, 0.0f);
    }

    TEST_P(ReflectionTest, ThingsWithoutShadowsAreInItButHideNoLight)
    {
        // One thing has no shadow. The mirror shows it, and the wall behind it is as bright as if it wasn't there.
        Mirrors() = Quad;
        const auto mirror = Mirror(), red = Paint({ 1.0f, 0.1f, 0.1f }), white = Paint(glm::vec3(0.8f));
        Light.Intensity = 0.8f;
        Light.Direction = { 1.0f, 0.0f, 1.0f };
        const auto see = [&](bool hasThing) {
            return Draw([&] {
                Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0, 0, 4.0f }, { 20.0f, 14.0f, 0.2f }));
                if (hasThing)
                    Renderer3D::DrawMesh(*Cube, 0, *red, Block({ 0, 0, 2.0f }, glm::vec3(1.0f)), Renderer3D::NoObject, false);
                DrawMirror(*mirror);
            });
        };
        const auto with = see(true), without = see(false);
        EXPECT_LT(At(with, kWide / 2, kWide / 2)[1], At(without, kWide / 2, kWide / 2)[1] / 2);
        // Its shadow would be 1.9 metres to the right of it.
        const auto right = static_cast<uint32_t>(kWide / 2 + kWide / 2 * (1.9f / 10.0f) / std::tan(glm::radians(30.0f)));
        EXPECT_NEAR(At(with, right, kWide / 2)[1], At(without, right, kWide / 2)[1], 2);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, WorksWithoutPerspectiveAndWithSamples)
    {
        Light.AmbientIntensity = 0.6f;
        View = { glm::lookAt(glm::vec3(0.3f, 0.2f, 0.0f), glm::vec3(0.3f, 0.2f, -1.0f), glm::vec3(0, 1, 0)), OrthographicProjection(-2, 2, -2.2f, 1.8f, 0, 100) };
        View.Mirrors.Strength = 1.0f;
        for (const uint32_t samples : { 1u, 4u })
        {
            Renderer3D::GetOptions().Samples = samples;
            ExpectSame([&](const glm::mat4& where) { DrawThings(where); }, 12, 0.04f, samples == 1 ? "Flat, 1 sample" : "Flat, 4 samples");
        }
    }

    TEST_P(ReflectionTest, OneCanLookAtOnlyWhatIsMirrored)
    {
        Mirrors() = Quad;
        const auto mirror = Mirror(), white = Paint(glm::vec3(0.8f)), glows = Paint(glm::vec3(0.0f), glm::vec3(0.5f));
        Light.AmbientIntensity = 0.5f;
        View.Xray.Shows = LightXray::Light::Mirrored;
        const auto picture = Draw([&] {
            Renderer3D::DrawMesh(*Cube, 0, *glows, Block({ 0, 0, 4.0f }, { 20.0f, 20.0f, 0.2f }));
            Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 1.0f, 0, -2.5f }, { 2.0f, 9.0f, 0.1f }));
            DrawMirror(*mirror);
        });
        EXPECT_GT(At(picture, kWide / 4, kWide / 2)[0], 100);
        EXPECT_LE(At(picture, kWide * 3 / 4, kWide / 2)[0], 2);
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, ManyPicturesDontBreakIt)
    {
        // More than the shaders know at a time. The rest shows its average colour.
        Mirrors() = Quad;
        std::vector<std::shared_ptr<Material>> looks;
        for (int i = 0; i < 150; ++i)
        {
            const auto one = Texture2D::Create(1, 1);
            const Color color{ 200, 100, 50, 255 };
            one->SetData(&color, sizeof(color));
            MaterialData data;
            data.Roughness = 1.0f;
            data.BaseColorTexture = AssetRegistry::Get().Add(one);
            looks.push_back(Material::Create(data));
        }
        Light.AmbientIntensity = 1.0f;
        const auto mirror = Mirror();
        const auto picture = Draw([&] {
            for (int i = 0; i < 150; ++i)
                Renderer3D::DrawMesh(*Cube, 0, *looks[i], Block({ -3.5f + (i % 15) * 0.5f, -2.25f + (i / 15) * 0.5f, 2.0f }, { 0.51f, 0.51f, 0.2f }));
            DrawMirror(*mirror);
        });
        for (uint32_t y = 40; y < 90; y += 5)
            for (uint32_t x = 40; x < 90; x += 5)
            {
                const Color& one = At(picture, x, y);
                EXPECT_NEAR(one[0], At(picture, 64, 64)[0], 4) << x << ", " << y;
                EXPECT_GT(one[0], one[1] + 40) << x << ", " << y;
            }
        Mirrors().reset();
    }

    TEST_P(ReflectionTest, CamerasOfAScenePassItOn)
    {
        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        Scene scene("Mirrors");
        Entity camera = scene.CreateEntity("Camera");
        camera.AddComponent<CameraComponent>().Mirrors = { 1.5f, 0.3f, 80.0f, 0.7f };
        const auto* registration = ComponentRegistry::Get().GetRegistration("camera");
        ASSERT_TRUE(registration);
        const auto saved = registration->Serialize(camera);
        scene.DestroyEntity(camera);
        registration->Deserialize(scene.CreateEntity("Same"), saved);
        const auto view = SceneRenderer::FindCamera(scene, 1.0f);
        ASSERT_TRUE(view);
        EXPECT_FLOAT_EQ(view->Mirrors.Strength, 1.5f);
        EXPECT_FLOAT_EQ(view->Mirrors.Roughest, 0.3f);
        EXPECT_FLOAT_EQ(view->Mirrors.Reach, 80.0f);
        EXPECT_FLOAT_EQ(view->Mirrors.Spread, 0.7f);

        auto old = saved;
        old.erase("mirrors");
        Scene other("Before");
        Entity from = other.CreateEntity("Old");
        registration->Deserialize(from, old);
        EXPECT_FALSE(from.GetComponent<CameraComponent>().Mirrors.IsOn());
    }

    // OpenGL can't send rays. Then everything looks as if nobody had asked for it.
    class NoReflectionTest : public ReflectionTest
    {
    protected:
        void SetUp() override
        {
            NeedsRays = false;
            ReflectionTest::SetUp();
        }
    };

    TEST_P(NoReflectionTest, WithoutRaysNothingChanges)
    {
        if (RayScene::IsSupported())
            GTEST_SKIP() << "This graphics card can send rays.";
        Mirrors() = Quad;
        const auto mirror = Mirror(0.1f);
        Light.AmbientIntensity = 0.5f;
        const auto draw = [&] { DrawThings(glm::mat4(1.0f)); DrawMirror(*mirror); };
        const auto with = Draw(draw);
        EXPECT_EQ(Renderer3D::GetStats().MirrorDrawCalls, 0u);
        View.Mirrors = {};
        EXPECT_EQ(Compare(with, Draw(draw), 0).first, 0.0f);
        Mirrors().reset();
    }

    INSTANTIATE_TEST_SUITE_P(Backends, ReflectionTest, ::testing::ValuesIn(Backends()), BackendName);
    INSTANTIATE_TEST_SUITE_P(Backends, NoReflectionTest, ::testing::ValuesIn(Backends()), BackendName);

}
