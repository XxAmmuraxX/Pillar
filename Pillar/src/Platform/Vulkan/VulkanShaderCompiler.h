#pragma once

// Used by the engine and by CompileEngineShaders.cpp, which runs during the build.

#include "Pillar/Renderer/DescriptorSet.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Pillar::VK {

    // The text the compiler gets: the shader with the PIL_* macros of ShaderSource.h defined.
    std::string PrepareShader(const std::string& source);

    // Returns nothing and describes the error if the prepared shader does not compile.
    std::vector<uint32_t> CompileShader(const std::string& prepared, ShaderStage stage, std::string& error);

    // A shader that was compiled during the build.
    struct PrecompiledShader
    {
        uint64_t Key;
        const uint32_t* Code;
        size_t WordCount;
    };
    uint64_t ShaderKey(const std::string& prepared, ShaderStage stage);
    // Returns null for shaders that are not in EngineShaders.h. The build generates this function.
    const PrecompiledShader* FindPrecompiledShader(uint64_t key);

}
