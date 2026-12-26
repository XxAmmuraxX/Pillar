#include "VulkanShaderCompiler.h"
#include "Pillar/Renderer/ShaderSource.h"
#include "Pillar/Utils/Hash.h"
#include <shaderc/shaderc.hpp>

namespace Pillar::VK {

    std::string PrepareShader(const std::string& source)
    {
        constexpr const char* macros = R"(
#extension GL_EXT_nonuniform_qualifier : require
#define PIL_VULKAN 1
#define PIL_PUSH_CONSTANTS layout(push_constant, std140) uniform
#define PIL_UNIFORM_BUFFER(s,b) layout(std140, set=s, binding=b) uniform
#define PIL_STORAGE_BUFFER(s,b) layout(std430, set=s, binding=b) readonly buffer
#define PIL_TEXTURE(s,b) layout(set=s, binding=b) uniform
#define PIL_NONUNIFORM(i) nonuniformEXT(i)
#define PIL_RAY_SCENE(s,b) layout(set=s, binding=b) uniform accelerationStructureEXT
#define PIL_VERTEX_INDEX gl_VertexIndex
)";
        return ShaderSource::InjectPreamble(source, macros);
    }

    std::vector<uint32_t> CompileShader(const std::string& prepared, ShaderStage stage, std::string& error)
    {
        const struct { shaderc_shader_kind Kind; const char* Name; } kind =
            stage == ShaderStage::Vertex     ? decltype(kind){ shaderc_vertex_shader, "Pillar.vert" } :
            stage == ShaderStage::Control    ? decltype(kind){ shaderc_tess_control_shader, "Pillar.tesc" } :
            stage == ShaderStage::Compute    ? decltype(kind){ shaderc_compute_shader, "Pillar.comp" } :
            stage == ShaderStage::Evaluation ? decltype(kind){ shaderc_tess_evaluation_shader, "Pillar.tese" } :
                                               decltype(kind){ shaderc_fragment_shader, "Pillar.frag" };
        static const shaderc::Compiler compiler; // Its first use takes 100 ms, every later one about 1 ms.
        shaderc::CompileOptions options;
        options.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_3);
        const auto result = compiler.CompileGlslToSpv(prepared, kind.Kind, kind.Name, options);
        if (result.GetCompilationStatus() != shaderc_compilation_status_success)
        {
            error = result.GetErrorMessage();
            return {};
        }
        return { result.begin(), result.end() };
    }

    uint64_t ShaderKey(const std::string& prepared, ShaderStage stage)
    {
        return HashBytes(prepared.data(), prepared.size(), HashBytes(&stage, sizeof(stage)));
    }

}
