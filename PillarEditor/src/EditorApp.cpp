#include "Pillar.h"
#include "Pillar/EntryPoint.h"
#include "EditorLayer.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/CookedCache.h"
#include "Pillar/Utils/AssetManager.h"
#include <filesystem>

class PillarEditorApp : public Pillar::Application
{
public:
    PillarEditorApp()
    {
        GetImGuiLayer()->SetViewportsEnabled(true);

        // Disable ImGui event blocking so viewport can receive scroll events
        // The EditorLayer handles event routing properly based on viewport hover state
        GetImGuiLayer()->SetBlockEvents(false);

        OpenAssets();
        PushLayer(new PillarEditor::EditorLayer());
    }

private:
    static void OpenAssets()
    {
        using Pillar::AssetManager;
        // An installed editor works on the project it was started in, not on its own files.
        const auto own = (AssetManager::GetExecutableDirectory() / "assets").lexically_normal();
        const auto project = std::filesystem::current_path() / "assets";
        if (std::filesystem::u8path(AssetManager::GetAssetsDirectory()).lexically_normal() == own && std::filesystem::is_directory(project))
            AssetManager::SetAssetsDirectory(project.u8string());

        auto& registry = Pillar::AssetRegistry::Get();
        const auto folder = std::filesystem::u8path(AssetManager::GetAssetsDirectory());
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (!registry.IsOpen() && !registry.Open(folder))
            return;
        registry.AssignMissingIDs();
        // Converted copies of assets that were deleted since the last time.
        Pillar::PruneCooked(registry.GetCookedFolder(), [&](const Pillar::CookedKey& key) {
            return registry.GetType(key.Asset) != Pillar::AssetType::Unknown;
        });
    }
};

Pillar::Application* Pillar::CreateApplication()
{
    return new PillarEditorApp();
}
