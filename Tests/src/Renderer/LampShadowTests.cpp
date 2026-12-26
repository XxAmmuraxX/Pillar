// Shadows of spots, such as torches and street lamps: which lamps get a map, and what they look like.

#include "Renderer3DFixture.h"
#include "../Motions/BendingBar.h"
#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/LampShadows.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

using namespace Pillar;
using namespace BackendTests;
using namespace MotionTests;

namespace {

    constexpr uint32_t kImage = 1024;

    SceneLamp SpotAt(const glm::vec3& position, const glm::vec3& target, float degrees = 40.0f, float intensity = 1.0f)
    {
        SceneLamp lamp;
        lamp.Position = position;
        lamp.Direction = target - position;
        lamp.OuterAngle = glm::radians(degrees);
        lamp.InnerAngle = lamp.OuterAngle * 0.9f;
        lamp.Intensity = intensity;
        lamp.Range = 40.0f;
        lamp.CastsShadows = true;
        return lamp;
    }
    SceneView LookingFrom(const glm::vec3& eye, const glm::vec3& direction)
    {
        return { glm::lookAt(eye, eye + direction, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.6f, 0.1f) };
    }
    std::vector<uint32_t> GetWinners(const SceneView& view, const std::vector<SceneLamp>& lamps, LampShadows& shadows)
    {
        shadows.Begin(view, kImage);
        for (uint32_t i = 0; i < lamps.size(); ++i)
            shadows.Add(lamps[i], i);
        std::vector<uint32_t> winners;
        for (uint32_t i = 0; i < shadows.GetCount(); ++i)
            winners.push_back(shadows.GetLamp(i));
        return winners;
    }

    TEST(LampShadowsTests, TheBrightestCloseToTheCameraGetTheMaps)
    {
        const SceneView view = LookingFrom({ 0, 1, 0 }, { 0, 0, -1 });
        std::vector<SceneLamp> lamps;
        for (int i = 0; i < 6; ++i) // 0 is the farthest
            lamps.push_back(SpotAt({ 1, 3, -20.0f + 3 * i }, { 1, 0, -20.0f + 3 * i }));
        LampShadows shadows;
        EXPECT_EQ(GetWinners(view, lamps, shadows), (std::vector<uint32_t>{ 5, 4, 3, 2 }));
        lamps[0].Intensity = 1000.0f;
        EXPECT_EQ(GetWinners(view, lamps, shadows), (std::vector<uint32_t>{ 0, 5, 4, 3 }));

        // Those that can't matter
        lamps[0].CastsShadows = false;
        lamps[1].Intensity = 0.0f;
        lamps[2].OuterAngle = 0.0f; // Shines everywhere
        lamps[3].HasPlace = false;
        lamps[4].Position.z = 60.0f; // Behind the camera
        EXPECT_EQ(GetWinners(view, lamps, shadows), std::vector<uint32_t>{ 5 });
        lamps[5].ShadowStart = 50.0f; // Nothing is between there and the end of its light.
        EXPECT_TRUE(GetWinners(view, lamps, shadows).empty());
        lamps[5].ShadowStart = 0.1f;
        shadows.Begin(view, 0); // Off
        shadows.Add(lamps[5], 5);
        EXPECT_EQ(shadows.GetCount(), 0u);
    }

    // Walking past a row of lamps, no shadow appears or disappears all at once.
    TEST(LampShadowsTests, ShadowsFadeBeforeOtherLampsGetTheirMaps)
    {
        std::vector<SceneLamp> lamps;
        for (int i = 0; i < 20; ++i)
            lamps.push_back(SpotAt({ 1, 4, -5.0f * i }, { 1, 0, -5.0f * i }));
        std::vector<float> last;
        std::set<uint32_t> seen;
        for (int step = 0; step < 2000; ++step)
        {
            LampShadows shadows;
            const auto winners = GetWinners(LookingFrom({ 0, 1.7f, 2.0f - 0.03f * step }, { 0.3f, 0, -1 }), lamps, shadows);
            std::vector<float> now(lamps.size(), 0.0f);
            for (uint32_t i = 0; i < winners.size(); ++i)
            {
                now[winners[i]] = shadows.GetStrength(i);
                seen.insert(winners[i]);
            }
            if (!last.empty())
                for (size_t i = 0; i < lamps.size(); ++i)
                    // One that goes out of sight behind the camera may take its shadow along.
                    if (std::count(winners.begin(), winners.end(), uint32_t(i)))
                        EXPECT_NEAR(now[i], last[i], 0.12f) << "step " << step << ", lamp " << i;
            EXPECT_EQ(shadows.GetStrength(0), 1.0f);
            last = now;
        }
        EXPECT_GT(seen.size(), 10u);
    }

