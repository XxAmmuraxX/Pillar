// Lights with a place: how they shine, and how Renderer3D finds the ones that matter for a pixel.

#include "Renderer3DFixture.h"
#include "Pillar/Renderer/LampGrid.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <random>

using namespace Pillar;
using namespace BackendTests;

namespace {

    bool Has(const LampGrid::Mask& mask, uint32_t lamp) { return (mask[lamp / 32] >> (lamp % 32)) & 1; }

    // The same steps as in the mesh shader.
    bool Reaches(const LampGrid& grid, const SceneView& view, const glm::vec3& point, uint32_t lamp)
    {
        const glm::vec4 clip = view.GetViewProjection() * glm::vec4(point, 1.0f);
        const glm::vec2 place = (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * glm::vec2(LampGrid::Columns, LampGrid::Rows);
        const auto column = std::min(static_cast<uint32_t>(place.x), LampGrid::Columns - 1);
        const auto row = std::min(static_cast<uint32_t>(place.y), LampGrid::Rows - 1);
        const float distance = glm::dot(view.GetForward(), point - view.GetPosition());
        const glm::vec3 formula = grid.GetSliceFormula();
        const auto slice = static_cast<uint32_t>(std::clamp(formula.x * std::log2(std::max(distance, 1e-6f)) + formula.y * distance + formula.z, 0.0f, 63.0f));
        return Has(grid.GetConstants().Tiles[row * LampGrid::Columns + column], lamp) && Has(grid.GetConstants().SliceMasks[slice], lamp);
    }

    TEST(LampGridTests, NoLitPointIsMissed)
    {
        std::mt19937 random(7);
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        const auto direction = [&] { return glm::normalize(glm::vec3(unit(random), unit(random), unit(random)) + 1e-4f); };

        uint32_t lit = 0, looked = 0;
        for (int round = 0; round < 40; ++round)
        {
            const glm::vec3 eye = 10.0f * glm::vec3(unit(random), unit(random), unit(random));
            const glm::mat4 look = glm::lookAt(eye, eye + direction(), glm::vec3(0, 1, 0));
            const SceneView view(look, round % 2 ? PerspectiveProjection(glm::radians(70.0f), 1.6f, 0.1f)
                                                 : OrthographicProjection(-16, 16, -9, 9, 0, 60));
            std::vector<SceneLamp> lamps(100);
            for (SceneLamp& lamp : lamps)
            {
                lamp.Position = 25.0f * glm::vec3(unit(random), unit(random), unit(random));
                lamp.Direction = direction();
                lamp.Range = 5.5f + 5.0f * unit(random);
                lamp.OuterAngle = std::max(0.0f, 1.6f * unit(random)); // Half of them shine everywhere
            }
            LampGrid grid;
            grid.Build(view, lamps, false);
            ASSERT_EQ(grid.GetCount(), lamps.size());

            for (int i = 0; i < 4000; ++i)
            {
                // A point near one of the lamps, so that most of them are lit
                const uint32_t number = i % lamps.size();
                const SceneLamp& lamp = lamps[number];
                const glm::vec3 way = direction();
                const glm::vec3 point = lamp.Position + way * lamp.Range * std::abs(unit(random));
                const glm::vec4 clip = view.GetViewProjection() * glm::vec4(point, 1.0f);
                if (clip.w <= 0.0f || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w || clip.z > clip.w || clip.z < 0.0f)
                    continue;
                ++looked;
                if (lamp.OuterAngle > 0.0f && glm::dot(way, lamp.Direction) < std::cos(lamp.OuterAngle))
                    continue;
                ++lit;
                ASSERT_TRUE(Reaches(grid, view, point, number)) << "round " << round << ", lamp " << number;
            }
        }
        EXPECT_GT(lit, 5000u);
        EXPECT_GT(looked, lit);
    }

    TEST(LampGridTests, MostPixelsSkipMostLamps)
    {
        const SceneView view(glm::mat4(1.0f), PerspectiveProjection(glm::radians(60.0f), 16.0f / 9.0f, 0.1f));
        std::vector<SceneLamp> lamps;
        for (int x = -5; x <= 5; ++x)
            for (int z = 1; z <= 10; ++z)
            {
                SceneLamp lamp;
                lamp.Position = { x * 4.0f, 0.0f, z * -4.0f };
                lamp.Range = 2.0f;
                lamps.push_back(lamp);
            }
        lamps.push_back(lamps[0]);
        lamps.back().Position = { 0, 0, 20 }; // Behind the camera
        LampGrid grid;
        grid.Build(view, lamps, true);
        EXPECT_LT(grid.GetCount(), lamps.size() - 10);

        size_t bits = 0, places = 0;
        for (const auto& tile : grid.GetConstants().Tiles)
            for (const auto& slice : grid.GetConstants().SliceMasks)
            {
                ++places;
                for (uint32_t lamp = 0; lamp < grid.GetCount(); ++lamp)
                    bits += Has(tile, lamp) && Has(slice, lamp);
            }
        EXPECT_LT(static_cast<double>(bits) / places, 3.0);
    }

    class LampTest : public Renderer3DTest
    {
    protected:
        std::shared_ptr<Material> Chalk;

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            Chalk = Material::Create();
        }
        void TearDown() override
        {
            Chalk.reset();
            Renderer3DTest::TearDown();
        }

        static SceneLight Darkness()
        {
            SceneLight light;
            light.Intensity = light.AmbientIntensity = 0.0f;
            return light;
        }
        static SceneLamp LampAt(const glm::vec3& position, float intensity = 1.0f)
        {
            SceneLamp lamp;
            lamp.Position = position;
            lamp.Intensity = intensity;
            lamp.Range = 100.0f;
            return lamp;
        }
        // How bright a white square is, in linear light from 0 to 1.
        float Light(const std::vector<SceneLamp>& lamps, const SceneLight& light = Darkness())
        {
            Render(FlatView(), light, [&] {
                for (const SceneLamp& lamp : lamps)
                    Renderer3D::AddLamp(lamp);
                Renderer3D::DrawMesh(*Quad, 0, *Chalk, glm::mat4(1.0f));
            });
            return SrgbToLinear(Read(kMiddle, kMiddle)[1] / 255.0f);
        }
    };

