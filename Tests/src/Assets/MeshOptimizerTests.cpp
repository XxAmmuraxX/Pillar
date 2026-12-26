// MeshOptimizerTests: optimised meshes look the same, read well on the GPU and have usable levels of detail.

#include "AssetTestFolder.h"
#include "Pillar/Assets/MeshOptimizer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <random>
#include <set>

using namespace Pillar;

namespace {

    struct Triangles
    {
        std::vector<MeshVertex> Vertices;
        std::vector<uint32_t> Indices;
    };

    // A square of quads from -1 to 1 seen from +Z. Every triangle has corners of its own, in
    // random order, as a careless exporter could write them.
    Triangles MakeGrid(int quads, const std::function<float(float, float)>& height, const std::function<glm::vec3(float, float)>& normal)
    {
        const auto vertex = [&](int column, int row) {
            const float x = 2.0f * column / quads - 1.0f, y = 2.0f * row / quads - 1.0f;
            return MeshVertex{ { x, y, height(x, y) }, normal(x, y), { x * 0.5f + 0.5f, y * 0.5f + 0.5f } };
        };
        std::vector<std::array<MeshVertex, 3>> triangles;
        for (int row = 0; row < quads; ++row)
        {
            for (int column = 0; column < quads; ++column)
            {
                const MeshVertex a = vertex(column, row), b = vertex(column + 1, row);
                const MeshVertex c = vertex(column + 1, row + 1), d = vertex(column, row + 1);
                triangles.push_back({ a, b, c });
                triangles.push_back({ c, d, a });
            }
        }
        std::shuffle(triangles.begin(), triangles.end(), std::mt19937(1));

        Triangles result;
        for (const auto& triangle : triangles)
        {
            for (const MeshVertex& corner : triangle)
            {
                result.Indices.push_back(static_cast<uint32_t>(result.Vertices.size()));
                result.Vertices.push_back(corner);
            }
        }
        return result;
    }

    float WaveHeight(float x, float y) { return 0.2f * std::sin(3.0f * x) * std::cos(2.0f * y); }
    glm::vec3 WaveNormal(float x, float y)
    {
        return glm::normalize(glm::vec3(-0.6f * std::cos(3.0f * x) * std::cos(2.0f * y), 0.4f * std::sin(3.0f * x) * std::sin(2.0f * y), 1.0f));
    }

    Triangles MakeWave(int quads) { return MakeGrid(quads, WaveHeight, WaveNormal); }

    size_t CountTriangles(const MeshData& mesh, size_t level)
    {
        size_t count = 0;
        for (const SubMesh& part : mesh.Levels[level].SubMeshes)
            count += part.IndexCount / 3;
        return count;
    }

    // Vertices the GPU works out per triangle, if it remembers the last 16.
    float GetVertexWork(const uint32_t* indices, size_t count)
    {
        std::vector<uint32_t> recent;
        size_t misses = 0;
        for (size_t i = 0; i < count; ++i)
        {
            if (std::find(recent.begin(), recent.end(), indices[i]) != recent.end())
                continue;
            ++misses;
            recent.push_back(indices[i]);
            if (recent.size() > 16)
                recent.erase(recent.begin());
        }
        return static_cast<float>(misses) / (count / 3);
    }

    using Corner = std::array<int, 8>;
    using Triangle = std::array<Corner, 3>;

    // Triangles as rounded numbers, with the smallest corner first and in a fixed order.
    std::vector<Triangle> GetSortedTriangles(const MeshData& mesh, const SubMesh& part)
    {
        std::vector<Triangle> triangles(part.IndexCount / 3);
        for (uint32_t i = 0; i < part.IndexCount; ++i)
        {
            const MeshVertex v = mesh.Unpack(mesh.Indices[part.FirstIndex + i]);
            const float values[] = { v.Position.x, v.Position.y, v.Position.z, v.Normal.x, v.Normal.y, v.Normal.z, v.TexCoord.x, v.TexCoord.y };
            for (size_t k = 0; k < 8; ++k)
                triangles[i / 3][i % 3][k] = static_cast<int>(std::lround(values[k] * 500.0f));
        }
        for (Triangle& triangle : triangles)
            std::rotate(triangle.begin(), std::min_element(triangle.begin(), triangle.end()), triangle.end());
        std::sort(triangles.begin(), triangles.end());
        return triangles;
    }

