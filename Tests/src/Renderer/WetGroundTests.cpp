// How things look after rain: darker, smoother, and with puddles where the ground is flat.

#include "Renderer3DFixture.h"

#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/WetnessComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/RayScene.h"
#include "Pillar/Renderer/Renderer.h"

namespace BackendTests {

    namespace {

        constexpr uint32_t kWide = 96;

        class WetGroundTest : public Renderer3DTest
        {
        protected:
            SceneView Above, Ahead;
            SceneLight Light;
            SceneWetness Wetness;

            void SetUp() override
            {
                Renderer3DTest::SetUp();
                Target = Framebuffer::Create({ kWide, kWide });
                // Straight down at 16 by 16 metres of ground
                Above = { glm::lookAt(glm::vec3(0, 10, 0), glm::vec3(0), glm::vec3(0, 0, -1)), OrthographicProjection(-8, 8, -8, 8, 0, 20) };
                Ahead = { glm::translate(glm::mat4(1.0f), { 0, -1.6f, 0 }), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.05f) };
                Light.Intensity = 0.0f;
                Light.AmbientIntensity = 0.6f;
                Light.AmbientColor = glm::vec3(1.0f);
            }

            static MaterialData Stone()
            {
                MaterialData data;
                data.Roughness = 0.9f;
                data.BaseColor = { 0.8f, 0.8f, 0.8f, 1.0f };
                return data;
            }
            static glm::mat4 Block(const glm::vec3& middle, const glm::vec3& size) { return glm::scale(glm::translate(glm::mat4(1.0f), middle), size); }

