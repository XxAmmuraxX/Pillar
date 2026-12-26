#pragma once

#include <string>
#include <string_view>

namespace Pillar::ShaderSource {

    // Engine and user GLSL is written once against these macros; each backend
    // defines them in a preamble that is injected right after #version:
    //
    //   PIL_PUSH_CONSTANTS Name { ... };             // CommandList::SetPushConstants data (std140, <= 128 bytes)
    //   PIL_UNIFORM_BUFFER(set, binding) Name { ... };  // UniformBuffer bound at (set, binding)
    //   PIL_STORAGE_BUFFER(set, binding) Name { vec4 u_List[]; }; // StorageBuffer, read only (std430)
    //   PIL_TEXTURE(set, binding) sampler2D u_Name;     // combined image sampler at (set, binding)
    //   PIL_RAY_SCENE(set, binding) u_Name;             // RayScene, only with Vulkan
    //   PIL_NONUNIFORM(index)                           // index into a sampler array that varies per draw/fragment
    //                                                // (OpenGL: per draw only; use constant indices to vary per fragment)
    //   PIL_VERTEX_INDEX                                // number of the vertex, or what the index buffer holds for it
    //
    // All stage inputs/outputs must also declare layout(location = N).
    // Set and binding must match PipelineSpecification::Layout. A sampled texture
    // array occupies one binding with one descriptor per element.

    // Inserts the preamble after the #version directive (or at the start if there is
    // none) and emits a #line directive so compiler diagnostics keep original line numbers.
    std::string InjectPreamble(std::string_view source, std::string_view preamble);

}
