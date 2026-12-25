// Meshes that bones bend, on the screen, on every backend.

#include "BendingBar.h"
#include "../Renderer/Renderer3DFixture.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/ECS/Systems/WorldTransformSystem.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/StorageBuffer.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <random>

using namespace Pillar;
using namespace BackendTests;
using namespace MotionTests;

namespace {

    using Rows = Renderer3D::Transform;

    // Colours that are as bright as can be come out a little darker.
    constexpr uint8_t kFull = 243;
    const Color kRed{ kFull, 0, 0, 255 }, kBlue{ 0, 0, kFull, 255 };

    Rows ToRows(const glm::mat4& matrix) { return Rows(glm::transpose(matrix)); }
    glm::mat4 At(const glm::vec3& position, float angle = 0.0f, float size = 1.0f)
    {
        return glm::rotate(glm::translate(glm::mat4(1.0f), position), angle, glm::vec3(0, 0, 1)) * glm::scale(glm::mat4(1.0f), glm::vec3(size));
    }

    class BentMeshTest : public Renderer3DTest
    {
    protected:
        std::shared_ptr<Mesh> Bar;

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            Bar = Mesh::Create(PackBar(MakeBar()));
            ASSERT_TRUE(Bar && Bar->GetSkin());
        }
        void TearDown() override
        {
            Bar.reset();
            Renderer3DTest::TearDown();
        }

