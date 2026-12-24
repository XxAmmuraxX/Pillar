#include "AssetTestFolder.h"
// ModelAssetsTests: a model file becomes assets and a prefab that belong together.
#include "GltfFile.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"

using namespace Pillar;

class ModelAssetsTests : public AssetTests::AssetFolderTest
{
protected:
    // A body with a wheel on each side. The wheels share one mesh.
    static ImportedModel MakeCar()
    {
        ImportedModel model;
        model.FileName = "my.car.glb";
        model.Images.push_back({ "Paint", ".png", {}, {} });
        const std::string png = AssetTests::MakePng(1, 1, { 255, 0, 0, 255 });
        model.Images[0].File.assign(png.begin(), png.end());
        model.Images[0].Settings.Style = TextureStyle::Smooth;
        ImportedMaterial paint;
        paint.Name = "Paint";
        paint.Data.Metallic = 0.25f;
        paint.BaseColorImage = 0;
        model.Materials.push_back(paint);
        model.Meshes.push_back({ "Body", MeshData::CreateCube(), { 0 } });
        model.Meshes.push_back({ "Wheel", MeshData::CreateSphere(), { -1 } });

        const auto addNode = [&](const char* name, const glm::vec3& position, int parent, int mesh) {
            ImportedNode node;
            node.Name = name;
            node.Transform.Position = position;
            node.Parent = parent;
            node.Mesh = mesh;
            model.Nodes.push_back(node);
        };
        addNode("Body", { 0, 1, 0 }, -1, 0);
        addNode("Left wheel", { -1, 0, 0 }, 0, 1);
        addNode("Right wheel", { 1, 0, 0 }, 0, 1);
        return model;
    }

    static Entity Find(Scene& scene, Entity root, const std::string& name)
    {
        for (const Entity entity : scene.GetEntityAndDescendants(root))
            if (entity.GetComponent<TagComponent>().Tag == name)
                return entity;
        return {};
    }
};

TEST_F(ModelAssetsTests, LightsAreInThePrefab)
{
    ASSERT_TRUE(AssetRegistry::Get().Open(Root));
    ImportedModel model = MakeCar();
    auto& headlight = model.Nodes[1].Lamp.emplace();
    headlight.Shape = LampShape::Spot;
    headlight.Color = { 0.25f, 0.5f, 1.0f };
    headlight.Intensity = 3.0f;
    headlight.Range = 12.0f;
    headlight.InnerAngle = 0.1f;
    headlight.OuterAngle = 0.2f;
    model.Nodes[2].Sun.emplace().Intensity = 0.75f;
    const WrittenModel written = WriteModel(model, File("models/car"));

    Scene scene;
    const Entity car = PrefabSerializer(&scene).DeserializeFromFile(written.PrefabFile.u8string());
    ASSERT_TRUE(car);
    const auto* lamp = Find(scene, car, "Left wheel").TryGetComponent<LampComponent>();
    ASSERT_TRUE(lamp);
    EXPECT_EQ(lamp->Shape, LampShape::Spot);
    EXPECT_EQ(lamp->Color, headlight.Color);
    EXPECT_FLOAT_EQ(lamp->Intensity, 3.0f);
    EXPECT_FLOAT_EQ(lamp->Range, 12.0f);
    EXPECT_FLOAT_EQ(lamp->InnerAngle, 0.1f);
    EXPECT_FLOAT_EQ(lamp->OuterAngle, 0.2f);
    const auto* sun = Find(scene, car, "Right wheel").TryGetComponent<DirectionalLightComponent>();
    ASSERT_TRUE(sun);
    EXPECT_FLOAT_EQ(sun->Intensity, 0.75f);
}

