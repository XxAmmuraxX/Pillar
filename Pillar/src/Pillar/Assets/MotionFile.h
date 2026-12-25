#pragma once

#include "Pillar/Core.h"
#include "Pillar/Motions/Motion.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace Pillar {

    // Reads and writes .motion files, which hold a Motion exactly as it is in memory. On any thread.
    struct PIL_API MotionFile
    {
        static std::vector<uint8_t> Serialize(const Motion& motion);
        // Both log what went wrong. Load gives null if the file is missing, damaged or written by a
        // newer version of the engine.
        static bool Save(const std::filesystem::path& file, const Motion& motion);
        static std::shared_ptr<const Motion> Load(const std::filesystem::path& file);
    };

}
