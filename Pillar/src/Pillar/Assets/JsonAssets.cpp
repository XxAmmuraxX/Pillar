#include "Pillar/Assets/JsonAssets.h"
#include <nlohmann/json.hpp>

namespace Pillar {

    static void Collect(const nlohmann::json& json, std::vector<AssetID>& ids)
    {
        if (json.is_string())
        {
            if (const auto id = AssetID::Parse(json.get_ref<const std::string&>()); id && *id)
                ids.push_back(*id);
        }
        else if (json.is_structured())
        {
            for (const auto& child : json)
                Collect(child, ids);
        }
    }

    std::vector<AssetID> FindAssetIDs(const nlohmann::json& json)
    {
        std::vector<AssetID> ids;
        Collect(json, ids);
        return ids;
    }

}
