// Skeletons and animations of glTF files.
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <filesystem>

#include "BendingBar.h"
#include "../Assets/AssetTestFolder.h"
#include "../Assets/GltfFile.h"
#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"

using namespace Pillar;
using namespace MotionTests;
using AssetTests::GltfFile;
using nlohmann::json;

class BoneImportTests : public AssetTests::AssetFolderTest
{
protected:
    std::string Error;

    std::optional<ImportedModel> Import(const GltfFile& file)
    {
        Write("model.glb", file.ToGlb());
        Error.clear();
        return ImportModel(File("model.glb"), Error);
    }

    ImportedModel ImportGood(const GltfFile& file)
    {
        auto model = Import(file);
        EXPECT_TRUE(model) << Error;
        return model ? std::move(*model) : ImportedModel();
    }

    // The nodes: 0 is Body, which holds the mesh and the bones. 1 is Lower and 2 is Upper.
    // The skin also knows node 3, which pulls at nothing.
    static GltfFile MakeFile()
    {
        const Bar bar = MakeBar();
        GltfFile file;
        std::vector<glm::vec3> positions, normals;
        std::vector<uint8_t> joints;
        std::vector<float> weights;
        for (size_t i = 0; i < bar.Vertices.size(); ++i)
        {
            positions.push_back(bar.Vertices[i].Position);
            normals.push_back(bar.Vertices[i].Normal);
            const float share = GetUpperShare(bar.Vertices[i].Position.y);
            for (const uint8_t joint : { 2, 1, 0, 0 }) // The skin lists its joints as unused, Lower, Upper.
                joints.push_back(joint);
            for (const float weight : { share, 1.0f - share, 0.0f, 0.0f })
                weights.push_back(weight);
        }
        const std::vector<uint16_t> indices(bar.Indices.begin(), bar.Indices.end());
        const json primitive{ { "attributes", { { "POSITION", file.AddVec3(positions) }, { "NORMAL", file.AddVec3(normals) },
            { "JOINTS_0", file.AddAccessor(joints, GltfFile::UnsignedByte, "VEC4", positions.size()) },
            { "WEIGHTS_0", file.AddAccessor(weights, GltfFile::Float, "VEC4", positions.size()) } } }, { "indices", file.AddIndices(indices) } };
        file.Add("meshes", { { "name", "Bar" }, { "primitives", json::array({ primitive }) } });
        file.Add("nodes", { { "name", "Body" }, { "mesh", 0 }, { "skin", 0 }, { "children", { 1 } } });
        file.Add("nodes", { { "name", "Lower" }, { "children", { 2, 3 } } });
        file.Add("nodes", { { "name", "Upper" }, { "translation", { 0, 1, 0 } } });
        file.Add("nodes", { { "name", "Unused" } });
        std::vector<float> matrices;
        for (const glm::mat4& matrix : { glm::mat4(3.0f), glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), { 0.0f, -1.0f, 0.0f }) })
            matrices.insert(matrices.end(), &matrix[0][0], &matrix[0][0] + 16);
        file.Add("skins", { { "joints", { 3, 1, 2 } }, { "inverseBindMatrices", file.AddAccessor(matrices, GltfFile::Float, "MAT4", 3) } });
        file.Json["scene"] = 0;
        file.Json["scenes"] = json::array({ { { "nodes", { 0 } } } });
        return file;
    }

    static void AddAnimation(GltfFile& file, const char* name, int node, const char* path, const std::vector<float>& times,
                             const std::vector<float>& values, const char* interpolation = "LINEAR")
    {
        const bool turns = std::string(path) == "rotation";
        const int input = file.AddAccessor(times, GltfFile::Float, "SCALAR", times.size());
        const int output = file.AddAccessor(values, GltfFile::Float, turns ? "VEC4" : "VEC3", values.size() / (turns ? 4 : 3));
        auto& animations = file.Json["animations"];
        json* animation = nullptr;
        for (json& one : animations)
            if (one["name"] == name)
                animation = &one;
        if (!animation)
        {
            animations.push_back({ { "name", name }, { "samplers", json::array() }, { "channels", json::array() } });
            animation = &animations.back();
        }
        const size_t sampler = (*animation)["samplers"].size();
        (*animation)["samplers"].push_back({ { "input", input }, { "output", output }, { "interpolation", interpolation } });
        (*animation)["channels"].push_back({ { "sampler", sampler }, { "target", { { "node", node }, { "path", path } } } });
    }

    static std::vector<float> Turns(const std::vector<float>& angles)
    {
        std::vector<float> values;
        for (const float angle : angles)
            values.insert(values.end(), { 0.0f, 0.0f, std::sin(angle * 0.5f), std::cos(angle * 0.5f) });
        return values;
    }

    static TransformComponent SampleOne(const ImportedMotion& motion, float time, int bone = 0)
    {
        std::vector<TransformComponent> pose(motion.Data->GetBones().size());
        motion.Data->Sample(time, pose.data());
        return pose[bone];
    }

    static bool HasWarning(const ImportedModel& model, const std::string& text)
    {
        return std::any_of(model.Warnings.begin(), model.Warnings.end(), [&](const std::string& warning) { return warning.find(text) != std::string::npos; });
    }
};