    TEST_P(LampTest, FadeWithDistance)
    {
        SceneLight sun = Headlight();
        sun.Intensity = 0.8f;
        const float bySun = Light({}, sun);
        EXPECT_GT(bySun, 0.6f);
        EXPECT_NEAR(Light({ LampAt({ 0, 0, 1 }, 0.8f) }), bySun, 0.02f);
        EXPECT_NEAR(Light({ LampAt({ 0, 0, 2 }, 0.8f) }), bySun / 4, 0.02f);
        EXPECT_NEAR(Light({ LampAt({ 0, 0, 2 }, 3.2f) }), bySun, 0.02f);
        EXPECT_EQ(Light({ LampAt({ 0, 0, -1 }) }), 0.0f); // Behind the surface
        EXPECT_EQ(Light({}), 0.0f);

        SceneLamp small = LampAt({ 0, 0, 1 }, 0.8f);
        small.Range = 0.95f;
        EXPECT_EQ(Light({ small }), 0.0f);
        small.Range = 1.2f;
        EXPECT_GT(Light({ small }), 0.05f);
        EXPECT_LT(Light({ small }), bySun);
        EXPECT_EQ(Renderer3D::GetStats().Lamps, 1u);

        EXPECT_NEAR(Light({ LampAt({ 0, 0, 1 }, 0.3f), LampAt({ 0, 0, 2 }, 0.8f) }), bySun * (0.3f / 0.8f + 0.25f), 0.03f);
        // Right at the surface it is far too bright for the image, which must not break the picture.
        EXPECT_GT(Light({ LampAt({ 0, 0, 0.0001f }, 10000.0f) }), 0.9f);
    }

    // Somebody may walk through a lamp that nobody sees.
    TEST_P(LampTest, LargeLampsDontBurnWhatIsClose)
    {
        const auto light = [&](float distance, float size) {
            SceneLamp lamp = LampAt({ 0, 0, distance }, 0.8f);
            lamp.Size = size;
            return Light({ lamp });
        };
        const float atOne = light(1.0f, 0.0f);
        EXPECT_GT(light(0.05f, 0.0f), 0.95f);
        EXPECT_NEAR(light(0.2f, 1.0f), atOne / 1.04f, 0.02f); // Hardly brighter than at a distance of 1
        EXPECT_NEAR(light(1.0f, 1.0f), atOne / 2, 0.02f);
        EXPECT_NEAR(light(2.0f, 1.0f), atOne / 5, 0.02f);
        EXPECT_NEAR(light(2.0f, 0.1f), light(2.0f, 0.0f), 0.01f); // Far away the size makes no difference.
        SceneLamp spot = LampAt({ 0, 0, 0.2f }, 0.8f);
        spot.Size = 1.0f;
        spot.InnerAngle = 0.5f;
        spot.OuterAngle = 0.6f;
        EXPECT_NEAR(Light({ spot }), atOne / 1.04f, 0.02f);
    }

