// Meshes that bones bend: packing, optimizing, and their files.
#include <gtest/gtest.h>

#include "BendingBar.h"
#include "../Assets/AssetTestFolder.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Assets/MeshOptimizer.h"

#include <random>

using namespace Pillar;
using namespace MotionTests;

TEST(BoneMeshTests, WeightsAlwaysAddUpExactly)
{
    std::mt19937 random(1);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int round = 0; round < 20000; ++round)
    {
        std::vector<std::pair<uint32_t, float>> bones;
        float sum = 0.0f;
        for (uint32_t i = 0; i < 1u + round % 4; ++i)
        {
            bones.emplace_back(i * 60 + 3, unit(random) * unit(random) + 1e-3f);
            sum += bones.back().second;
        }
        const BoneWeights weights = BoneWeights::Pick(bones);
        ASSERT_EQ(weights.Weights.x + weights.Weights.y + weights.Weights.z + weights.Weights.w, 255);
        for (int i = 0; i < 4; ++i)
        {
            const auto bone = std::find_if(bones.begin(), bones.end(), [&](const auto& one) { return one.first == weights.Bones[i]; });
            if (weights.Weights[i])
                ASSERT_NEAR(weights.Weights[i], bone->second / sum * 255.0f, 1.0f);
        }
    }
}

TEST(BoneMeshTests, TheStrongestFourBonesStay)
{
    const BoneWeights weights = BoneWeights::Pick({ { 1, 0.1f }, { 2, 0.3f }, { 3, 0.05f }, { 4, 0.2f }, { 5, 0.25f }, { 6, 0.1f }, { 7, NAN } });
    EXPECT_EQ(weights.Bones.x, 2);
    EXPECT_EQ(weights.Bones.y, 5);
    EXPECT_EQ(weights.Bones.z, 4);
    EXPECT_NEAR(weights.Weights.x, 0.3f / 0.85f * 255.0f, 1.0f);
    EXPECT_EQ(BoneWeights::Pick({}), BoneWeights()); // Follows the first bone
    EXPECT_EQ(BoneWeights::Pick({ { 9, 0.0f } }).Weights.x, 255);
}

TEST(BoneMeshTests, BonesThatDoNotFitAreRefused)
{
    const Bar bar = MakeBar();
    MeshData mesh = MeshData::Pack(bar.Vertices, bar.Indices);
    const auto isRefused = [&](const std::function<void(MeshSkin&)>& change) {
        MeshSkin skin = bar.Skin;
        change(skin);
        return !mesh.SetSkin(skin) && mesh.Skin.IsEmpty();
    };
    EXPECT_TRUE(isRefused([](MeshSkin& skin) { skin.Vertices.pop_back(); }));
    EXPECT_TRUE(isRefused([](MeshSkin& skin) { skin.Vertices[3].Bones.x = 2; }));
    EXPECT_TRUE(isRefused([](MeshSkin& skin) { skin.Vertices[3].Weights.x -= 1; }));
    EXPECT_TRUE(isRefused([](MeshSkin& skin) { skin.FromMesh.pop_back(); }));
    EXPECT_TRUE(isRefused([](MeshSkin& skin) { skin.FromMesh[1][2].y = INFINITY; }));
    EXPECT_TRUE(isRefused([](MeshSkin& skin) { skin.Bones.clear(); skin.FromMesh.clear(); }));
    EXPECT_TRUE(mesh.SetSkin(bar.Skin));
}

TEST(BoneMeshTests, TheBallsHoldTheMeshHoweverItIsBent)
{
    const MeshData mesh = PackBar(MakeBar());
    ASSERT_EQ(mesh.Skin.Balls.size(), 2u);
    EXPECT_LT(mesh.Skin.Balls[0].Radius, 1.0f); // Each only holds its own end.
    EXPECT_LT(mesh.Skin.Balls[1].Radius, 1.0f);

    std::mt19937 random(2);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int round = 0; round < 200; ++round)
    {
        std::vector<glm::mat4> bones;
        glm::vec3 low(INFINITY), high(-INFINITY);
        for (int i = 0; i < 2; ++i)
        {
            const float size = 1.0f + 0.5f * unit(random);
            const glm::quat turn = glm::normalize(glm::quat(unit(random), unit(random), unit(random), unit(random) + 1e-3f));
            bones.push_back(glm::translate(glm::mat4(1.0f), 5.0f * glm::vec3(unit(random), unit(random), unit(random))) * glm::mat4_cast(turn) *
                            glm::scale(glm::mat4(1.0f), glm::vec3(size)));
            const glm::vec3 center = bones[i] * glm::vec4(mesh.Skin.Balls[i].Center, 1.0f);
            low = glm::min(low, center - mesh.Skin.Balls[i].Radius * size);
            high = glm::max(high, center + mesh.Skin.Balls[i].Radius * size);
        }
        for (uint32_t i = 0; i < mesh.PositionStream.size(); ++i)
        {
            const glm::vec3 place = Bend(mesh, i, bones);
            ASSERT_TRUE(glm::all(glm::greaterThanEqual(place, low - 1e-5f)) && glm::all(glm::lessThanEqual(place, high + 1e-5f)));
        }
    }
}

