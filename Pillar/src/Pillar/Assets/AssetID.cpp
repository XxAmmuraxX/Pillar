#include "Pillar/Assets/AssetID.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Logger.h"
#include <random>

namespace Pillar {

    AssetID AssetID::Generate()
    {
        // Every bit comes from the system. A generator seeded with 32 bits would
        // repeat whole runs of IDs between machines, and these IDs are permanent.
        static std::random_device random;
        AssetID id;
        while (id.GetValue() < 0x10000) // Zero means none, and the engine's own assets use the small numbers.
            id = AssetID((static_cast<uint64_t>(random()) << 32) | random());
        return id;
    }

    std::string AssetID::ToString() const
    {
        return AssetFiles::ToHex(m_Value);
    }

    std::optional<AssetID> AssetID::Parse(std::string_view text)
    {
        const auto value = AssetFiles::ParseHex(text);
        return value ? std::optional<AssetID>(AssetID(*value)) : std::nullopt;
    }

    AssetID AssetID::ParseOrNone(std::string_view text)
    {
        const auto id = Parse(text);
        if (!id)
            PIL_CORE_WARN("'{}' is not an asset ID", text);
        return id.value_or(AssetID());
    }

}
