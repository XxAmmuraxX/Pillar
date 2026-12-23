#pragma once

#include "Pillar/Assets/AssetID.h"
#include <nlohmann/json_fwd.hpp>
#include <vector>

namespace Pillar {

    // Every asset ID in a scene or prefab file, wherever it stands. For AssetRegistry::Preload:
    // with all files on their way at once, a scene opens several times faster.
    std::vector<AssetID> FindAssetIDs(const nlohmann::json& json);

}