    // The matrix that draws a map and the numbers with which the shader reads it say the same, and all
    // that the lamp lights is in the map.
    TEST(LampShadowsTests, TheMapShowsTheWholeBeam)
    {
        std::mt19937 random(11);
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        const auto direction = [&] { return glm::normalize(glm::vec3(unit(random), unit(random), unit(random)) + 1e-4f); };
        const SceneView view{ glm::mat4(1.0f), OrthographicProjection(-100, 100, -100, 100, -100, 100) };
        for (int round = 0; round < 30; ++round)
        {
            std::vector<SceneLamp> lamps;
            for (int i = 0; i < 4; ++i)
            {
                const glm::vec3 position = 10.0f * direction();
                lamps.push_back(SpotAt(position, position + (round == 0 ? glm::vec3(0, i % 2 ? 1 : -1, 0) : direction()), 40.0f + 38.0f * unit(random), 4.0f - i));
            }
            LampShadows shadows;
            ASSERT_EQ(GetWinners(view, lamps, shadows), (std::vector<uint32_t>{ 0, 1, 2, 3 }));
            const auto constants = shadows.GetConstants();
            EXPECT_EQ(constants.Info.x, 15.0f);
            for (uint32_t map = 0; map < 4; ++map)
            {
                const SceneLamp& lamp = lamps[map];
                const auto tile = shadows.GetTile(map);
                const glm::vec3 beam = glm::normalize(lamp.Direction);
                for (int i = 0; i < 200; ++i)
                {
                    const float distance = 0.2f + 39.0f * std::abs(unit(random)), angle = lamp.OuterAngle * std::abs(unit(random));
                    const glm::vec3 side = glm::normalize(glm::cross(beam, direction()));
                    const glm::vec3 way = (beam * std::cos(angle) + side * std::sin(angle)) * distance, point = lamp.Position + way;
                    const glm::vec4 clip = shadows.GetMatrix(map) * glm::vec4(point, 1.0f);
                    const glm::vec3 place(glm::vec2(clip) / clip.w * 0.5f + 0.5f, clip.z / clip.w);
                    const glm::vec2 pixel = glm::vec2(place) * float(kImage);
                    ASSERT_GT(std::min(pixel.x - tile.X, pixel.y - tile.Y), 3.0f);
                    ASSERT_LT(std::max(pixel.x - tile.X, pixel.y - tile.Y), tile.Size - 3.0f);
                    if (distance * std::cos(angle) > lamp.ShadowStart)
                        ASSERT_LT(place.z, 1.0f);
                    ASSERT_GT(place.z, 0.0f);
                    EXPECT_TRUE(shadows.Touches(map, point, 1.0f));

                    const auto& numbers = constants.Maps[map];
                    const float along = glm::dot(way, beam);
                    const glm::vec2 inside = glm::vec2(glm::dot(way, glm::vec3(numbers.Right)), glm::dot(way, glm::vec3(numbers.Up))) / along;
                    EXPECT_NEAR(numbers.Tile.x + inside.x * numbers.Tile.z, place.x, 1e-4f);
                    EXPECT_NEAR(numbers.Tile.y + inside.y * numbers.Tile.z, place.y, 1e-4f);
                    EXPECT_NEAR(numbers.Right.w / along, place.z, 1e-4f);
                }
                EXPECT_FALSE(shadows.Touches(map, lamp.Position - beam * 5.0f, 1.0f)); // Behind it
                EXPECT_FALSE(shadows.Touches(map, lamp.Position + beam * 45.0f, 1.0f)); // Too far away
                EXPECT_FALSE(shadows.Touches(map, lamp.Position + beam * 20.0f, 1e-5f)); // Too small to see
            }
        }
    }

    TEST(LampGridTests, TheFirstLampsKeepTheirPlace)
    {
        const SceneView view = LookingFrom({ 0, 0, 0 }, { 0, 0, -1 });
        std::vector<SceneLamp> lamps(300);
        for (size_t i = 0; i < lamps.size(); ++i)
        {
            lamps[i].Position = { 0.001f * i, 0, i < 3 ? -100.0f : -5.0f };
            lamps[i].Range = 1.0f;
        }
        LampGrid grid;
        grid.Build(view, lamps, true, 3);
        ASSERT_EQ(grid.GetCount(), LampGrid::MaxLamps);
        for (int i = 0; i < 3; ++i)
            EXPECT_EQ(glm::vec3(grid.GetConstants().Lamps[i].Place), lamps[i].Position);
    }

