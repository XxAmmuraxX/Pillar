#pragma once

#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Motions/Motion.h"
#include "Pillar/Renderer/Mesh.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Pillar {

    // The parts of a model, already in the engine's own terms. They refer to each other by their
    // place in the lists of ImportedModel, where -1 means none.

    struct ImportedMesh
    {
        std::string Name;
        MeshData Data;
        std::vector<int> Materials; // One per submesh.
    };

    struct ImportedImage
    {
        std::string Name;
        std::string Extension;     // ".png" or ".jpg"
        std::vector<uint8_t> File; // As it was in the model, still compressed.
        TextureImportSettings Settings;
    };

    struct ImportedMaterial
    {
        std::string Name;
        MaterialData Data; // Without its textures: those get their IDs when they are written.
        int BaseColorImage = -1;
        int MetallicRoughnessImage = -1;
        int NormalImage = -1;
        int EmissiveImage = -1;
    };

    // One animation of the file. Its bones are nodes of the model, found by name.
    struct ImportedMotion
    {
        std::string Name;
        std::shared_ptr<const Motion> Data;
    };

    // A node with a mirrored axis has a negative scale, which turns its triangles inside out.
    struct ImportedNode
    {
        std::string Name;
        TransformComponent Transform; // Relative to the parent.
        int Parent = -1;              // Always earlier in the list.
        int Mesh = -1;                // Several nodes can show the same mesh.
        std::optional<LampComponent> Lamp;
        std::optional<DirectionalLightComponent> Sun;
    };

    // Everything that a model file contains, still in memory.
    struct ImportedModel
    {
        std::string FileName; // "ship.glb"
        std::vector<ImportedMesh> Meshes;
        std::vector<ImportedImage> Images;
        std::vector<ImportedMaterial> Materials;
        std::vector<ImportedNode> Nodes; // Those that are bones or that a motion moves have names of their own.
        std::vector<ImportedMotion> Motions;
        std::vector<std::string> Warnings; // What the model has and Pillar doesn't, for the user.
    };

    // Reads a .gltf or .glb file (glTF 2.0) and prepares its meshes for drawing. Other files are
    // only read from the model's own folder and the folders in it.
    // Can take seconds on large models, and can run on any thread.
    // Returns nothing if the file can't be used, and then error says why.
    std::optional<ImportedModel> ImportModel(const std::filesystem::path& file, std::string& error);

}