    TEST(MeshOptimizerTests, FullLevelHasTheSameTrianglesInFewerVertices)
    {
        const Triangles source = MakeWave(20);
        const MeshData plain = MeshData::Pack(source.Vertices, source.Indices);
        const MeshData mesh = OptimizeMesh(source.Vertices, source.Indices);
        ASSERT_TRUE(mesh.IsValid());

        EXPECT_EQ(source.Vertices.size(), 20u * 20u * 6u);
        EXPECT_EQ(mesh.PositionStream.size(), 21u * 21u);
        EXPECT_EQ(mesh.Levels[0].Error, 0.0f);
        EXPECT_EQ(GetSortedTriangles(mesh, mesh.Levels[0].SubMeshes[0]), GetSortedTriangles(plain, plain.Levels[0].SubMeshes[0]));

        const SubMesh& full = mesh.Levels[0].SubMeshes[0];
        EXPECT_EQ(GetVertexWork(source.Indices.data(), source.Indices.size()), 3.0f);
        EXPECT_LT(GetVertexWork(mesh.Indices.data() + full.FirstIndex, full.IndexCount), 0.85f);
        // Vertices lie in memory in the order they are first used.
        uint32_t next = 0;
        for (const uint32_t index : mesh.Indices)
        {
            ASSERT_LE(index, next);
            next = std::max(next, index + 1);
        }
    }

    TEST(MeshOptimizerTests, EachLevelHalvesTheTrianglesAndKnowsItsError)
    {
        const Triangles source = MakeWave(64);
        const MeshData mesh = OptimizeMesh(source.Vertices, source.Indices);
        ASSERT_TRUE(mesh.IsValid());
        ASSERT_GE(mesh.Levels.size(), 5u);

        for (size_t level = 1; level < mesh.Levels.size(); ++level)
        {
            const float share = static_cast<float>(CountTriangles(mesh, level)) / CountTriangles(mesh, level - 1);
            EXPECT_GT(share, 0.4f) << level;
            EXPECT_LT(share, 0.8f) << level;
            EXPECT_GT(mesh.Levels[level].Error, mesh.Levels[level - 1].Error) << level;
            EXPECT_LE(mesh.Levels[level].Error, 0.2f) << level;

            // Compare the middle of every triangle and edge with the surface it stands for.
            float farthest = 0.0f;
            const SubMesh& part = mesh.Levels[level].SubMeshes[0];
            for (uint32_t i = 0; i < part.IndexCount; i += 3)
            {
                glm::vec3 corners[3];
                for (uint32_t k = 0; k < 3; ++k)
                    corners[k] = mesh.Unpack(mesh.Indices[part.FirstIndex + i + k]).Position;
                for (const glm::vec3& point : { (corners[0] + corners[1] + corners[2]) / 3.0f, (corners[0] + corners[1]) * 0.5f,
                                                (corners[1] + corners[2]) * 0.5f, (corners[2] + corners[0]) * 0.5f })
                {
                    const float gap = std::abs(point.z - WaveHeight(point.x, point.y));
                    farthest = std::max(farthest, gap * WaveNormal(point.x, point.y).z);
                }
            }
            EXPECT_LE(farthest, mesh.Levels[level].Error * 1.5f + 0.001f) << level;
        }
        EXPECT_LE(CountTriangles(mesh, mesh.Levels.size() - 1), 128u);
    }

