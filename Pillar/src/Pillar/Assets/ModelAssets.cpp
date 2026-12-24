#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ImportFolder.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include <algorithm>
#include <utility>

namespace Pillar {

    static AssetID Get(const std::vector<AssetID>& ids, int index)
    {
        return index >= 0 && static_cast<size_t>(index) < ids.size() ? ids[index] : AssetID();
    }

    // The part of a file name before the first ending.
    static std::string GetModelName(const std::string& fileName)
    {
        return AssetFiles::ToUtf8(std::filesystem::u8path(fileName).stem());
    }

    static std::string MakePrefab(const ImportedModel& model, const std::vector<AssetID>& meshes, const std::vector<AssetID>& materials)
    {
        Scene scene;
        const std::string name = GetModelName(model.FileName);

        // One object that holds the whole model, so placing it doesn't disturb how its parts lie.
        // A model that is a single unmoved object doesn't need it.
        const auto isRoot = [](const ImportedNode& node) { return node.Parent < 0; };
        const auto root = std::find_if(model.Nodes.begin(), model.Nodes.end(), isRoot);
        const bool single = std::count_if(model.Nodes.begin(), model.Nodes.end(), isRoot) == 1 &&
                            root->Transform.GetTransform() == glm::mat4(1.0f);
        const Entity whole = single ? Entity() : scene.CreateEntity(name);

        std::vector<Entity> entities;
        for (const ImportedNode& node : model.Nodes)
        {
            Entity entity = scene.CreateEntity(single && node.Parent < 0 ? name : node.Name);
            entity.GetComponent<TransformComponent>() = node.Transform;
            entity.SetParent(node.Parent >= 0 ? entities[node.Parent] : whole, false);
            entities.push_back(entity);

            if (node.Lamp)
                entity.AddComponent<LampComponent>(*node.Lamp);
            if (node.Sun)
                entity.AddComponent<DirectionalLightComponent>(*node.Sun);

            const AssetID mesh = Get(meshes, node.Mesh);
            if (!mesh)
                continue;
            auto& renderer = entity.AddComponent<MeshRendererComponent>(mesh);
            for (const int material : model.Meshes[node.Mesh].Materials)
            {
                const AssetID id = Get(materials, material);
                renderer.MaterialIDs.push_back(id ? id : BuiltinAssets::DefaultMaterial);
            }
        }
        return PrefabSerializer(&scene).SerializeToString(single ? entities[root - model.Nodes.begin()] : whole);
    }

    WrittenModel WriteModel(const ImportedModel& model, const std::filesystem::path& folder)
    {
        auto& registry = AssetRegistry::Get();
        const auto toBytes = [](const std::string& text) { return std::vector<uint8_t>(text.begin(), text.end()); };

        ImportFolder files(folder, model.FileName);
        const ImportedAssets assets = WriteMeshesAndImages(model, files);
        registry.Scan(); // Materials also store the paths of their textures.

        std::vector<AssetID> materials;
        for (const ImportedMaterial& material : model.Materials)
        {
            MaterialData data = material.Data;
            data.BaseColorTexture = Get(assets.Images, material.BaseColorImage);
            data.MetallicRoughnessTexture = Get(assets.Images, material.MetallicRoughnessImage);
            data.NormalTexture = Get(assets.Images, material.NormalImage);
            data.EmissiveTexture = Get(assets.Images, material.EmissiveImage);
            materials.push_back(files.Write(material.Name, ".material.json", toBytes(SerializeMaterial(data))));
        }
        registry.Scan();

        WrittenModel written;
        written.Prefab = files.Write(GetModelName(model.FileName), ".prefab.json", toBytes(MakePrefab(model, assets.Meshes, materials)));
        registry.Scan();
        if (written.Prefab)
            written.PrefabFile = registry.GetRoot() / std::filesystem::u8path(registry.GetPath(written.Prefab));
        for (const auto* list : { &assets.Meshes, &assets.Images, &std::as_const(materials) })
            for (const AssetID id : *list)
                if (id && std::find(written.Assets.begin(), written.Assets.end(), id) == written.Assets.end())
                    written.Assets.push_back(id);
        written.Warnings = files.GetWarnings();
        return written;
    }

}
