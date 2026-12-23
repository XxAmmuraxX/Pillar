#pragma once

#include "Pillar/Assets/AssetID.h"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace Pillar {

    enum class TextureUsage : uint8_t
    {
        Color,
        Data,     // Numbers that are not colours, such as roughness.
        NormalMap // Directions, as x, y and z in red, green and blue.
    };
    enum class TextureStyle : uint8_t { PixelArt, Smooth };

    struct TextureImportSettings
    {
        TextureUsage Usage = TextureUsage::Color;
        // PixelArt keeps hard pixels when enlarged. Smooth blends them and keeps smaller copies,
        // so it is wrong for sprite sheets: neighbouring sprites would run into each other.
        TextureStyle Style = TextureStyle::PixelArt;
        // Off by default because block compression smears pixel art.
        bool Compress = false;
    };

    // The small file beside an asset, such as player.png.meta, that holds its
    // permanent ID and import settings.
    struct AssetMeta
    {
        static constexpr int FormatVersion = 1;

        AssetID ID;
        AssetType Type = AssetType::Unknown;
        TextureImportSettings Texture; // Saved for textures only.

        // The file as it was read. Saving starts from it, so fields and values
        // written by a newer version of the engine are kept.
        nlohmann::ordered_json Json = nlohmann::ordered_json::object();
    };

    std::filesystem::path GetMetaPath(const std::filesystem::path& asset);
    AssetType GetAssetTypeFromName(const std::filesystem::path& asset);

    // Both take the path of the asset, not of its .meta file, and log what went wrong.
    std::optional<AssetMeta> LoadAssetMeta(const std::filesystem::path& asset);
    bool SaveAssetMeta(const std::filesystem::path& asset, const AssetMeta& meta);

    // Everything in the .meta that can change how the asset is converted.
    std::string GetImportSettingsText(const AssetMeta& meta);

}
