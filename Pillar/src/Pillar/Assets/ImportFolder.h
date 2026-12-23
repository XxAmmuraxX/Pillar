#pragma once

#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Assets/ModelImporter.h"
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Pillar {

    // Writes the assets that a model becomes into one folder of the asset directory, each with its
    // .meta file. That file also remembers which part of which model the asset came from. So when
    // the model is imported again, each asset keeps its ID, its import settings and its file name,
    // even if someone has renamed it within the folder.
    // Files that didn't come from this model are never touched. Files that someone has changed
    // since the last import are left as they are, with a warning.
    // Call AssetRegistry::Scan() when everything is written.
    class ImportFolder
    {
    public:
        // modelFile is the name that identifies the model, such as "ship.glb".
        ImportFolder(const std::filesystem::path& folder, const std::string& modelFile);

        // name can hold any characters: the file gets one that Windows accepts and that is free.
        // Parts of a model with the same name must be written in the same order every time.
        // Returns the asset's ID, or no asset if it can't be written, which is logged.
        AssetID Write(const std::string& name, const std::string& extension, const std::vector<uint8_t>& content,
                      const TextureImportSettings& texture = {});

        // For the user, about files that were left as they are.
        const std::vector<std::string>& GetWarnings() const { return m_Warnings; }

    private:
        struct Asset
        {
            std::filesystem::path Path;
            AssetMeta Meta;
        };

        std::filesystem::path FindFreePath(const std::string& name, const std::string& extension) const;

        std::filesystem::path m_Folder;
        std::string m_ModelFile;
        std::map<std::string, Asset> m_Earlier; // From earlier imports, by the part of the model
        std::set<std::string> m_Written;        // Parts of the model that are done
        std::vector<std::string> m_Warnings;
    };

    // The IDs of a model's meshes and images, in the same order as in ImportedModel.
    struct ImportedAssets
    {
        std::vector<AssetID> Meshes;
        std::vector<AssetID> Images;
    };

    // Writes the .mesh and image files. Materials and prefabs need these IDs, so they come after.
    ImportedAssets WriteMeshesAndImages(const ImportedModel& model, ImportFolder& folder);

}