        // The picture is 2 units wide, so make the bar half as large: 0.2 wide and 1 high.
        static std::vector<Rows> Bones(const glm::vec3& place, float bend, float size = 0.5f)
        {
            const glm::mat4 lower = At(place, 0.0f, size);
            return { ToRows(lower), ToRows(lower * At({ 0, 1, 0 }, bend)) };
        }
        static int ToPixel(float x) { return static_cast<int>((x + 1.0f) * 0.5f * kSize); }
        Color ReadAt(float x, float y) { return Read(ToPixel(x), ToPixel(y)); }
        std::vector<Color> ReadAll()
        {
            std::vector<Color> pixels;
            for (int y = 1; y < static_cast<int>(kSize); y += 3)
                for (int x = 1; x < static_cast<int>(kSize); x += 3)
                    pixels.push_back(Read(x, y));
            return pixels;
        }
    };

    TEST_P(BentMeshTest, VerticesFollowTheirBones)
    {
        const auto red = Plain({ 1, 0, 0, 1 });
        Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Bar, 0, *red, Bones({ 0, -0.75f, 0 }, 0.0f)); });
        ExpectColor(ReadAt(0.0f, -0.6f), kRed, 1);
        ExpectColor(ReadAt(0.0f, 0.15f), kRed, 1);
        ExpectColor(ReadAt(-0.35f, -0.25f), { 0, 0, 0, 255 }, 1);

        Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Bar, 0, *red, Bones({ 0, -0.75f, 0 }, glm::half_pi<float>())); });
        ExpectColor(ReadAt(0.0f, -0.6f), kRed, 1);   // The lower half stays
        ExpectColor(ReadAt(0.0f, 0.15f), { 0, 0, 0, 255 }, 1);     // and the upper one points to the left.
        ExpectColor(ReadAt(-0.35f, -0.25f), kRed, 1);
        ExpectColor(ReadAt(0.35f, -0.25f), { 0, 0, 0, 255 }, 1);
    }

    TEST_P(BentMeshTest, UnbentItLooksJustLikeAStiffMesh)
    {
        const auto chalk = Material::Create();
        SceneLight light;
        light.Direction = { -1, -0.5f, -1 };
        const glm::mat4 place = At({ 0.1f, -0.6f, 0 }, 0.4f, 0.6f) * glm::rotate(glm::mat4(1.0f), 0.7f, glm::vec3(0, 1, 0));
        Render(PerspectiveView(), light, [&] { Renderer3D::DrawMesh(*Bar, 0, *chalk, place); });
        const auto stiff = ReadAll();
        Render(PerspectiveView(), light, [&] {
            Renderer3D::DrawMesh(*Bar, 0, *chalk, std::vector<Rows>{ ToRows(place), ToRows(place * At({ 0, 1, 0 })) });
        });
        const auto bent = ReadAll();
        int visible = 0;
        for (size_t i = 0; i < stiff.size(); ++i)
        {
            visible += stiff[i][0] > 20;
            ExpectColor(bent[i], stiff[i], 2);
        }
        EXPECT_GT(visible, 10);
    }

    TEST_P(BentMeshTest, LightFollowsTheBend)
    {
        const auto chalk = Material::Create();
        SceneLight light = Headlight();
        light.Direction = { 0, -1, -0.02f }; // From above
        Render(PerspectiveView(), light, [&] {
            // Bent towards the camera, the front of the upper half becomes its underside.
            const glm::mat4 lower = At({ 0, -0.75f, 0 }, 0.0f, 0.5f);
            Renderer3D::DrawMesh(*Bar, 0, *chalk, std::vector<Rows>{ ToRows(lower), ToRows(lower * glm::rotate(At({ 0, 1, 0 }), -glm::half_pi<float>(), glm::vec3(1, 0, 0))) });
        });
        EXPECT_GT(ReadAt(0.0f, -0.10f)[0], 200); // Its back now looks up, into the light.
        EXPECT_LT(ReadAt(0.0f, -0.55f)[0], 90);
    }

    TEST_P(BentMeshTest, EqualCharactersShareADrawCall)
    {
        const auto red = Plain({ 1, 0, 0, 1 }), blue = Plain({ 0, 0, 1, 1 });
        const auto draw = [&] {
            for (int i = 0; i < 10; ++i)
                Renderer3D::DrawMesh(*Bar, 0, *red, Bones({ -0.9f + 0.2f * i, -0.9f, 0 }, 0.0f, 0.2f + 0.02f * i));
            Renderer3D::DrawMesh(*Bar, 0, *red, At({ -0.5f, 0.3f, 0 }, 0.0f, 0.2f)); // The same mesh, but stiff
            Renderer3D::DrawMesh(*Quad, 0, *blue, At({ 0.5f, 0.6f, 0 }, 0.0f, 0.4f));
        };
        Render(FlatView(), Headlight(), draw);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 3u);
        ExpectColor(ReadAt(-0.9f, -0.8f), kRed, 1);
        ExpectColor(ReadAt(0.9f, -0.3f), kRed, 1); // Each has bones of its own: the last one is higher.
        ExpectColor(ReadAt(-0.9f, -0.3f), { 0, 0, 0, 255 }, 1);
        ExpectColor(ReadAt(-0.5f, 0.5f), kRed, 1);
        ExpectColor(ReadAt(0.5f, 0.6f), kBlue, 1);
        const auto together = ReadAll();
        Renderer3D::GetOptions().Instancing = false;
        Render(FlatView(), Headlight(), draw);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 12u);
        EXPECT_EQ(ReadAll(), together);
    }

    TEST_P(BentMeshTest, WhatCountsIsWhereTheBonesAre)
    {
        const auto red = Plain({ 1, 0, 0, 1 });
        // Far from where the mesh was modelled, but in the picture
        Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Bar, 0, *red, std::vector<Rows>{ ToRows(At({ 50, 0, 0 })), ToRows(At({ 0, -0.5f, 0 })) }); });
        EXPECT_EQ(Renderer3D::GetStats().Culled, 0u);
        ExpectColor(ReadAt(0.0f, 0.2f), kRed, 1);
        Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Bar, 0, *red, Bones({ 5, 0, 0 }, 1.0f)); });
        EXPECT_EQ(Renderer3D::GetStats().Culled, 1u);
        // Bones that are missing are an error, not a crash.
        Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Bar, 0, *red, std::vector<Rows>(1)); });
        EXPECT_EQ(Renderer3D::GetStats().Meshes, 0u);
    }

    TEST_P(BentMeshTest, MirroredCharactersShowTheirFronts)
    {
        const auto chalk = Material::Create();
        const glm::mat4 mirror = glm::scale(glm::mat4(1.0f), glm::vec3(-1, 1, 1));
        Render(FlatView(), Headlight(), [&] {
            const auto bones = Bones({ 0, -0.75f, 0 }, 0.0f);
            Renderer3D::DrawMesh(*Bar, 0, *chalk, std::vector<Rows>{ ToRows(mirror * glm::transpose(glm::mat4(bones[0]))), ToRows(mirror * glm::transpose(glm::mat4(bones[1]))) });
        });
        EXPECT_GT(ReadAt(0.0f, -0.3f)[0], 200);
    }

    TEST_P(BentMeshTest, ShadowsBendToo)
    {
        // The sun comes from the right. A bar stands beside the view, and only its upper half, bent to the
        // left, can shade the wall.
        const auto chalk = Material::Create();
        const auto halves = Texture2D::Create(1, 2);
        const Color pixels[2] = { { 255, 255, 255, 0 }, { 255, 255, 255, 255 } }; // Nothing at the bottom
        halves->SetData(pixels, sizeof(pixels));
        for (const MaterialSurface surface : { MaterialSurface::Solid, MaterialSurface::Cutout })
        {
            MaterialData data;
            data.Surface = surface;
            data.AlphaCutoff = 0.5f;
            data.BaseColorTexture = AssetRegistry::Get().Add(halves);
            const auto look = Material::Create(data);
            SceneLight light = Headlight();
            light.ShadowDistance = 30.0f;
            const auto drawWith = [&](float bend) {
                Render(FlatView(), light, [&] {
                    Renderer3D::DrawMesh(*Quad, 0, *chalk, At({ 0, 0, 0 }, 0.0f, 4.0f));
                    Renderer3D::DrawMesh(*Bar, 0, *look, Bones({ 0.5f, -0.75f, 3.0f }, bend));
                });
            };
            light.Direction = { -0.1f, 0.0f, -1.0f }; // The shadow is 0.3 to the left.
            const auto expectLower = [&] { EXPECT_EQ(ReadAt(0.2f, -0.6f)[0] < 60, surface == MaterialSurface::Solid) << "surface " << int(surface); };
            drawWith(0.0f);
            EXPECT_GT(ReadAt(-0.15f, -0.25f)[0], 200);
            EXPECT_LT(ReadAt(0.2f, 0.1f)[0], 60);
            expectLower();
            drawWith(glm::half_pi<float>());
            EXPECT_LT(ReadAt(-0.2f, -0.25f)[0], 60) << "surface " << int(surface);
            expectLower();
            EXPECT_GT(ReadAt(0.2f, 0.1f)[0], 200);
        }
    }

    TEST_P(BentMeshTest, SeeThroughAndCutOutBendToo)
    {
        for (const MaterialSurface surface : { MaterialSurface::SeeThrough, MaterialSurface::Cutout })
        {
            const auto red = Plain({ 1, 0, 0, 0.75f }, surface);
            Render(FlatView(), Headlight(), [&] { Renderer3D::DrawMesh(*Bar, 0, *red, Bones({ 0, -0.75f, 0 }, glm::half_pi<float>())); });
            EXPECT_GT(ReadAt(-0.35f, -0.25f)[0], 180);
            ExpectColor(ReadAt(0.0f, 0.15f), { 0, 0, 0, 255 }, 1);
        }
    }

    TEST_P(BentMeshTest, TheMouseFindsBentMeshes)
    {
        const auto chalk = Material::Create();
        const auto numbers = Framebuffer::Create({ kSize, kSize, AttachmentFormats{ RenderFormat::R32UInt, RenderFormat::Depth } });
        std::shared_ptr<const PixelReadback> up, left;
        Frame([&] {
            Renderer3D::BeginScene(FlatView());
            Renderer3D::DrawMesh(*Bar, 0, *chalk, Bones({ 0, -0.75f, 0 }, glm::half_pi<float>()), 7);
            RenderPassInfo pass;
            pass.Target = numbers.get();
            pass.ClearColor = pass.ClearDepth = true;
            Commands->BeginRenderPass(pass);
            Renderer3D::DrawObjectNumbers(*Commands, { kSize, kSize });
            Commands->EndRenderPass();
            up = Commands->ReadPixels(*numbers, ToPixel(0.0f), ToPixel(0.15f));
            left = Commands->ReadPixels(*numbers, ToPixel(-0.35f), ToPixel(-0.25f));
        });
        Renderer::GetDevice()->WaitIdle();
        for (int i = 0; i < 4 && !left->IsReady(); ++i)
            Frame([] {});
        ASSERT_TRUE(left->IsReady() && up->IsReady());
        EXPECT_NE(up->At<uint32_t>(0, 0), 7u);
        EXPECT_EQ(left->At<uint32_t>(0, 0), 7u);
    }

    TEST_P(BentMeshTest, ManyBonesInManyScenesOfOneFrame)
    {
        // Each scene needs more room than there was, while the ones before still wait to be drawn.
        const auto red = Plain({ 1, 0, 0, 1 });
        std::vector<std::shared_ptr<Framebuffer>> targets;
        for (int i = 0; i < 4; ++i)
            targets.push_back(Framebuffer::Create({ kSize, kSize }));
        for (int round = 0; round < 3; ++round)
            Frame([&] {
                for (int i = 0; i < 4; ++i)
                {
                    Renderer3D::BeginScene(FlatView(), Headlight());
                    for (int k = 0; k < 400 * (i + 1); ++k) // Behind each other
                        Renderer3D::DrawMesh(*Bar, 0, *red, Bones({ -0.75f + 0.5f * i, -0.75f, -0.001f * k }, 0.0f));
                    Renderer3D::EndScene(*Commands, { kSize, kSize });
                    RenderPassInfo pass;
                    pass.Target = targets[i].get();
                    pass.ClearColor = pass.ClearDepth = true;
                    Commands->BeginRenderPass(pass);
                    Renderer3D::Composite(*Commands);
                    Commands->EndRenderPass();
                }
            });
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 4; ++k)
                EXPECT_EQ(ReadPixel(*targets[i], ToPixel(-0.75f + 0.5f * k), ToPixel(0.0f))[0], i == k ? kFull : 0) << i << k;
    }

    // ---- Whole scenes

    TEST_P(BentMeshTest, EachCharacterFindsItsOwnBones)
    {
        Scene scene;
        const AssetID mesh = AssetRegistry::Get().Add(Bar);
        MaterialData data;
        data.Shading = MaterialShading::Unlit;
        data.BaseColor = { 1, 0, 0, 1 };
        const AssetID red = AssetRegistry::Get().Add(Material::Create(data));
        Entity crowd = scene.CreateEntity("Crowd");
        const auto addPerson = [&](const glm::vec3& place, float bend) {
            Entity top = scene.CreateEntity("Bar"), shape = scene.CreateEntity("Shape"), rig = scene.CreateEntity("Rig"), lower = scene.CreateEntity("Lower"), upper = scene.CreateEntity("Upper");
            top.SetParent(crowd, false);
            top.GetComponent<TransformComponent>().Position = place;
            top.GetComponent<TransformComponent>().SetScale(0.5f);
            shape.SetParent(top, false);
            shape.GetComponent<TransformComponent>().Position = { 3, 4, 5 }; // Doesn't matter: the bones say where it is.
            shape.AddComponent<MeshRendererComponent>(mesh, red);
            rig.SetParent(top, false);
            lower.SetParent(rig, false);
            upper.SetParent(lower, false);
            upper.GetComponent<TransformComponent>().Position = { 0, 1, 0 };
            upper.GetComponent<TransformComponent>().SetRotationZ(bend);
            return top;
        };
        const auto find = [&](Entity top, const char* name) {
            for (Entity entity : scene.GetEntityAndDescendants(top))
                if (entity.GetComponent<TagComponent>().Tag == name)
                    return entity;
            return Entity();
        };
        const auto draw = [&] {
            Frame([&] {
                SceneRenderer::PrepareMeshes(scene, FlatView(), *Commands, { kSize, kSize });
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = pass.ClearDepth = true;
                Commands->BeginRenderPass(pass);
                Renderer3D::Composite(*Commands);
                Commands->EndRenderPass();
            });
        };
        Entity straight = addPerson({ -0.6f, -0.75f, 0 }, 0.0f), bent = addPerson({ 0.6f, -0.75f, 0 }, glm::half_pi<float>());
        draw(); // The first time, the bones are looked for,
        draw(); // and the second time they are known.
        EXPECT_EQ(ReadAt(-0.6f, 0.15f)[0], kFull);
        EXPECT_EQ(ReadAt(0.6f, 0.15f)[0], 0);
        EXPECT_EQ(ReadAt(0.25f, -0.25f)[0], kFull);
        EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 1u);

        find(straight, "Upper").GetComponent<TransformComponent>().SetRotationZ(-glm::half_pi<float>());
        draw();
        EXPECT_EQ(ReadAt(-0.6f, 0.15f)[0], 0);
        EXPECT_EQ(ReadAt(-0.25f, -0.25f)[0], kFull);

        // Without all its bones, a mesh is drawn as it was modelled, where its object is.
        find(bent, "Shape").GetComponent<TransformComponent>().Position = { 0, 0, 0 };
        scene.DestroyEntity(find(bent, "Upper"));
        draw();
        draw();
        EXPECT_EQ(ReadAt(0.6f, 0.15f)[0], kFull); // It doesn't take those of its neighbour.
    }

    // ---- What the shaders read the bones from

    TEST_P(BentMeshTest, ShadersReadLongLists)
    {
        const char* vertex = R"(#version 450 core
layout(location = 0) in vec2 a_Position;
PIL_STORAGE_BUFFER(0, 0) Colors { vec4 u_Colors[]; };
layout(location = 0) out vec4 v_Color;
void main() { v_Color = u_Colors[90000 + gl_InstanceIndex * 0]; gl_Position = vec4(a_Position, 0.0, 1.0); }
)";
        const char* fragment = R"(#version 450 core
