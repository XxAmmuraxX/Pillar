# Third-Party Notices

Pillar uses third-party software under the licenses published by their
respective authors. The SDK includes the upstream license texts under
`licenses/third-party/`:

| Dependency | Pinned version | License notice |
|---|---:|---|
| Box2D | 2.4.2 | `box2d/LICENSE` |
| cgltf | 1.15 | `cgltf/LICENSE` |
| Dear ImGui | pinned docking snapshot | `imgui/LICENSE.txt` |
| EnTT | 3.13.2 | `entt/LICENSE` |
| GLAD2 | 2.0.8 | `glad/LICENSE` |
| GLFW | 3.4 | `glfw/LICENSE.md` |
| GLM | 1.0.1 | `glm/copying.txt` |
| ImGuizmo | pinned upstream commit | `imguizmo/LICENSE` |
| Jolt Physics | 5.7.0 | `jolt/LICENSE` |
| meshoptimizer | 1.3 | `meshoptimizer/LICENSE.md` |
| nlohmann/json | 3.12.0 | `nlohmann-json/LICENSE.MIT` |
| OpenAL-Soft | 1.24.3 | `openal-soft/COPYING`, `openal-soft/LICENSE-pffft` |
| spdlog | 1.15.3 | `spdlog/LICENSE` |
| stb_image | pinned upstream commit | `stb/LICENSE` |
| Vulkan Memory Allocator (Vulkan builds) | 3.3.0 | `vma/LICENSE.txt` |

OpenAL-Soft is distributed as a shared library. Preserve its license notices
when redistributing `OpenAL32.dll`; do not replace this runtime with a
statically linked OpenAL-Soft build without separately satisfying its license
requirements. Its corresponding upstream source snapshot is included under
`licenses/third-party/openal-soft/source/`.

Vulkan-enabled builds also compile SPIRV-Reflect and use the shaderc shared
library from the selected Vulkan SDK. A Pillar SDK built with Vulkan contains
that library and the import library of the Vulkan loader, so that games can be
built without a Vulkan SDK. These components are distributed under the Apache
License 2.0. See the Vulkan SDK for the accompanying third-party notices.

GoogleTest 1.18.0 is a build-time test dependency and is not included in the
SDK. Its upstream license is included in source-built SDK packages when tests
are enabled.