            // How bright each pixel is, as light
            std::vector<float> Draw(const SceneView& view, const std::function<void()>& draw)
            {
                std::shared_ptr<const PixelReadback> pixels;
                Frame([&] {
                    Renderer3D::BeginScene(view, Light);
                    if (Wetness.Amount >= 0.0f)
                        Renderer3D::SetWetness(Wetness);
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
            std::vector<float> DrawGround(Material& look)
            {
                return Draw(Above, [&] { Renderer3D::DrawMesh(*Cube, 0, look, Block({ 0, -0.5f, 0 }, { 40, 1, 40 })); });
            }
            static float Average(const std::vector<float>& picture)
            {
                float sum = 0.0f;
                for (const float one : picture)
                    sum += one;
                return sum / picture.size();
            }
            static float PartBelow(const std::vector<float>& picture, float light)
            {
                return float(std::count_if(picture.begin(), picture.end(), [&](float one) { return one < light; })) / picture.size();
            }
        };

    }

    TEST_P(WetGroundTest, WaterDarkensWhatSoaksItUp)
    {
        Wetness.Puddles = 0.0f;
        const auto stone = Material::Create(Stone());
        MaterialData data = Stone();
        data.GetsWet = 0.0f;
        const auto sheltered = Material::Create(data);
        data = Stone();
        data.Roughness = 0.3f;
        const auto tiles = Material::Create(data);
        const auto see = [&](Material& look, float amount) {
            Wetness.Amount = amount;
            return Average(DrawGround(look));
        };
        const float dry = see(*stone, -1.0f); // Nobody has said anything about rain.
        EXPECT_FLOAT_EQ(see(*stone, 0.0f), dry);
        EXPECT_LT(see(*stone, 1.0f), dry * 0.7f);
        EXPECT_GT(see(*stone, 1.0f), dry * 0.35f);
        EXPECT_LT(see(*stone, 1.0f), see(*stone, 0.5f));
        EXPECT_LT(see(*stone, 0.5f), dry);
        EXPECT_FLOAT_EQ(see(*sheltered, 1.0f), dry);
        EXPECT_NEAR(see(*tiles, 1.0f), see(*tiles, 0.0f), 0.02f) << "Smooth things don't soak.";
    }

    TEST_P(WetGroundTest, PuddlesCoverAsMuchAsAsked)
    {
        const auto stone = Material::Create(Stone());
        const auto under = [&](float puddles, float size) {
            Wetness.Puddles = 0.0f;
            const float light = Average(DrawGround(*stone));
            Wetness.Puddles = puddles;
            Wetness.PuddleSize = size;
            return PartBelow(DrawGround(*stone), light * 0.75f);
        };
        EXPECT_EQ(under(0.0f, 3.0f), 0.0f);
        const float few = under(0.35f, 1.0f), half = under(0.5f, 1.0f), many = under(0.65f, 1.0f);
        EXPECT_GT(few, 0.03f);
        EXPECT_LT(few, 0.35f);
        EXPECT_NEAR(half, 0.5f, 0.15f);
        EXPECT_GT(many, 0.65f);
        EXPECT_GT(under(1.0f, 3.0f), 0.98f);
    }

    TEST_P(WetGroundTest, NoPuddlesOnWallsAndSlopes)
    {
        const auto stone = Material::Create(Stone());
        for (const float tilt : { 90.0f, 40.0f })
        {
            const auto draw = [&] {
                Renderer3D::DrawMesh(*Cube, 0, *stone, glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), { 0, 1.6f, -6 }), glm::radians(tilt), { 1, 0, 0 }), { 40, 0.1f, 40 }));
            };
            Wetness.Puddles = 1.0f;
            const auto wet = Draw(Ahead, draw);
            Wetness.Puddles = 0.0f;
            const auto none = Draw(Ahead, draw);
            // The ground near water is wetter, but none of it is under water.
            EXPECT_LT(PartBelow(wet, Average(none) * 0.7f), 0.01f) << tilt;
        }
    }

    TEST_P(WetGroundTest, SmoothPlacesOfATextureFillFirst)
    {
        // The left half of the texture is smooth already.
        const auto surface = Texture2D::Create(2, 1);
        const Color pixels[2] = { { 0, 20, 0, 255 }, { 0, 255, 0, 255 } };
        surface->SetData(pixels, sizeof(pixels));
        MaterialData data = Stone();
        data.Roughness = 1.0f;
        data.MetallicRoughnessTexture = AssetRegistry::Get().Add(surface);
        const auto ground = Material::Create(data);
        Wetness.PuddleSize = 1.0f;
        const auto cover = [&](float puddles) {
            Wetness.Puddles = puddles;
            return DrawGround(*ground);
        };
        const auto none = cover(0.0f), some = cover(0.4f);
        // The mesh has the texture once across 40 metres, and its middle is that of the picture.
        int count[2] = {};
        for (uint32_t y = 0; y < kWide; ++y)
            for (uint32_t x = 0; x < kWide; ++x)
                if (x < kWide / 4 || x >= kWide * 3 / 4)
                    count[x >= kWide / 2] += some[y * kWide + x] < none[y * kWide + x] * 0.8f;
        EXPECT_GT(std::max(count[0], count[1]), 2 * std::min(count[0], count[1]));
    }

    TEST_P(WetGroundTest, PuddlesMirrorWhatIsAboveThem)
    {
        if (!RayScene::IsSupported())
            GTEST_SKIP() << "This graphics card can't send rays.";
        MaterialData data = Stone();
        data.BaseColor = { 0, 0, 0, 1 };
        const auto ground = Material::Create(data);
        data.Emissive = glm::vec3(1.0f);
        const auto sign = Material::Create(data);
        Light.AmbientIntensity = 0.0f;
        Ahead.Mirrors.Strength = 1.0f;
        const auto see = [&](float amount, float puddles) {
            Wetness.Amount = amount;
            Wetness.Puddles = puddles;
            return Draw(Ahead, [&] {
                Renderer3D::DrawMesh(*Cube, 0, *ground, Block({ 0, -0.5f, 0 }, { 80, 1, 80 }));
                Renderer3D::DrawMesh(*Cube, 0, *sign, Block({ 0, 2.0f, -9.0f }, { 1.0f, 4.0f, 0.1f }));
            });
        };
        // Up to 11.6 degrees below the horizon, one sees the ground in front of the sign, and in it the sign.
        const auto dry = see(0.0f, 1.0f), wet = see(1.0f, 1.0f), film = see(1.0f, 0.0f);
        const uint32_t row = static_cast<uint32_t>(kWide / 2 - kWide / 2 * std::tan(glm::radians(18.0f)) / std::tan(glm::radians(30.0f)));
        const auto at = [&](const std::vector<float>& picture, uint32_t x) {
            // Rows may go up or down. The sign is only in the upper half.
            const bool isUp = picture[(kWide * 5 / 8) * kWide + kWide / 2] > 0.5f;
            return picture[(isUp ? row : kWide - 1 - row) * kWide + x];
        };
        EXPECT_LT(at(dry, kWide / 2), 0.005f);
        EXPECT_GT(at(wet, kWide / 2), 0.05f);
        EXPECT_LT(at(wet, kWide / 4), 0.01f) << "Water is flat, so nothing is blurred sideways.";
        EXPECT_GT(at(film, kWide / 2), 0.02f) << "A film of water shows a streak.";
        EXPECT_LT(at(film, kWide / 2), at(wet, kWide / 2));
    }

    TEST_P(WetGroundTest, ABulbShinesAroundItselfInAPuddle)
    {
        if (!RayScene::IsSupported())
            GTEST_SKIP() << "This graphics card can't send rays.";
        // Water is never quite still. So there is a weak streak above and below the bulb, but none in a floor that is as smooth and dry.
        MaterialData data = Stone();
        data.BaseColor = { 0, 0, 0, 1 };
        const auto ground = Material::Create(data);
        data.Roughness = 0.04f;
        const auto polished = Material::Create(data);
        data.Emissive = glm::vec3(1.0f);
        data.EmissiveStrength = 60.0f;
        data.GivesLight = false;
        const auto bulb = Material::Create(data);
        Light.AmbientIntensity = 0.0f;
        Ahead.Mirrors.Strength = 1.0f;
        const auto see = [&](float amount, Material& floor) {
            Wetness.Amount = amount;
            Wetness.Puddles = 1.0f;
            const auto picture = Draw(Ahead, [&] {
                SceneLamp lamp;
                lamp.Position = { 0, 3.8f, -9.0f };
                lamp.Direction = { 0, -1, 0 };
                lamp.OuterAngle = 0.3f;
                lamp.InnerAngle = 0.2f;
                lamp.CastsShadows = false;
                lamp.Range = 20.0f;
                lamp.Intensity = 1.0f;
                Renderer3D::AddLamp(lamp);
                Renderer3D::DrawMesh(*Cube, 0, floor, Block({ 0, -0.5f, 0 }, { 80, 1, 80 }));
                Renderer3D::DrawMesh(*Cube, 0, *bulb, Block({ 0, 4.0f, -9.0f }, glm::vec3(0.3f)));
            });
            // In the column of the bulb, how many pixels are neither dark nor the bulb
            int count = 0;
            for (uint32_t y = 0; y < kWide; ++y)
                count += picture[y * kWide + kWide / 2] > 0.004f && picture[y * kWide + kWide / 2] < 0.9f;
            return count;
        };
        const int inWater = see(1.0f, *ground), inPolish = see(0.0f, *polished);
        EXPECT_GT(inWater, inPolish + 8);
    }

    TEST_P(WetGroundTest, AComponentWetsTheScene)
    {
        Scene scene("Rain");
        Entity camera = scene.CreateEntity("Camera");
        camera.AddComponent<CameraComponent>().Projection = CameraProjection::Perspective;
        Entity sun = scene.CreateEntity("Sun");
        sun.AddComponent<DirectionalLightComponent>().AmbientIntensity = 0.6f;
        const auto stone = Material::Create(Stone());
        Entity rain = scene.CreateEntity("Rain");
        rain.AddComponent<WetnessComponent>() = {};
        rain.GetComponent<WetnessComponent>().Puddles = 0.3f;
        rain.GetComponent<WetnessComponent>().PuddleSize = 5.0f;
        rain.GetComponent<WetnessComponent>().Amount = 0.8f;

        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        const auto* registration = ComponentRegistry::Get().GetRegistration("wetness");
        ASSERT_NE(registration, nullptr);
        Entity loaded = scene.CreateEntity("Loaded");
        registration->Deserialize(loaded, registration->Serialize(rain));
        for (Entity entity : { scene.DuplicateEntity(rain), loaded })
        {
            EXPECT_FLOAT_EQ(entity.GetComponent<WetnessComponent>().Amount, 0.8f);
            EXPECT_FLOAT_EQ(entity.GetComponent<WetnessComponent>().Puddles, 0.3f);
            EXPECT_FLOAT_EQ(entity.GetComponent<WetnessComponent>().PuddleSize, 5.0f);
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, WetGroundTest, ::testing::ValuesIn(Backends()), BackendName);

}
