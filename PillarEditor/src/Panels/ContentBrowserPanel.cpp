#include "ContentBrowserPanel.h"
#include "ConsolePanel.h"
#include <imgui.h>
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "SpriteSheetMetadata.h"
#include <algorithm>

#define NOMINMAX  // Prevent Windows.h from defining min/max macros
#include <windows.h>
#include <shellapi.h>

namespace PillarEditor {

    ContentBrowserPanel::ContentBrowserPanel()
        : EditorPanel("Content Browser")
    {
        m_BaseDirectory = Pillar::AssetRegistry::Get().GetRoot();
        m_CurrentDirectory = m_BaseDirectory;
    }

    void ContentBrowserPanel::OnImGuiRender()
    {
        ImGui::Begin("Content Browser");

        // Toolbar
        ImGui::BeginGroup();
        
        // Back button
        ImGui::BeginDisabled(m_CurrentDirectory == m_BaseDirectory);
        if (ImGui::Button("<- Back"))
        {
            m_CurrentDirectory = m_CurrentDirectory.parent_path();
        }
        ImGui::EndDisabled();

        ImGui::SameLine();

        // Forward/Up button
        if (ImGui::Button("^ Up"))
        {
            if (m_CurrentDirectory != m_BaseDirectory)
                m_CurrentDirectory = m_CurrentDirectory.parent_path();
        }

        ImGui::SameLine();

        // Refresh button (F5)
        if (ImGui::Button("Refresh") || (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_F5)))
        {
            RefreshDirectory();
        }

        ImGui::SameLine();

        // Create folder button
        if (ImGui::Button("+ New Folder"))
        {
            m_ShowCreateFolderDialog = true;
        }

        ImGui::SameLine();
        ImGui::Spacing();
        ImGui::SameLine();

        // Thumbnail size slider
        ImGui::SetNextItemWidth(120);
        ImGui::SliderFloat("##ThumbnailSize", &m_ThumbnailSize, 64.0f, 196.0f, "%.0f");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Thumbnail Size");

        ImGui::EndGroup();

        // Breadcrumb navigation
        DrawBreadcrumbs();

        ImGui::Separator();

        // Search bar
        DrawSearchBar();

        ImGui::Separator();
        ImGui::Spacing();

        // Asset grid
        DrawAssetGrid();