TEST(BoneMeshTests, OptimizingKeepsEachVertexWithItsBones)
{
    const Bar bar = MakeBar(160);
    const MeshData mesh = OptimizeMesh(bar.Vertices, bar.Indices, {}, bar.Skin);
    ASSERT_TRUE(mesh.IsValid());
    ASSERT_EQ(mesh.Skin.Vertices.size(), mesh.PositionStream.size());
    EXPECT_EQ(mesh.Skin.Bones, bar.Skin.Bones);
    for (uint32_t i = 0; i < mesh.PositionStream.size(); ++i)
    {
        float share = 0.0f;
        for (int k = 0; k < 4; ++k)
            share += mesh.Skin.Vertices[i].Bones[k] == 1 ? mesh.Skin.Vertices[i].Weights[k] / 255.0f : 0.0f;
        ASSERT_NEAR(share, GetUpperShare(mesh.Unpack(i).Position.y), 0.005f);
    }
    // Straight sides could be two triangles each, but then nothing would be left to bend.
    ASSERT_GT(mesh.Levels.size(), 1u);
    const auto& last = mesh.Levels.back().SubMeshes[0];
    bool bends = false;
    for (uint32_t i = 0; i < last.IndexCount; ++i)
    {
        const float y = mesh.Unpack(mesh.Indices[last.FirstIndex + i]).Position.y;
        bends |= y > 0.3f && y < 1.7f;
    }
    EXPECT_TRUE(bends);

    MeshSkin wrong = bar.Skin;
    wrong.Vertices.pop_back();
    EXPECT_FALSE(OptimizeMesh(bar.Vertices, bar.Indices, {}, wrong).IsValid());
}

class BoneMeshFileTests : public AssetTests::AssetFolderTest {};

TEST_F(BoneMeshFileTests, BonesSurviveTheFile)
{
    const Bar bar = MakeBar();
    const MeshData mesh = OptimizeMesh(bar.Vertices, bar.Indices, {}, bar.Skin);
    ASSERT_TRUE(SaveMesh(File("bar.mesh"), mesh));
    const MeshData loaded = LoadMesh(File("bar.mesh"));
    ASSERT_TRUE(loaded.IsValid());
    EXPECT_EQ(loaded.Skin.Bones, mesh.Skin.Bones);
    EXPECT_TRUE(loaded.Skin.Vertices == mesh.Skin.Vertices);
    EXPECT_TRUE(loaded.Skin.FromMesh == mesh.Skin.FromMesh);
    ASSERT_EQ(loaded.Skin.Balls.size(), 2u);
    EXPECT_EQ(loaded.Skin.Balls[1].Center, mesh.Skin.Balls[1].Center);
    EXPECT_EQ(loaded.Skin.Balls[1].Radius, mesh.Skin.Balls[1].Radius);
    EXPECT_EQ(SerializeMesh(loaded), SerializeMesh(mesh));
    EXPECT_EQ(Log.CountProblems(), 0);
}

TEST_F(BoneMeshFileTests, StiffMeshesAreWrittenAsBefore)
{
    const auto stiff = SerializeMesh(MeshData::CreateCube()), bent = SerializeMesh(PackBar(MakeBar()));
    EXPECT_EQ(stiff[4], 1); // The version
    EXPECT_EQ(bent[4], 2);
    const MeshData cube = MeshData::CreateCube();
    // The header, one level with one part, and nothing that has to do with bones
    EXPECT_EQ(stiff.size(), 104 + 4 + 8 + cube.PositionStream.size() * 16 + cube.Indices.size() * 4);
}

TEST_F(BoneMeshFileTests, FilesWithBrokenBonesAreRefused)
{
    MeshData mesh = PackBar(MakeBar());
    const auto file = SerializeMesh(mesh);
    for (const size_t cut : { size_t(1), size_t(20), file.size() / 3 })
    {
        Write("cut.mesh", std::string(file.begin(), file.end() - cut));
        EXPECT_FALSE(LoadMesh(File("cut.mesh")).IsValid());
    }
    // Written correctly, but nonsense
    mesh.Skin.Vertices[0].Bones.x = 7;
    const auto nonsense = SerializeMesh(mesh);
    Write("nonsense.mesh", std::string(nonsense.begin(), nonsense.end()));
    EXPECT_FALSE(LoadMesh(File("nonsense.mesh")).IsValid());
    EXPECT_EQ(Log.Count("does not fit together"), 1);
}
