#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/Material.h"

#include <filesystem>
#include <optional>
#include <string>

namespace Pillar {

    // The text of a .material.json file.
    PIL_API std::string SerializeMaterial(const MaterialData& material);

    // .material.json files. Values equal to the defaults are written too, so that a file is a
    // complete list of what can be changed. Both functions log what went wrong.
    PIL_API bool SaveMaterial(const std::filesystem::path& file, const MaterialData& material);
    PIL_API std::optional<MaterialData> LoadMaterial(const std::filesystem::path& file);

}
