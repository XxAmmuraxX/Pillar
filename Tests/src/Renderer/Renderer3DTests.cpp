// What Renderer3D puts on the screen for each kind of material, on every backend.

#include "BackendFixture.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/Texture.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <functional>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr uint32_t kSize = 64;
    constexpr int kMiddle = kSize / 2;

    class Renderer3DTest : public BackendTest
    {
    protected:
        std::shared_ptr<Mesh> Cube, Quad;
        std::shared_ptr<Framebuffer> Target;
        std::unique_ptr<CommandList> Commands;
        glm::vec4 Background{ 0.0f, 0.0f, 0.0f, 1.0f };

        void SetUp() override
        {
            BackendTest::SetUp();
            Cube = Mesh::Create(MeshData::CreateCube());
            // Faces the camera, which looks along -Z. Texture coordinates run right and up.
            const glm::vec3 normal(0, 0, 1);
            Quad = Mesh::Create(MeshData::Pack({ { { -0.5f, -0.5f, 0 }, normal, { 0, 0 } }, { { 0.5f, -0.5f, 0 }, normal, { 1, 0 } },
                                                 { { 0.5f, 0.5f, 0 }, normal, { 1, 1 } }, { { -0.5f, 0.5f, 0 }, normal, { 0, 1 } } },
                                               { 0, 1, 2, 2, 3, 0 }));
            Target = Framebuffer::Create({ kSize, kSize });
            Commands = CommandList::Create();
            Renderer3D::GetOptions() = {};
        }

        void TearDown() override
        {
            Renderer3D::GetOptions() = {};
            Commands.reset();
            Target.reset();
            Cube.reset();
            Quad.reset();
            BackendTest::TearDown();
        }

        // Shows x and y from -1 to 1 at any distance.
        static SceneView FlatView()
        {
            return { glm::translate(glm::mat4(1.0f), { 0, 0, -10 }), OrthographicProjection(-1, 1, -1, 1, 0, 20) };
        }
        static SceneView PerspectiveView(float distance = 3.0f)
        {
            return { glm::translate(glm::mat4(1.0f), { 0, 0, -distance }), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
        }
        // Shines straight at what the camera sees and nowhere else.
        static SceneLight Headlight()
        {
            SceneLight light;
            light.Direction = { 0, 0, -1 };
            light.AmbientIntensity = 0.0f;
            return light;
        }

        static std::shared_ptr<Material> Plain(const glm::vec4& color, MaterialSurface surface = MaterialSurface::Solid)
        {
            MaterialData data;
            data.Shading = MaterialShading::Unlit;
            data.Surface = surface;
            data.BaseColor = color;
            return Material::Create(data);
        }

        void Frame(const std::function<void()>& record)
        {
            ASSERT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            ASSERT_TRUE(Commands->Begin());
            record();
            Commands->End();
            ASSERT_TRUE(Renderer::Submit(*Commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        void Render(const SceneView& view, const SceneLight& light, const std::function<void()>& draw)
        {
            Frame([&] {
                Renderer3D::BeginScene(view, light);
                draw();
                Renderer3D::EndScene(*Commands, { kSize, kSize });
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = pass.ClearDepth = true;
                pass.ClearColorValue = Background;
                Commands->BeginRenderPass(pass);
                Renderer3D::Composite(*Commands);
                Commands->EndRenderPass();
            });
        }

        Color DrawQuad(const std::shared_ptr<Material>& material, const SceneLight& light = Headlight(), const glm::mat4& transform = glm::mat4(1.0f))
        {
            Render(FlatView(), light, [&] { Renderer3D::DrawMesh(*Quad, 0, *material, transform); });
            return Read(kMiddle, kMiddle);
        }

        Color Read(int x, int y) { return ReadPixel(*Target, x, y); }

        static void ExpectColor(const Color& actual, const Color& expected, int tolerance = 2)
        {
            for (int i = 0; i < 4; ++i)
                EXPECT_NEAR(actual[i], expected[i], tolerance) << "channel " << i;
        }
    };

    TEST_P(Renderer3DTest, UnlitColorsStayAsTheyWerePicked)
    {
        ExpectColor(DrawQuad(Plain({ 200 / 255.0f, 100 / 255.0f, 10 / 255.0f, 1 })), { 200, 100, 10, 255 }, 1);
        ExpectColor(Read(2, 2), { 0, 0, 0, 255 }, 0); // Nothing is there
    }

    TEST_P(Renderer3DTest, LightDependsOnTheAngle)
    {
        const auto chalk = Material::Create();
        SceneLight light = Headlight();
        const Color facing = DrawQuad(chalk, light);
        EXPECT_GT(facing[0], 235);
        light.Direction = { std::sqrt(3.0f), 0, -1 }; // 60 degrees off, so half the light
        EXPECT_NEAR(DrawQuad(chalk, light)[0], 188, 6);
        light.Direction = { 0, 0, 1 };
        ExpectColor(DrawQuad(chalk, light), { 0, 0, 0, 255 }, 0);
        light.AmbientIntensity = 0.5f;
        EXPECT_GT(DrawQuad(chalk, light)[2], 100);
        light.Direction = { 0, 0, 0 }; // Nonsense must not spread into the picture
        EXPECT_GT(DrawQuad(chalk, light)[2], 100);
    }

    TEST_P(Renderer3DTest, MetalMirrorsTheLightAndChalkSpreadsIt)
    {
        SceneLight light = Headlight();
        light.Direction = { 1, 0, -1 };
        MaterialData data;
        data.BaseColor = { 1.0f, 0.5f, 0.2f, 1.0f };
        data.Metallic = 1.0f;
        data.Roughness = 0.3f;
        const Color metalAside = DrawQuad(Material::Create(data), light);
        light = Headlight();
        const Color metalFacing = DrawQuad(Material::Create(data), light);
        EXPECT_LT(metalAside[0], 100);
        EXPECT_GT(metalFacing[0], 240);
        EXPECT_GT(metalFacing[0], metalFacing[2] + 20); // Metals tint what they mirror
    }

    TEST_P(Renderer3DTest, StretchedObjectsAreLitByTheirRealSurface)
    {
        // A slope of 45 degrees that is stretched to be 10 times as long almost faces up.
        const float s = std::sqrt(0.5f);
        const glm::vec3 normal(0, s, s);
        const auto slope = Mesh::Create(MeshData::Pack({ { { -0.5f, -0.5f, 0.5f }, normal, {} }, { { 0.5f, -0.5f, 0.5f }, normal, {} },
                                                         { { 0.5f, 0.5f, -0.5f }, normal, {} }, { { -0.5f, 0.5f, -0.5f }, normal, {} } },
                                                       { 0, 1, 2, 2, 3, 0 }));
        const auto chalk = Material::Create();
        SceneLight light = Headlight();
        light.Direction = { 0, -1, 0 };
        for (const float mirror : { 1.0f, -1.0f })
        {
            Render(FlatView(), light, [&] { Renderer3D::DrawMesh(*slope, 0, *chalk, glm::scale(glm::mat4(1.0f), { mirror, 1, 10 })); });
            EXPECT_GT(Read(kMiddle, kMiddle)[0], 235) << "mirror " << mirror;
        }
    }

    TEST_P(Renderer3DTest, OnlyFrontsAreDrawnUnlessTwoSided)
    {
        const glm::mat4 turned = glm::rotate(glm::mat4(1.0f), glm::pi<float>(), { 0, 1, 0 });
        const glm::mat4 mirrored = glm::scale(glm::mat4(1.0f), { -1, 1, 1 });
        MaterialData data;
        ExpectColor(DrawQuad(Material::Create(data), Headlight(), turned), { 0, 0, 0, 255 }, 0);
        EXPECT_GT(DrawQuad(Material::Create(data), Headlight(), mirrored)[0], 235);
        ExpectColor(DrawQuad(Material::Create(data), Headlight(), turned * mirrored), { 0, 0, 0, 255 }, 0);
        data.TwoSided = true;
        EXPECT_GT(DrawQuad(Material::Create(data), Headlight(), turned)[0], 235); // Lit like a front
        EXPECT_GT(DrawQuad(Material::Create(data), Headlight(), mirrored)[0], 235);
    }

    TEST_P(Renderer3DTest, SeeThroughMeshesBlendFromFarToNear)
    {
        const auto red = Plain({ 1, 0, 0, 0.5f }, MaterialSurface::SeeThrough);
        const auto green = Plain({ 0, 1, 0, 0.5f }, MaterialSurface::SeeThrough);
        const auto blue = Plain({ 0, 0, 1, 1 });
        const auto at = [](float z) { return glm::translate(glm::mat4(1.0f), { 0, 0, z }); };
        const auto expected = [](float r, float g, float b) {
            const glm::vec3 color = LinearToSrgb({ r, g, b }) * 255.0f;
            return Color{ uint8_t(color.r), uint8_t(color.g), uint8_t(color.b), 255 };
        };

        Render(FlatView(), Headlight(), [&] {
            Renderer3D::DrawMesh(*Quad, 0, *red, at(2)); // Given in the wrong order on purpose
            Renderer3D::DrawMesh(*Quad, 0, *green, at(1));
            Renderer3D::DrawMesh(*Quad, 0, *blue, at(0));
        });
        ExpectColor(Read(kMiddle, kMiddle), expected(0.5f, 0.25f, 0.25f), 3);
        Render(FlatView(), Headlight(), [&] {
            Renderer3D::DrawMesh(*Quad, 0, *red, at(1));
            Renderer3D::DrawMesh(*Quad, 0, *green, at(2));
            Renderer3D::DrawMesh(*Quad, 0, *blue, at(3));
        });
        ExpectColor(Read(kMiddle, kMiddle), Color{ 0, 0, 250, 255 }, 10); // Behind something solid

        // With nothing behind it, it blends with what the pass already holds.
        Background = { 0, 0, 0.8f, 1 };
        ExpectColor(DrawQuad(red), { 121, 0, 102, 255 }, 12);
    }

    TEST_P(Renderer3DTest, TexturesColorAndCutOut)
    {
        auto texture = Texture2D::Create(2, 1);
        const Color pixels[2] = { { 0, 100, 200, 255 }, { 255, 255, 255, 0 } };
        texture->SetData(pixels, sizeof(pixels));
        const AssetID id = AssetRegistry::Get().Add(texture);

        MaterialData data;
        data.Shading = MaterialShading::Unlit;
        data.Surface = MaterialSurface::Cutout;
        data.BaseColorTexture = id;
        const auto material = Material::Create(data);
        DrawQuad(material);
        ExpectColor(Read(24, kMiddle), { 0, 100, 200, 255 }, 1);
        ExpectColor(Read(40, kMiddle), { 0, 0, 0, 255 }, 0);

        data.TexCoordOffset = { 0.5f, 0.0f }; // Changing a material in use shows at once
        material->SetData(data);
        DrawQuad(material);
        ExpectColor(Read(24, kMiddle), { 0, 0, 0, 255 }, 0);
        ExpectColor(Read(40, kMiddle), { 0, 100, 200, 255 }, 1);

        data.BaseColorTexture = {};
        material->SetData(data);
        DrawQuad(material);
        EXPECT_GT(Read(24, kMiddle)[0], 235);
    }

    TEST_P(Renderer3DTest, NormalMapsTiltTheSurface)
    {
        const auto textureOf = [](const Color& color) {
            auto texture = Texture2D::Create(1, 1);
            texture->SetData(color.data(), sizeof(color));
            return AssetRegistry::Get().Add(texture);
        };
        MaterialData data;
        SceneLight fromRight = Headlight(), fromAbove = Headlight();
        fromRight.Direction = { -1, 0, 0 };
        fromAbove.Direction = { 0, -1, 0 };

        data.NormalTexture = textureOf({ 218, 128, 218, 255 }); // Leans to the right of the texture
        const auto right = Material::Create(data);
        EXPECT_GT(DrawQuad(right, fromRight)[0], 180);
        EXPECT_LT(DrawQuad(right, fromAbove)[0], 40);
        fromRight.Direction = { 1, 0, 0 };
        EXPECT_LT(DrawQuad(right, fromRight)[0], 5);
        // Seen in a mirror it leans to the left.
        EXPECT_GT(DrawQuad(right, fromRight, glm::scale(glm::mat4(1.0f), { -1, 1, 1 }))[0], 180);

        data.NormalTexture = textureOf({ 128, 218, 218, 255 }); // Leans up
        const auto up = Material::Create(data);
        EXPECT_GT(DrawQuad(up, fromAbove)[0], 180);
        fromAbove.Direction = { 0, 1, 0 };
        EXPECT_LT(DrawQuad(up, fromAbove)[0], 5);
    }

    TEST_P(Renderer3DTest, EmissiveGlowsInTheDark)
    {
        MaterialData data;
        data.BaseColor = { 0, 0, 0, 1 };
        data.Emissive = { 0, 0.5f, 0 };
        SceneLight dark = Headlight();
        dark.Intensity = 0.0f;
        ExpectColor(DrawQuad(Material::Create(data), dark), { 0, 128, 0, 255 }, 1);
        data.EmissiveStrength = 100.0f; // Far too bright for a screen: still green, but paler
        const Color bright = DrawQuad(Material::Create(data), dark);
        EXPECT_GT(bright[1], 250);
        EXPECT_GT(bright[0], 150);
        EXPECT_LT(bright[0], bright[1]);
    }

    TEST_P(Renderer3DTest, EqualMeshesShareADrawCall)
    {
        const auto red = Plain({ 1, 0, 0, 1 }), green = Plain({ 0, 0.5f, 0, 1 });
        const auto draw = [&] {
            for (int i = 0; i < 100; ++i)
            {
                const glm::vec3 position((i % 10 - 4.5f) * 0.2f, (i / 10 - 4.5f) * 0.2f, 0);
                Renderer3D::DrawMesh(*Cube, 0, i % 2 ? *red : *green, glm::scale(glm::translate(glm::mat4(1.0f), position), glm::vec3(0.15f)), i);
            }
        };
        std::vector<Color> pictures[2];
        for (const bool instancing : { false, true })
        {
            Renderer3D::GetOptions().Instancing = instancing;
            Render(FlatView(), Headlight(), draw);
            EXPECT_EQ(Renderer3D::GetStats().Meshes, 100u);
            EXPECT_EQ(Renderer3D::GetStats().Culled, 0u);
            EXPECT_EQ(Renderer3D::GetStats().DrawCalls, instancing ? 2u : 100u);
            for (int i = 0; i < 10; ++i)
                pictures[instancing].push_back(Read(3 + i * 6, 3 + i * 6));
        }
        EXPECT_EQ(pictures[0], pictures[1]);
        EXPECT_EQ(pictures[1][0][0], 0);
        EXPECT_GT(pictures[1][0][1], 100);
    }

    TEST_P(Renderer3DTest, SkipsWhatTheCameraCannotSee)
    {
        const auto material = Plain({ 1, 1, 1, 1 });
        const auto count = [&](const SceneView& view, const glm::vec3& position) {
            Render(view, Headlight(), [&] { Renderer3D::DrawMesh(*Cube, 0, *material, glm::translate(glm::mat4(1.0f), position)); });
            return Renderer3D::GetStats().Meshes - Renderer3D::GetStats().Culled;
        };
        EXPECT_EQ(count(PerspectiveView(), { 0, 0, 0 }), 1u);
        EXPECT_EQ(count(PerspectiveView(), { 0, 0, -10000 }), 1u); // There is no far plane
        EXPECT_EQ(count(PerspectiveView(), { 0, 0, 4 }), 0u);      // Behind the camera
        EXPECT_EQ(count(PerspectiveView(), { 2.2f, 0, 0 }), 1u);   // Half outside
        EXPECT_EQ(count(PerspectiveView(), { 4, 0, 0 }), 0u);
        EXPECT_EQ(count(PerspectiveView(), { 0, -4, 0 }), 0u);
        EXPECT_EQ(count(FlatView(), { 0, 0, -8 }), 1u);
        EXPECT_EQ(count(FlatView(), { 0, 0, -12 }), 0u);
        EXPECT_EQ(count(FlatView(), { 0, 0, 12 }), 0u);
        Renderer3D::GetOptions().Culling = false;
        EXPECT_EQ(count(FlatView(), { 0, 0, 12 }), 1u);
    }

    TEST_P(Renderer3DTest, NearerMeshesCoverFartherOnes)
    {
        const auto red = Plain({ 1, 0, 0, 1 }), blue = Plain({ 0, 0, 1, 1 });
        for (const bool nearFirst : { true, false })
        {
            Render(PerspectiveView(), Headlight(), [&] {
                const auto at = [](float z) { return glm::translate(glm::mat4(1.0f), { 0, 0, z }); };
                Renderer3D::DrawMesh(*Cube, 0, nearFirst ? *red : *blue, at(nearFirst ? 1.0f : 0.0f));
                Renderer3D::DrawMesh(*Cube, 0, nearFirst ? *blue : *red, at(nearFirst ? 0.0f : 1.0f));
            });
            EXPECT_GT(Read(kMiddle, kMiddle)[0], 200);
            EXPECT_EQ(Read(kMiddle, kMiddle)[2], 0);
        }
    }

    TEST_P(Renderer3DTest, ShrunkTargetsAndSmallFormatsShowTheSamePicture)
    {
        const auto material = Plain({ 0.5f, 0.25f, 0, 1 });
        for (const bool small : { false, true })
        {
            for (const float resolution : { 1.0f, 0.5f })
            {
                Renderer3D::GetOptions().SmallTarget = small;
                Renderer3D::GetOptions().Resolution = resolution;
                ExpectColor(DrawQuad(material), { 128, 64, 0, 255 }, 3);
                ExpectColor(Read(2, 2), { 0, 0, 0, 255 }, 0);
            }
        }
    }

    TEST_P(Renderer3DTest, SeveralScenesInOneFrame)
    {
        const auto red = Plain({ 1, 0, 0, 1 }), green = Plain({ 0, 0.5f, 0, 1 });
        Frame([&] {
            for (const bool left : { true, false })
            {
                Renderer3D::BeginScene(FlatView(), Headlight());
                Renderer3D::DrawMesh(*Quad, 0, left ? *red : *green, glm::translate(glm::mat4(1.0f), { left ? -0.5f : 0.5f, 0, 0 }));
                Renderer3D::EndScene(*Commands, { kSize, kSize });
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = left;
                pass.ClearDepth = true;
                Commands->BeginRenderPass(pass);
                EXPECT_TRUE(Renderer3D::Composite(*Commands));
                Commands->EndRenderPass();
            }
            // An empty scene draws nothing, not the previous picture.
            Renderer3D::BeginScene(FlatView());
            Renderer3D::EndScene(*Commands, { kSize, kSize });
            RenderPassInfo pass;
            pass.Target = Target.get();
            Commands->BeginRenderPass(pass);
            EXPECT_FALSE(Renderer3D::Composite(*Commands));
            Commands->EndRenderPass();
        });
        EXPECT_GT(Read(16, kMiddle)[0], 200);
        EXPECT_GT(Read(48, kMiddle)[1], 100);
        EXPECT_EQ(Read(48, kMiddle)[0], 0);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, Renderer3DTest, ::testing::ValuesIn(Backends()), BackendName);

}
