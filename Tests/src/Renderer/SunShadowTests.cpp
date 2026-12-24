// The sun's shadow map: where its parts are placed, and what the shadows look like.

#include "Renderer3DFixture.h"
#include "Pillar/Renderer/SunShadows.h"

#include <algorithm>
#include <cmath>
#include <random>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr uint32_t kMapSize = 1024;

    SceneView LookingFrom(const glm::vec3& eye, const glm::vec3& direction)
    {
        return { glm::lookAt(eye, eye + direction, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.6f, 0.1f) };
    }

    // From 0 to 1 across the map, and its depth
    glm::vec3 InMap(const SunShadows& shadows, uint32_t cascade, const glm::vec3& point)
    {
        const glm::vec3 place = shadows.GetMatrix(cascade) * glm::vec4(point, 1.0f);
        return { glm::vec2(place) * 0.5f + 0.5f, place.z };
    }

    bool Shows(const SunShadows& shadows, uint32_t cascade, const glm::vec3& point)
    {
        const glm::vec3 place = InMap(shadows, cascade, point) * glm::vec3(kMapSize, kMapSize, 1.0f);
        const auto [x, y, size] = shadows.GetTile(cascade);
        return place.x > x + 2.0f && place.x < x + size - 2.0f && place.y > y + 2.0f && place.y < y + size - 2.0f && place.z >= 0.0f && place.z <= 1.0f;
    }

    TEST(SunShadowsTests, AllThatTheCameraSeesIsInTheMap)
    {
        std::mt19937 random(3);
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        const auto direction = [&] { return glm::normalize(glm::vec3(unit(random), unit(random), unit(random)) + 1e-4f); };
        for (int round = 0; round < 50; ++round)
        {
            const SceneView view = LookingFrom(50.0f * direction(), direction());
            SunShadows shadows;
            shadows.Begin(view, direction(), 60.0f, kMapSize);
            ASSERT_EQ(shadows.GetCount(), SunShadows::MaxCascades);

            const glm::mat4 toWorld = glm::inverse(view.View);
            for (int i = 0; i < 500; ++i)
            {
                const float distance = 0.2f + 59.0f * std::abs(unit(random));
                const glm::vec3 point = toWorld * glm::vec4(unit(random) * distance / view.Projection[0][0],
                                                            unit(random) * distance / view.Projection[1][1], -distance, 1.0f);
                uint32_t cascade = 0;
                while (cascade < SunShadows::MaxCascades && !Shows(shadows, cascade, point))
                    ++cascade;
                ASSERT_LT(cascade, SunShadows::MaxCascades) << "round " << round << ", distance " << distance;
                if (distance < 2.0f)
                    EXPECT_EQ(cascade, 0u) << distance;
            }
        }
    }

    // Otherwise the edges of shadows crawl when the camera moves.
    TEST(SunShadowsTests, PixelsStayInPlaceWhenTheCameraMoves)
    {
        const glm::vec3 sun(0.4f, -1.0f, 0.3f), point(1.0f, 2.0f, 3.0f);
        SunShadows before, after;
        before.Begin(LookingFrom({ 0, 3, 10 }, { 0, 0, -1 }), sun, 60.0f, kMapSize);
        for (int step = 1; step < 40; ++step)
        {
            after.Begin(LookingFrom({ 0.037f * step, 3, 10 - 0.013f * step }, { 0.02f * step, -0.01f * step, -1 }), sun, 60.0f, kMapSize);
            for (uint32_t i = 0; i < SunShadows::MaxCascades; ++i)
            {
                const glm::vec2 moved = (glm::vec2(InMap(after, i, point)) - glm::vec2(InMap(before, i, point))) * float(kMapSize);
                EXPECT_NEAR(moved.x, std::round(moved.x), 0.01f) << "step " << step << ", cascade " << i;
                EXPECT_NEAR(moved.y, std::round(moved.y), 0.01f) << "step " << step << ", cascade " << i;
            }
        }
    }

    TEST(SunShadowsTests, KeepsWhatIsBetweenTheSunAndThePicture)
    {
        SunShadows shadows;
        shadows.Begin(LookingFrom({ 0, 0, 0 }, { 0, 0, -1 }), { 0, -1, 0 }, 60.0f, kMapSize);
        const glm::vec3 above(0, 500, -5), below(0, -500, -5), beside(500, 0, -5);
        EXPECT_TRUE(shadows.TouchesAny(above, 1.0f));
        EXPECT_FALSE(shadows.TouchesAny(below, 1.0f));
        EXPECT_FALSE(shadows.TouchesAny(beside, 1.0f));

        ASSERT_TRUE(shadows.Touches(1, above, 1.0f));
        EXPECT_GT(InMap(shadows, 1, above).z, 1.0f);
        shadows.Include(1, above, 1.0f);
        EXPECT_LE(InMap(shadows, 1, above + glm::vec3(0, 1, 0)).z, 1.0001f);
        EXPECT_GT(InMap(shadows, 1, above).z, InMap(shadows, 1, { 0, 0, -5 }).z); // Greater is nearer to the sun
    }

    class SunShadowTest : public Renderer3DTest
    {
    protected:
        std::shared_ptr<Material> White;

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            MaterialData data;
            data.Roughness = 1.0f;
            White = Material::Create(data);
        }
        void TearDown() override
        {
            White.reset();
            Renderer3DTest::TearDown();
        }

        // Shines from the left at 45 degrees. A thing 0.5 in front of the ground, which faces the
        // camera, has its shadow 0.5 farther right. Only its light can be seen.
        static SceneLight FromTheLeft()
        {
            SceneLight light = Headlight();
            light.Direction = { 1, 0, -1 };
            return light;
        }
        void DrawGround() { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(glm::mat4(1.0f), { 20, 20, 1 })); }
        void DrawThing(Material& material, const glm::vec3& position, float size = 0.25f, bool castsShadow = true)
        {
            Renderer3D::DrawMesh(*Cube, 0, material, glm::scale(glm::translate(glm::mat4(1.0f), position), glm::vec3(size)), Renderer3D::NoObject, castsShadow);
        }
        static int Pixel(float place) { return static_cast<int>((place * 0.5f + 0.5f) * kSize); } // In FlatView
    };

    TEST_P(SunShadowTest, ThingsKeepLightFromWhatIsBehindThem)
    {
        const auto draw = [&](bool castsShadow) {
            return [this, castsShadow] { DrawGround(); DrawThing(*White, { -0.5f, 0, 0.5f }, 0.25f, castsShadow); };
        };
        Render(FlatView(), FromTheLeft(), draw(true));
        const Color lit = Read(Pixel(0.6f), kMiddle);
        EXPECT_GT(lit[0], 150);
        ExpectColor(Read(Pixel(0.0f), kMiddle), { 0, 0, 0, 255 });
        ExpectColor(Read(Pixel(0.0f), Pixel(0.6f)), lit);
        EXPECT_GT(Read(Pixel(-0.5f), kMiddle)[0], 150); // The thing itself
        EXPECT_GT(Renderer3D::GetStats().ShadowDrawCalls, 0u);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 2u);

        Render(FlatView(), FromTheLeft(), draw(false));
        ExpectColor(Read(Pixel(0.0f), kMiddle), lit);

        SceneLight light = FromTheLeft();
        light.CastsShadows = false;
        Render(FlatView(), light, draw(true));
        ExpectColor(Read(Pixel(0.0f), kMiddle), lit);
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 0u);

        Renderer3D::GetOptions().Shadows = false;
        Render(FlatView(), FromTheLeft(), draw(true));
        ExpectColor(Read(Pixel(0.0f), kMiddle), lit);
    }

    TEST_P(SunShadowTest, ThingsOutsideThePictureCastShadowsToo)
    {
        const float distance = 3.0f;
        Render(PerspectiveView(distance), FromTheLeft(), [&] { DrawGround(); });
        const Color lit = Read(kMiddle, kMiddle);
        EXPECT_GT(lit[0], 150);
        EXPECT_EQ(Renderer3D::GetStats().Culled, 0u);

        // Behind the camera, and so far to the left that its shadow is in the middle
        Render(PerspectiveView(distance), FromTheLeft(), [&] { DrawGround(); DrawThing(*White, { -6, 0, 6 }, 1.0f); });
        ExpectColor(Read(kMiddle, kMiddle), { 0, 0, 0, 255 });
        ExpectColor(Read(2, kMiddle), lit, 4);
        EXPECT_EQ(Renderer3D::GetStats().Culled, 1u);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 1u);
    }

    // Every pixel of the map stands for a small square of a surface. If that goes wrong, lit
    // surfaces are covered in stripes.
    TEST_P(SunShadowTest, LitSurfacesDoNotShadeThemselves)
    {
        const auto sphere = Mesh::Create(MeshData::CreateSphere());
        for (const uint32_t mapSize : { 512u, 4096u })
        {
            Renderer3D::GetOptions().ShadowMapSize = mapSize;
            for (const float angle : { 5.0f, 30.0f, 60.0f, 80.0f })
            {
                SceneLight light = Headlight();
                light.Direction = { std::sin(glm::radians(angle)), 0.1f, -std::cos(glm::radians(angle)) };
                light.Intensity = 0.8f;
                std::vector<Color> pictures[2];
                for (const bool shadows : { false, true })
                {
                    Renderer3D::GetOptions().Shadows = shadows;
                    Render(PerspectiveView(2.0f), light, [&] {
                        Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -0.5f }), { 60, 60, 1 }));
                    });
                    for (uint32_t i = 0; i < kSize; i += 3)
                        pictures[shadows].push_back(Read(i, kSize - 1 - i));
                    // The part of the ball that faces the light
                    Render(PerspectiveView(2.0f), light, [&] { Renderer3D::DrawMesh(*sphere, 0, *White, glm::mat4(1.0f)); });
                    const float middle = -std::sin(glm::radians(angle * 0.5f)) * 0.5f;
                    for (int i = -3; i <= 3; ++i)
                        pictures[shadows].push_back(Read(kMiddle + static_cast<int>(middle * 28.0f) + i, kMiddle + i));
                }
                for (size_t i = 0; i < pictures[0].size(); ++i)
                    EXPECT_NEAR(pictures[1][i][0], pictures[0][i][0], 3) << "angle " << angle << ", map " << mapSize << ", place " << i;
            }
        }
    }

    TEST_P(SunShadowTest, HolesLetLightThrough)
    {
        const Color pixels[] = { { 255, 255, 255, 255 }, { 255, 255, 255, 0 } }; // The right half is missing
        TextureSettings settings;
        settings.Magnification = TextureFilter::Nearest;
        auto texture = Texture2D::Create(2, 1, settings);
        texture->SetData(const_cast<Color*>(pixels), sizeof(pixels));
        const AssetID id = AssetRegistry::Get().Add(texture);

        MaterialData data;
        data.Roughness = 1.0f;
        data.TwoSided = true;
        data.BaseColorTexture = id;
        for (const bool hasHoles : { true, false })
        {
            data.Surface = hasHoles ? MaterialSurface::Cutout : MaterialSurface::Solid;
            const auto material = Material::Create(data);
            // From x = -0.8 to -0.2, so its shadow goes from -0.3 to 0.3
            Render(FlatView(), FromTheLeft(), [&] {
                DrawGround();
                Renderer3D::DrawMesh(*Quad, 0, *material, glm::scale(glm::translate(glm::mat4(1.0f), { -0.5f, 0, 0.5f }), glm::vec3(0.6f)));
            });
            EXPECT_LT(Read(Pixel(-0.1f), kMiddle)[0], 5);
            if (hasHoles)
                EXPECT_GT(Read(Pixel(0.15f), kMiddle)[0], 150);
            else
                EXPECT_LT(Read(Pixel(0.15f), kMiddle)[0], 5);
        }
    }

    TEST_P(SunShadowTest, SeeThroughThingsCastNone)
    {
        MaterialData data;
        data.Surface = MaterialSurface::SeeThrough;
        data.BaseColor = { 1, 1, 1, 0.5f };
        const auto glass = Material::Create(data);
        Render(FlatView(), FromTheLeft(), [&] { DrawGround(); DrawThing(*glass, { -0.5f, 0, 0.5f }); });
        EXPECT_GT(Read(Pixel(0.0f), kMiddle)[0], 150);
    }

    TEST_P(SunShadowTest, ShadowsEndAtTheirDistance)
    {
        SceneLight light = FromTheLeft();
        light.ShadowDistance = 30.0f;
        const auto draw = [&] { DrawGround(); DrawThing(*White, { -0.5f, 0, 0.5f }, 0.4f); };
        Render(PerspectiveView(5.0f), light, draw);
        ExpectColor(Read(kMiddle, kMiddle), { 0, 0, 0, 255 });
        light.ShadowDistance = 4.0f;
        Render(PerspectiveView(5.0f), light, draw);
        EXPECT_GT(Read(kMiddle, kMiddle)[0], 150);
    }

    TEST_P(SunShadowTest, EqualThingsShareADrawCall)
    {
        const auto draw = [&] {
            DrawGround();
            for (int i = 0; i < 9; ++i)
                DrawThing(*White, { -0.8f + 0.2f * i, 0.5f, 0.5f }, 0.1f);
        };
        Render(FlatView(), FromTheLeft(), draw);
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 2u); // One map is enough without perspective
        Renderer3D::GetOptions().Instancing = false;
        Render(FlatView(), FromTheLeft(), draw);
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 10u);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SunShadowTest, ::testing::ValuesIn(Backends()), BackendName);

    class SmoothEdgeTest : public Renderer3DTest
    {
    protected:
        // Draws a quad with slanted edges and counts the pixels that are neither its colour nor the
        // background's.
        int CountMixed(const std::shared_ptr<Material>& material)
        {
            const glm::mat4 slanted = glm::rotate(glm::mat4(1.0f), 0.3f, glm::vec3(0, 0, 1));
            Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Quad, 0, *material, slanted); });
            const Color inside = Read(kMiddle, kMiddle), outside = Read(1, 1);
            int mixed = 0;
            for (uint32_t x = 0; x < kSize; ++x)
                for (const uint32_t y : { 18u, 24u, 40u })
                {
                    const Color color = Read(x, y);
                    if (color == inside || color == outside)
                        continue;
                    ++mixed;
                    EXPECT_GE(color[0], std::min(inside[0], outside[0]));
                    EXPECT_LE(color[0], std::max(inside[0], outside[0]));
                }
            return mixed;
        }
    };

    TEST_P(SmoothEdgeTest, FourSamplesBlendTheEdges)
    {
        Background = { 0.0f, 0.0f, 1.0f, 1.0f }; // What was there before must show through
        for (const float brightness : { 1.0f, 30.0f })
        {
            MaterialData data;
            data.Shading = MaterialShading::Unlit;
            data.BaseColor = { 0, 0, 0, 1 };
            data.Emissive = { 1, 0, 0 };
            data.EmissiveStrength = brightness;
            const auto material = Material::Create(data);
            for (const bool small : { false, true })
            {
                Renderer3D::GetOptions().SmallTarget = small;
                Renderer3D::GetOptions().Samples = 4;
                EXPECT_GE(CountMixed(material), 4) << "brightness " << brightness;
                const Color smooth = Read(kMiddle, kMiddle);
                Renderer3D::GetOptions().Samples = 1;
                EXPECT_EQ(CountMixed(material), 0) << "brightness " << brightness;
                ExpectColor(Read(kMiddle, kMiddle), smooth, 1);
            }
        }
    }

    TEST_P(SmoothEdgeTest, HolesInTexturesHaveSmoothEdgesToo)
    {
        std::vector<Color> pixels(16 * 16);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                pixels[y * 16 + x] = { 255, 255, 255, static_cast<uint8_t>(std::clamp((x * 2 + y - 23) * 16 + 128, 0, 255)) };
        TextureSettings settings;
        settings.Magnification = TextureFilter::Linear; // Enlarged square pixels keep their hard edges
        auto texture = Texture2D::Create(16, 16, settings);
        texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size() * sizeof(Color)));
        MaterialData data;
        data.Shading = MaterialShading::Unlit;
        data.Surface = MaterialSurface::Cutout;
        data.BaseColorTexture = AssetRegistry::Get().Add(texture);
        const auto material = Material::Create(data);

        const auto count = [&](uint32_t samples) {
            Renderer3D::GetOptions().Samples = samples;
            Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Quad, 0, *material, glm::scale(glm::mat4(1.0f), glm::vec3(2.0f))); });
            int mixed = 0;
            for (uint32_t x = 0; x < kSize; ++x)
                for (const uint32_t y : { 13u, 30u, 47u })
                    mixed += Read(x, y)[0] > 5 && Read(x, y)[0] < 238;
            EXPECT_LT(Read(1, 1)[0], 5);
            EXPECT_GT(Read(kSize - 2, kSize - 2)[0], 240);
            return mixed;
        };
        EXPECT_EQ(count(1), 0);
        EXPECT_GE(count(4), 2);
    }

    TEST_P(SmoothEdgeTest, WorkInShrunkPictures)
    {
        const auto material = Plain({ 0.8f, 0.5f, 0, 1 });
        Renderer3D::GetOptions().Resolution = 0.5f;
        Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Quad, 0, *material, glm::mat4(1.0f)); });
        ExpectColor(Read(kMiddle, kMiddle), { 204, 128, 0, 255 });
        ExpectColor(Read(18, kMiddle), { 204, 128, 0, 255 });
        ExpectColor(Read(13, kMiddle), { 0, 0, 0, 255 });
        ExpectColor(Read(kSize - 2, 2), { 0, 0, 0, 255 });

        // Very bright, so that applying the tone curve twice would show
        MaterialData data;
        data.Shading = MaterialShading::Unlit;
        data.Emissive = { 1, 0.5f, 0 };
        data.EmissiveStrength = 20.0f;
        const auto bright = Material::Create(data);
        const auto look = [&](float resolution) {
            Renderer3D::GetOptions().Resolution = resolution;
            Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Quad, 0, *bright, glm::mat4(1.0f)); });
            return Read(kMiddle, kMiddle);
        };
        const Color full = look(1.0f);
        EXPECT_GT(full[0], 240);
        ExpectColor(look(0.5f), full, 1);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SmoothEdgeTest, ::testing::ValuesIn(Backends()), BackendName);

}
