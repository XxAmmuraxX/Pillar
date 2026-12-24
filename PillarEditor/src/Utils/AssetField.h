#pragma once

#include "Pillar/Assets/AssetID.h"

namespace PillarEditor {

    // A button that shows which asset something uses, across the width that is left. Drop a file
    // from the Content Browser on it, or click it to pick from every asset of that type.
    // Returns true when the user chose another asset or none.
    bool AssetField(const char* id, Pillar::AssetType type, Pillar::AssetID& asset);

}
