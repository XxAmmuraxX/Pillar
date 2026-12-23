#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/RenderFormat.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace Pillar {

    class CommandList;
    class DescriptorSet;
    class Material;
    class Mesh;

    // Where a scene is seen from. Works with any camera, perspective or orthographic.
    struct PIL_API SceneView
    {
        glm::mat4 View{ 1.0f };       // Rotation and position only.
        glm::mat4 Projection{ 1.0f }; // From Projection.h.

        SceneView() = default;
        SceneView(const glm::mat4& view, const glm::mat4& projection) : View(view), Projection(projection) {}

        bool IsPerspective() const { return Projection[3][3] == 0.0f; }
        glm::mat4 GetViewProjection() const { return Projection * View; }
        glm::vec3 GetPosition() const;
        // The way the camera looks.
        glm::vec3 GetForward() const { return -glm::vec3(View[0][2], View[1][2], View[2][2]); }
    };

    // One sun, and the light of the sky around everything. Colours are sRGB, like those of materials.
    struct SceneLight
    {
        glm::vec3 Direction{ -0.4f, -0.8f, -0.45f }; // The way the light travels. Any length.
        glm::vec3 Color{ 1.0f };
        float Intensity = 1.0f; // 1 shows a white surface facing the sun as nearly white.
        glm::vec3 AmbientColor{ 0.75f, 0.85f, 1.0f };
        float AmbientIntensity = 0.3f; // Keeps the sides that face away from the sun from being black.
    };

    // Draws meshes. They are collected first, then sorted and drawn in as few draw calls as
    // possible into an image of their own, because light can be brighter than a window can show and
    // an OpenGL window has too little depth precision. Composite then puts that image, with its
    // depth, into the pass that the rest of the scene is drawn in.
    //
    //   Renderer3D::BeginScene(view, light);
    //   Renderer3D::DrawMesh(mesh, 0, material, transform);
    //   Renderer3D::EndScene(commands, { width, height }); // Between render passes.
    //   commands.BeginRenderPass(pass);
    //   Renderer3D::Composite(commands);                   // Then 2D content, for example.
    //
    // SceneRenderer does all of this for a Scene.
    class PIL_API Renderer3D
    {
    public:
        // The top three rows of an object's matrix, as in WorldTransformComponent.
        using Transform = glm::mat3x4;
        static constexpr uint32_t NoObject = 0xffffffff;

        // For measuring what each step saves, and for finding out which one breaks something.
        struct Options
        {
            bool Culling = true;      // Skip meshes and sprites the camera can't see.
            bool Instancing = true;   // Draw equal meshes with equal materials in one draw call.
            bool DetailLevels = true; // Use simpler versions of meshes that are small on screen.
            float DetailError = 1.0f; // How many pixels a simpler version may be off.
            // Half the bytes per pixel when nothing is see-through. Smooth gradients, mostly blue
            // ones, can show faint steps.
            bool SmallTarget = false;
            float Resolution = 1.0f;  // Size of the image the meshes are drawn into, from 0.25 to 1.
        };
        static Options& GetOptions();

        struct Stats
        {
            uint32_t Meshes = 0; // Parts given to DrawMesh.
            uint32_t Culled = 0; // Of those, how many the camera can't see.
            uint32_t DrawCalls = 0;
        };
        // Of the last finished scene.
        static const Stats& GetStats();

        static void BeginScene(const SceneView& view, const SceneLight& light = {});
        // The mesh and the material must live until EndScene. The object number is what
        // DrawObjectNumbers writes.
        static void DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const Transform& transform,
                             uint32_t object = NoObject);
        static void DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const glm::mat4& transform,
                             uint32_t object = NoObject)
        {
            DrawMesh(mesh, subMesh, material, Transform(glm::transpose(transform)), object);
        }
        // Records a render pass that draws everything. The size is that of the final image.
        static void EndScene(CommandList& commands, Extent2D size);
        // Puts the finished scene into the current render pass. Its target needs depth. Returns
        // false if there was nothing to draw.
        static bool Composite(CommandList& commands);

        // Instead of EndScene: draws the number of the object at each pixel into the current render
        // pass, whose target must be R32UInt with Depth. For finding what the mouse points at.
        static void DrawObjectNumbers(CommandList& commands, Extent2D size);

    private:
        friend class Renderer;
        static void Shutdown();
        static const std::shared_ptr<const DescriptorSet>& GetTextures(Material& material);
    };

}