TEST_F(BoneImportTests, SkinsKeepTheBonesThatPull)
{
    const ImportedModel model = ImportGood(MakeFile());
    EXPECT_TRUE(model.Warnings.empty()) << json(model.Warnings).dump();
    ASSERT_EQ(model.Meshes.size(), 1u);
    const MeshData& mesh = model.Meshes[0].Data;
    ASSERT_EQ(mesh.Skin.Bones.size(), 2u); // Not the unused one
    const size_t upper = mesh.Skin.Bones[0] == "Upper" ? 0 : 1;
    EXPECT_EQ(mesh.Skin.Bones[upper], "Upper");
    EXPECT_EQ(mesh.Skin.Bones[1 - upper], "Lower");
    EXPECT_EQ(mesh.Skin.FromMesh[upper], glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.0f, 0.0f)));
    EXPECT_EQ(mesh.Skin.FromMesh[1 - upper], glm::mat4(1.0f));
    for (uint32_t i = 0; i < mesh.PositionStream.size(); ++i)
    {
        int share = 0;
        for (int k = 0; k < 4; ++k)
            share += mesh.Skin.Vertices[i].Bones[k] == upper ? mesh.Skin.Vertices[i].Weights[k] : 0;
        EXPECT_NEAR(share / 255.0f, GetUpperShare(mesh.Unpack(i).Position.y), 0.004f);
    }
    ASSERT_EQ(model.Nodes.size(), 4u);
    EXPECT_EQ(model.Nodes[2].Name, "Upper"); // Bones are nodes like all others.
    EXPECT_EQ(model.Nodes[2].Parent, 1);
}

TEST_F(BoneImportTests, OneMeshWithTwoSkeletonsBecomesTwo)
{
    GltfFile file = MakeFile();
    file.Add("nodes", { { "name", "Second" }, { "mesh", 0 }, { "skin", 1 }, { "children", { 5 } } });
    file.Add("nodes", { { "name", "Lower" }, { "children", { 6 } } }); // The same name again
    file.Add("nodes", { { "name", "Upper B" } });
    file.Add("skins", { { "joints", { 3, 5, 6 } } }); // Without matrices, the mesh is in the space of each bone.
    file.Json["scenes"][0]["nodes"] = { 0, 4 };
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Meshes.size(), 2u);
    EXPECT_NE(model.Nodes[0].Mesh, model.Nodes[4].Mesh);
    auto bones = model.Meshes[1].Data.Skin.Bones;
    std::sort(bones.begin(), bones.end());
    EXPECT_EQ(bones, (std::vector<std::string>{ "Lower 2", "Upper B" }));
    EXPECT_EQ(model.Nodes[1].Name, "Lower");
    EXPECT_EQ(model.Nodes[5].Name, "Lower 2");
}