TEST_F(ModelAssetsTests, BecomesAPrefabWithItsAssets)
{
    auto& registry = AssetRegistry::Get();
    ASSERT_TRUE(registry.Open(Root));
    const WrittenModel written = WriteModel(MakeCar(), File("models/car"));
    ASSERT_TRUE(written.Prefab);
    EXPECT_EQ(written.Assets.size(), 4u);
    EXPECT_TRUE(written.Warnings.empty());
    EXPECT_EQ(registry.GetPath(written.Prefab), "models/car/my.car.prefab.json");
    EXPECT_EQ(registry.GetType(written.Prefab), AssetType::Prefab);

    Scene scene;
    const Entity car = PrefabSerializer(&scene).DeserializeFromFile(written.PrefabFile.u8string());
    ASSERT_TRUE(car);
    EXPECT_EQ(car.GetComponent<TagComponent>().Tag, "my.car");
    const Entity body = Find(scene, car, "Body"), left = Find(scene, car, "Left wheel"), right = Find(scene, car, "Right wheel");
    ASSERT_TRUE(body && left && right);
    EXPECT_EQ(body.GetParent(), car);
    EXPECT_EQ(left.GetParent(), body);
    EXPECT_EQ(scene.GetWorldPosition(left), glm::vec3(-1, 1, 0));
    EXPECT_EQ(scene.GetWorldPosition(right), glm::vec3(1, 1, 0));

    const auto& wheel = left.GetComponent<MeshRendererComponent>();
    EXPECT_EQ(wheel.MeshID, right.GetComponent<MeshRendererComponent>().MeshID);
    EXPECT_EQ(registry.GetPath(wheel.MeshID), "models/car/Wheel.mesh");
    EXPECT_EQ(wheel.GetMaterial(0), BuiltinAssets::DefaultMaterial);

    const AssetID paint = body.GetComponent<MeshRendererComponent>().GetMaterial(0);
    const auto material = LoadMaterial(File(registry.GetPath(paint)));
    ASSERT_TRUE(material);
    EXPECT_EQ(material->Metallic, 0.25f);
    EXPECT_EQ(registry.GetPath(material->BaseColorTexture), "models/car/Paint.png");
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_F(ModelAssetsTests, ImportingAgainKeepsIDsAndMaterialsChangedByHand)
{
    auto& registry = AssetRegistry::Get();
    ASSERT_TRUE(registry.Open(Root));
    ImportedModel car = MakeCar();
    const WrittenModel first = WriteModel(car, File("models/car"));
    const auto paint = File("models/car/Paint.material.json");
    MaterialData green = *LoadMaterial(paint);
    green.BaseColor = { 0, 1, 0, 1 };
    ASSERT_TRUE(SaveMaterial(paint, green));

    car.Meshes[1].Data = MeshData::CreatePlane();
    car.Nodes[1].Transform.Position = { -2, 0, 0 };
    const WrittenModel second = WriteModel(car, File("models/car"));
    EXPECT_EQ(second.Prefab, first.Prefab);
    EXPECT_EQ(second.Assets, first.Assets);
    EXPECT_EQ(second.Warnings.size(), 1u);
    EXPECT_EQ(LoadMaterial(paint)->BaseColor, glm::vec4(0, 1, 0, 1));

    Scene scene;
    const Entity root = PrefabSerializer(&scene).DeserializeFromFile(second.PrefabFile.u8string());
    EXPECT_EQ(scene.GetWorldPosition(Find(scene, root, "Left wheel")), glm::vec3(-2, 1, 0));
}

TEST_F(ModelAssetsTests, ASingleUnmovedObjectNeedsNoParent)
{
    ASSERT_TRUE(AssetRegistry::Get().Open(Root));
    ImportedModel model = MakeCar();
    model.FileName = "crate.gltf";
    model.Nodes.resize(1);
    model.Nodes[0].Transform.Position = {};
    Scene scene;
    const Entity crate = PrefabSerializer(&scene).DeserializeFromFile(WriteModel(model, File("crate")).PrefabFile.u8string());
    ASSERT_TRUE(crate);
    EXPECT_EQ(scene.GetEntityAndDescendants(crate).size(), 1u);
    EXPECT_EQ(crate.GetComponent<TagComponent>().Tag, "crate");
    EXPECT_TRUE(crate.HasComponent<MeshRendererComponent>());
}

// signpost.glb comes from Blender: a sign with the letter F that faces the front, a monkey on the
// left and a cone on the right. Its picture has a red edge on the left and a blue one on top.
TEST_F(ModelAssetsTests, AModelFromBlenderIsTheRightWayRound)
{
    std::string error;
    const auto model = ImportModel(std::filesystem::u8path(PILLAR_TEST_DATA "/signpost.glb"), error);
    ASSERT_TRUE(model) << error;
    EXPECT_TRUE(model->Warnings.empty());
    ASSERT_TRUE(AssetRegistry::Get().Open(Root));
    const WrittenModel written = WriteModel(*model, File("signpost"));

    Scene scene;
    const Entity sign = PrefabSerializer(&scene).DeserializeFromFile(written.PrefabFile.u8string());
    ASSERT_TRUE(sign);
    const auto at = [&](const char* name) { return scene.GetWorldPosition(Find(scene, sign, name)); };
    EXPECT_GT(at("Ball on top").y, at("Board").y);
    EXPECT_GT(at("Board").y, at("Base").y);
    EXPECT_LT(at("Monkey on the left").x, -0.5f);
    EXPECT_GT(at("Cone on the right").x, 0.5f);
    EXPECT_EQ(Find(scene, sign, "Board").GetParent().GetComponent<TagComponent>().Tag, "Post group");

    // The corner of the board at the top left shows the top left of the picture.
    const auto node = std::find_if(model->Nodes.begin(), model->Nodes.end(), [](const auto& n) { return n.Name == "Board"; });
    ASSERT_NE(node, model->Nodes.end());
    const MeshData& board = model->Meshes[node->Mesh].Data;
    const glm::mat4 world = scene.ComputeWorldTransform(Find(scene, sign, "Board"));
    for (const uint32_t index : board.Indices)
    {
        const MeshVertex vertex = board.Unpack(index);
        const glm::vec3 corner = world * glm::vec4(vertex.Position, 1.0f);
        const glm::vec3 normal = glm::normalize(glm::mat3(world) * vertex.Normal);
        EXPECT_NEAR(vertex.TexCoord.x, corner.x < 0.0f ? 0.0f : 1.0f, 0.001f);
        EXPECT_NEAR(vertex.TexCoord.y, corner.y < at("Board").y ? 0.0f : 1.0f, 0.001f);
        EXPECT_GT(normal.z, 0.99f); // Towards the viewer
    }
}