layout(location = 0) in vec4 v_Color;
layout(location = 0) out vec4 o_Color;
void main() { o_Color = v_Color; }
)";
        std::string text = vertex;
        text.replace(text.find(" + gl_InstanceIndex * 0"), 23, "");
        PipelineSpecification spec;
        spec.ShaderProgram = Shader::Create(text, fragment);
        spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
        spec.Layout.Sets = { { { 0, DescriptorType::StorageBuffer, ShaderStage::Vertex } } };
        spec.Attachments = Target->GetSpecification().Attachments;
        ASSERT_TRUE(spec.ShaderProgram);
        const auto pipeline = Pipeline::Create(spec);
        ASSERT_TRUE(pipeline);

        const auto list = StorageBuffer::Create(2 * 100000 * sizeof(glm::vec4)); // 3.2 MB. Uniform buffers end at 64 KB.
        ASSERT_TRUE(list);
        EXPECT_EQ(list->GetSize(), 3200000u);
        EXPECT_EQ(StorageBuffer::Create(0), nullptr);
        const uint32_t second = 1600000 / 256 * 256;
        const auto whole = DescriptorSet::Create(spec.Layout.Sets[0], { DescriptorWrite::StorageRange(0, list) });
        const auto half = DescriptorSet::Create(spec.Layout.Sets[0], { DescriptorWrite::StorageRange(0, list, second) });
        ASSERT_TRUE(whole && half);
        EXPECT_FALSE(DescriptorSet::Create(spec.Layout.Sets[0], { DescriptorWrite::StorageRange(0, list, 100) }));
        EXPECT_FALSE(DescriptorSet::Create(spec.Layout.Sets[0], { DescriptorWrite::Uniform(0, UniformBuffer::Create(256)) }));

        const glm::vec2 corners[3] = { { -1, -1 }, { 3, -1 }, { -1, 3 } };
        const auto triangle = VertexBuffer::Create(corners, sizeof(corners));
        for (int frame = 0; frame < 4; ++frame) // Each frame in flight has its own copy.
        {
            std::vector<glm::vec4> colors(100000, { 1, 1, 1, 1 });
            Frame([&] {
                colors[90000] = { frame / 4.0f, 0, 0, 1 };
                list->SetData(colors.data(), second);
                colors[90000] = { 0, frame / 4.0f, 0, 1 };
                list->SetData(colors.data(), static_cast<uint32_t>(colors.size() * sizeof(glm::vec4)), second);
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = true;
                Commands->BeginRenderPass(pass);
                Commands->BindPipeline(*pipeline);
                Commands->BindVertexBuffer(*triangle);
                Commands->BindDescriptorSet(0, frame % 2 ? half : whole);
                Commands->Draw(3);
                Commands->EndRenderPass();
            });
            const auto value = static_cast<uint8_t>(frame / 4.0f * 255.0f + 0.5f);
            ExpectColor(Read(5, 5), frame % 2 ? Color{ 0, value, 0, 255 } : Color{ value, 0, 0, 255 }, 1);
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, BentMeshTest, ::testing::ValuesIn(Backends()), BackendName);

}