TEST_F(BoneImportTests, EightWeightsBecomeTheStrongestFour)
{
    GltfFile file = MakeFile();
    json& attributes = file.Json["meshes"][0]["primitives"][0]["attributes"];
    const size_t count = MakeBar().Vertices.size();
    std::vector<uint16_t> joints(count * 4, 0);
    std::vector<uint8_t> weights(count * 4, 0);
    for (size_t i = 0; i < count; ++i)
        weights[i * 4] = 255; // As strong as all others together
    attributes["JOINTS_1"] = file.AddAccessor(joints, GltfFile::UnsignedShort, "VEC4", count);
    attributes["WEIGHTS_1"] = file.AddAccessor(weights, GltfFile::UnsignedByte, "VEC4", count, true);
    const ImportedModel model = ImportGood(file);
    EXPECT_TRUE(HasWarning(model, "at most four bones"));
    const MeshSkin& skin = model.Meshes[0].Data.Skin;
    ASSERT_EQ(skin.Bones.size(), 3u);
    const auto unused = std::find(skin.Bones.begin(), skin.Bones.end(), "Unused") - skin.Bones.begin();
    for (const BoneWeights& vertex : skin.Vertices)
        EXPECT_NEAR(vertex.Weights[0] + (vertex.Bones[1] == unused ? vertex.Weights[1] : 0), 128, 128); // Valid at all
    EXPECT_EQ(skin.Vertices[0].Bones[0] == unused || skin.Vertices[0].Bones[1] == unused, true);
}

TEST_F(BoneImportTests, EvenKeysBecomeFramesExactly)
{
    GltfFile file = MakeFile();
    std::vector<float> times, angles;
    for (int i = 0; i <= 24; ++i)
    {
        times.push_back(2.0f + i / 24.0f); // Files often begin later than 0.
        angles.push_back(0.05f * i * i * 0.1f);
    }
    AddAnimation(file, "Bend", 2, "rotation", times, Turns(angles));
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Motions.size(), 1u);
    const ImportedMotion& motion = model.Motions[0];
    EXPECT_EQ(motion.Name, "Bend");
    EXPECT_FLOAT_EQ(motion.Data->GetDuration(), 1.0f);
    EXPECT_NEAR(motion.Data->GetFramesPerSecond(), 48.0f, 0.01f); // Each key and one more in between
    ASSERT_EQ(motion.Data->GetBones().size(), 1u);
    EXPECT_EQ(motion.Data->GetBones()[0].Name, "Upper");
    for (int i = 0; i <= 24; ++i)
        EXPECT_NEAR(SampleOne(motion, i / 24.0f).GetRotationZ(), angles[i], 3e-4f) << i;
    EXPECT_NEAR(SampleOne(motion, 10.25f / 24.0f).GetRotationZ(), glm::mix(angles[10], angles[11], 0.25f), 3e-4f);
}

TEST_F(BoneImportTests, KeysFarApartAreFollowedInBetween)
{
    GltfFile file = MakeFile();
    AddAnimation(file, "All", 2, "rotation", { 0.0f, 1.0f }, Turns({ 0.0f, 3.0f }));
    AddAnimation(file, "All", 2, "scale", { 0.0f, 0.5f, 1.0f }, { 1, 1, 1, 2, 2, 2, 5, 5, 5 }, "STEP");
    // In, value and out for each key
    AddAnimation(file, "All", 1, "translation", { 0.0f, 1.0f }, { 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 1, 2, 0, 0, 0, 0 }, "CUBICSPLINE");
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Motions.size(), 1u);
    const ImportedMotion& motion = model.Motions[0];
    EXPECT_GE(motion.Data->GetFramesPerSecond(), 30.0f);
    ASSERT_EQ(motion.Data->GetBones().size(), 2u);
    EXPECT_EQ(motion.Data->GetBones()[0].Name, "Lower"); // Parents first
    for (float time = 0.0f; time <= 1.0f; time += 0.0625f)
    {
        EXPECT_NEAR(SampleOne(motion, time, 1).GetRotationZ(), 3.0f * time, 1e-3f) << time;
        const float t = time, x = 3.0f * (t * t * t - 2.0f * t * t + t) + (3.0f * t * t - 2.0f * t * t * t), y = 2.0f * (3.0f * t * t - 2.0f * t * t * t);
        EXPECT_NEAR(SampleOne(motion, time, 0).Position.x, x, 3e-3f) << time;
        EXPECT_NEAR(SampleOne(motion, time, 0).Position.y, y, 3e-3f) << time;
    }
    EXPECT_NEAR(SampleOne(motion, 0.45f, 1).Scale.x, 1.0f, 1e-3f);
    EXPECT_NEAR(SampleOne(motion, 0.5f, 1).Scale.x, 2.0f, 1e-3f);
    EXPECT_NEAR(SampleOne(motion, 0.95f, 1).Scale.x, 2.0f, 1e-3f);
    EXPECT_NEAR(SampleOne(motion, 1.0f, 1).Scale.x, 5.0f, 1e-3f);
}

