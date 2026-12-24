#pragma once

#include "Pillar/Assets/AssetID.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

namespace Pillar {

    struct AssetMeta;

    // Names one cooked file: an asset converted into the form the engine loads.
    // Any change to the source, its settings or the converter gives a new hash.
    struct CookedKey
    {
        AssetID Asset;
        uint64_t Hash = 0;
    };

    // Raise converterVersion whenever the converter's output changes.
    CookedKey MakeCookedKey(const AssetMeta& meta, const std::vector<uint8_t>& source, uint32_t converterVersion);

    // Returns the stored bytes for the key. If there are none, or they are damaged,
    // calls cook and stores what it returns. No bytes from cook means it failed, and
    // nothing is stored.
    std::vector<uint8_t> GetOrCook(const std::filesystem::path& folder, const CookedKey& key,
                                   const std::function<std::vector<uint8_t>()>& cook);

    // Deletes the cooked files that keep returns false for, and what interrupted
    // writes left behind. Other files in the folder are not touched. Returns how
    // many files were deleted.
    size_t PruneCooked(const std::filesystem::path& folder, const std::function<bool(const CookedKey&)>& keep);

}
