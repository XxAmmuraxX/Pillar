#pragma once

#include "Pillar/Core.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace Pillar {

    class CommandList;
    class Mesh;
    class StorageBuffer;

    // All things that shaders can send rays into. A ray says whether anything lies between two places, exactly and without
    // any picture of it. For that, the graphics card sorts all triangles into boxes inside boxes, and most of them never
    // have to be looked at. Only some graphics cards can do this, and only with Vulkan.
    //
    // Usage:
    //   auto scene = RayScene::Create();            // null if it can't
    //   scene->Build(commands, things, nullptr);    // every picture, between passes
    //   DescriptorWrite::Rays(7, scene)             // `PIL_RAY_SCENE(0, 7) u_Things;` and rayQueryEXT in the shader
    class PIL_API RayScene
    {
    public:
        virtual ~RayScene() = default;

        static bool IsSupported();
        static std::shared_ptr<RayScene> Create();

        // How many textures the shaders know at a time. With more, the rest counts as solid, or has its average colour.
        static constexpr uint32_t MaxTextures = 128;

        // One part of one object. Rays hit both of its sides.
        struct Thing
        {
            const Mesh* MeshData = nullptr;
            uint32_t SubMesh = 0, Level = 0;
            // From the numbers in the vertex buffer to the world, as the top three rows. For a mesh that bends, only
            // the first number matters: which one of the bones is its first.
            glm::mat3x4 Rows{ 1.0f };
            bool Bends = false;
            // For one that bends: any number that is another one when its bones have moved. 0: they always have.
            uint64_t Pose = 0;
            // For a material with holes: a place is missing where the alpha of its texture times this one is less than
            // the cutoff.
            bool HasHoles = false;
            uint32_t Texture = 0; // Which of the textures that the shader knows
            glm::vec4 TexCoord{ 1.0f, 1.0f, 0.0f, 0.0f }; // Scale and offset for the numbers in the vertex buffer
            float Alpha = 1.0f, Cutoff = 0.0f;
            bool BlocksLight = true; // Otherwise only mirrors show it.
            bool IsGlass = false;    // Then only they do, too, and Alpha says how much it hides.

            // For shaders that want to know what it is that they have hit (Part in the shaders). Without that, only its holes
            // are known.
            bool HasLook = false;
            bool TwoSided = false; // Otherwise a ray that hits its back is inside of something.
            // How much of the light it gives back, and how much it gives off by itself. The last number says which of the
            // average colours of textures to multiply it with.
            glm::vec4 Color{ 1.0f, 1.0f, 1.0f, 0.0f }, Glow{ 0.0f };
            bool GivesLight = true; // Otherwise a lamp stands for its glow, and only mirrors show that.
            // For mirrors: which of the textures that the shader knows have the colours themselves
            uint32_t ColorTexture = MaxTextures, GlowTexture = MaxTextures;
            float GetsWet = 0.0f;
        };
        // Takes the place of whatever was in it. The parts of one object that bends must follow each other. Bones are
        // the matrices of all of them, as Mesh::GetBoneUnpackRows makes them.
        virtual void Build(CommandList& commands, const std::vector<Thing>& things, const StorageBuffer* bones) = 0;

        // For shaders: where the graphics card finds out more about the things of the last call (Parts in the shaders)
        virtual uint64_t GetParts() const = 0;

        // How many triangles the last call had to sort into boxes again: those of new meshes and of what bends
        virtual uint32_t GetSortedTriangles() const = 0;
    };

}