    TEST(LampComponentTests, SettingsAreSavedAndCopied)
    {
        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        const auto* registration = ComponentRegistry::Get().GetRegistration("lamp");
        ASSERT_NE(registration, nullptr);
        Scene scene;
        Entity original = scene.CreateEntity("Torch");
        auto& lamp = original.AddComponent<LampComponent>();
        EXPECT_FALSE(lamp.CastsShadows);
        EXPECT_EQ(lamp.Size, 0.0f);
        lamp.Shape = LampShape::Spot;
        lamp.CastsShadows = true;
        lamp.ShadowStart = 0.35f;
        lamp.Size = 1.25f;
        Entity loaded = scene.CreateEntity("Loaded"), copy = scene.CreateEntity("Copy"), old = scene.CreateEntity("Old");
        registration->Deserialize(loaded, registration->Serialize(original));
        registration->Copy(original, copy);
        for (Entity entity : { loaded, copy })
        {
            const auto& result = entity.GetComponent<LampComponent>();
            EXPECT_EQ(result.Shape, LampShape::Spot);
            EXPECT_TRUE(result.CastsShadows);
            EXPECT_FLOAT_EQ(result.ShadowStart, 0.35f);
            EXPECT_FLOAT_EQ(result.Size, 1.25f);
        }
        // A file from before there were shadows
        registration->Deserialize(old, { { "shape", "spot" }, { "range", 7.0f } });
        EXPECT_FALSE(old.GetComponent<LampComponent>().CastsShadows);
        EXPECT_FLOAT_EQ(old.GetComponent<LampComponent>().ShadowStart, 0.1f);
        EXPECT_FLOAT_EQ(old.GetComponent<LampComponent>().Size, 0.0f);
    }

    constexpr int kPixels = 128;

    class LampShadowTest : public Renderer3DTest
    {
    protected:
        std::shared_ptr<Material> White;
        std::vector<SceneLamp> Lamps;
        SceneLight Sun;
        std::shared_ptr<const PixelReadback> Picture;

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            Target = Framebuffer::Create({ kPixels, kPixels });
            White = Rough();
            Sun.Intensity = Sun.AmbientIntensity = 0.0f;
        }
        void TearDown() override
        {
            Picture.reset();
            White.reset();
            Renderer3DTest::TearDown();
        }

        static std::shared_ptr<Material> Rough(MaterialData data = {})
        {
            data.Roughness = 1.0f;
            return Material::Create(data);
        }
        // Shines from the left at 45 degrees. A thing 0.5 in front of the ground, which faces the camera,
        // has its shadow about 0.5 farther right.
        static SceneLamp FromTheLeft() { return SpotAt({ -3, 0, 3 }, { 0, 0, 0 }, 40.0f, 20.0f); }

