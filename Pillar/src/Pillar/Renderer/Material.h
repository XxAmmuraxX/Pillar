#pragma once

#include "Pillar/Assets/AssetID.h"

#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <memory>

namespace Pillar {

    enum class MaterialShading : uint8_t
    {
        Lit,   // Shaded by the scene's lights.
        Unlit  // Shows its colour whatever the light. Like everywhere in 3D, near-white is softened.
    };

    enum class MaterialSurface : uint8_t
    {
        Solid,
        Cutout,    // Every pixel is either fully there or missing, such as leaves and fences.
        SeeThrough // Blended over what is behind it.
    };

    // What a surface looks like. Colours are written the way colour pickers and image files write
    // them (sRGB); the shader turns them into amounts of light.
    struct MaterialData
    {
        MaterialShading Shading = MaterialShading::Lit;
        MaterialSurface Surface = MaterialSurface::Solid;
        bool TwoSided = false;

        // Multiplied by the texture. Alpha matters for Cutout and SeeThrough only.
        glm::vec4 BaseColor{ 1.0f };
        AssetID BaseColorTexture;

        float Metallic = 0.0f;  // 0 is plastic, wood or stone; 1 is bare metal.
        float Roughness = 0.8f; // 0 is a mirror, 1 is chalk.
        // Green multiplies Roughness and blue multiplies Metallic, as in glTF.
        AssetID MetallicRoughnessTexture;

        AssetID NormalTexture; // Fakes small bumps. Green points up the texture.
        float NormalStrength = 1.0f;

        glm::vec3 Emissive{ 0.0f }; // Light the surface gives off by itself.
        float EmissiveStrength = 1.0f;
        AssetID EmissiveTexture;

        float AlphaCutoff = 0.5f; // Cutout pixels with less alpha than this are missing.

        // Repeats and shifts every texture of the material.
        glm::vec2 TexCoordScale{ 1.0f };
        glm::vec2 TexCoordOffset{ 0.0f };
    };

    class DescriptorSet;
    class Texture2D;

    // A material that objects are drawn with. Changing it changes everything that uses it.
    class PIL_API Material
    {
    public:
        static std::shared_ptr<Material> Create(const MaterialData& data = {});

        const MaterialData& GetData() const { return m_Data; }
        void SetData(const MaterialData& data) { m_Data = data; }
        // Different for every material, so that draws can be sorted by it.
        uint32_t GetNumber() const { return m_Number; }

    private:
        friend class Renderer3D;
        static constexpr uint32_t TextureCount = 4;

        Material() = default;

        MaterialData m_Data;
        uint32_t m_Number = 0;
        // Made by Renderer3D when it first draws the material, and again when a texture changes.
        std::shared_ptr<const DescriptorSet> m_Textures;
        std::array<const Texture2D*, TextureCount> m_BoundTextures{};
        uint64_t m_CheckedFrame = 0;
    };

}
