#pragma once

#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/Assets/ModelImporter.h"

#include <filesystem>
#include <future>
#include <optional>
#include <string>

namespace PillarEditor {

    // Imports one model at a time without freezing the editor: the slow parts run on another
    // thread while a small window says what is happening.
    class ModelImport
    {
    public:
        void Start(const std::filesystem::path& model);
        bool IsRunning() const { return !m_Name.empty(); }

        // Call once per frame, inside an ImGui frame. When an import is done, returns the prefab
        // file, once. Problems are written to the console.
        std::optional<std::filesystem::path> Update();

    private:
        struct Result
        {
            std::optional<Pillar::ImportedModel> Model;
            std::string Error;
        };

        std::string m_Name; // Of the model file. Empty if nothing is running.
        std::future<Result> m_Reading;
        std::future<void> m_Cooking;
        Pillar::WrittenModel m_Written;
    };

}