        void Draw(const SceneView& view, const std::function<void()>& draw)
        {
            Frame([&] {
                Renderer3D::BeginScene(view, Sun);
                for (const SceneLamp& lamp : Lamps)
                    Renderer3D::AddLamp(lamp);
                draw();
                Renderer3D::EndScene(*Commands, { kPixels, kPixels });
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = pass.ClearDepth = true;
                pass.ClearColorValue = Background;
                Commands->BeginRenderPass(pass);
                Renderer3D::Composite(*Commands);
                Commands->EndRenderPass();
                Picture = Commands->ReadPixels(*Target, 0, 0, kPixels, kPixels);
            });
            Renderer::GetDevice()->WaitIdle();
            ASSERT_TRUE(Picture && Picture->IsReady());
        }
        void DrawGround(float size = 20.0f) { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(glm::mat4(1.0f), { size, size, 1 })); }
        void DrawThing(Material& material, const glm::vec3& position, const glm::vec3& size = glm::vec3(0.25f), bool castsShadow = true)
        {
            Renderer3D::DrawMesh(*Cube, 0, material, glm::scale(glm::translate(glm::mat4(1.0f), position), size), Renderer3D::NoObject, castsShadow);
        }
        static int ToPixel(float place) { return static_cast<int>((place * 0.5f + 0.5f) * kPixels); } // In FlatView
        Color ReadAt(float x, float y = 0.0f) const { return Picture->At<Color>(ToPixel(x), ToPixel(y)); }
        std::vector<Color> GetAll() const
        {
            std::vector<Color> all;
            for (int y = 0; y < kPixels; ++y)
                for (int x = 0; x < kPixels; ++x)
                    all.push_back(Picture->At<Color>(x, y));
            return all;
        }
    };

    TEST_P(LampShadowTest, ThingsKeepLightFromWhatIsBehindThem)
    {
        Lamps = { FromTheLeft() };
        const auto draw = [&](bool castsShadow) {
            Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { -0.5f, 0, 0.5f }, glm::vec3(0.25f), castsShadow); });
        };
        draw(true);
        const Color lit = ReadAt(0.0f, 0.6f);
        EXPECT_GT(lit[0], 150);
        EXPECT_GT(ReadAt(0.6f)[0], 120);
        EXPECT_GT(ReadAt(-0.5f)[0], 150); // The thing itself
        ExpectColor(ReadAt(0.0f), { 0, 0, 0, 255 });
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 1u);
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 2u);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 2u);

        draw(false);
        const Color without = ReadAt(0.0f);
        EXPECT_GT(without[0], 150);
        const auto expectNone = [&](const char* why) {
            draw(true);
            ExpectColor(ReadAt(0.0f), without);
            EXPECT_EQ(Renderer3D::GetStats().LampShadows, 0u) << why;
            EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 0u) << why;
            EXPECT_EQ(Renderer3D::GetStats().Lamps, 1u) << why;
        };
        Lamps[0].CastsShadows = false;
        expectNone("not asked for");
        Lamps[0].CastsShadows = true;
        Lamps[0].OuterAngle = 0.0f;
        expectNone("shines everywhere");
        Lamps = { FromTheLeft() };
        Renderer3D::GetOptions().Shadows = false;
        expectNone("switched off");
    }

    TEST_P(LampShadowTest, ThingsOutsideThePictureCastShadowsToo)
    {
        Lamps = { SpotAt({ 0, 0, 8 }, { 0, 0, 0 }, 40.0f, 50.0f) }; // Behind the camera
        const auto draw = [&](bool thing) {
            Draw(PerspectiveView(3.0f), [&] {
                DrawGround();
                if (thing)
                    DrawThing(*White, { 0, 0, 4 }, glm::vec3(0.5f)); // Also behind it
            });
        };
        draw(false);
        const Color lit = ReadAt(0.0f), side = ReadAt(0.8f);
        EXPECT_GT(lit[0], 150);
        draw(true);
        ExpectColor(ReadAt(0.0f), { 0, 0, 0, 255 });
        ExpectColor(ReadAt(0.8f), side);
        EXPECT_EQ(Renderer3D::GetStats().Culled, 1u);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 1u);
    }

    // Every pixel of the map stands for a small square of a surface. If that goes wrong, lit surfaces
    // are covered in stripes.
    TEST_P(LampShadowTest, LitSurfacesDoNotShadeThemselves)
    {
        const auto ball = Mesh::Create(MeshData::CreateSphere(64, 32));
        for (const uint32_t mapSize : { 512u, 2048u })
            for (const float width : { 20.0f, 50.0f, 75.0f })
                for (const float angle : { 0.0f, 30.0f, 60.0f, 80.0f })
                {
                    Renderer3D::GetOptions().LampShadowMapSize = mapSize;
                    const float turn = glm::radians(angle);
                    Lamps = { SpotAt(5.0f * glm::vec3(-std::sin(turn), 0.05f, std::cos(turn)), { 0, 0, 0 }, width, 25.0f) };
                    std::vector<Color> pictures[2][2];
                    for (const bool shadows : { false, true })
                    {
                        Lamps[0].CastsShadows = shadows;
                        Draw(PerspectiveView(2.0f), [&] { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -0.5f }), { 60, 60, 1 })); });
                        pictures[0][shadows] = GetAll();
                        Draw(PerspectiveView(2.0f), [&] { Renderer3D::DrawMesh(*ball, 0, *White, glm::mat4(1.0f)); });
                        pictures[1][shadows] = GetAll();
                    }
                    for (const int round : { 0, 1 })
                    {
                        int wrong = 0, looked = 0;
                        for (size_t i = 0; i < pictures[round][0].size(); ++i)
                        {
                            const int without = pictures[round][0][i][0], with = pictures[round][1][i][0];
                            if (without < (round ? 90 : 8)) // The ball does shade its own edge.
                                continue;
                            ++looked;
                            wrong += std::abs(with - without) > 3;
                        }
                        EXPECT_GT(looked, 500);
                        EXPECT_LE(wrong, round ? looked / 200 : 0) << (round ? "ball" : "wall") << ", width " << width << ", angle " << angle << ", map " << mapSize;
                    }
                }
    }

    // A table straight below a lamp is equally far down everywhere, so its depths differ only by what numbers
    // can't hold. Without a small distance, it gets a weave of dark dots.
    TEST_P(LampShadowTest, SurfacesSquareToTheLightDoNotShadeThemselves)
    {
        const glm::vec3 place(10.317f, 0.861f, -8.093f);
        const SceneView view{ glm::lookAt(place + glm::vec3(0.4f, 0.9f, 1.3f), place, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
        const glm::mat4 lying = glm::rotate(glm::translate(glm::mat4(1.0f), place), -glm::half_pi<float>(), glm::vec3(1, 0, 0));
        const auto count = [&](const std::function<void(bool)>& cast) {
            std::vector<Color> pictures[2];
            for (const bool shadows : { false, true })
            {
                cast(shadows);
                Draw(view, [&] { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(lying, { 4, 4, 1 })); });
                pictures[shadows] = GetAll();
            }
            int wrong = 0, looked = 0;
            for (size_t i = 0; i < pictures[0].size(); ++i)
                if (pictures[0][i][0] >= 8)
                    ++looked, wrong += std::abs(pictures[1][i][0] - pictures[0][i][0]) > 3;
            EXPECT_GT(looked, 1000);
            return wrong;
        };
        for (const glm::vec3& way : { glm::vec3(-4.517f, 1.489f, -1.277f), glm::vec3(0.113f, 1.759f, 0.271f), glm::vec3(1.931f, 0.977f, -0.613f) })
        {
            Lamps = { SpotAt(place + way, place + glm::vec3(way.x, 0.0f, way.z), 82.0f, 30.0f) };
            EXPECT_EQ(count([&](bool shadows) { Lamps[0].CastsShadows = shadows; }), 0) << "lamp " << way.x << ", " << way.y;
        }
        Lamps.clear();
        Sun.Direction = { 0, -1, 0 };
        Sun.Intensity = 1.0f;
        EXPECT_EQ(count([&](bool shadows) { Sun.CastsShadows = shadows; }), 0) << "sun";
    }

    TEST_P(LampShadowTest, ShadowsStartRightAtTheFoot)
    {
        Lamps = { FromTheLeft() };
        Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { 0, 0, 0.25f }, glm::vec3(0.5f)); }); // From -0.25 to 0.25
        for (const float y : { -0.15f, 0.0f, 0.15f })
        {
            EXPECT_LT(ReadAt(0.28f, y)[0], 25) << y;
            EXPECT_EQ(ReadAt(0.5f, y)[0], 0) << y;
            EXPECT_GT(ReadAt(-0.28f, y)[0], 150) << y;
        }
        // Up close, too, where the camera sees the slightest gap
        SceneView close{ glm::translate(glm::mat4(1.0f), { -0.25f, 0, -10 }), OrthographicProjection(-0.1f, 0.1f, -0.1f, 0.1f, 0, 20) };
        Draw(close, [&] { DrawGround(); DrawThing(*White, { 0, 0, 0.25f }, glm::vec3(0.5f)); });
        int brightest = 0;
        for (int x = kPixels / 2 + 16; x < kPixels; ++x) // From 2.5 cm beside it
            brightest = std::max(brightest, int(Picture->At<Color>(x, kPixels / 2)[0]));
        EXPECT_LT(brightest, 10);
    }

    TEST_P(LampShadowTest, EdgesAreSoft)
    {
        Lamps = { FromTheLeft() };
        Renderer3D::GetOptions().LampShadowMapSize = 512;
        Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { -0.5f, 0, 0.5f }, { 0.25f, 4.0f, 0.25f }); });
        int between = 0, last = 0;
        const int full = ReadAt(0.5f)[0];
        for (int x = ToPixel(0.0f); x < ToPixel(0.5f); ++x)
        {
            const int now = Picture->At<Color>(x, kPixels / 2)[0];
            EXPECT_GE(now, last - 2);
            between += now > 15 && now < full - 15;
            last = now;
        }
        EXPECT_GE(between, 3);
        EXPECT_LE(between, 12);
    }

    TEST_P(LampShadowTest, HolesLetLightThroughAndGlassCastsNone)
    {
        const Color pixels[] = { { 255, 255, 255, 255 }, { 255, 255, 255, 0 } }; // The right half is missing
        TextureSettings settings;
        settings.Magnification = TextureFilter::Nearest;
        auto texture = Texture2D::Create(2, 1, settings);
        texture->SetData(const_cast<Color*>(pixels), sizeof(pixels));
        MaterialData data;
        data.TwoSided = true;
        data.BaseColorTexture = AssetRegistry::Get().Add(texture);
        Lamps = { FromTheLeft() };
        for (const MaterialSurface surface : { MaterialSurface::Cutout, MaterialSurface::Solid, MaterialSurface::SeeThrough })
        {
            data.Surface = surface;
            const auto material = Rough(data);
            // From x = -0.8 to -0.2, so its shadow goes from about -0.36 to 0.36
            Draw(FlatView(), [&] {
                DrawGround();
                Renderer3D::DrawMesh(*Quad, 0, *material, glm::scale(glm::translate(glm::mat4(1.0f), { -0.5f, 0, 0.5f }), glm::vec3(0.6f)));
            });
            EXPECT_EQ(ReadAt(-0.1f)[0] < 5, surface != MaterialSurface::SeeThrough) << int(surface);
            EXPECT_EQ(ReadAt(0.15f)[0] < 5, surface == MaterialSurface::Solid) << int(surface);
        }
    }

    TEST_P(LampShadowTest, ShadowsBendWithTheirMesh)
    {
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        ASSERT_TRUE(bar && bar->GetSkin());
        const auto at = [](const glm::vec3& position, float angle, float size) {
            return glm::rotate(glm::translate(glm::mat4(1.0f), position), angle, glm::vec3(0, 0, 1)) * glm::scale(glm::mat4(1.0f), glm::vec3(size));
        };
        const auto halves = Texture2D::Create(1, 2);
        const Color pixels[2] = { { 255, 255, 255, 0 }, { 255, 255, 255, 255 } }; // Nothing at the bottom
        halves->SetData(pixels, sizeof(pixels));
        MaterialData data;
        data.BaseColorTexture = AssetRegistry::Get().Add(halves);
        Lamps = { SpotAt({ 2, 0, 9 }, { 0, 0, 0 }, 30.0f, 80.0f) };
        for (const MaterialSurface surface : { MaterialSurface::Solid, MaterialSurface::Cutout })
        {
            data.Surface = surface;
            const auto look = Rough(data);
            // The bar stands at x = 0.6 and is 1 high. The light goes to the left behind it: its shadow is at
            // -0.1, and a half larger.
            const auto drawWith = [&](float bend) {
                const glm::mat4 lower = at({ 0.6f, -0.5f, 3.0f }, 0.0f, 0.5f);
                Draw(FlatView(), [&] {
                    DrawGround();
                    Renderer3D::DrawMesh(*bar, 0, *look, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)),
                                                                                             Renderer3D::Transform(glm::transpose(lower * at({ 0, 1, 0 }, bend, 1.0f))) });
                });
            };
            drawWith(0.0f);
            EXPECT_LT(ReadAt(-0.1f, 0.4f)[0], 5);
            EXPECT_GT(ReadAt(-0.6f, 0.0f)[0], 150);
            EXPECT_EQ(ReadAt(-0.1f, -0.5f)[0] < 5, surface == MaterialSurface::Solid);
            drawWith(glm::half_pi<float>());
            EXPECT_GT(ReadAt(-0.1f, 0.4f)[0], 150);
            EXPECT_LT(ReadAt(-0.6f, 0.0f)[0], 5) << "surface " << int(surface);
            EXPECT_EQ(ReadAt(-0.1f, -0.5f)[0] < 5, surface == MaterialSurface::Solid);
        }
    }

    TEST_P(LampShadowTest, EqualThingsShareADrawCall)
    {
        Lamps = { FromTheLeft() };
        const auto draw = [&] {
            Draw(FlatView(), [&] {
                DrawGround();
                for (int i = 0; i < 9; ++i)
                    DrawThing(*White, { -0.8f + 0.2f * i, 0.5f, 0.5f }, glm::vec3(0.1f));
            });
            return GetAll();
        };
        const auto together = draw();
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 2u);
        Renderer3D::GetOptions().Instancing = false;
        EXPECT_EQ(draw(), together);
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 10u);
    }

    TEST_P(LampShadowTest, FourLampsCastShadowsAtATime)
    {
        // Six lamps above a wall, each with a thing right below it. The camera sees them without perspective,
        // so the brighter lamps win.
        for (int i = 0; i < 6; ++i)
        {
            const glm::vec3 place(-0.6f + 0.6f * (i % 3), i < 3 ? 0.5f : -0.5f, 0.0f);
            Lamps.push_back(SpotAt(place + glm::vec3(0, 0, 1), place, 15.0f, 0.7f * std::pow(1.35f, float(i))));
        }
        std::reverse(Lamps.begin(), Lamps.end()); // Their order must not matter.
        const auto draw = [&] {
            Draw(FlatView(), [&] {
                DrawGround();
                for (const SceneLamp& lamp : Lamps)
                    DrawThing(*White, lamp.Position - glm::vec3(0, 0, 0.5f), glm::vec3(0.1f)); // Its shadow is 0.22 wide.
            });
            std::vector<bool> isDark;
            for (int i = 0; i < 6; ++i) // Next to the thing, but still in its shadow
                isDark.push_back(ReadAt(-0.6f + 0.6f * (i % 3) + 0.08f, i < 3 ? 0.5f : -0.5f)[0] < 40);
            return isDark;
        };
        EXPECT_EQ(draw(), (std::vector<bool>{ false, false, true, true, true, true }));
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 4u);
        EXPECT_EQ(Renderer3D::GetStats().Lamps, 6u);
        for (SceneLamp& lamp : Lamps)
            lamp.CastsShadows = lamp.Intensity < 1.0f || lamp.Intensity > 3.0f;
        EXPECT_EQ(draw(), (std::vector<bool>{ true, true, false, false, false, true }));
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 3u);
        // Only so many lamps can shine at once. Those that cast shadows stay, even if all others are nearer.
        SceneLamp faint;
        faint.Position = { 0, 0, 5 };
        faint.Range = 100.0f;
        faint.Intensity = 1e-6f;
        Lamps.insert(Lamps.begin(), 200, faint);
        draw();
        EXPECT_EQ(Renderer3D::GetStats().Lamps, Renderer3D::MaxLamps);
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 3u);
        for (int i = 0; i < 6; ++i) // Beside the shadow, but still in the beam
            EXPECT_EQ(ReadAt(-0.6f + 0.6f * (i % 3) + 0.18f, i < 3 ? 0.5f : -0.5f)[0] > 80, i < 2 || i == 5) << i;
    }

    TEST_P(LampShadowTest, TheHousingOfALampCastsNone)
    {
        Lamps = { FromTheLeft() };
        const auto draw = [&](float start) {
            Lamps[0].ShadowStart = start;
            Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, Lamps[0].Position, glm::vec3(0.1f)); }); // All around the lamp
            return int(ReadAt(0.0f)[0]);
        };
        EXPECT_GT(draw(0.1f), 150);
        EXPECT_EQ(draw(0.01f), 0);
    }

    TEST_P(LampShadowTest, EachShadowOnlyTakesTheLightOfItsOwnLamp)
    {
        SceneLamp left = SpotAt({ -3, 0, 3 }, { 0, 0, 0 }, 40.0f, 8.0f), right = SpotAt({ 3, 0, 3 }, { 0, 0, 0 }, 40.0f, 8.0f);
        left.Color = { 1, 0, 0 };
        right.Color = { 0, 1, 0 };
        SceneLight sun = Headlight();
        sun.Color = { 0, 0, 1 };
        sun.Direction = { 0, 1, -1 }; // Its shadow goes up.
        sun.Intensity = 0.5f;
        const auto draw = [&] { Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { 0, 0, 0.5f }, glm::vec3(0.25f)); }); };
        Lamps = { left, right };
        Sun = sun;
        draw();
        const auto isLit = [](const Color& color) { return std::array{ color[0] > 80, color[1] > 80, color[2] > 80 }; };
        EXPECT_EQ(isLit(ReadAt(0.5f)), (std::array{ false, true, true }));
        EXPECT_EQ(isLit(ReadAt(-0.5f)), (std::array{ true, false, true }));
        EXPECT_EQ(isLit(ReadAt(0.0f, 0.5f)), (std::array{ true, true, false }));
        EXPECT_EQ(isLit(ReadAt(0.0f, -0.5f)), (std::array{ true, true, true }));
        const Color both = ReadAt(0.0f, 0.5f);

        // The sun's shadow looks the same without lamps, and theirs without the sun.
        Lamps.clear();
        draw();
        EXPECT_EQ(isLit(ReadAt(0.0f, 0.5f)), (std::array{ false, false, false }));
        EXPECT_EQ(isLit(ReadAt(0.5f)), (std::array{ false, false, true }));
        Lamps = { left, right };
        Sun.Intensity = 0.0f;
        draw();
        EXPECT_EQ(isLit(ReadAt(0.5f)), (std::array{ false, true, false }));
        ExpectColor(ReadAt(0.0f, 0.5f), { both[0], both[1], 0, 255 });
    }

    // Light of a lamp comes through thin skin just as sunlight does.
    TEST_P(LampShadowTest, TheMapMeasuresHowThickThingsAre)
    {
        MaterialData data;
        data.Translucency = 1.0f;
        data.TranslucencyColor = { 1.0f, 0.5f, 0.0f };
        data.TranslucencyDepth = 0.1f;
        const auto skin = Rough(data);
        const auto behind = [&](float depth, bool roof) {
            Draw(FlatView(), [&] {
                DrawThing(*skin, { 0, 0, 0 }, { 1, 1, depth });
                if (roof) // Between the lamp and all of it
                    DrawThing(*White, { 0, 0, -5 }, { 4, 4, 0.1f });
            });
            return ReadAt(0.0f);
        };
        std::vector<Color> byLamp, bySun;
        for (const bool lamp : { true, false })
        {
            Sun = lamp ? SceneLight{} : Headlight();
            Sun.Direction = { 0, 0, 1 };
            Sun.Intensity = lamp ? 0.0f : 1.0f;
            Sun.AmbientIntensity = 0.0f;
            Lamps.clear();
            if (lamp)
                Lamps = { SpotAt({ 0, 0, -20 }, { 0, 0, 0 }, 10.0f, 400.0f) };
            if (lamp)
                Lamps[0].Range = 1000.0f;
            auto& results = lamp ? byLamp : bySun;
            results = { behind(0.02f, false), behind(0.15f, false), behind(1.0f, false), behind(0.02f, true) };
        }
        EXPECT_GT(byLamp[0][0], 150);
        EXPECT_LT(byLamp[1][0], byLamp[0][0] - 20);
        EXPECT_LT(byLamp[2][0], 10);
        EXPECT_LT(byLamp[3][0], 10); // Whatever gets no light can't let any through.
        for (size_t i = 0; i < byLamp.size(); ++i)
            ExpectColor(byLamp[i], bySun[i], 5);
    }

    // All kinds of surfaces show the shadows on them.
    TEST_P(LampShadowTest, EveryMaterialShowsShadows)
    {
        Lamps = { FromTheLeft() };
        for (const MaterialSurface surface : { MaterialSurface::Solid, MaterialSurface::Cutout, MaterialSurface::SeeThrough })
            for (const float skin : { 0.0f, 0.5f })
                for (const uint32_t samples : { 1u, 4u })
                {
                    Renderer3D::GetOptions().Samples = samples;
                    MaterialData data;
                    data.Surface = surface;
                    data.Translucency = skin;
                    data.TranslucencyDepth = 0.001f;
                    const auto ground = Rough(data);
                    Draw(FlatView(), [&] {
                        Renderer3D::DrawMesh(*Quad, 0, *ground, glm::scale(glm::mat4(1.0f), glm::vec3(20)));
                        DrawThing(*White, { -0.5f, 0, 0.5f });
                    });
                    EXPECT_LT(ReadAt(0.0f)[0], 8) << int(surface) << ", skin " << skin;
                    EXPECT_GT(ReadAt(0.0f, 0.6f)[0], 150) << int(surface) << ", skin " << skin;
                }
    }

    TEST_P(LampShadowTest, ScenesHandTheSettingsOver)
    {
        AssetRegistry& registry = AssetRegistry::Get();
        Scene scene;
        auto& sun = scene.CreateEntity("Sun").AddComponent<DirectionalLightComponent>();
        sun.Intensity = sun.AmbientIntensity = 0.0f;
        const auto add = [&](AssetID mesh, const glm::vec3& position, const glm::vec3& size) {
            Entity entity = scene.CreateEntity("Thing");
            entity.GetComponent<TransformComponent>().Position = position;
            entity.GetComponent<TransformComponent>().Scale = size;
            entity.AddComponent<MeshRendererComponent>(mesh).MaterialIDs = { registry.Add(White) };
            return entity;
        };
        add(registry.Add(Quad), { 0, 0, 0 }, glm::vec3(20));
        Entity thing = add(BuiltinAssets::Cube, { -0.5f, 0, 0.5f }, glm::vec3(0.25f));
        Entity torch = scene.CreateEntity("Torch");
        torch.GetComponent<TransformComponent>().Position = { -3, 0, 3 };
        torch.GetComponent<TransformComponent>().LookAt({ 0, 0, 0 });
        auto& lamp = torch.AddComponent<LampComponent>();
        lamp.Shape = LampShape::Spot;
        lamp.OuterAngle = 0.7f;
        lamp.Intensity = 20.0f;
        lamp.Range = 40.0f;
        const auto draw = [&] {
            EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            SceneRenderer::Render(scene, FlatView(), pass);
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return int(ReadPixel(*Target, ToPixel(0.0f), kPixels / 2)[0]);
        };
        const int lit = draw();
        EXPECT_GT(lit, 100);
        lamp.CastsShadows = true;
        EXPECT_LT(draw(), 5);
        lamp.ShadowStart = 5.0f; // Behind the cube
        EXPECT_GT(draw(), 100);
        lamp.ShadowStart = 0.1f;
        thing.GetComponent<MeshRendererComponent>().CastsShadows = false;
        EXPECT_GT(draw(), 100);
        lamp.Size = 4.0f;
        EXPECT_LT(draw(), lit - 20);
        lamp.Shape = LampShape::Point;
        thing.GetComponent<MeshRendererComponent>().CastsShadows = true;
        lamp.Size = 0.0f;
        EXPECT_GT(draw(), 100); // Point lamps cast none.
    }

    INSTANTIATE_TEST_SUITE_P(Backends, LampShadowTest, ::testing::ValuesIn(Backends()), BackendName);

}
