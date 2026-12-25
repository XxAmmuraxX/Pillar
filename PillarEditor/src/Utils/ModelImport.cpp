#include "ModelImport.h"
#include "../Panels/ConsolePanel.h"
#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/TextureCooker.h"

#include <imgui.h>

#include <chrono>
#include <utility>
#include <vector>

namespace PillarEditor {

    template <typename T>
    static bool IsDone(const std::future<T>& future)
    {
        return future.valid() && future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    void ModelImport::Start(const std::filesystem::path& model)
    {
        if (IsRunning())
            return;
        m_Name = model.filename().u8string();
        m_Reading = std::async(std::launch::async, [model] {
            Result result;
            result.Model = Pillar::ImportModel(model, result.Error);
            return result;
        });
        ConsolePanel::Log("Importing " + m_Name, LogLevel::Info);
    }

    std::optional<std::filesystem::path> ModelImport::Update()
    {
        if (!IsRunning())
            return std::nullopt;

        auto& registry = Pillar::AssetRegistry::Get();
        std::optional<std::filesystem::path> finished;
        if (IsDone(m_Reading))
        {
            const Result result = m_Reading.get();
            if (!result.Model)
            {
                ConsolePanel::Log("Can't import " + m_Name + ": " + result.Error, LogLevel::Error);
                m_Name.clear();
            }
            else
            {
                // Always the same folder, so importing a changed model again updates its files.
                const auto folder = registry.GetRoot() / "models" / std::filesystem::u8path(m_Name).stem();
                m_Written = Pillar::WriteModel(*result.Model, folder);
                for (const auto* warnings : { &result.Model->Warnings, &std::as_const(m_Written.Warnings) })
                    for (const std::string& warning : *warnings)
                        ConsolePanel::Log(m_Name + ": " + warning, LogLevel::Warn);

                // Compress the pictures now, or they would hold up the first frame that needs them.
                std::vector<std::filesystem::path> textures;
                for (const Pillar::AssetID id : m_Written.Assets)
                    if (registry.GetType(id) == Pillar::AssetType::Texture)
                        textures.push_back(registry.GetRoot() / std::filesystem::u8path(registry.GetPath(id)));
                ConsolePanel::Log("Imported " + m_Name + ": " + std::to_string(result.Model->Meshes.size()) + " meshes, " +
                                  std::to_string(result.Model->Materials.size()) + " materials, " +
                                  std::to_string(textures.size()) + " pictures, " + std::to_string(result.Model->Motions.size()) + " motions", LogLevel::Info);
                m_Cooking = std::async(std::launch::async, [textures, folder = registry.GetCookedFolder()] {
                    for (const auto& texture : textures)
                    {
                        const auto meta = Pillar::LoadAssetMeta(texture);
                        if (meta && Pillar::NeedsCooking(meta->Texture))
                            Pillar::LoadCookedTexture(texture, folder);
                    }
                });
            }
        }
        else if (IsDone(m_Cooking))
        {
            m_Cooking.get();
            for (const Pillar::AssetID id : m_Written.Assets)
                registry.Reload(id); // In case an earlier version of the model is in use.
            if (m_Written.Prefab)
                finished = m_Written.PrefabFile;
            else
                ConsolePanel::Log("Can't write the prefab of " + m_Name, LogLevel::Error);
            m_Written = {};
            m_Name.clear();
        }

        const char* title = "Importing";
        if (IsRunning() && !ImGui::IsPopupOpen(title))
            ImGui::OpenPopup(title);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
        {
            ImGui::TextUnformatted(m_Name.c_str());
            ImGui::ProgressBar(-static_cast<float>(ImGui::GetTime()), ImVec2(300, 0), m_Cooking.valid() ? "Preparing pictures" : "Reading");
            if (!IsRunning())
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return finished;
    }

}
