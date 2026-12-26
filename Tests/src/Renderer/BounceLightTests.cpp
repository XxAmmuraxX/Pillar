// Light that bounces off walls. In simple rooms one can work out how bright they have to get.

#include "Renderer3DFixture.h"
#include "../Motions/BendingBar.h"

#include "Pillar/Renderer/BounceLight.h"

#include <cmath>
#include <set>

namespace BackendTests {

    using namespace MotionTests;

    namespace {

        SceneLight Darkness()
        {
            SceneLight dark;
            dark.Intensity = dark.AmbientIntensity = 0.0f;
            return dark;
        }

        // Gives back a part of the light, and gives off some by itself. Both as light, not as colours.
        std::shared_ptr<Material> Paint(const glm::vec3& back, const glm::vec3& glow = glm::vec3(0.0f))
        {
            MaterialData data;
            data.BaseColor = glm::vec4(LinearToSrgb(back), 1.0f);
            data.Roughness = 1.0f;
            const float strength = std::max({ glow.r, glow.g, glow.b, 1e-6f });
            data.Emissive = LinearToSrgb(glow / strength);
            data.EmissiveStrength = strength;
            return Material::Create(data);
        }

        glm::mat4 Block(const glm::vec3& middle, const glm::vec3& size)
        {
            return glm::scale(glm::translate(glm::mat4(1.0f), middle), size);
        }

        glm::vec3 Light(const Color& shown) { return SrgbToLinear(glm::vec3(shown[0], shown[1], shown[2]) / 255.0f); }

        class BounceLightTest : public Renderer3DTest
        {
        protected:
            BounceLight Bounces;
            LightXray Xray;
            bool NeedsRays = true, HasBounces = true;

            void SetUp() override
            {
                Renderer3DTest::SetUp();
                if (!IsSkipped() && NeedsRays && !BounceLight::IsSupported())
                    GTEST_SKIP() << "This graphics card can't send rays.";
                Bounces.Use.Spacing = 0.5f;
            }
            void TearDown() override
            {
                Bounces = {};
                Renderer3DTest::TearDown();
            }

            // Four metres wide, long and high around the origin. The walls are 20 cm thick.
            void DrawRoom(Material& left, Material& others)
            {
                Renderer3D::DrawMesh(*Cube, 0, left, Block({ -2.1f, 0, 0 }, { 0.2f, 4.4f, 4.4f }));
                Renderer3D::DrawMesh(*Cube, 0, others, Block({ 2.1f, 0, 0 }, { 0.2f, 4.4f, 4.4f }));
                Renderer3D::DrawMesh(*Cube, 0, others, Block({ 0, -2.1f, 0 }, { 4.4f, 0.2f, 4.4f }));
                Renderer3D::DrawMesh(*Cube, 0, others, Block({ 0, 2.1f, 0 }, { 4.4f, 0.2f, 4.4f }));
                Renderer3D::DrawMesh(*Cube, 0, others, Block({ 0, 0, -2.1f }, { 4.4f, 4.4f, 0.2f }));
                Renderer3D::DrawMesh(*Cube, 0, others, Block({ 0, 0, 2.1f }, { 4.4f, 4.4f, 0.2f }));
            }

