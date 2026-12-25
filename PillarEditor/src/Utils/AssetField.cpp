#include "AssetField.h"
#include "../Panels/ConsolePanel.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Renderer/Texture.h"
#include <imgui.h>
#include <filesystem>

namespace PillarEditor {

    static const char* GetTypeName(Pillar::AssetType type)
    {
        switch (type)
        {
        case Pillar::AssetType::Texture:   return "image";
        case Pillar::AssetType::Audio:     return "sound";
        case Pillar::AssetType::Animation: return "animation";
        case Pillar::AssetType::Mesh:      return "mesh";
        case Pillar::AssetType::Material:  return "material";
        case Pillar::AssetType::Prefab:    return "prefab";
        case Pillar::AssetType::Brain:     return "brain";
        case Pillar::AssetType::Motion:    return "motion";
        default:                           return "asset";
        }
    }

    static std::string GetFileName(const std::string& path)
    {
        return path.substr(path.find_last_of("/\\") + 1);
    }

    static bool AcceptDrop(Pillar::AssetType type, Pillar::AssetID& asset)
    {
        bool changed = false;
        if (!ImGui::BeginDragDropTarget())
            return false;
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
        {
            auto& registry = Pillar::AssetRegistry::Get();
            const auto path = std::filesystem::u8path(static_cast<const char*>(payload->Data));
            const Pillar::AssetID dropped = registry.FindByPath(path);
            if (dropped && registry.GetType(dropped) == type)
            {
                changed = asset != dropped;
                asset = dropped;
            }
            else
                ConsolePanel::Log("'" + path.filename().u8string() + "' can't be used here. Drop an " +
                                  GetTypeName(type) + " file", LogLevel::Warn);
        }
        ImGui::EndDragDropTarget();
        return changed;
    }

    static bool DrawPicker(Pillar::AssetType type, Pillar::AssetID& asset)
    {
        static ImGuiTextFilter filter;
        auto& registry = Pillar::AssetRegistry::Get();
        bool changed = false;
        const auto choose = [&](Pillar::AssetID id) {
            changed = asset != id;
            asset = id;
            ImGui::CloseCurrentPopup();
        };

        if (ImGui::IsWindowAppearing())
        {
            filter.Clear();
            ImGui::SetKeyboardFocusHere();
        }
        filter.Draw("##Search", -1.0f);
        if (ImGui::Selectable("None", !asset))
            choose(Pillar::AssetID());
        ImGui::Separator();

        if (ImGui::BeginChild("Assets", ImVec2(380.0f, 320.0f)))
        {
            bool any = false;
            for (const Pillar::AssetID id : registry.List(type))
            {
                const std::string path = registry.GetPath(id);
                if (!filter.PassFilter(path.c_str()))
                    continue;
                any = true;

                ImGui::PushID(path.c_str());
                const float size = type == Pillar::AssetType::Texture ? 40.0f : ImGui::GetTextLineHeight();
                const ImVec2 start = ImGui::GetCursorPos();
                if (ImGui::Selectable("##Row", id == asset, 0, ImVec2(0.0f, size)))
                    choose(id);
                // Images are only loaded once their row is on screen.
                if (ImGui::IsItemVisible())
                {
                    ImGui::SetCursorPos(start);
                    if (type == Pillar::AssetType::Texture)
                    {
                        if (const auto& texture = registry.GetTexture(id))
                            ImGui::Image((ImTextureID)texture->GetImGuiTextureID(), ImVec2(size, size), ImVec2(0, 1), ImVec2(1, 0));
                        ImGui::SameLine();
                    }
                    ImGui::BeginGroup();
                    ImGui::TextUnformatted(type == Pillar::AssetType::Texture ? GetFileName(path).c_str() : path.c_str());
                    if (type == Pillar::AssetType::Texture)
                        ImGui::TextDisabled("%s", path.c_str());
                    ImGui::EndGroup();
                    ImGui::SetCursorPos(ImVec2(start.x, start.y + size + ImGui::GetStyle().ItemSpacing.y));
                    ImGui::Dummy(ImVec2(0.0f, 0.0f));
                }
                ImGui::PopID();
            }
            if (!any)
                ImGui::TextDisabled("No %s files found", GetTypeName(type));
        }
        ImGui::EndChild();
        return changed;
    }

    bool AssetField(const char* id, Pillar::AssetType type, Pillar::AssetID& asset)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        const std::string path = registry.GetPath(asset);
        std::string label = "None";
        if (asset)
            label = path.empty() ? asset.ToString() : GetFileName(path);
        const bool missing = asset && registry.GetType(asset) == Pillar::AssetType::Unknown;
        if (missing)
            label += " (missing)";

        ImGui::PushID(id);
        if (missing)
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.5f, 0.3f, 1.0f));
        if (ImGui::Button((label + "###Asset").c_str(), ImVec2(-1.0f, 0.0f)))
            ImGui::OpenPopup("Pick");
        if (missing)
            ImGui::PopStyleColor();
        bool changed = AcceptDrop(type, asset);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s%sClick to choose, or drop an %s file here", path.c_str(), path.empty() ? "" : "\n", GetTypeName(type));

        if (ImGui::BeginPopup("Pick"))
        {
            changed |= DrawPicker(type, asset);
            ImGui::EndPopup();
        }
        ImGui::PopID();
        return changed;
    }

}
