#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Logger.h"

#include <nlohmann/json.hpp>

namespace Pillar {

    using Json = nlohmann::ordered_json;

    static constexpr const char* ShadingNames[] = { "lit", "unlit" };
    static constexpr const char* SurfaceNames[] = { "solid", "cutout", "seeThrough" };

    template <int Size>
    static Json ToJson(const glm::vec<Size, float>& value)
    {
        Json json = Json::array();
        for (int i = 0; i < Size; ++i)
            json.push_back(value[i]);
        return json;
    }

    // A value of the wrong kind keeps the default, so one bad line doesn't lose a whole material.
    static void Read(const Json& json, const char* key, float& value)
    {
        const auto found = json.find(key);
        if (found != json.end() && found->is_number())
            value = found->get<float>();
    }

    static void Read(const Json& json, const char* key, bool& value)
    {
        const auto found = json.find(key);
        if (found != json.end() && found->is_boolean())
            value = found->get<bool>();
    }

    template <int Size>
    static void Read(const Json& json, const char* key, glm::vec<Size, float>& value)
    {
        const auto found = json.find(key);
        if (found == json.end() || !found->is_array() || found->size() != Size)
            return;
        for (int i = 0; i < Size; ++i)
            if ((*found)[i].is_number())
                value[i] = (*found)[i].get<float>();
    }

    template <typename Enum, size_t Count>
    static void Read(const Json& json, const char* key, Enum& value, const char* const (&names)[Count])
    {
        const auto found = json.find(key);
        for (size_t i = 0; i < Count; ++i)
            if (found != json.end() && *found == names[i])
                value = static_cast<Enum>(i);
    }

    static void WriteTexture(Json& json, const std::string& key, AssetID id)
    {
        json[key] = id;
        json[key + "Path"] = AssetRegistry::Get().GetPath(id);
    }

    static void ReadTexture(const Json& json, const std::string& key, AssetID& id)
    {
        const auto path = json.find(key + "Path");
        id = AssetRegistry::Get().Resolve(json.value(key, AssetID()), path != json.end() && path->is_string() ? path->get<std::string>() : "");
    }

    // Everything but the textures
    static void ReadSettings(const Json& json, MaterialData& material)
    {
        Read(json, "shading", material.Shading, ShadingNames);
        Read(json, "surface", material.Surface, SurfaceNames);
        Read(json, "twoSided", material.TwoSided);
        Read(json, "baseColor", material.BaseColor);
        Read(json, "metallic", material.Metallic);
        Read(json, "roughness", material.Roughness);
        Read(json, "occlusionStrength", material.OcclusionStrength);
        Read(json, "normalStrength", material.NormalStrength);
        Read(json, "detailScale", material.DetailScale);
        Read(json, "detailStrength", material.DetailStrength);
        Read(json, "emissive", material.Emissive);
        Read(json, "emissiveStrength", material.EmissiveStrength);
        Read(json, "givesLight", material.GivesLight);
        Read(json, "translucency", material.Translucency);
        Read(json, "translucencyColor", material.TranslucencyColor);
        Read(json, "translucencyDepth", material.TranslucencyDepth);
        Read(json, "thinness", material.Thinness);
        Read(json, "getsWet", material.GetsWet);
        Read(json, "alphaCutoff", material.AlphaCutoff);
        Read(json, "glassy", material.Glassy);
        Read(json, "solidDepth", material.SolidDepth);
        Read(json, "texCoordScale", material.TexCoordScale);
        Read(json, "texCoordOffset", material.TexCoordOffset);
    }

    std::string SerializeMaterial(const MaterialData& material)
    {
        Json json;
        json["formatVersion"] = 1;
        json["shading"] = ShadingNames[static_cast<int>(material.Shading)];
        json["surface"] = SurfaceNames[static_cast<int>(material.Surface)];
        json["twoSided"] = material.TwoSided;
        json["baseColor"] = ToJson(material.BaseColor);
        WriteTexture(json, "baseColorTexture", material.BaseColorTexture);
        json["metallic"] = material.Metallic;
        json["roughness"] = material.Roughness;
        WriteTexture(json, "metallicRoughnessTexture", material.MetallicRoughnessTexture);
        json["occlusionStrength"] = material.OcclusionStrength;
        WriteTexture(json, "normalTexture", material.NormalTexture);
        json["normalStrength"] = material.NormalStrength;
        WriteTexture(json, "detailNormalTexture", material.DetailNormalTexture);
        json["detailScale"] = material.DetailScale;
        json["detailStrength"] = material.DetailStrength;
        json["emissive"] = ToJson(material.Emissive);
        json["emissiveStrength"] = material.EmissiveStrength;
        WriteTexture(json, "emissiveTexture", material.EmissiveTexture);
        json["givesLight"] = material.GivesLight;
        json["translucency"] = material.Translucency;
        json["translucencyColor"] = ToJson(material.TranslucencyColor);
        json["translucencyDepth"] = material.TranslucencyDepth;
        json["thinness"] = material.Thinness;
        json["getsWet"] = material.GetsWet;
        json["alphaCutoff"] = material.AlphaCutoff;
        json["glassy"] = material.Glassy;
        json["solidDepth"] = material.SolidDepth;
        json["texCoordScale"] = ToJson(material.TexCoordScale);
        json["texCoordOffset"] = ToJson(material.TexCoordOffset);

        return json.dump(2) + "\n";
    }

    bool SaveMaterial(const std::filesystem::path& file, const MaterialData& material)
    {
        const std::string text = SerializeMaterial(material);
        if (AssetFiles::WriteAtomic(file, text.data(), text.size()))
            return true;
        PIL_CORE_ERROR("Can't write '{}'", AssetFiles::ToUtf8(file));
        return false;
    }

    std::optional<MaterialData> LoadMaterial(const std::filesystem::path& file)
    {
        const auto data = AssetFiles::Read(file);
        const Json json = data ? Json::parse(data->begin(), data->end(), nullptr, false) : Json();
        if (!json.is_object())
        {
            PIL_CORE_ERROR("'{}' is not a material file", AssetFiles::ToUtf8(file));
            return std::nullopt;
        }

        MaterialData material;
        ReadSettings(json, material);
        ReadTexture(json, "baseColorTexture", material.BaseColorTexture);
        ReadTexture(json, "metallicRoughnessTexture", material.MetallicRoughnessTexture);
        ReadTexture(json, "normalTexture", material.NormalTexture);
        ReadTexture(json, "detailNormalTexture", material.DetailNormalTexture);
        ReadTexture(json, "emissiveTexture", material.EmissiveTexture);
        return material;
    }

    void ReadMaterialSettings(const std::string& text, MaterialData& material)
    {
        const Json json = Json::parse(text, nullptr, false);
        if (json.is_object())
            ReadSettings(json, material);
    }

}