TEST_F(BoneImportTests, OnlyWhatTheMotionChangesIsKept)
{
    GltfFile file = MakeFile();
    AddAnimation(file, "Still", 2, "translation", { 0.0f, 0.5f, 1.0f }, { 0, 1, 0, 0, 1, 0, 0, 1, 0 }); // Where it is anyway
    AddAnimation(file, "Still", 2, "rotation", { 0.0f, 1.0f }, Turns({ 0.5f, 0.5f }));
    AddAnimation(file, "Moved", 2, "translation", { 0.0f, 1.0f }, { 0, 2, 0, 0, 2, 0 });
    AddAnimation(file, "Shapes", 2, "weights", { 0.0f }, { 0, 0, 0 });
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Motions.size(), 2u);
    EXPECT_FALSE(model.Motions[0].Data->GetBones()[0].HasPosition);
    EXPECT_TRUE(model.Motions[0].Data->GetBones()[0].HasRotation);
    EXPECT_FLOAT_EQ(model.Motions[0].Data->GetDuration(), 1.0f);
    EXPECT_TRUE(model.Motions[1].Data->GetBones()[0].HasPosition);
    EXPECT_TRUE(HasWarning(model, "Shape keys (morph targets) are not supported and are left out: 'Shapes'"));
    EXPECT_TRUE(HasWarning(model, "Animations that move no nodes are left out: 'Shapes'"));
}

TEST_F(BoneImportTests, DamagedFilesAreRefused)
{
    const auto isRefused = [&](const std::function<void(GltfFile&)>& change) {
        GltfFile file = MakeFile();
        AddAnimation(file, "Bend", 2, "rotation", { 0.0f, 1.0f }, Turns({ 0.0f, 1.0f }));
        change(file);
        return !Import(file) && !Error.empty();
    };
    EXPECT_FALSE(isRefused([](GltfFile&) {}));
    EXPECT_TRUE(isRefused([](GltfFile& file) { AddAnimation(file, "Bend", 2, "translation", { 0.0f, 1.0f }, { 0, 0, 0 }); }));
    EXPECT_TRUE(isRefused([](GltfFile& file) { AddAnimation(file, "Bend", 2, "translation", { 1.0f, 0.0f }, { 0, 0, 0, 1, 1, 1 }); }));
    EXPECT_TRUE(isRefused([](GltfFile& file) { AddAnimation(file, "Bend", 2, "translation", { 0.0f, NAN }, { 0, 0, 0, 1, 1, 1 }); }));
    EXPECT_TRUE(isRefused([](GltfFile& file) { AddAnimation(file, "Bend", 2, "scale", { 0.0f, 1.0f }, { 0, INFINITY, 0, 1, 1, 1 }); }));
    EXPECT_TRUE(isRefused([](GltfFile& file) { file.Json["skins"][0]["joints"] = { 1 }; }));           // Vertices follow the third.
    EXPECT_TRUE(isRefused([](GltfFile& file) { file.Json["accessors"].back()["count"] = 100000; }));
    EXPECT_TRUE(isRefused([](GltfFile& file) { file.Json["meshes"][0]["primitives"][0]["attributes"].erase("WEIGHTS_0"); }));
}

TEST_F(BoneImportTests, AFileThatClaimsToGoOnForYearsStaysSmall)
{
    GltfFile file = MakeFile();
    AddAnimation(file, "Long", 2, "translation", { 0.0f, 0.01f, 1.0e9f }, { 0, 0, 0, 1, 1, 1, 2, 2, 2 });
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Motions.size(), 1u);
    EXPECT_LE(model.Motions[0].Data->GetFrameCount(), 65536u);
    EXPECT_NEAR(model.Motions[0].Data->GetDuration(), 1.0e9f, 1.0e6f);
}

