// Skin, membranes and leaves: creases, light that gets into a surface, and glassy edges.

#include "Renderer3DFixture.h"
#include "../Motions/BendingBar.h"

#include <algorithm>

using namespace Pillar;
using namespace BackendTests;
using namespace MotionTests;

namespace {

    using Rows = Renderer3D::Transform;

    class SkinLightTest : public Renderer3DTest
    {
    protected:
        // One pixel of a colour, or a few side by side. What a material reads from it stays exact.
        static AssetID Picture(const std::vector<Color>& pixels)
        {
            auto texture = Texture2D::Create(static_cast<uint32_t>(pixels.size()), 1);
            texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size() * sizeof(Color)));
            return AssetRegistry::Get().Add(texture);
        }
        static MaterialData Skin(float thinness = 0.0f)
        {
            MaterialData data;
            data.Roughness = 1.0f;
            data.Thinness = thinness;
            data.Translucency = 1.0f;
            data.TranslucencyColor = { 1.0f, 0.5f, 0.0f };
            data.TranslucencyDepth = 0.1f;
            return data;
        }
        static SceneLight From(const glm::vec3& direction, float ambient = 0.0f)
        {
            SceneLight light;
            light.Direction = direction;
            light.AmbientColor = { 1.0f, 1.0f, 1.0f };
            light.AmbientIntensity = ambient;
            return light;
        }
        // How bright a square is that faces the camera, for a light at an angle to its front
        Color Tilted(const MaterialData& data, float degrees)
        {
            const float angle = glm::radians(degrees);
            SceneLight light = From({ std::sin(angle), 0.0f, -std::cos(angle) });
            light.CastsShadows = false;
            light.Intensity = 0.5f;
            return DrawQuad(Material::Create(data), light);
        }
        static Color Bytes(const glm::vec4& color)
        {
            const glm::vec4 bytes = glm::clamp(color, 0.0f, 1.0f) * 255.0f + 0.5f;
            return { uint8_t(bytes.r), uint8_t(bytes.g), uint8_t(bytes.b), uint8_t(bytes.a) };
        }
    };

    TEST_P(SkinLightTest, CreasesAreDarkOnlyIfTheMaterialAsksForIt)
    {
        MaterialData data;
        data.BaseColor = { 0.6f, 0.6f, 0.6f, 1.0f };
        data.Roughness = 1.0f;
        data.MetallicRoughnessTexture = Picture({ { 0, 255, 0, 255 } }); // Red is 0: deep inside a fold
        const auto material = Material::Create(data);
        const SceneLight sky = From({ 0, 0, 1 }, 1.0f), flat = From({ 3, 0, -1 }), straight = From({ 0, 0, -1 });
        const Color skyBefore = DrawQuad(material, sky), flatBefore = DrawQuad(material, flat), straightBefore = DrawQuad(material, straight);
        EXPECT_GT(skyBefore[0], 100);
        EXPECT_GT(flatBefore[0], 60);

        data.OcclusionStrength = 1.0f;
        material->SetData(data);
        EXPECT_LT(DrawQuad(material, sky)[0], 10);
        EXPECT_LT(DrawQuad(material, flat)[0], flatBefore[0] / 2); // Flat light can't get into the fold,
        ExpectColor(DrawQuad(material, straight), straightBefore); // but light that shines right into it can.

        data.OcclusionStrength = 0.5f;
        material->SetData(data);
        const Color half = DrawQuad(material, sky);
        EXPECT_GT(half[0], 40);
        EXPECT_LT(half[0], skyBefore[0] - 20);

        // Without a texture there is nothing to read, and open places stay as they are.
        data.OcclusionStrength = 1.0f;
        data.MetallicRoughnessTexture = Picture({ { 255, 255, 0, 255 } });
        material->SetData(data);
        ExpectColor(DrawQuad(material, sky), skyBefore);
        data.MetallicRoughnessTexture = {};
        material->SetData(data);
        data.OcclusionStrength = 0.0f;
        ExpectColor(DrawQuad(material, sky), DrawQuad(Material::Create(data), sky));
    }

    TEST_P(SkinLightTest, LightGetsAroundTheEdgeOfTheLitSide)
    {
        MaterialData stone = Skin();
        stone.Translucency = 0.0f;
        // Straight light is the same for both, and a little behind the edge only skin is lit, mostly red.
        ExpectColor(Tilted(Skin(), 0.0f), Tilted(stone, 0.0f), 4);
        EXPECT_EQ(Tilted(stone, 95.0f)[0], 0);
        const Color skin = Tilted(Skin(), 95.0f);
        EXPECT_GT(skin[0], 30);
        EXPECT_GT(skin[0], skin[1] + 5);
        EXPECT_GT(skin[1], skin[2]);
        EXPECT_EQ(Tilted(Skin(), 150.0f)[0], 0); // Far behind it, nothing comes through something thick.
    }

    TEST_P(SkinLightTest, BlueOneIsThinAndZeroIsThick)
    {
        const auto fromBehind = [&](float thinness) { return Tilted(Skin(thinness), 170.0f); };
        const Color thick = fromBehind(0.0f), middle = fromBehind(0.5f), thin = fromBehind(1.0f);
        EXPECT_EQ(thick[0], 0);
        EXPECT_GT(middle[0], 80);
        EXPECT_GT(thin[0], middle[0] + 30);
        EXPECT_GT(thin[0], thin[1] + 30); // It took on the colour of the inside.
        EXPECT_LT(thin[2], 40);
        const SceneLight sky = From({ 0, 1, 0 }, 0.3f); // From all sides
        EXPECT_GT(DrawQuad(Material::Create(Skin(1.0f)), sky)[0], DrawQuad(Material::Create(Skin(0.0f)), sky)[0] + 10);

        // The same from a texture: left thick, right thin
        MaterialData data = Skin();
        data.MetallicRoughnessTexture = Picture({ { 255, 255, 0, 255 }, { 255, 255, 255, 255 } });
        Tilted(data, 170.0f);
        ExpectColor(Read(kMiddle - 10, kMiddle), thick);
        ExpectColor(Read(kMiddle + 10, kMiddle), thin);
        data.Thinness = 1.0f; // The texture can only make it thinner than that.
        Tilted(data, 170.0f);
        ExpectColor(Read(kMiddle - 10, kMiddle), thin);
        ExpectColor(Read(kMiddle + 10, kMiddle), thin);

        // Blue doesn't make it metal, and alpha has nothing to do with it.
        const Color lit = Tilted(Skin(), 30.0f);
        data.Thinness = 0.0f;
        data.Metallic = 1.0f;
        data.BaseColor.a = 0.0f;
        Tilted(data, 30.0f);
        ExpectColor(Read(kMiddle - 10, kMiddle), lit);
        ExpectColor(Read(kMiddle + 10, kMiddle), lit);
        // Without translucency it is metal, as ever. That mirrors the light past the camera.
        data.Translucency = 0.0f;
        Tilted(data, 30.0f);
        EXPECT_GT(Read(kMiddle - 10, kMiddle)[0], lit[0] - 10);
        EXPECT_LT(Read(kMiddle + 10, kMiddle)[0], lit[0] - 30);
    }

    TEST_P(SkinLightTest, LampsShineThroughThinParts)
    {
        const auto fromBehind = [&](float thinness) {
            const auto material = Material::Create(Skin(thinness));
            SceneLight dark = From({ 0, 0, -1 });
            dark.Intensity = 0.0f;
            Render(FlatView(), dark, [&] {
                SceneLamp lamp;
                lamp.Position = { 0, 0, -1 };
                Renderer3D::AddLamp(lamp);
                Renderer3D::DrawMesh(*Quad, 0, *material, glm::mat4(1.0f));
            });
            return Read(kMiddle, kMiddle);
        };
        EXPECT_EQ(fromBehind(0.0f)[0], 0);
        const Color thin = fromBehind(1.0f);
        EXPECT_GT(thin[0], 100);
        EXPECT_GT(thin[0], thin[1] + 30);
    }

    // The sun's map tells a finger from a fist, even if the material says nothing.
    TEST_P(SkinLightTest, TheShadowMapMeasuresHowThickThingsAre)
    {
        const auto skin = Material::Create(Skin()), stone = Material::Create();
        const auto behind = [&](float depth, bool roof) {
            Render(FlatView(), From({ 0, 0, 1 }), [&] {
                Renderer3D::DrawMesh(*Cube, 0, *skin, glm::scale(glm::mat4(1.0f), { 1, 1, depth }));
                if (roof) // Between the sun and all of it, but far away
                    Renderer3D::DrawMesh(*Cube, 0, *stone, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -5 }), { 4, 4, 0.1f }));
            });
            return Read(kMiddle, kMiddle);
        };
        const Color thin = behind(0.02f, false), middle = behind(0.15f, false), thick = behind(1.0f, false);
        EXPECT_GT(thin[0], 150);
        EXPECT_GT(middle[0], 60);
        EXPECT_LT(middle[0], thin[0] - 20);
        EXPECT_LT(thick[0], 10);
        EXPECT_GT(thin[1] * middle[0], middle[1] * thin[0]); // The longer the way, the redder.
        EXPECT_LT(behind(0.02f, true)[0], 10); // Whatever gets no light can't let any through.
    }

    TEST_P(SkinLightTest, SmallBumpsStandOnTheLargeOnes)
    {
        const Color flat{ 128, 128, 255, 255 };
        const auto tilted = [](float x, uint8_t blue = 255) { return Color{ uint8_t(std::lround((x * 0.5f + 0.5f) * 255.0f)), 128, blue, 255 }; };
        const auto turned = [](float degrees) { return std::sin(glm::radians(degrees)); };
        MaterialData data;
        data.Roughness = 1.0f;
        const auto brightness = [&](const Color& large, const Color& small, float strength) {
            data.NormalTexture = Picture({ large });
            data.DetailNormalTexture = Picture({ small });
            data.DetailStrength = strength;
            return int(Tilted(data, -70.0f)[0]); // The light comes from the right.
        };
        // Two slopes of 20 degrees are as steep as one of 40.
        const int once = brightness(tilted(turned(20)), flat, 1.0f), twice = brightness(tilted(turned(20)), tilted(turned(20)), 1.0f);
        const int steep = brightness(tilted(turned(40)), flat, 1.0f);
        EXPECT_GT(twice, once + 20);
        EXPECT_NEAR(twice, steep, 4);
        EXPECT_NEAR(brightness(tilted(turned(20)), tilted(turned(-20)), 1.0f), brightness(flat, flat, 1.0f), 4);
        EXPECT_NEAR(brightness(tilted(turned(20)), tilted(turned(20)), 0.0f), once, 2);
        data.NormalTexture = {};
        data.DetailNormalTexture = Picture({ tilted(turned(20)) });
        data.DetailStrength = 1.0f;
        EXPECT_NEAR(Tilted(data, -70.0f)[0], once, 3); // Without a large one

        // Blue is how open a pore is. No blue at all means that the texture has none.
        EXPECT_LT(brightness(flat, tilted(0.0f, 60), 1.0f), brightness(flat, flat, 1.0f) - 20);
        EXPECT_NEAR(brightness(flat, tilted(0.0f, 0), 1.0f), brightness(flat, flat, 1.0f), 2);
    }

    TEST_P(SkinLightTest, TheDetailMapRepeatsAndFadesFarAway)
    {
        MaterialData data;
        data.Shading = MaterialShading::Lit;
        data.Roughness = 1.0f;
        // Half of the texture leans to the left and half to the right.
        TextureSettings settings;
        settings.Magnification = TextureFilter::Linear;
        settings.Mipmaps = true;
        std::vector<Color> pixels(64);
        for (int i = 0; i < 64; ++i)
            pixels[i] = { uint8_t(i % 8 < 4 ? 40 : 216), 128, 255, 255 };
        auto texture = Texture2D::Create(8, 8, settings);
        texture->SetData(pixels.data(), 64 * sizeof(Color));
        data.DetailNormalTexture = AssetRegistry::Get().Add(texture);

        const auto spread = [&](float scale) {
            data.DetailScale = scale;
            Tilted(data, -60.0f);
            int low = 255, high = 0, changes = 0, last = Read(17, kMiddle)[0];
            for (int x = 17; x < 47; ++x)
            {
                const int now = Read(x, kMiddle)[0];
                low = std::min(low, now);
                high = std::max(high, now);
                changes += std::abs(now - last) > 40;
                last = now;
            }
            return std::pair(high - low, changes);
        };
        EXPECT_GT(spread(1.0f).first, 80);
        EXPECT_GT(spread(4.0f).second, spread(1.0f).second + 3); // The square is 32 pixels wide.
        EXPECT_LT(spread(64.0f).first, 6); // Many times in each pixel: only the average is left, which is flat.
    }

    TEST_P(SkinLightTest, GlassyHighlightsDontFadeWithTheSurface)
    {
        MaterialData data;
        data.Surface = MaterialSurface::SeeThrough;
        data.BaseColor = { 0.0f, 0.0f, 0.0f, 0.1f };
        data.Roughness = 0.4f;
        const Color faded = DrawQuad(Material::Create(data));
        data.Glassy = 1.0f;
        const Color glassy = DrawQuad(Material::Create(data));
        EXPECT_GT(glassy[0], faded[0] + 60);

        // What is behind it still shows.
        const auto pane = Material::Create(data), red = Plain({ 0.8f, 0, 0, 1 });
        SceneLight dark = Headlight();
        dark.Intensity = 0.0f;
        Render(FlatView(), dark, [&] {
            Renderer3D::DrawMesh(*Quad, 0, *red, glm::translate(glm::mat4(1.0f), { 0, 0, -1 }));
            Renderer3D::DrawMesh(*Quad, 0, *pane, glm::mat4(1.0f));
        });
        EXPECT_GT(Read(kMiddle, kMiddle)[0], 180);
    }

    TEST_P(SkinLightTest, GlassyEdgesHideMore)
    {
        MaterialData data;
        data.Surface = MaterialSurface::SeeThrough;
        data.BaseColor = { 0, 0, 0, 0.3f };
        SceneLight dark = Headlight();
        dark.Intensity = 0.0f;
        const auto red = Plain({ 0.8f, 0, 0, 1 });
        const auto shows = [&](float glassy, float degrees) {
            data.Glassy = glassy;
            const auto pane = Material::Create(data);
            Render(FlatView(), dark, [&] {
                Renderer3D::DrawMesh(*Quad, 0, *red, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -4 }), glm::vec3(2)));
                Renderer3D::DrawMesh(*Quad, 0, *pane, glm::rotate(glm::mat4(1.0f), glm::radians(degrees), { 0, 1, 0 }));
            });
            return int(Read(kMiddle, kMiddle)[0]);
        };
        EXPECT_NEAR(shows(0.0f, 0.0f), shows(0.0f, 75.0f), 2);
        EXPECT_NEAR(shows(1.0f, 0.0f), shows(0.0f, 0.0f), 6);
        EXPECT_LT(shows(1.0f, 75.0f), shows(1.0f, 0.0f) - 40);
    }

    // Two see-through parts of one mesh, a small ball in the middle of a large one. Which of them
    // is drawn first must not depend on their order in the mesh or on the direction of the camera.
    TEST_P(SkinLightTest, SeeThroughPartsOfOneMeshBlendFromFarToNear)
    {
        const auto partsOf = [](const std::vector<std::pair<glm::vec3, float>>& balls) {
            std::vector<MeshVertex> vertices;
            std::vector<uint32_t> indices;
            std::vector<SubMesh> parts;
            const MeshData ball = MeshData::CreateSphere(16, 8);
            for (const auto& [center, size] : balls)
            {
                const auto first = static_cast<uint32_t>(vertices.size());
                parts.push_back({ static_cast<uint32_t>(indices.size()), static_cast<uint32_t>(ball.Indices.size()) });
                for (uint32_t i = 0; i < ball.PositionStream.size(); ++i)
                {
                    MeshVertex vertex = ball.Unpack(i);
                    vertex.Position = vertex.Position * size + center;
                    vertices.push_back(vertex);
                }
                for (const uint32_t index : ball.Indices)
                    indices.push_back(first + index);
            }
            return MeshData::Pack(vertices, indices, parts);
        };
        const auto red = Plain({ 1, 0, 0, 0.5f }, MaterialSurface::SeeThrough), green = Plain({ 0, 1, 0, 0.5f }, MaterialSurface::SeeThrough);
        const auto wall = Plain({ 0, 0, 0, 1 });
        const Color redInFront = Bytes(glm::vec4(LinearToSrgb({ 0.5f, 0.25f, 0.0f }), 1)), greenInFront = Bytes(glm::vec4(LinearToSrgb({ 0.25f, 0.5f, 0.0f }), 1));
        const auto draw = [&](Mesh& mesh, float turn, const std::vector<Rows>* bones = nullptr) {
            Render(FlatView(), Headlight(), [&] {
                Renderer3D::DrawMesh(*Quad, 0, *wall, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -5 }), glm::vec3(4)));
                for (uint32_t part = 0; part < 2; ++part)
                {
                    if (bones)
                        Renderer3D::DrawMesh(mesh, part, part ? *green : *red, *bones);
                    else
                        Renderer3D::DrawMesh(mesh, part, part ? *green : *red, glm::rotate(glm::mat4(1.0f), turn, { 0, 1, 0 }));
                }
            });
            return Read(kMiddle, kMiddle);
        };
        for (const bool largeFirst : { false, true })
        {
            std::vector<std::pair<glm::vec3, float>> nested{ { { 0, 0, 0 }, 1.6f }, { { 0, 0, 0.2f }, 0.6f } }, apart{ { { 0, 0, 0.8f }, 0.8f }, { { 0, 0, -0.8f }, 0.8f } };
            if (!largeFirst)
                std::swap(nested[0], nested[1]);
            const auto shell = Mesh::Create(partsOf(nested)), pair = Mesh::Create(partsOf(apart));
            for (const float turn : { 0.0f, glm::pi<float>() })
            {
                ExpectColor(draw(*shell, turn), largeFirst ? redInFront : greenInFront, 6);
                ExpectColor(draw(*pair, turn), turn == 0.0f ? redInFront : greenInFront, 6);
            }

            // The same with a bone for each ball. They swap places.
            MeshData data = partsOf(apart);
            MeshSkin skin;
            skin.Bones = { "a", "b" };
            skin.FromMesh.assign(2, glm::mat4(1.0f));
            for (uint32_t i = 0; i < data.PositionStream.size(); ++i)
                skin.Vertices.push_back(BoneWeights::Pick({ { data.Unpack(i).Position.z > 0.0f ? 0u : 1u, 1.0f } }));
            ASSERT_TRUE(data.SetSkin(skin));
            const auto bent = Mesh::Create(data);
            const auto at = [](float z) { return Rows(glm::transpose(glm::translate(glm::mat4(1.0f), { 0, 0, z }))); };
            const std::vector<Rows> stay{ at(0), at(0) }, swapped{ at(-1.6f), at(1.6f) };
            ExpectColor(draw(*bent, 0.0f, &stay), redInFront, 6);
            ExpectColor(draw(*bent, 0.0f, &swapped), greenInFront, 6);
        }
    }

    TEST_P(SkinLightTest, TheBackOfAGlassIsBehindItsFront)
    {
        const auto ball = Mesh::Create(MeshData::CreateSphere());
        MaterialData data;
        data.Shading = MaterialShading::Unlit;
        data.Surface = MaterialSurface::SeeThrough;
        data.TwoSided = true;
        data.BaseColorTexture = Picture({ { 255, 0, 0, 128 }, { 0, 255, 0, 128 } }); // One half of the ball each
        const auto glass = Material::Create(data);
        const auto draw = [&](float turn) {
            Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*ball, 0, *glass, glm::rotate(glm::mat4(1.0f), turn, { 0, 1, 0 })); });
            return Read(kMiddle, kMiddle);
        };
        // Whichever half is in front, it covers the other one.
        const Color one = draw(glm::radians(90.0f)), other = draw(glm::radians(-90.0f));
        EXPECT_GT(std::abs(one[0] - one[1]), 40);
        EXPECT_NEAR(one[0], other[1], 6);
        EXPECT_NEAR(one[1], other[0], 6);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 2u);
    }

    // The mesh shader for bones is another one.
    TEST_P(SkinLightTest, BentMeshesHaveSkinToo)
    {
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        const glm::mat4 lower = glm::scale(glm::translate(glm::mat4(1.0f), { 0, -0.5f, 0 }), glm::vec3(0.5f));
        const std::vector<Rows> bones{ Rows(glm::transpose(lower)), Rows(glm::transpose(glm::translate(lower, { 0, 1, 0 }))) };
        const auto draw = [&](float thinness) {
            const auto material = Material::Create(Skin(thinness));
            SceneLight light = From({ 0.3f, 0, 1 });
            light.CastsShadows = false;
            Render(FlatView(), light, [&] { Renderer3D::DrawMesh(*bar, 0, *material, bones); });
            return Read(kMiddle, kMiddle);
        };
        EXPECT_LT(draw(0.0f)[0], 5);
        EXPECT_GT(draw(1.0f)[0], 100);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SkinLightTest, ::testing::ValuesIn(Backends()), BackendName);

}