    TEST(MeshOptimizerTests, BorderBetweenSubMeshesStaysClosedInEveryLevel)
    {
        const Triangles source = MakeWave(32);
        std::vector<uint32_t> indices[2];
        for (size_t i = 0; i < source.Indices.size(); i += 3)
        {
            const float middle = source.Vertices[i].Position.x + source.Vertices[i + 1].Position.x + source.Vertices[i + 2].Position.x;
            auto& part = indices[middle > 0.0f];
            part.insert(part.end(), source.Indices.begin() + i, source.Indices.begin() + i + 3);
        }
        const uint32_t half = static_cast<uint32_t>(indices[0].size());
        std::vector<uint32_t> all = indices[0];
        all.insert(all.end(), indices[1].begin(), indices[1].end());

        const MeshData mesh = OptimizeMesh(source.Vertices, all, { { 0, half }, { half, half } });
        ASSERT_TRUE(mesh.IsValid());
        ASSERT_GE(mesh.Levels.size(), 3u);
        for (size_t level = 0; level < mesh.Levels.size(); ++level)
        {
            for (int side = 0; side < 2; ++side)
            {
                const SubMesh& part = mesh.Levels[level].SubMeshes[side];
                std::set<int> border;
                for (uint32_t i = 0; i < part.IndexCount; ++i)
                {
                    const glm::vec3 position = mesh.Unpack(mesh.Indices[part.FirstIndex + i]).Position;
                    ASSERT_TRUE(side ? position.x > -0.001f : position.x < 0.001f);
                    if (std::abs(position.x) < 0.001f)
                        border.insert(static_cast<int>(std::lround(position.y * 16.0f)));
                }
                EXPECT_EQ(border.size(), 33u) << "level " << level << ", side " << side;
            }
        }
    }

    TEST(MeshOptimizerTests, FlatShadedModelsGetLevelsToo)
    {
        // Every triangle has its own normal, so no two triangles share a vertex.
        Triangles source = MakeWave(32);
        for (size_t i = 0; i < source.Indices.size(); i += 3)
        {
            MeshVertex* corners = &source.Vertices[i];
            const glm::vec3 normal = glm::normalize(glm::cross(corners[1].Position - corners[0].Position, corners[2].Position - corners[0].Position));
            for (int k = 0; k < 3; ++k)
                corners[k].Normal = normal;
        }
        const MeshData mesh = OptimizeMesh(source.Vertices, source.Indices);
        ASSERT_TRUE(mesh.IsValid());
        EXPECT_GE(mesh.Levels.size(), 3u);
    }

    // Each blade of grass is a piece of its own, and far narrower than the whole. Leaving one out is
    // a mistake as large as it is wide, however little area that is.
    TEST(MeshOptimizerTests, LevelsKnowThatTheyLeaveOutThinPieces)
    {
        constexpr int Side = 20;
        constexpr float Width = 0.008f, Height = 0.25f, Apart = 0.17f;
        Triangles grass;
        for (int row = 0; row < Side; ++row)
        {
            for (int column = 0; column < Side; ++column)
            {
                const glm::vec3 foot(column * Apart, 0.0f, row * Apart), bent(0.0f, 0.0f, 0.08f);
                for (const float side : { 1.0f, -1.0f })
                {
                    const glm::vec3 normal = glm::normalize(glm::vec3(0.0f, 1.0f, side * 0.45f)), half(Width * 0.5f * side, 0.0f, 0.0f);
                    const glm::vec3 middle = foot + glm::vec3(0.0f, 0.6f * Height, 0.0f) + bent * 0.25f;
                    const glm::vec3 places[] = { foot - half, foot + half, middle + half * 0.8f, middle - half * 0.8f, foot + glm::vec3(0.0f, Height, 0.0f) + bent };
                    const uint32_t first = static_cast<uint32_t>(grass.Vertices.size());
                    for (const glm::vec3& place : places)
                        grass.Vertices.push_back({ place, normal, glm::vec2(0.0f) });
                    for (const uint32_t corner : { 0, 1, 2, 0, 2, 3, 3, 2, 4 })
                        grass.Indices.push_back(first + corner);
                }
            }
        }
        const MeshData mesh = OptimizeMesh(grass.Vertices, grass.Indices);
        ASSERT_TRUE(mesh.IsValid());
        for (size_t level = 1; level < mesh.Levels.size(); ++level)
        {
            // How much of each blade is still there
            std::vector<float> tops(Side * Side, 0.0f);
            for (const SubMesh& part : mesh.Levels[level].SubMeshes)
                for (uint32_t i = part.FirstIndex; i < part.FirstIndex + part.IndexCount; ++i)
                {
                    const glm::vec3 place = mesh.Unpack(mesh.Indices[i]).Position;
                    float& top = tops[static_cast<size_t>(std::lround(place.z / Apart - 0.2f)) * Side + static_cast<size_t>(std::lround(place.x / Apart))];
                    top = std::max(top, place.y);
                }
            const auto cut = std::count_if(tops.begin(), tops.end(), [&](float top) { return top < 0.75f * Height; });
            if (cut > 0)
                EXPECT_GE(mesh.Levels[level].Error, 0.5f * Width) << "Level " << level << " leaves out " << cut << " blades";
            // Half of the blades must do until they look half as large, or all would go at once.
            if (level > 1)
                EXPECT_GE(mesh.Levels[level].Error, 1.5f * mesh.Levels[level - 1].Error) << level;
        }
    }

