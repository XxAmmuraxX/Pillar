// Runs during a Vulkan build: compiles every shader in EngineShaders.h to SPIR-V and writes the
// result as a source file of the engine.
// usage: PillarShaderCompiler <output.cpp>

#include "Pillar/Renderer/EngineShaders.h"
#include "Platform/Vulkan/VulkanShaderCompiler.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

int main(int argc, char** argv)
{
    using namespace Pillar;
    if (argc != 2)
        return std::fprintf(stderr, "usage: PillarShaderCompiler <output.cpp>\n"), 1;

    std::ostringstream arrays, table;
    for (const EngineShader& shader : EngineShaders)
    {
        const std::string prepared = VK::PrepareShader(shader.Source);
        std::string error;
        const auto code = VK::CompileShader(prepared, shader.Stage, error);
        if (code.empty())
            return std::fprintf(stderr, "Engine shader %s: error: %s\n", shader.Name, error.c_str()), 1;

        arrays << "    static const uint32_t " << shader.Name << "[] = {";
        for (size_t i = 0; i < code.size(); ++i)
            arrays << (i % 16 ? "," : i ? ",\n        " : "\n        ") << code[i] << 'u';
        arrays << "\n    };\n";
        table << "        { " << VK::ShaderKey(prepared, shader.Stage) << "ull, " << shader.Name << ", " << code.size() << " },\n";
    }

    std::ofstream file(argv[1], std::ios::binary);
    file << "// Written by CompileEngineShaders.cpp during the build.\n"
            "#include \"Platform/Vulkan/VulkanShaderCompiler.h\"\n\n"
            "namespace Pillar::VK {\n\n" << arrays.str() << "\n"
            "    static const PrecompiledShader Shaders[] = {\n" << table.str() << "    };\n\n"
            "    const PrecompiledShader* FindPrecompiledShader(uint64_t key)\n"
            "    {\n"
            "        for (const auto& shader : Shaders)\n"
            "            if (shader.Key == key)\n"
            "                return &shader;\n"
            "        return nullptr;\n"
            "    }\n\n}\n";
    file.close();
    if (!file)
        return std::fprintf(stderr, "Could not write %s\n", argv[1]), 1;
    return 0;
}
