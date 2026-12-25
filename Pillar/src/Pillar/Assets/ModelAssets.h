#pragma once

#include "Pillar/Assets/AssetID.h"
#include "Pillar/Assets/ModelImporter.h"
#include <filesystem>
#include <string>
#include <vector>

namespace Pillar {

    struct WrittenModel
    {
        AssetID Prefab;
        std::filesystem::path PrefabFile;
        std::vector<AssetID> Assets;       // All that were written, without repeats
        std::vector<std::string> Warnings; // For the user, about files that were left as they are
    };

    // Writes everything a model becomes into one folder of the asset directory: meshes, images,
    // materials, motions, and a prefab with one object per node of the model. If there are motions, its
    // top object has an AnimatorComponent. Then updates the registry.
    // Importing the same model again keeps all IDs, see ImportFolder.
    // If the prefab can't be written, its ID is empty and the log says why.
    WrittenModel WriteModel(const ImportedModel& model, const std::filesystem::path& folder);

}