TEST_F(BoneImportTests, TheSpeedOfStepsIsMeasured)
{
    // Two feet that take turns: one goes back along the ground at 1.5 metres per second while the other one
    // comes forward through the air.
    GltfFile file;
    file.Add("nodes", { { "name", "Hips" }, { "translation", { 0, 1, 0 } }, { "children", { 1, 2 } } });
    file.Add("nodes", { { "name", "Left" } });
    file.Add("nodes", { { "name", "Right" } });
    file.Json["scene"] = 0;
    file.Json["scenes"] = json::array({ { { "nodes", { 0 } } } });
    std::vector<float> times, places[2], ahead;
    for (int i = 0; i <= 30; ++i)
    {
        times.push_back(i / 30.0f);
        for (int side = 0; side < 2; ++side)
        {
            const float p = std::fmod(i / 30.0f + 0.5f * side, 1.0f);
            const float z = p < 0.5f ? 1.5f * (p - 0.25f) : 1.5f * (0.75f - p), y = p < 0.5f ? -1.0f : -1.0f + 0.2f * std::sin((p - 0.5f) * glm::two_pi<float>());
            places[side].insert(places[side].end(), { 0.0f, y, z });
        }
        ahead.insert(ahead.end(), { 0.0f, 1.0f, -1.5f * i / 30.0f });
    }
    AddAnimation(file, "OnTheSpot", 1, "translation", times, places[0]);
    AddAnimation(file, "OnTheSpot", 2, "translation", times, places[1]);
    AddAnimation(file, "Ahead", 0, "translation", times, ahead);
    AddAnimation(file, "Ahead", 1, "translation", times, places[0]);
    AddAnimation(file, "Ahead", 2, "translation", times, places[1]);
    AddAnimation(file, "Nod", 0, "rotation", { 0.0f, 0.5f, 1.0f }, Turns({ 0.0f, 0.01f, 0.0f }));
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Motions.size(), 3u);
    EXPECT_NEAR(model.Motions[0].Data->GetMoveSpeed(), 1.5f, 0.02f);
    EXPECT_NEAR(model.Motions[1].Data->GetMoveSpeed(), 1.5f, 0.02f);
    EXPECT_EQ(model.Motions[2].Data->GetMoveSpeed(), 0.0f);
}

TEST_F(BoneImportTests, AModelBecomesMotionsAndAnAnimator)
{
    ASSERT_TRUE(Registry.Open(Root));
    GltfFile file = MakeFile();
    AddAnimation(file, "Bend", 2, "rotation", { 0.0f, 1.0f }, Turns({ 0.0f, 1.0f }));
    AddAnimation(file, "Idle", 2, "rotation", { 0.0f, 1.0f }, Turns({ 0.0f, 0.1f }));
    const WrittenModel written = WriteModel(ImportGood(file), File("models/bar"));
    ASSERT_TRUE(written.Prefab);
    const AssetID bend = Registry.FindByPath("models/bar/Bend.motion"), idle = Registry.FindByPath("models/bar/Idle.motion");
    ASSERT_TRUE(bend && idle);
    EXPECT_EQ(Registry.GetType(bend), AssetType::Motion);
    ASSERT_TRUE(Registry.GetMotion(bend));
    EXPECT_EQ(Registry.GetMotion(bend), Registry.GetMotion(bend)); // Loaded once
    EXPECT_FLOAT_EQ(Registry.GetMotion(bend)->GetDuration(), 1.0f);
    EXPECT_EQ(std::count(written.Assets.begin(), written.Assets.end(), bend), 1);

    Scene scene;
    const Entity top = PrefabSerializer(&scene).DeserializeFromFile(written.PrefabFile.u8string());
    ASSERT_TRUE(top && top.HasComponent<AnimatorComponent>());
    EXPECT_EQ(top.GetComponent<AnimatorComponent>().MotionID, idle);
    EXPECT_TRUE(scene.FindEntityByName("Body")); // The top object has a name of its own.

    // The IDs stay when the model is imported again, and a motion that changed is read again. Some
    // compilers only see whole seconds in the times of files, so the first import was a while ago.
    std::filesystem::last_write_time(File("models/bar/Bend.motion"), std::filesystem::last_write_time(File("models/bar/Bend.motion")) - std::chrono::seconds(3));
    ASSERT_TRUE(Registry.Scan());
    ASSERT_TRUE(Registry.GetMotion(bend));
    GltfFile longer = MakeFile();
    AddAnimation(longer, "Bend", 2, "rotation", { 0.0f, 2.0f }, Turns({ 0.0f, 1.0f }));
    AddAnimation(longer, "Idle", 2, "rotation", { 0.0f, 1.0f }, Turns({ 0.0f, 0.1f }));
    WriteModel(ImportGood(longer), File("models/bar"));
    EXPECT_EQ(Registry.FindByPath("models/bar/Bend.motion"), bend);
    EXPECT_FLOAT_EQ(Registry.GetMotion(bend)->GetDuration(), 2.0f);
}