    TEST_P(LampTest, SpotsOnlyLightTheirBeam)
    {
        SceneLamp spot = LampAt({ 0, 0, 1 }, 2.0f);
        spot.InnerAngle = glm::radians(10.0f);
        spot.OuterAngle = glm::radians(20.0f);
        const float inside = Light({ spot });
        EXPECT_GT(inside, 0.8f);
        EXPECT_GT(Read(kMiddle + 4, kMiddle)[1], 200); // 7 degrees off
        EXPECT_EQ(Read(kMiddle + 14, kMiddle)[1], 0);  // 24 degrees off
        const int edge = Read(kMiddle + 9, kMiddle)[1]; // 16 degrees off
        EXPECT_GT(edge, 20);
        EXPECT_LT(edge, 230);

        spot.Direction = { 0, 0, 1 };
        EXPECT_EQ(Light({ spot }), 0.0f);
        spot.Direction = { 1, 0, -1 };
        EXPECT_EQ(Light({ spot }), 0.0f);
        spot.Position = { -1, 0, 1 }; // Now the beam arrives, slanted and from farther away
        EXPECT_GT(Light({ spot }), 0.3f);
    }

    TEST_P(LampTest, ColoursAndMoreSuns)
    {
        SceneLamp red = LampAt({ 0, 0, 1 }), sun;
        red.Color = { 1, 0, 0 };
        sun.HasPlace = false;
        sun.Color = { 0, 0, 1 };
        Light({ red, sun });
        const Color color = Read(kMiddle, kMiddle);
        EXPECT_GT(color[0], 230);
        EXPECT_EQ(color[1], 0);
        EXPECT_GT(color[2], 230);
        sun.Direction = { 0, 0, 1 };
        Light({ red, sun });
        EXPECT_EQ(Read(kMiddle, kMiddle)[2], 0);
    }

    // The picture must not depend on how well the lamps are sorted out.
    TEST_P(LampTest, ManyLampsLightTheRightPlaces)
    {
        const auto floor = glm::scale(glm::mat4(1.0f), { 40, 40, 1 });
        const SceneView view{ glm::lookAt(glm::vec3(0, -12, 6), glm::vec3(0, 0, 0), glm::vec3(0, 0, 1)),
                              PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
        std::vector<glm::vec3> places;
        for (int i = 0; i < 100; ++i)
            places.push_back({ (i % 10 - 4.5f) * 2.0f, (i / 10 - 4.5f) * 2.0f, 0.3f });
        Render(view, Darkness(), [&] {
            for (const glm::vec3& place : places)
            {
                SceneLamp lamp = LampAt(place, 0.1f);
                lamp.Range = 0.8f;
                Renderer3D::AddLamp(lamp);
            }
            Renderer3D::DrawMesh(*Quad, 0, *Chalk, floor);
        });
        int looked = 0;
        const auto look = [&](const glm::vec3& point) {
            const glm::vec4 clip = view.GetViewProjection() * glm::vec4(point, 1.0f);
            const glm::vec2 place = glm::vec2(clip) / clip.w;
            if (clip.w > 15.0f || std::abs(place.x) > 0.95f || std::abs(place.y) > 0.95f)
                return -1; // Too small in the picture, or outside of it
            ++looked;
            return static_cast<int>(Read(static_cast<int>((place.x * 0.5f + 0.5f) * kSize), static_cast<int>((place.y * 0.5f + 0.5f) * kSize))[1]);
        };
        for (int i = 0; i < 100; ++i)
        {
            const int below = look({ places[i].x, places[i].y, 0 }), between = look({ places[i].x + 1.0f, places[i].y + 1.0f, 0 });
            EXPECT_TRUE(below == -1 || below > 120) << i << ": " << below;
            EXPECT_LT(between, 40) << i;
        }
        EXPECT_GT(looked, 40);
    }

    TEST_P(LampTest, TheNearestWinWhenThereAreTooMany)
    {
        std::vector<SceneLamp> lamps(300, LampAt({ 0, 0, -5 }));
        lamps.push_back(LampAt({ 0, 0, 1 }, 0.8f)); // The camera looks from z = 10.
        lamps.back().Range = 5.0f;
        for (SceneLamp& lamp : lamps)
            lamp.Range = 5.0f;
        EXPECT_GT(Light(lamps), 0.6f);
        EXPECT_EQ(Renderer3D::GetStats().Lamps, Renderer3D::MaxLamps);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, LampTest, ::testing::ValuesIn(Backends()), BackendName);

}