        // Shortcuts for the selected file
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::GetIO().WantTextInput && !m_SelectedPath.empty())
        {
            if (ImGui::IsKeyPressed(ImGuiKey_F2))
                RenameAsset(m_SelectedPath);
            if (ImGui::IsKeyPressed(ImGuiKey_Delete))
                DeleteAsset(m_SelectedPath);
        }
        DrawRenameDialog();
        DrawDeleteDialog();
        DrawImportSettingsDialog();

        // Create folder dialog
        if (m_ShowCreateFolderDialog)
        {
            ImGui::OpenPopup("Create Folder");
            m_ShowCreateFolderDialog = false;
        }

        if (ImGui::BeginPopupModal("Create Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("Enter folder name:");
            ImGui::SetKeyboardFocusHere();
            bool enterPressed = ImGui::InputText("##FolderName", m_NewFolderName, sizeof(m_NewFolderName), ImGuiInputTextFlags_EnterReturnsTrue);
            
            ImGui::Spacing();
            
            if (ImGui::Button("Create", ImVec2(120, 0)) || enterPressed)
            {
                CreateFolder();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(120, 0)))
            {
                ImGui::CloseCurrentPopup();
            }
            
            ImGui::EndPopup();
        }

        ImGui::End();
    }

    void ContentBrowserPanel::DrawBreadcrumbs()
    {
        // Build breadcrumb path
        std::vector<std::filesystem::path> pathSegments;
        std::filesystem::path tempPath = m_CurrentDirectory;
        
        while (tempPath != m_BaseDirectory && !tempPath.empty())
        {
            pathSegments.push_back(tempPath);
            tempPath = tempPath.parent_path();
        }
        pathSegments.push_back(m_BaseDirectory);
        
        std::reverse(pathSegments.begin(), pathSegments.end());

        // Draw clickable breadcrumbs
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Assets");
        
        for (size_t i = 1; i < pathSegments.size(); i++)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "/");
            ImGui::SameLine();
            
            std::string segmentName = pathSegments[i].filename().u8string();
            ImGui::PushID((int)i);
            
            if (ImGui::Button(segmentName.c_str()))
            {
                m_CurrentDirectory = pathSegments[i];
            }
            
            ImGui::PopID();
        }
    }

    void ContentBrowserPanel::DrawSearchBar()
    {
        ImGui::SetNextItemWidth(-1);
        bool searchChanged = ImGui::InputTextWithHint("##Search", "Search assets...", m_SearchBuffer, sizeof(m_SearchBuffer));
        
        if (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            m_SearchBuffer[0] = '\0';
        }
        
        // Ctrl+F to focus search
        if (ImGui::IsWindowFocused() && !ImGui::IsAnyItemActive() && 
            ImGui::IsKeyPressed(ImGuiKey_F) && ImGui::GetIO().KeyCtrl)
        {
            ImGui::SetKeyboardFocusHere(-1);
        }
    }

    void ContentBrowserPanel::DrawAssetGrid()
    {
        // Calculate grid layout
        float padding = 16.0f;
        float cellSize = m_ThumbnailSize + padding;

        float panelWidth = ImGui::GetContentRegionAvail().x;
        int columnCount = std::max(1, (int)(panelWidth / cellSize));

        ImGui::Columns(columnCount, nullptr, false);

        // Iterate directory contents
        if (!std::filesystem::exists(m_CurrentDirectory))
        {
            ImGui::TextDisabled("Directory not found");
            if (ImGui::Button("Create assets folder"))
            {
                std::filesystem::create_directories(m_BaseDirectory);
                m_CurrentDirectory = m_BaseDirectory;
            }
            ImGui::Columns(1);
            return;
        }

        // Collect and sort entries
        std::vector<std::filesystem::directory_entry> entries;
        try
        {
            for (auto& entry : std::filesystem::directory_iterator(m_CurrentDirectory))
            {
                std::string filename = entry.path().filename().u8string();
                
                // Skip hidden files, and the settings file beside each asset
                if (filename[0] == '.' || entry.path().extension() == ".meta")
                    continue;
                
                // Apply search filter
                if (m_SearchBuffer[0] != '\0' && !MatchesSearch(filename))
                    continue;
                
                entries.push_back(entry);
            }
        }
        catch (const std::exception& e)
        {
            ImGui::TextDisabled("Error reading directory");
        }

        // Sort: directories first, then alphabetically
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            if (a.is_directory() != b.is_directory())
                return a.is_directory();
            return a.path().filename() < b.path().filename();
        });

        // Draw items
        for (const auto& entry : entries)
        {
            DrawAssetItem(entry.path(), entry.is_directory());
        }

        ImGui::Columns(1);
    }

    void ContentBrowserPanel::DrawAssetItem(const std::filesystem::path& path, bool isDirectory)
    {
        std::string filenameString = path.filename().u8string();
        
        ImGui::PushID(filenameString.c_str());
        ImGui::BeginGroup();

        // Button with thumbnail/icon
        ImVec4 buttonColor = isDirectory ? 
            ImVec4(0.25f, 0.35f, 0.50f, 1.0f) :  // Blue for folders
            ImVec4(0.30f, 0.30f, 0.32f, 1.0f);   // Gray for files

        bool isSelected = (m_SelectedPath == path);
        if (isSelected)
        {
            buttonColor = ImVec4(0.2f, 0.5f, 0.8f, 1.0f);  // Highlight selected
        }

        ImGui::PushStyleColor(ImGuiCol_Button, buttonColor);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(buttonColor.x + 0.1f, buttonColor.y + 0.1f, buttonColor.z + 0.1f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(buttonColor.x + 0.15f, buttonColor.y + 0.15f, buttonColor.z + 0.15f, 1.0f));

        // Try to get thumbnail for images
        auto& registry = Pillar::AssetRegistry::Get();
        std::shared_ptr<Pillar::Texture2D> thumbnail;
        if (!isDirectory && Pillar::GetAssetTypeFromName(path) == Pillar::AssetType::Texture)
        {
            thumbnail = registry.GetTexture(registry.FindByPath(path));
        }

        // Draw button
        if (thumbnail)
        {
            // Draw image thumbnail (flip V coordinate for OpenGL)
            ImGui::ImageButton(filenameString.c_str(), (ImTextureID)thumbnail->GetImGuiTextureID(),
                              ImVec2(m_ThumbnailSize, m_ThumbnailSize),
                              ImVec2(0, 1), ImVec2(1, 0));
        }
        else
        {
            // Draw text icon
            const char* icon = GetFileIcon(path, isDirectory);
            ImGui::Button(icon, ImVec2(m_ThumbnailSize, m_ThumbnailSize));
        }

        ImGui::PopStyleColor(3);

        // Drag source for assets
        if (!isDirectory && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
        {
            std::string pathStr = path.u8string();
            ImGui::SetDragDropPayload("CONTENT_BROWSER_ITEM", pathStr.c_str(), pathStr.size() + 1);
            ImGui::Text("%s", filenameString.c_str());
            ImGui::EndDragDropSource();
        }

        // Click to select
        if (ImGui::IsItemClicked())
        {
            m_SelectedPath = path;
        }

        // Double-click handling
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            if (isDirectory)
            {
                m_CurrentDirectory = path;
                m_SelectedPath.clear();
            }
            else
            {
                if (m_OnOpen)
                    m_OnOpen(path);
            }
        }

        // Context menu
        DrawContextMenu(path, isDirectory);

        // Tooltip
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("%s", filenameString.c_str());
            
            if (!isDirectory)
            {
                try
                {
                    auto fileSize = std::filesystem::file_size(path);
                    if (fileSize < 1024)
                        ImGui::TextDisabled("%llu bytes", fileSize);
                    else if (fileSize < 1024 * 1024)
                        ImGui::TextDisabled("%.1f KB", fileSize / 1024.0f);
                    else
                        ImGui::TextDisabled("%.1f MB", fileSize / (1024.0f * 1024.0f));
                        
                    auto lastWrite = std::filesystem::last_write_time(path);
                    ImGui::TextDisabled("Modified: %s", "Recently");  // Simplified for now
                }
                catch (...) {}
            }
            
            ImGui::EndTooltip();
        }

        // Filename label
        ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + m_ThumbnailSize);
        ImGui::TextWrapped("%s", filenameString.c_str());
        ImGui::PopTextWrapPos();

        ImGui::EndGroup();
        ImGui::NextColumn();
        ImGui::PopID();
    }

    void ContentBrowserPanel::DrawContextMenu(const std::filesystem::path& path, bool isDirectory)
    {
        if (ImGui::BeginPopupContextItem())
        {
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", path.filename().u8string().c_str());
            ImGui::Separator();

            if (ImGui::MenuItem("Rename", "F2"))
            {
                RenameAsset(path);
            }

            if (ImGui::MenuItem("Delete", "Del"))
            {
                DeleteAsset(path);
            }

            const bool isPrefab = Pillar::GetAssetTypeFromName(path) == Pillar::AssetType::Prefab;
            if (!isDirectory && m_OnOpen && (isPrefab || IsModel(path)) && ImGui::MenuItem(isPrefab ? "Add to Scene" : "Import Model"))
                m_OnOpen(path);

            if (!isDirectory && Pillar::GetAssetTypeFromName(path) == Pillar::AssetType::Texture &&
                ImGui::MenuItem("Import Settings..."))
            {
                if (const auto meta = Pillar::LoadAssetMeta(path))
                {
                    m_DialogPath = path;
                    m_ImportSettings = meta->Texture;
                    m_ShowImportSettingsDialog = true;
                }
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Copy Path"))
            {
                ImGui::SetClipboardText(path.u8string().c_str());
                ConsolePanel::Log("Copied path to clipboard", LogLevel::Info);
            }

            if (ImGui::MenuItem("Show in Explorer"))
            {
                auto windowsPath = path;
                const std::wstring arguments = L"/select,\"" + windowsPath.make_preferred().native() + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", arguments.c_str(), nullptr, SW_SHOWNORMAL);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Refresh", "F5"))
            {
                RefreshDirectory();
            }

            ImGui::EndPopup();
        }
    }

    bool ContentBrowserPanel::MatchesSearch(const std::string& filename)
    {
        if (m_SearchBuffer[0] == '\0')
            return true;

        std::string lowerFilename = filename;
        std::string lowerSearch = m_SearchBuffer;
        
        std::transform(lowerFilename.begin(), lowerFilename.end(), lowerFilename.begin(), ::tolower);
        std::transform(lowerSearch.begin(), lowerSearch.end(), lowerSearch.begin(), ::tolower);
        
        return lowerFilename.find(lowerSearch) != std::string::npos;
    }

    void ContentBrowserPanel::CreateFolder()
    {
        if (m_NewFolderName[0] == '\0')
            return;

        std::filesystem::path newPath = m_CurrentDirectory / std::filesystem::u8path(m_NewFolderName);
        
        if (std::filesystem::exists(newPath))
        {
            ConsolePanel::Log("Folder already exists: " + std::string(m_NewFolderName), LogLevel::Warn);
            return;
        }

        try
        {
            std::filesystem::create_directory(newPath);
            ConsolePanel::Log("Created folder: " + std::string(m_NewFolderName), LogLevel::Info);
            
            // Reset dialog
            strcpy_s(m_NewFolderName, sizeof(m_NewFolderName), "New Folder");
        }
        catch (const std::exception& e)
        {
            ConsolePanel::Log("Failed to create folder: " + std::string(e.what()), LogLevel::Error);
        }
    }

    void ContentBrowserPanel::RenameAsset(const std::filesystem::path& path)
    {
        m_DialogPath = path;
        strncpy_s(m_NewName, path.filename().u8string().c_str(), _TRUNCATE);
        m_ShowRenameDialog = true;
    }

    void ContentBrowserPanel::DeleteAsset(const std::filesystem::path& path)
    {
        m_DialogPath = path;
        m_ShowDeleteDialog = true;
    }

    void ContentBrowserPanel::DrawRenameDialog()
    {
        if (m_ShowRenameDialog)
            ImGui::OpenPopup("Rename");
        m_ShowRenameDialog = false;
        if (!ImGui::BeginPopupModal("Rename", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;

        ImGui::TextUnformatted("New name:");
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(360.0f);
        bool confirmed = ImGui::InputText("##Name", m_NewName, sizeof(m_NewName), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::TextDisabled("Scenes and prefabs keep finding it under the new name.");
        ImGui::Spacing();
        confirmed |= ImGui::Button("Rename", ImVec2(120, 0));
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();

        const auto newPath = m_DialogPath.parent_path() / std::filesystem::u8path(m_NewName);
        if (confirmed && m_NewName[0] != '\0')
        {
            ImGui::CloseCurrentPopup();
            // A sprite sheet's grid is kept in a second file that is found by name.
            const auto oldGrid = SpriteSheetMetadata::GetMetadataPath(m_DialogPath.u8string());
            const auto newGrid = SpriteSheetMetadata::GetMetadataPath(newPath.u8string());
            if (newPath == m_DialogPath)
                ;
            else if (!Pillar::AssetRegistry::Get().Move(m_DialogPath, newPath))
                ConsolePanel::Log("Can't rename '" + m_DialogPath.filename().u8string() + "' to '" + m_NewName + "'. The log says why",
                                  LogLevel::Error);
            else
            {
                std::error_code error;
                if (std::filesystem::is_regular_file(std::filesystem::u8path(oldGrid), error))
                    Pillar::AssetRegistry::Get().Move(std::filesystem::u8path(oldGrid), std::filesystem::u8path(newGrid));
                ConsolePanel::Log("Renamed '" + m_DialogPath.filename().u8string() + "' to '" + m_NewName + "'", LogLevel::Info);
                m_SelectedPath = newPath;
            }
        }
        ImGui::EndPopup();
    }

    void ContentBrowserPanel::DrawDeleteDialog()
    {
        if (m_ShowDeleteDialog)
            ImGui::OpenPopup("Delete");
        m_ShowDeleteDialog = false;
        if (!ImGui::BeginPopupModal("Delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;

        const std::string name = m_DialogPath.filename().u8string();
        std::error_code error;
        const bool isDirectory = std::filesystem::is_directory(m_DialogPath, error);
        ImGui::Text(isDirectory ? "Move the folder '%s' and everything in it to the recycle bin?"
                                : "Move '%s' to the recycle bin?", name.c_str());
        ImGui::TextDisabled("Anything that uses it will show it as missing until you restore it.");
        ImGui::Spacing();
        if (ImGui::Button("Delete", ImVec2(120, 0)))
        {
            ImGui::CloseCurrentPopup();
            if (Pillar::AssetRegistry::Get().Recycle(m_DialogPath))
                ConsolePanel::Log("Moved '" + name + "' to the recycle bin", LogLevel::Info);
            else
                ConsolePanel::Log("Can't delete '" + name + "'. It may be open in another program", LogLevel::Error);
            m_SelectedPath.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void ContentBrowserPanel::DrawImportSettingsDialog()
    {
        if (m_ShowImportSettingsDialog)
            ImGui::OpenPopup("Import Settings");
        m_ShowImportSettingsDialog = false;
        if (!ImGui::BeginPopupModal("Import Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;

        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", m_DialogPath.filename().u8string().c_str());
        ImGui::Spacing();

        const auto choice = [](const char* label, auto& setting, auto value, const char* help) {
            if (ImGui::RadioButton(label, setting == value))
                setting = value;
            ImGui::SameLine(130.0f);
            ImGui::TextDisabled("%s", help);
        };
        ImGui::SeparatorText("How it is drawn");
        choice("Pixel art", m_ImportSettings.Style, Pillar::TextureStyle::PixelArt, "Hard pixels. For pixel art and sprite sheets");
        choice("Smooth", m_ImportSettings.Style, Pillar::TextureStyle::Smooth, "Blended pixels. For photos and 3D models");

        ImGui::SeparatorText("What it holds");
        choice("Color", m_ImportSettings.Usage, Pillar::TextureUsage::Color, "A picture you look at");
        choice("Data", m_ImportSettings.Usage, Pillar::TextureUsage::Data, "Numbers for a material, such as roughness");

        ImGui::SeparatorText("Size");
        ImGui::Checkbox("Compress", &m_ImportSettings.Compress);
        ImGui::SameLine(130.0f);
        ImGui::TextDisabled("Uses a quarter of the graphics memory. Smears pixel art");

        ImGui::Spacing();
        if (ImGui::Button("Apply", ImVec2(120, 0)))
        {
            ImGui::CloseCurrentPopup();
            auto meta = Pillar::LoadAssetMeta(m_DialogPath);
            if (meta)
                meta->Texture = m_ImportSettings;
            if (meta && Pillar::SaveAssetMeta(m_DialogPath, *meta))
                Pillar::AssetRegistry::Get().Reload(meta->ID);
            else
                ConsolePanel::Log("Can't save the import settings of '" + m_DialogPath.filename().u8string() + "'", LogLevel::Error);
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void ContentBrowserPanel::RefreshDirectory()
    {
        auto& registry = Pillar::AssetRegistry::Get();
        registry.Scan();
        registry.AssignMissingIDs();
        ConsolePanel::Log("Refreshed content browser", LogLevel::Info);
    }

    bool ContentBrowserPanel::IsModel(const std::filesystem::path& path)
    {
        const auto extension = Pillar::AssetFiles::FoldCase(path.extension().native());
        return extension == L".GLB" || extension == L".GLTF";
    }

    const char* ContentBrowserPanel::GetFileIcon(const std::filesystem::path& path, bool isDirectory)
    {
        if (isDirectory)
            return "Folder";
        switch (Pillar::GetAssetTypeFromName(path))
        {
        case Pillar::AssetType::Texture:   return "Image";
        case Pillar::AssetType::Audio:     return "Sound";
        case Pillar::AssetType::Animation: return "Animation";
        case Pillar::AssetType::Mesh:      return "Mesh";
        case Pillar::AssetType::Material:  return "Material";
        case Pillar::AssetType::Prefab:    return "Prefab";
        case Pillar::AssetType::Brain:     return "Brain";
        case Pillar::AssetType::Motion:    return "Motion";
        default: break;
        }
        const std::string name = path.filename().u8string();
        const auto contains = [&](const char* text) { return name.find(text) != std::string::npos; };
        return contains(".scene.") ? "Scene" : IsModel(path) ? "3D model" : contains(".template.") ? "Template" : "File";
    }

}
