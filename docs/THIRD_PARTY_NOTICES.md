# Third-Party Notices

Pillar uses third-party software under the licenses published by their
respective authors. The SDK includes the upstream license texts under
`licenses/third-party/`:

| Dependency | Pinned version | License notice |
|---|---:|---|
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

The film curve of the renderer (`LikeFilm` in `EmbeddedShaders.h` and `GetFilm`
in `Renderer3D.cpp`) follows two published pieces of code: the tone mapping
curve by Allen Pestaluky (https://allenwp.com/blog/2025/05/29/allenwp-tonemapping-curve/),
and the colour matrices of the Godot Engine's version of AgX, a look by Troy
Sobotka as made by EaryChow for Blender. Both come under this licence:

> Copyright (c) 2025 Allen Pestaluky
>
> Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md).
> Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all
> copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
> SOFTWARE.

GoogleTest 1.18.0 is a build-time test dependency and is not included in the
SDK. Its upstream license is included in source-built SDK packages when tests
are enabled.