    TEST(MeshOptimizerTests, SmallMeshesKeepOneLevel)
    {
        std::vector<MeshVertex> vertices;
        const MeshData cube = MeshData::CreateCube();
        for (uint32_t i = 0; i < cube.PositionStream.size(); ++i)
            vertices.push_back(cube.Unpack(i));
        const MeshData mesh = OptimizeMesh(vertices, cube.Indices);
        ASSERT_TRUE(mesh.IsValid());
        EXPECT_EQ(mesh.Levels.size(), 1u);
        EXPECT_EQ(mesh.PositionStream.size(), 24u);
        EXPECT_EQ(mesh.Indices.size(), 36u);
    }

    TEST(MeshOptimizerTests, UselessVerticesAndTrianglesAreDropped)
    {
        const std::vector<MeshVertex> vertices{ { { 0, 0, 0 } }, { { 1, 0, 0 } }, { { 0, 1, 0 } },
                                                { { -0.0f, 0, -0.0f }, { -0.0f, 1, 0 } }, // The first one again
                                                { { 1, 0, 0 }, { 1, 0, 0 } },             // Same place, other normal
                                                { { 100, 100, 100 } } };                  // Never used
        const MeshData mesh = OptimizeMesh(vertices, { 0, 1, 2, /**/ 3, 1, 2, /**/ 0, 1, 3, /**/ 1, 4, 2 },
                                           { { 0, 6 }, { 6, 6 } });
        ASSERT_TRUE(mesh.IsValid());
        EXPECT_EQ(mesh.PositionStream.size(), 3u);
        EXPECT_EQ(mesh.Box.Max, glm::vec3(1, 1, 0));
        ASSERT_EQ(mesh.Levels[0].SubMeshes.size(), 2u);
        EXPECT_EQ(mesh.Levels[0].SubMeshes[0].IndexCount, 6u);
        EXPECT_EQ(mesh.Levels[0].SubMeshes[1].IndexCount, 0u);
    }

    TEST(MeshOptimizerTests, BadInputGivesInvalidData)
    {
        AssetTests::LogCapture log;
        const std::vector<MeshVertex> vertices{ { { 0, 0, 0 } }, { { 1, 0, 0 } }, { { 0, 1, 0 } }, { { NAN, 0, 0 } } };
        EXPECT_FALSE(OptimizeMesh({}, {}).IsValid());
        EXPECT_FALSE(OptimizeMesh(vertices, { 0, 1, 2 }).IsValid());
        const std::vector<MeshVertex> good(vertices.begin(), vertices.begin() + 3);
        EXPECT_FALSE(OptimizeMesh(good, { 0, 1, 3 }).IsValid());
        EXPECT_FALSE(OptimizeMesh(good, { 0, 1, 2 }, { { 0, 6 } }).IsValid());
        EXPECT_FALSE(OptimizeMesh(good, { 0, 1, 1 }).IsValid()) << "nothing with an area";
        EXPECT_EQ(log.Count("error"), 5);
        EXPECT_TRUE(OptimizeMesh(good, { 0, 1, 2 }).IsValid());
    }

}
