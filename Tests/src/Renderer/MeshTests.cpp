// Packed mesh data on the CPU, and drawing it on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Projection.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

    void ExpectNear(const glm::vec3& actual, const glm::vec3& expected, float tolerance)
    {
        EXPECT_LE(glm::distance(actual, expected), tolerance)
            << "got " << actual.x << ", " << actual.y << ", " << actual.z
            << " instead of " << expected.x << ", " << expected.y << ", " << expected.z;
    }

    // Every triangle must be counter-clockwise seen from the side its normals point to.
    void ExpectFrontFacesFollowNormals(const MeshData& data)
    {
        for (size_t i = 0; i < data.Indices.size(); i += 3)
        {
            const MeshVertex a = data.Unpack(data.Indices[i]), b = data.Unpack(data.Indices[i + 1]), c = data.Unpack(data.Indices[i + 2]);
            const glm::vec3 face = glm::cross(b.Position - a.Position, c.Position - a.Position);
            ASSERT_GT(glm::dot(face, a.Normal + b.Normal + c.Normal), 0.0f) << "triangle " << i / 3;
        }
    }

    TEST(MeshDataTests, PackingKeepsVerticesWithinHalfAStep)
    {
        std::vector<MeshVertex> vertices;
        for (int i = 0; i < 300; ++i)
        {
            const float t = i * 0.37f;
            vertices.push_back({ { 100.0f + 5.0f * std::sin(t), -20.0f + 2.0f * std::cos(1.7f * t), 0.5f * std::sin(3.1f * t) },
                                 glm::normalize(glm::vec3(std::cos(t), std::sin(2.0f * t), std::sin(t) + 0.1f)),
                                 { 0.5f + 0.5f * std::sin(t), i / 299.0f } });
        }
        const MeshData data = MeshData::Pack(vertices, { 0, 1, 2 });
        ASSERT_TRUE(data.IsValid());

        // One scale for all three axes, taken from the longest one.
        EXPECT_NEAR(data.Scale, 5.0f, 0.02f);
        ExpectNear(data.Center, { 100.0f, -20.0f, 0.0f }, 0.02f);
        EXPECT_EQ(data.TexCoordOffset, glm::vec2(0.0f));
        EXPECT_EQ(data.TexCoordScale, glm::vec2(1.0f));

        const float step = data.Scale / 32767.0f;
        for (uint32_t i = 0; i < vertices.size(); ++i)
        {
            const MeshVertex actual = data.Unpack(i);
            // Half a step per axis, plus float rounding at a distance of 100 from the origin.
            ExpectNear(actual.Position, vertices[i].Position, step * 0.87f + 0.00002f);
            ExpectNear(actual.Normal, vertices[i].Normal, 0.002f);
            EXPECT_LE(glm::distance(actual.TexCoord, vertices[i].TexCoord), 0.00002f);

            // The matrix does the same as Unpack.
            const glm::vec3 packed = glm::vec3(data.PositionStream[i]) / 32767.0f;
            ExpectNear(glm::vec3(data.GetUnpackTransform() * glm::vec4(packed, 1.0f)), actual.Position, 0.00002f);

            // Nothing sticks out of the bounds that culling will use.
            EXPECT_TRUE(glm::all(glm::greaterThanEqual(actual.Position, data.Box.Min)));
            EXPECT_TRUE(glm::all(glm::lessThanEqual(actual.Position, data.Box.Max)));
            EXPECT_LE(glm::distance(actual.Position, data.Sphere.Center), data.Sphere.Radius);
        }
    }

    TEST(MeshDataTests, RepeatingTexturesKeepTheirCoordinates)
    {
        const MeshData data = MeshData::Pack({ { { 0, 0, 0 }, { 0, 0, 1 }, { -3.0f, 0.5f } },
                                               { { 1, 0, 0 }, { 0, 0, 1 }, { 5.0f, 0.25f } },
                                               { { 0, 1, 0 }, { 0, 0, 1 }, { 1.0f, 2.0f } } }, { 0, 1, 2 });
        EXPECT_EQ(data.TexCoordOffset, glm::vec2(-3.0f, 0.0f));
        EXPECT_EQ(data.TexCoordScale, glm::vec2(8.0f, 2.0f));
        EXPECT_NEAR(data.Unpack(0).TexCoord.x, -3.0f, 0.0001f);
        EXPECT_NEAR(data.Unpack(1).TexCoord.x, 5.0f, 0.0001f);
        EXPECT_NEAR(data.Unpack(2).TexCoord.x, 1.0f, 0.0001f);
        EXPECT_NEAR(data.Unpack(2).TexCoord.y, 2.0f, 0.0001f);
    }

    TEST(MeshDataTests, OddButUsableInputWorks)
    {
        // All corners in one place and a missing normal.
        const MeshVertex point{ { 3, 4, 5 }, glm::vec3(0.0f), {} };
        const MeshData data = MeshData::Pack({ point, point, point }, { 0, 1, 2 });
        ASSERT_TRUE(data.IsValid());
        EXPECT_EQ(data.Unpack(1).Position, point.Position);
        EXPECT_EQ(data.Unpack(1).Normal, glm::vec3(0.0f));
        EXPECT_EQ(data.Sphere.Radius, 0.0f);
    }

    TEST(MeshDataTests, BadInputGivesInvalidData)
    {
        const std::vector<MeshVertex> triangle{ { { 0, 0, 0 } }, { { 1, 0, 0 } }, { { 0, 1, 0 } } };
        EXPECT_TRUE(MeshData::Pack(triangle, { 0, 1, 2 }).IsValid());
        EXPECT_FALSE(MeshData().IsValid());
        EXPECT_FALSE(MeshData::Pack({}, {}).IsValid());
        EXPECT_FALSE(MeshData::Pack(triangle, {}).IsValid());
        EXPECT_FALSE(MeshData::Pack(triangle, { 0, 1 }).IsValid());
        EXPECT_FALSE(MeshData::Pack(triangle, { 0, 1, 3 }).IsValid());
        EXPECT_FALSE(MeshData::Pack(triangle, { 0, 1, 2 }, { { 0, 6 } }).IsValid());
        EXPECT_FALSE(MeshData::Pack(triangle, { 0, 1, 2 }, { { 3, UINT32_MAX - 2 } }).IsValid());

        for (float bad : { std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() })
        {
            auto vertices = triangle;
            vertices[1].Position.y = bad;
            EXPECT_FALSE(MeshData::Pack(vertices, { 0, 1, 2 }).IsValid());
        }
        auto huge = triangle;
        huge[0].Position.x = -3e38f;
        huge[1].Position.x = 3e38f;
        EXPECT_FALSE(MeshData::Pack(huge, { 0, 1, 2 }).IsValid());

        // An importer that fills in the levels itself is checked too.
        MeshData data = MeshData::Pack(triangle, { 0, 1, 2 });
        data.Levels.push_back({ { { 0, 3 }, { 0, 3 } }, 1.0f });
        EXPECT_FALSE(data.IsValid()) << "levels must have the same submeshes";
        data.Levels[1].SubMeshes = { { 3, 3 } };
        EXPECT_FALSE(data.IsValid()) << "level outside the index list";
        data.Levels[1].SubMeshes = { { 0, 3 } };
        EXPECT_TRUE(data.IsValid());
        data.AttributeStream.pop_back();
        EXPECT_FALSE(data.IsValid());
    }

    TEST(MeshDataTests, BuiltInShapesAreOneUnitAndFaceOutwards)
    {
        const MeshData cube = MeshData::CreateCube();
        ASSERT_TRUE(cube.IsValid());
        EXPECT_EQ(cube.PositionStream.size(), 24u);
        EXPECT_EQ(cube.Indices.size(), 36u);
        EXPECT_EQ(cube.Box.Min, glm::vec3(-0.5f));
        EXPECT_EQ(cube.Box.Max, glm::vec3(0.5f));
        EXPECT_NEAR(cube.Sphere.Radius, std::sqrt(0.75f), 0.00001f);
        ExpectFrontFacesFollowNormals(cube);

        const MeshData plane = MeshData::CreatePlane();
        ASSERT_TRUE(plane.IsValid());
        EXPECT_EQ(plane.Indices.size(), 6u);
        EXPECT_EQ(plane.Box.Min, glm::vec3(-0.5f, 0.0f, -0.5f));
        EXPECT_EQ(plane.Box.Max, glm::vec3(0.5f, 0.0f, 0.5f));
        EXPECT_EQ(plane.Unpack(0).Normal, glm::vec3(0, 1, 0));
        ExpectFrontFacesFollowNormals(plane);

        const MeshData sphere = MeshData::CreateSphere(32, 16);
        ASSERT_TRUE(sphere.IsValid());
        EXPECT_EQ(sphere.Indices.size(), 32u * (2 * 16 - 2) * 3);
        EXPECT_NEAR(sphere.Sphere.Radius, 0.5f, 0.0001f);
        ExpectNear(sphere.Sphere.Center, glm::vec3(0.0f), 0.0001f);
        for (uint32_t i = 0; i < sphere.PositionStream.size(); ++i)
            ExpectNear(sphere.Unpack(i).Position, sphere.Unpack(i).Normal * 0.5f, 0.001f);
        ExpectFrontFacesFollowNormals(sphere);

        const MeshData capsule = MeshData::CreateCapsule(0.5f, 2.0f);
        ASSERT_TRUE(capsule.IsValid());
        ExpectNear(capsule.Box.Min, glm::vec3(-0.5f, -1.0f, -0.5f), 0.001f);
        ExpectNear(capsule.Box.Max, glm::vec3(0.5f, 1.0f, 0.5f), 0.001f);
        for (uint32_t i = 0; i < capsule.PositionStream.size(); ++i)
        {
            const MeshVertex vertex = capsule.Unpack(i);
            const glm::vec3 middle(0.0f, vertex.Position.y > 0.0f ? 0.5f : -0.5f, 0.0f);
            ExpectNear(vertex.Position, middle + vertex.Normal * 0.5f, 0.001f);
        }
        ExpectFrontFacesFollowNormals(capsule);

        const MeshData cylinder = MeshData::CreateCylinder(0.5f, 1.0f, 32);
        ASSERT_TRUE(cylinder.IsValid());
        EXPECT_EQ(cylinder.Indices.size(), 32u * 4 * 3); // One triangle for each end, and two for the side
        ExpectNear(cylinder.Box.Min, glm::vec3(-0.5f), 0.001f);
        ExpectNear(cylinder.Box.Max, glm::vec3(0.5f), 0.001f);
        ExpectFrontFacesFollowNormals(cylinder);

        // Too few parts to enclose anything are raised to the smallest closed shape.
        EXPECT_TRUE(MeshData::CreateSphere(0, 0).IsValid());
        EXPECT_TRUE(MeshData::CreateCapsule(0.5f, 0.0f, 0, 0).IsValid());
        EXPECT_TRUE(MeshData::CreateCylinder(0.5f, 1.0f, 0).IsValid());
    }

    constexpr uint32_t kSize = 128;

    // Colours show the texture coordinates in red and green, and the normal's z in blue
    // (0 for -1, 255 for 1). Each instance brings its own matrix.
    class MeshTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;
        std::shared_ptr<Pipeline> Shaded;

        void SetUp() override
        {
            BackendTest::SetUp();
            Target = Framebuffer::Create({ kSize, kSize });
            CreatePipeline();
        }

        void TearDown() override
        {
            Target.reset();
            Shaded.reset();
            BackendTest::TearDown();
        }

        void CreatePipeline()
        {
            PipelineSpecification spec;
            spec.DebugName = "Mesh test";
            spec.ShaderProgram = Shader::Create(R"(#version 450
                layout(location=0) in vec3 a_Position;
                layout(location=1) in vec3 a_Normal;
                layout(location=2) in vec2 a_TexCoord;
                layout(location=3) in mat4 i_Transform;
                layout(location=0) out vec3 v_Color;
                void main() {
                    v_Color = vec3(a_TexCoord, a_Normal.z * 0.5 + 0.5);
                    gl_Position = i_Transform * vec4(a_Position, 1.0);
                })", R"(#version 450
                layout(location=0) in vec3 v_Color;
                layout(location=0) out vec4 o_Color;
                void main() { o_Color = vec4(v_Color, 1.0); })");
            spec.VertexLayout = Mesh::GetPositionLayout();
            spec.ExtraVertexLayouts = { Mesh::GetAttributeLayout(),
                                        BufferLayout({ { ShaderDataType::Mat4, "i_Transform" } }, VertexRate::PerInstance) };
            spec.DepthTest = spec.DepthWrite = true;
            spec.Cull = CullMode::Back;
            Shaded = Pipeline::Create(spec);
            ASSERT_TRUE(Shaded);
        }

        // Looks from +Z at the square from -1 to 1.
        void Render(const Mesh& mesh, std::vector<glm::mat4> models, const std::function<void(CommandList&)>& draw)
        {
            const glm::mat4 projection = OrthographicProjection(-1, 1, -1, 1, -2, 2);
            for (auto& model : models)
                model = projection * model * mesh.GetUnpackTransform();
            auto instances = VertexBuffer::Create(models.data(), static_cast<uint32_t>(models.size() * sizeof(glm::mat4)));

            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = pass.ClearDepth = true;
            ASSERT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
            auto commands = CommandList::Create();
            ASSERT_TRUE(commands->Begin());
            commands->BeginRenderPass({});
            commands->BindPipeline(*Shaded);
            mesh.Bind(*commands);
            commands->BindVertexBuffer(*instances, 2);
            draw(*commands);
            commands->End();
            ASSERT_TRUE(Renderer::Submit(*commands));
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        // Pixel at a point of the -1 to 1 square.
        Color At(float x, float y)
        {
            return ReadPixel(*Target, static_cast<int>((x + 1) * 0.5f * kSize), static_cast<int>((y + 1) * 0.5f * kSize));
        }

        void ExpectAt(float x, float y, const Color& expected, int tolerance = 3)
        {
            const Color actual = At(x, y);
            for (int channel = 0; channel < 4; ++channel)
                EXPECT_NEAR(actual[channel], expected[channel], tolerance) << "channel " << channel << " at " << x << ", " << y;
        }

        void ExpectNothingAt(float x, float y) { EXPECT_EQ(At(x, y), (Color{ 0, 0, 0, 255 })) << x << ", " << y; }
    };

    const glm::mat4 kIdentity(1.0f);

    TEST_P(MeshTest, CubeShowsItsFrontFaceUpright)
    {
        auto cube = Mesh::Create(MeshData::CreateCube());
        ASSERT_TRUE(cube);
        EXPECT_EQ(cube->GetIndexBuffer().GetIndexSize(), 2u);
        Render(*cube, { kIdentity }, [&](CommandList& commands) { cube->Draw(commands, 0); });
        ExpectAt(-0.25f, -0.25f, { 64, 64, 255, 255 });
        ExpectAt(0.25f, -0.25f, { 191, 64, 255, 255 });
        ExpectAt(-0.25f, 0.25f, { 64, 191, 255, 255 });
        ExpectNothingAt(0.6f, 0.0f);
        ExpectNothingAt(0.0f, -0.6f);
    }

    TEST_P(MeshTest, SphereIsRound)
    {
        auto sphere = Mesh::Create(MeshData::CreateSphere());
        ASSERT_TRUE(sphere);
        Render(*sphere, { kIdentity }, [&](CommandList& commands) { sphere->Draw(commands, 0); });
        // The middle of the texture faces the camera and the normal points straight at it.
        ExpectAt(0.0f, 0.0f, { 128, 128, 255, 255 }, 5);
        // Towards the right edge the normal turns away: z = sqrt(1 - 0.8 * 0.8) = 0.6.
        ExpectAt(0.4f, 0.0f, { 165, 128, 204, 255 }, 6);
        ExpectNothingAt(0.42f, 0.42f);
        ExpectNothingAt(0.55f, 0.0f);
    }

    TEST_P(MeshTest, PlaneIsVisibleOnlyFromAbove)
    {
        auto plane = Mesh::Create(MeshData::CreatePlane());
        ASSERT_TRUE(plane);
        const glm::mat4 towardsCamera = glm::rotate(kIdentity, glm::radians(90.0f), { 1, 0, 0 });
        Render(*plane, { towardsCamera }, [&](CommandList& commands) { plane->Draw(commands, 0); });
        // The normal in the mesh itself is +Y, so its z is 0.
        ExpectAt(-0.25f, 0.25f, { 64, 191, 128, 255 });
        const glm::mat4 away = glm::rotate(kIdentity, glm::radians(-90.0f), { 1, 0, 0 });
        Render(*plane, { away }, [&](CommandList& commands) { plane->Draw(commands, 0); });
        ExpectNothingAt(-0.25f, 0.25f);
    }

    TEST_P(MeshTest, InstancesShareOneMesh)
    {
        // Off-centre and stretched, so the centre and scale of the packed form matter.
        std::vector<MeshVertex> vertices;
        for (const glm::vec2& corner : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1) })
            vertices.push_back({ { 10.0f + corner.x * 0.4f, 5.0f + corner.y * 0.8f, 0.0f }, { 0, 0, 1 }, corner });
        auto mesh = Mesh::Create(MeshData::Pack(vertices, { 0, 1, 2, 2, 3, 0 }));
        ASSERT_TRUE(mesh);

        const auto place = [](float x, float y) { return glm::translate(kIdentity, { x - 10.0f, y - 5.0f, 0.0f }); };
        Render(*mesh, { place(-1.0f, -1.0f), place(-0.9f, 0.1f), place(0.5f, -0.4f), place(0.5f, 0.6f) },
            [&](CommandList& commands) { mesh->Draw(commands, 0, 0, 2, 1); });
        // The second and third instance, each from its corner to 0.4 right and 0.8 up.
        ExpectAt(-0.7f, 0.5f, { 128, 128, 255, 255 }, 5);
        ExpectAt(0.7f, 0.0f, { 128, 128, 255, 255 }, 5);
        ExpectAt(0.6f, 0.3f, { 64, 223, 255, 255 }, 6);
        ExpectNothingAt(-0.8f, -0.6f); // First instance
        ExpectNothingAt(0.7f, 0.8f);   // Fourth instance
        ExpectNothingAt(-0.4f, 0.5f);
        ExpectNothingAt(0.7f, 0.5f);
    }

    TEST_P(MeshTest, SubMeshesAndLevelsPickTheirIndices)
    {
        // Three squares side by side. Level 0 draws the left and the middle one, level 1 only the right one twice.
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        for (uint32_t square = 0; square < 3; ++square)
        {
            for (const glm::vec2& corner : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1) })
                vertices.push_back({ { -0.9f + square * 0.6f + corner.x * 0.4f, corner.y - 0.5f, 0.0f }, { 0, 0, 1 }, corner });
            for (uint32_t corner : { 0u, 1u, 2u, 2u, 3u, 0u })
                indices.push_back(square * 4 + corner);
        }
        MeshData data = MeshData::Pack(vertices, indices, { { 0, 6 }, { 6, 6 } });
        data.Levels.push_back({ { { 12, 6 }, { 12, 6 } }, 0.5f });
        auto mesh = Mesh::Create(data);
        ASSERT_TRUE(mesh);
        ASSERT_EQ(mesh->GetLevels().size(), 2u);
        EXPECT_EQ(mesh->GetLevels()[1].Error, 0.5f);

        const auto drawn = [&](uint32_t subMesh, uint32_t level) {
            Render(*mesh, { kIdentity }, [&](CommandList& commands) { mesh->Draw(commands, subMesh, level); });
            std::string squares;
            for (float x : { -0.7f, -0.1f, 0.5f })
                squares += At(x, 0.0f)[2] == 255 ? '#' : '.';
            return squares;
        };
        EXPECT_EQ(drawn(0, 0), "#..");
        EXPECT_EQ(drawn(1, 0), ".#.");
        EXPECT_EQ(drawn(0, 1), "..#");
        EXPECT_EQ(drawn(2, 0), "...");
        EXPECT_EQ(drawn(0, 2), "...");
    }

    TEST_P(MeshTest, LargeMeshesSwitchToWideIndices)
    {
        // Unused vertices push the visible square's indices past what 16 bits can hold.
        for (uint32_t total : { 65535u, 65536u, 70000u })
        {
            SCOPED_TRACE(total);
            std::vector<MeshVertex> vertices(total);
            const uint32_t first = total - 4;
            const glm::vec2 corners[] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            for (uint32_t i = 0; i < 4; ++i)
                vertices[first + i] = { glm::vec3(corners[i] - 0.5f, 0.0f), { 0, 0, 1 }, corners[i] };
            auto mesh = Mesh::Create(MeshData::Pack(vertices, { first, first + 1, first + 2, first + 2, first + 3, first }));
            ASSERT_TRUE(mesh);
            EXPECT_EQ(mesh->GetIndexBuffer().GetIndexSize(), total == 65535 ? 2u : 4u);
            Render(*mesh, { kIdentity }, [&](CommandList& commands) { mesh->Draw(commands, 0); });
            ExpectAt(-0.25f, 0.25f, { 64, 191, 255, 255 });
            ExpectNothingAt(0.6f, 0.0f);
        }
    }

    TEST_P(MeshTest, InvalidDataIsRefused)
    {
        EXPECT_FALSE(Mesh::Create(MeshData()));
    }

#ifdef PIL_VULKAN
    TEST_P(MeshTest, NormalsSurviveWithoutTenBitSupport)
    {
        if (GetParam() != RendererAPI::Vulkan)
            GTEST_SKIP() << "OpenGL can always read 10-10-10-2 vertices";
        static_cast<VK::Device*>(Renderer::GetDevice())->PackedNormals = false;
        CreatePipeline();
        auto sphere = Mesh::Create(MeshData::CreateSphere());
        ASSERT_TRUE(sphere);
        Render(*sphere, { kIdentity }, [&](CommandList& commands) { sphere->Draw(commands, 0); });
        ExpectAt(0.0f, 0.0f, { 128, 128, 255, 255 }, 5);
        ExpectAt(0.4f, 0.0f, { 165, 128, 204, 255 }, 7);
    }
#endif

    INSTANTIATE_TEST_SUITE_P(Backends, MeshTest, ::testing::ValuesIn(Backends()), BackendName);

}