            // Looks from there along -Z, turned around the vertical axis.
            void Watch(int pictures, const std::function<void()>& draw, const SceneLight& light = Darkness(), const glm::vec3& eye = glm::vec3(0.0f), float turn = 0.0f)
            {
                SceneView view(glm::rotate(glm::mat4(1.0f), glm::radians(-turn), { 0, 1, 0 }) * glm::translate(glm::mat4(1.0f), -eye),
                               PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.05f));
                view.Bounces = HasBounces ? &Bounces : nullptr;
                view.Xray = Xray;
                for (int i = 0; i < pictures; ++i)
                    Render(view, light, draw);
            }
        };

    }

    TEST(BounceWays, CoverTheBallEvenlyInEachRound)
    {
        for (const uint32_t count : { 128u, 256u, 512u })
        {
            std::set<std::array<int, 3>> all;
            for (uint32_t round = 0; round < BounceLight::Rounds; ++round)
            {
                glm::vec3 sum(0.0f), squares(0.0f);
                const uint32_t each = count / BounceLight::Rounds;
                for (uint32_t i = 0; i < each; ++i)
                {
                    const glm::vec3 way = BounceLight::GetWay(round * each + i, count);
                    EXPECT_NEAR(glm::length(way), 1.0f, 1e-3f);
                    sum += way / float(each);
                    squares += way * way / float(each);
                    all.insert({ int(std::lround(way.x * 10000)), int(std::lround(way.y * 10000)), int(std::lround(way.z * 10000)) });
                }
                EXPECT_LT(glm::length(sum), 0.13f) << count << " rays, round " << round;
                for (int axis = 0; axis < 3; ++axis)
                    EXPECT_NEAR(squares[axis], 1.0f / 3.0f, 0.07f) << count << " rays, round " << round << ", axis " << axis;
            }
            EXPECT_EQ(all.size(), count) << "No way comes twice.";
        }
    }

    TEST_P(BounceLightTest, ARoomGetsAsBrightAsItHasTo)
    {
        // Every wall gives off 0.1 and gives back half of what it gets. So all see 0.1 + 0.05 + 0.025 + ... = 0.2.
        const auto wall = Paint(glm::vec3(0.5f), glm::vec3(0.1f));
        Watch(60, [&] { DrawRoom(*wall, *wall); });
        for (const glm::ivec2 place : { glm::ivec2(kMiddle, kMiddle), glm::ivec2(8, 8), glm::ivec2(56, 30) })
            EXPECT_NEAR(Light(Read(place.x, place.y)).r, 0.2f, 0.012f) << place.x << ", " << place.y;
        EXPECT_GT(Renderer3D::GetStats().BounceRays, 100000u);

        // The same with walls that are drawn like in a mirror. Their front is still their front.
        Bounces.Forget();
        Watch(60, [&] {
            for (const float side : { -1.0f, 1.0f })
            {
                Renderer3D::DrawMesh(*Cube, 0, *wall, Block({ 2.1f * side, 0, 0 }, { -0.2f, 4.4f, 4.4f }));
                Renderer3D::DrawMesh(*Cube, 0, *wall, Block({ 0, 2.1f * side, 0 }, { 4.4f, -0.2f, 4.4f }));
                Renderer3D::DrawMesh(*Cube, 0, *wall, Block({ 0, 0, 2.1f * side }, { 4.4f, 4.4f, -0.2f }));
            }
        });
        EXPECT_NEAR(Light(Read(kMiddle, kMiddle)).r, 0.2f, 0.012f);
    }

    TEST_P(BounceLightTest, AWallGivesItsColorToTheOthers)
    {
        const auto red = Paint({ 0.8f, 0.05f, 0.05f }), white = Paint(glm::vec3(0.7f));
        SceneLamp lamp;
        lamp.Position = { 0.0f, 1.0f, 0.0f };
        lamp.CastsShadows = false;
        Xray.Shows = LightXray::Light::Bounced;
        Watch(40, [&] {
            Renderer3D::AddLamp(lamp);
            DrawRoom(*red, *white);
        });
        const glm::vec3 nearRed = Light(Read(4, 20)), farFromIt = Light(Read(60, 20)); // On the wall ahead
        EXPECT_GT(nearRed.r, nearRed.g * 1.5f);
        EXPECT_GT(nearRed.r / nearRed.g, farFromIt.r / farFromIt.g * 1.15f);
        EXPECT_GT(farFromIt.g, 0.02f);
    }

    TEST_P(BounceLightTest, NoLightGetsThroughAWall)
    {
        // The left half of the room glows, and a wall is between both.
        const auto bright = Paint(glm::vec3(0.5f), glm::vec3(2.0f)), dark = Paint(glm::vec3(0.5f));
        for (const float thick : { 0.2f, 0.1f })
        {
            Bounces.Forget();
            const auto draw = [&] {
                DrawRoom(*bright, *dark);
                Renderer3D::DrawMesh(*Cube, 0, *dark, Block({ 0, 0, 0 }, { thick, 4.2f, 4.2f }));
            };
            Watch(40, draw, Darkness(), { -1.0f, 0, 0 });
            const float left = Light(Read(kMiddle, kMiddle)).r;
            Watch(40, draw, Darkness(), { 1.0f, 0, 0 });
            float most = 0.0f;
            for (int x = 2; x < 64; x += 6)
                for (int y = 2; y < 64; y += 6)
                    most = std::max(most, Light(Read(x, y)).r);
            EXPECT_GT(left, 0.4f);
            EXPECT_LT(most, 0.004f) << thick << " m thick";
        }
    }

    TEST_P(BounceLightTest, NothingFlickers)
    {
        const auto red = Paint({ 0.8f, 0.1f, 0.05f }), white = Paint(glm::vec3(0.7f));
        std::vector<SceneLamp> lamps(5);
        for (size_t i = 0; i < lamps.size(); ++i)
        {
            lamps[i].Position = { -1.5f + 0.7f * i, 0.3f * i, -0.8f + 0.3f * i };
            lamps[i].Intensity = 0.1f;
            lamps[i].CastsShadows = i % 2 == 0;
        }
        const auto draw = [&] {
            for (const SceneLamp& lamp : lamps)
                Renderer3D::AddLamp(lamp);
            DrawRoom(*red, *white);
            Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0.4f, -1.5f, -0.8f }, glm::vec3(0.8f)));
        };
        Watch(120, draw);
        std::vector<Color> before;
        for (int i = 0; i < 64; ++i)
            before.push_back(Read(i, (i * 29) % 64));
        for (int picture = 0; picture < 16; ++picture)
        {
            Watch(1, draw);
            for (int i = 0; i < 64; i += 7)
                for (int channel = 0; channel < 3; ++channel)
                    EXPECT_NEAR(Read(i, (i * 29) % 64)[channel], before[i][channel], 1) << "picture " << picture << ", pixel " << i;
        }
    }

    TEST_P(BounceLightTest, ItGetsDarkWhenTheLampGoesOff)
    {
        const auto wall = Paint(glm::vec3(0.6f));
        SceneLamp lamp;
        lamp.CastsShadows = false;
        lamp.Intensity = 3.0f;
        Xray.Shows = LightXray::Light::Bounced;
        const auto draw = [&] {
            Renderer3D::AddLamp(lamp);
            DrawRoom(*wall, *wall);
        };
        Watch(50, draw);
        const float on = Light(Read(kMiddle, kMiddle)).r;
        EXPECT_GT(on, 0.2f);
        lamp.Intensity = 0.0f;
        // Each time that it bounces takes eight pictures, and 60 % are left then.
        Watch(16, draw);
        EXPECT_LT(Light(Read(kMiddle, kMiddle)).r, on * 0.45f);
        Watch(60, draw);
        EXPECT_LT(Light(Read(kMiddle, kMiddle)).r, on * 0.03f);
    }

    TEST_P(BounceLightTest, WalkingAroundChangesNothing)
    {
        const auto red = Paint({ 0.8f, 0.1f, 0.05f }, { 0.4f, 0.05f, 0.02f }), white = Paint(glm::vec3(0.7f));
        const auto draw = [&] { DrawRoom(*red, *white); };
        Watch(60, draw);
        const glm::vec3 before = Light(Read(kMiddle, kMiddle));
        for (int step = 1; step <= 20; ++step) // Three metres to and fro
            Watch(1, draw, Darkness(), { 0.0f, 0.0f, step <= 10 ? 0.15f * step : 0.15f * (20 - step) });
        const glm::vec3 after = Light(Read(kMiddle, kMiddle));
        for (int channel = 0; channel < 3; ++channel)
            EXPECT_NEAR(after[channel], before[channel], before[channel] * 0.04f + 0.002f);
        // From far away it takes only a few pictures.
        Watch(3, draw, Darkness(), { 300.0f, 0.0f, 0.0f });
        Watch(6, draw);
        for (int channel = 0; channel < 3; ++channel)
            EXPECT_NEAR(Light(Read(kMiddle, kMiddle))[channel], before[channel], before[channel] * 0.2f + 0.004f);
    }

    TEST_P(BounceLightTest, TheSkyOnlyGetsToWhereOneCanSeeIt)
    {
        const auto white = Paint(glm::vec3(0.5f)), black = Paint(glm::vec3(0.0f));
        SceneLight sky;
        sky.Intensity = 0.0f;
        sky.AmbientColor = glm::vec3(1.0f);
        sky.AmbientIntensity = 0.8f;
        // In a closed room there is none, and before, it was the same everywhere.
        Watch(20, [&] { DrawRoom(*white, *white); }, sky);
        EXPECT_LT(Light(Read(kMiddle, kMiddle)).r, 0.004f);
        Bounces.Use.Flat = 1.0f;
        Watch(20, [&] { DrawRoom(*white, *white); }, sky);
        EXPECT_NEAR(Light(Read(kMiddle, kMiddle)).r, 0.8f * 0.75f * 0.5f, 0.02f);
        Bounces.Use.Flat = 0.0f;

        // A floor under an open sky is as bright as with the flat light.
        SceneView view(glm::lookAt(glm::vec3(0, 3, 0), glm::vec3(0, 0, -0.1f), glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.05f));
        view.Bounces = &Bounces;
        Bounces.Forget();
        for (int i = 0; i < 20; ++i)
            Render(view, sky, [&] { Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0, -0.5f, 0 }, { 40, 1, 40 })); });
        const float open = Light(Read(kMiddle, kMiddle)).r;
        view.Bounces = nullptr;
        Render(view, sky, [&] { Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0, -0.5f, 0 }, { 40, 1, 40 })); });
        EXPECT_NEAR(open, Light(Read(kMiddle, kMiddle)).r, 0.02f);
    }

    TEST_P(BounceLightTest, WhatGlowsGivesLightUnlessALampStandsForIt)
    {
        // It is behind the camera. That mustn't matter.
        const auto wall = Paint(glm::vec3(0.5f)), glows = Paint(glm::vec3(0.0f), glm::vec3(4.0f));
        const auto draw = [&] {
            DrawRoom(*wall, *wall);
            Renderer3D::DrawMesh(*Cube, 0, *glows, Block({ 0, 0, 1.7f }, { 2.0f, 2.0f, 0.2f }));
        };
        Watch(30, draw);
        EXPECT_GT(Light(Read(kMiddle, kMiddle)).r, 0.1f);
        MaterialData data = glows->GetData();
        data.GivesLight = false;
        glows->SetData(data);
        Watch(90, draw);
        EXPECT_LT(Light(Read(kMiddle, kMiddle)).r, 0.002f);
    }

    TEST_P(BounceLightTest, ABentThingLightsWhatItBendsTo)
    {
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        ASSERT_TRUE(bar && bar->GetSkin());
        const auto wall = Paint(glm::vec3(0.5f)), glows = Paint(glm::vec3(0.0f), glm::vec3(3.0f));
        // The camera looks at the wall at -X. The bar stands beside it, and its upper half points at that wall or away from it.
        const auto see = [&](float bend) {
            const glm::mat4 lower = Block({ 0, -1.0f, 0.9f }, glm::vec3(1.0f));
            Bounces.Forget();
            Watch(20, [&] {
                DrawRoom(*wall, *wall);
                const glm::mat4 upper = lower * glm::rotate(glm::translate(glm::mat4(1.0f), { 0, 1, 0 }), bend, glm::vec3(0, 0, 1));
                Renderer3D::DrawMesh(*bar, 0, *glows, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)), Renderer3D::Transform(glm::transpose(upper)) });
            }, Darkness(), glm::vec3(0.0f), 90.0f);
            return Light(Read(kMiddle, kMiddle)).r;
        };
        EXPECT_GT(see(glm::half_pi<float>()), see(-glm::half_pi<float>()) * 1.15f);
    }

    TEST_P(BounceLightTest, APatternGivesBackItsAverageColor)
    {
        // Three quarters are black. As light, the rest is a quarter of white.
        const auto pattern = Texture2D::Create(2, 2);
        const Color pixels[4] = { { 255, 255, 255, 255 }, { 0, 0, 0, 255 }, { 0, 0, 0, 255 }, { 0, 0, 0, 255 } };
        pattern->SetData(pixels, sizeof(pixels));
        MaterialData data;
        data.Roughness = 1.0f;
        data.BaseColor = glm::vec4(LinearToSrgb(glm::vec3(0.8f)), 1.0f);
        data.BaseColorTexture = AssetRegistry::Get().Add(pattern);
        const auto floor = Material::Create(data), same = Paint(glm::vec3(0.2f)), wall = Paint(glm::vec3(0.5f), glm::vec3(0.1f));
        const auto see = [&](Material& below) {
            Bounces.Forget();
            Watch(40, [&] {
                DrawRoom(*wall, *wall);
                Renderer3D::DrawMesh(*Cube, 0, below, Block({ 0, -1.9f, 0 }, { 4.0f, 0.2f, 4.0f }));
            });
            return Light(Read(kMiddle, kMiddle)).r;
        };
        EXPECT_NEAR(see(*floor), see(*same), 0.004f);
    }

    // OpenGL can't do it. Then everything looks as if nobody had asked for it.
    class NoBounceLightTest : public BounceLightTest
    {
    protected:
        void SetUp() override
        {
            NeedsRays = false;
            BounceLightTest::SetUp();
        }
    };

    TEST_P(NoBounceLightTest, WithoutRaysNothingChanges)
    {
        if (BounceLight::IsSupported())
            GTEST_SKIP() << "This graphics card can send rays.";
        const auto wall = Paint(glm::vec3(0.5f));
        SceneLight sky = Darkness();
        sky.AmbientColor = glm::vec3(1.0f);
        sky.AmbientIntensity = 0.8f;
        Xray.Rays = Xray.Spot = Xray.Points = Xray.PointRays = true;
        Xray.Dims = 0.0f;
        Watch(2, [&] { DrawRoom(*wall, *wall); }, sky);
        EXPECT_NEAR(Light(Read(kMiddle, kMiddle)).r, 0.8f * 0.75f * 0.5f, 0.02f);
        EXPECT_EQ(Renderer3D::GetStats().BounceRays, 0u);
    }

    // How light gets to where it is
    class LightXrayTest : public BounceLightTest
    {
    protected:
        void SetUp() override
        {
            NeedsRays = false;
            BounceLightTest::SetUp();
        }

        int CountPixels(const std::function<bool(const Color&)>& isMeant)
        {
            int count = 0;
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    count += isMeant(Read(x, y));
            return count;
        }
    };

    TEST_P(LightXrayTest, StraightAndBouncedLightTogetherAreAll)
    {
        const auto wall = Paint({ 0.6f, 0.2f, 0.1f });
        SceneLight light = Headlight();
        light.Intensity = 0.4f;
        light.AmbientColor = glm::vec3(1.0f);
        light.AmbientIntensity = 0.4f;
        const auto see = [&](LightXray::Light shows, bool isWhite) {
            SceneView view = FlatView();
            view.Xray.Shows = shows;
            view.Xray.WhiteWalls = isWhite;
            Render(view, light, [&] { Renderer3D::DrawMesh(*Quad, 0, *wall, glm::mat4(1.0f)); });
            return Light(Read(kMiddle, kMiddle));
        };
        const glm::vec3 all = see(LightXray::Light::All, false), straight = see(LightXray::Light::Straight, false), bounced = see(LightXray::Light::Bounced, false);
        for (int channel = 0; channel < 3; ++channel)
        {
            EXPECT_GT(straight[channel], 0.01f);
            EXPECT_GT(bounced[channel], 0.01f);
            EXPECT_NEAR(straight[channel] + bounced[channel], all[channel], 0.01f);
        }
        const glm::vec3 white = see(LightXray::Light::All, true);
        EXPECT_NEAR(white.r, white.b, 0.01f);
        EXPECT_GT(white.g, all.g * 2.0f);
    }

    TEST_P(LightXrayTest, ShowsWhereALampIsEvenBehindAWall)
    {
        const auto wall = Paint(glm::vec3(0.1f));
        SceneLamp lamp;
        lamp.Position = { 0.0f, 0.0f, -4.0f };
        lamp.Color = { 0.1f, 1.0f, 0.1f };
        lamp.Range = 1.0f; // It lights nothing.
        const auto draw = [&] {
            Renderer3D::AddLamp(lamp);
            Renderer3D::DrawMesh(*Cube, 0, *wall, Block({ 0, 0, -2.0f }, { 6, 6, 0.2f }));
        };
        Xray.Lamps = false;
        Watch(1, draw);
        EXPECT_EQ(CountPixels([](const Color& c) { return c[1] > c[0] + 20; }), 0);
        Xray.Lamps = true;
        Watch(1, draw);
        EXPECT_GT(CountPixels([](const Color& c) { return c[1] > c[0] + 20; }), 3);
        Xray.ThroughWalls = 0.0f;
        Watch(1, draw);
        EXPECT_EQ(CountPixels([](const Color& c) { return c[1] > c[0] + 20; }), 0);
    }

    TEST_P(LightXrayTest, SaysWhichLampsASpotCanSee)
    {
        if (!BounceLight::IsSupported())
            GTEST_SKIP() << "This graphics card can't send rays.";
        // The spot is on the floor below the camera. One lamp is on the left, and one on the right behind a board.
        const auto white = Paint(glm::vec3(0.02f));
        SceneLamp free, hidden;
        free.Position = { -1.2f, 0.0f, -2.0f };
        free.Color = { 0.1f, 1.0f, 0.1f };
        hidden.Position = { 1.2f, 0.0f, -2.0f };
        hidden.Color = { 0.1f, 1.0f, 0.1f };
        free.CastsShadows = hidden.CastsShadows = true;
        free.Intensity = hidden.Intensity = 0.05f;
        bool hasBoard = true;
        const auto draw = [&] {
            Renderer3D::AddLamp(free);
            Renderer3D::AddLamp(hidden);
            Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0, -1.0f, -2.0f }, { 6, 0.2f, 3 }));
            if (hasBoard)
                Renderer3D::DrawMesh(*Cube, 0, *white, Block({ 0.8f, -0.4f, -2.0f }, { 0.04f, 0.5f, 0.5f }));
        };
        Xray.Spot = true;
        Xray.SpotEye = { 0.0f, 1.0f, -2.0f };
        Xray.SpotWay = { 0.0f, -1.0f, 0.0f };
        Watch(1, draw);
        const auto isRed = [](const Color& c) { return c[0] > c[1] + 40; };
        const auto isGreen = [](const Color& c) { return c[1] > c[0] + 40; };
        EXPECT_GT(CountPixels(isRed), 8);
        EXPECT_GT(CountPixels(isGreen), 8);
        hasBoard = false;
        const int green = CountPixels(isGreen);
        Watch(1, draw);
        EXPECT_EQ(CountPixels(isRed), 0);
        EXPECT_GT(CountPixels(isGreen), green + 5);
    }

    TEST_P(LightXrayTest, LightLeavesALampAndTakesColorsWithIt)
    {
        if (!BounceLight::IsSupported())
            GTEST_SKIP() << "This graphics card can't send rays.";
        const auto red = Paint({ 0.7f, 0.02f, 0.02f });
        SceneLamp lamp;
        lamp.Position = { 0.0f, 0.0f, -1.0f };
        lamp.Intensity = 0.001f;
        const auto draw = [&] {
            Renderer3D::AddLamp(lamp);
            DrawRoom(*red, *red);
        };
        const auto isWhite = [](const Color& c) { return c[1] > 60; };
        const auto isRed = [](const Color& c) { return c[0] > 60 && c[0] > c[1] + 40; };
        Watch(1, draw);
        EXPECT_EQ(CountPixels(isWhite) + CountPixels(isRed), 0);
        Xray.Rays = true;
        Xray.RayBounces = 0;
        Watch(1, draw);
        EXPECT_GT(CountPixels(isWhite), 30);
        const int red0 = CountPixels(isRed);
        Xray.RayBounces = 3;
        Watch(1, draw);
        EXPECT_GT(CountPixels(isRed), red0 + 100);
    }

    TEST_P(LightXrayTest, ShowsMeasuringPointsWhereThereIsSomething)
    {
        if (!BounceLight::IsSupported())
            GTEST_SKIP() << "This graphics card can't send rays.";
        const auto wall = Paint(glm::vec3(0.5f), glm::vec3(0.2f));
        Xray.Points = true;
        Xray.Dims = 0.0f;
        const auto isEdge = [](const Color& c) { return c[1] < 60; }; // Each ball has a dark one.
        Watch(10, [&] { DrawRoom(*wall, *wall); });
        EXPECT_GT(CountPixels(isEdge), 30);
        const int points = CountPixels(isEdge);
        Xray.PointRays = true;
        Xray.Points = false;
        Watch(1, [&] { DrawRoom(*wall, *wall); });
        EXPECT_LT(CountPixels(isEdge), points / 4);
        EXPECT_GT(CountPixels([](const Color& c) { return c[1] > 170; }), 100); // Brighter than any wall
        // Without BounceLight there are none.
        HasBounces = false;
        Xray.Points = true;
        Watch(1, [&] { DrawRoom(*wall, *wall); });
        EXPECT_EQ(CountPixels(isEdge), 0);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, BounceLightTest, ::testing::ValuesIn(Backends()), BackendName);

    INSTANTIATE_TEST_SUITE_P(Backends, NoBounceLightTest, ::testing::ValuesIn(Backends()), BackendName);
    INSTANTIATE_TEST_SUITE_P(Backends, LightXrayTest, ::testing::ValuesIn(Backends()), BackendName);

}
