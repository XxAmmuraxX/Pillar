#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Logger.h"

namespace Pillar {

    using Json = nlohmann::ordered_json;

    // Text that isn't in a list reads as the first entry.
    NLOHMANN_JSON_SERIALIZE_ENUM(AssetType, {
        { AssetType::Unknown, "unknown" },
        { AssetType::Texture, "texture" },
        { AssetType::Audio, "audio" },
        { AssetType::Animation, "animation" },
        { AssetType::Mesh, "mesh" },
        { AssetType::Material, "material" },
        { AssetType::Prefab, "prefab" },
        { AssetType::Brain, "brain" },
        { AssetType::Motion, "motion" },
    })
    NLOHMANN_JSON_SERIALIZE_ENUM(TextureUsage, {
        { TextureUsage::Color, "color" },
        { TextureUsage::Data, "data" },
        { TextureUsage::NormalMap, "normal" },
    })
    NLOHMANN_JSON_SERIALIZE_ENUM(TextureStyle, {
        { TextureStyle::PixelArt, "pixelArt" },
        { TextureStyle::Smooth, "smooth" },
    })

    template <typename T>
    static T ReadField(const Json& json, const char* key, T fallback)
    {
        const auto field = json.find(key);
        if (field == json.end())
            return fallback;
        try
        {
            return field->template get<T>();
        }
        catch (const Json::exception&)
        {
            return fallback;
        }
    }

    // Leaves the field alone unless its meaning changed, so a value this
    // version doesn't know isn't replaced by a default.
    template <typename T>
    static void WriteField(Json& json, const char* key, T value)
    {
        if (!json.contains(key) || ReadField(json, key, T{}) != value)
            json[key] = value;
    }

    static Json ToJson(const AssetMeta& meta)
    {
        Json json = meta.Json;
        // A newer version number stays, because the newer fields stay too.
        if (ReadField(json, "formatVersion", 0) < AssetMeta::FormatVersion)
            json["formatVersion"] = AssetMeta::FormatVersion;
        json["id"] = meta.ID;
        WriteField(json, "type", meta.Type);
        if (meta.Type == AssetType::Texture)
        {
            Json& texture = json["texture"];
            if (!texture.is_object())
                texture = Json::object();
            WriteField(texture, "usage", meta.Texture.Usage);
            WriteField(texture, "filter", meta.Texture.Style);
            WriteField(texture, "compress", meta.Texture.Compress);
        }
        return json;
    }

    std::filesystem::path GetMetaPath(const std::filesystem::path& asset)
    {
        std::filesystem::path meta = asset;
        meta += ".meta";
        return meta;
    }

    AssetType GetAssetTypeFromName(const std::filesystem::path& asset)
    {
        const std::wstring name = AssetFiles::FoldCase(asset.filename().native());
        const auto endsWith = [&](std::wstring_view ending) {
            return name.size() > ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0;
        };
        for (const wchar_t* ending : { L".PNG", L".JPG", L".JPEG", L".BMP", L".TGA" })
            if (endsWith(ending))
                return AssetType::Texture;
        if (endsWith(L".WAV"))
            return AssetType::Audio;
        if (endsWith(L".ANIM.JSON"))
            return AssetType::Animation;
        if (endsWith(L".MESH"))
            return AssetType::Mesh;
        if (endsWith(L".MATERIAL.JSON"))
            return AssetType::Material;
        if (endsWith(L".PREFAB.JSON"))
            return AssetType::Prefab;
        if (endsWith(L".BRAIN"))
            return AssetType::Brain;
        if (endsWith(L".MOTION"))
            return AssetType::Motion;
        return AssetType::Unknown;
    }

    std::optional<AssetMeta> LoadAssetMeta(const std::filesystem::path& asset)
    {
        const std::string name = AssetFiles::ToUtf8(GetMetaPath(asset));
        const auto text = AssetFiles::Read(GetMetaPath(asset));
        if (!text)
        {
            PIL_CORE_ERROR("Can't read '{}'", name);
            return std::nullopt;
        }

        AssetMeta meta;
        meta.Json = Json::parse(*text, nullptr, false);
        if (meta.Json.is_object())
            meta.ID = AssetID::Parse(ReadField(meta.Json, "id", std::string())).value_or(AssetID());
        if (!meta.ID)
        {
            PIL_CORE_ERROR("'{}' is damaged: it has no readable asset ID. Restore it from version control, or delete it to "
                           "give the asset a new ID", name);
            return std::nullopt;
        }

        meta.Type = ReadField(meta.Json, "type", GetAssetTypeFromName(asset));
        const Json texture = ReadField(meta.Json, "texture", Json::object());
        meta.Texture.Usage = ReadField(texture, "usage", meta.Texture.Usage);
        meta.Texture.Style = ReadField(texture, "filter", meta.Texture.Style);
        meta.Texture.Compress = ReadField(texture, "compress", meta.Texture.Compress);
        return meta;
    }

    bool SaveAssetMeta(const std::filesystem::path& asset, const AssetMeta& meta)
    {
        const std::string text = ToJson(meta).dump(2) + "\n";
        if (AssetFiles::WriteAtomic(GetMetaPath(asset), text.data(), text.size()))
            return true;
        PIL_CORE_ERROR("Can't write '{}'", AssetFiles::ToUtf8(GetMetaPath(asset)));
        return false;
    }

    std::string GetImportSettingsText(const AssetMeta& meta)
    {
        Json json = ToJson(meta);
        json.erase("formatVersion");
        json.erase("id");
        json.erase("importedFrom"); // Where the asset came from, see ImportFolder.h
        return json.dump();
    }

}
