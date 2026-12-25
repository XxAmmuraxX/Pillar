#pragma once

#include "Pillar/Core.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Pillar {

    // What kind of file an asset is. Only these kinds are given IDs automatically.
    enum class AssetType : uint8_t
    {
        Unknown,
        Texture,
        Audio,
        Animation,
        Mesh,
        Material,
        Prefab,
        Brain,
        Motion
    };

    // Permanent name of an asset, stored in the .meta file beside it. Zero means no asset.
    // It is its own type so that an entity UUID can't be passed by mistake.
    class PIL_API AssetID
    {
    public:
        constexpr AssetID() = default;
        constexpr explicit AssetID(uint64_t value) : m_Value(value) {}

        static AssetID Generate();

        // Files hold IDs as 16 hex digits. Many JSON readers turn numbers into
        // doubles, which only hold 53 of the 64 bits.
        std::string ToString() const;
        static std::optional<AssetID> Parse(std::string_view text);
        // Like Parse, but logs text that isn't an ID and returns no asset.
        static AssetID ParseOrNone(std::string_view text);

        constexpr uint64_t GetValue() const { return m_Value; }
        constexpr explicit operator bool() const { return m_Value != 0; }

        friend constexpr bool operator==(AssetID a, AssetID b) { return a.m_Value == b.m_Value; }
        friend constexpr bool operator!=(AssetID a, AssetID b) { return a.m_Value != b.m_Value; }

    private:
        uint64_t m_Value = 0;
    };

    // Assets that come with the engine and need no file. They can be used like any other.
    namespace BuiltinAssets
    {
        inline constexpr AssetID Cube{ 0x1001 };
        inline constexpr AssetID Sphere{ 0x1002 };
        inline constexpr AssetID Plane{ 0x1003 };
        inline constexpr AssetID Capsule{ 0x1004 }; // Twice as high as it is wide
        inline constexpr AssetID Cylinder{ 0x1005 };
        inline constexpr AssetID DefaultMaterial{ 0x1101 };
    }

    // These let json["texture"] = id and json["texture"].get<AssetID>() work.
    // A value that isn't an ID must not stop a whole scene from loading.
    template <typename Json>
    void to_json(Json& json, const AssetID& id)
    {
        json = id.ToString();
    }

    template <typename Json>
    void from_json(const Json& json, AssetID& id)
    {
        id = AssetID::ParseOrNone(json.is_string() ? json.template get<std::string>() : json.type_name());
    }

}

template <>
struct std::hash<Pillar::AssetID>
{
    size_t operator()(Pillar::AssetID id) const noexcept { return std::hash<uint64_t>{}(id.GetValue()); }
};
