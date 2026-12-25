#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ImportFolder.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/MotionFile.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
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

    // What the model does until the game says something else: stand and breathe, if a motion is called
    // "Idle", or play the first one. If there are steps for walking or running, the speed picks from them.
    static AnimatorComponent MakeAnimator(const ImportedModel& model, const std::vector<AssetID>& motions)
    {
        AnimatorComponent animator;
        animator.MotionID = motions[0];
        bool stands = false;
        for (size_t i = 0; i < motions.size(); ++i)
        {
            // "Armature|Walk" is a walk.
            std::string name = model.Motions[i].Name;
            name.erase(0, name.rfind('|') + 1);
            std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
            const float speed = model.Motions[i].Data->GetMoveSpeed();
            if (name == "idle" && !stands)
            {
                stands = true;
                animator.MotionID = motions[i];
                animator.BySpeed.insert(animator.BySpeed.begin(), { motions[i], 0.0f });
            }
            else if (speed > 0.0f && (name == "walk" || name == "jog" || name == "run" || name == "sprint"))
                animator.BySpeed.push_back({ motions[i], speed });
        }
        std::stable_sort(animator.BySpeed.begin(), animator.BySpeed.end(), [](const auto& a, const auto& b) { return a.MoveSpeed < b.MoveSpeed; });
        if (stands && animator.BySpeed.size() > 1)
            animator.MotionID = {};
        else
            animator.BySpeed.clear();
        return animator;
    }

    static std::string MakePrefab(const ImportedModel& model, const std::vector<AssetID>& meshes, const std::vector<AssetID>& materials,
                                  const std::vector<AssetID>& motions)
    {
        Scene scene;
        const std::string name = GetModelName(model.FileName);

        // One object that holds the whole model, so placing it doesn't disturb how its parts lie.
        // A model that is a single unmoved object doesn't need it.
        const auto isRoot = [](const ImportedNode& node) { return node.Parent < 0; };
        const auto root = std::find_if(model.Nodes.begin(), model.Nodes.end(), isRoot);
        const bool hasBones = !model.Motions.empty() || std::any_of(model.Meshes.begin(), model.Meshes.end(),
            [](const ImportedMesh& mesh) { return !mesh.Data.Skin.IsEmpty(); }); // Then the names of all nodes matter.
        const bool single = !hasBones && std::count_if(model.Nodes.begin(), model.Nodes.end(), isRoot) == 1 &&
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
        if (!motions.empty())
            Entity(whole).AddComponent<AnimatorComponent>(MakeAnimator(model, motions));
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
        std::vector<AssetID> motions;
        for (const ImportedMotion& motion : model.Motions)
            motions.push_back(files.Write(motion.Name, ".motion", MotionFile::Serialize(*motion.Data)));
        registry.Scan();

        WrittenModel written;
        written.Prefab = files.Write(GetModelName(model.FileName), ".prefab.json", toBytes(MakePrefab(model, assets.Meshes, materials, motions)));
        registry.Scan();
        if (written.Prefab)
            written.PrefabFile = registry.GetRoot() / std::filesystem::u8path(registry.GetPath(written.Prefab));
        for (const auto* list : { &assets.Meshes, &assets.Images, &std::as_const(materials), &std::as_const(motions) })
            for (const AssetID id : *list)
                if (id && std::find(written.Assets.begin(), written.Assets.end(), id) == written.Assets.end())
                    written.Assets.push_back(id);
        written.Warnings = files.GetWarnings();
        return written;
    }

}
