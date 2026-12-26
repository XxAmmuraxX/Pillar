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
        // Green multiplies Roughness and blue multiplies Metallic, as in glTF. With Translucency there
        // is no metal, and blue is how thin the thing is at this place instead: 1 lets light shine
        // through easily, like an ear or a membrane, and 0 is thick.
        AssetID MetallicRoughnessTexture;
        // Lets the red of that texture darken creases: 1 is open to the light around it, 0 is deep
        // inside a fold. It takes away the light of the sky, and that of the sun and lamps only where
        // it comes in flat. At 0 the red is ignored, because many textures have something else there.
        float OcclusionStrength = 0.0f;

        AssetID NormalTexture; // Fakes small bumps. Green points up the texture.
        float NormalStrength = 1.0f;

        // A second normal map that repeats many times on top of everything: pores, the weave of
        // cloth, the grain of stone. It keeps large things sharp when the camera is close to them,
        // and fades by itself when they are far away. Its blue darkens what lies deep, such as pores:
        // 1 changes nothing. Import it as Data to use the blue. Normal maps are stored without it.
        AssetID DetailNormalTexture;
        float DetailScale = 16.0f; // How often it repeats while the other textures do so once.
        float DetailStrength = 1.0f;

        glm::vec3 Emissive{ 0.0f }; // Light the surface gives off by itself.
        float EmissiveStrength = 1.0f;
        AssetID EmissiveTexture;
        // Where light bounces (BounceLight), what glows also lights what is around it. Switch that off if there is a lamp in
        // the same place that stands for it, or the light would come twice.
        bool GivesLight = true;

        // For skin, wax and leaves: light gets in, spreads, and comes out again nearby. The edge
        // between light and shadow becomes soft and takes on the colour, and light from behind shines
        // through thin parts. The sun's shadow map measures how thick they are. For lamps and the sky,
        // which have none, only Thinness and the blue of MetallicRoughnessTexture say it.
        float Translucency = 0.0f; // From 0 to 1
        glm::vec3 TranslucencyColor{ 1.0f, 0.4f, 0.25f }; // What is left of white light on its way through
        float TranslucencyDepth = 0.02f; // How far light gets, in metres. Giants need more than people.
        float Thinness = 0.0f; // Of the whole thing: 0 is thick, 1 a leaf. The texture can make places thinner.

        // How much rain gets to it (SceneWetness). 0 keeps it dry, such as what is indoors. See-through materials ignore it.
        float GetsWet = 1.0f;

        float AlphaCutoff = 0.5f; // Cutout pixels with less alpha than this are missing.
        // For SeeThrough: at 0, everything fades with alpha, like paint on a window. At 1 it is like
        // glass, water or a wet skin: highlights stay strong however clear it is, and where the
        // surface is seen at a flat angle, it hides more of what is behind it.
        float Glassy = 0.0f;
        // SeeThrough only: counts as solid for everything that is drawn after the meshes. Ink lines go
        // around it and not around what is inside, and sprites behind it are hidden.
        bool SolidDepth = false;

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
        static constexpr uint32_t TextureCount = 5;

        Material() = default;

        MaterialData m_Data;
        uint32_t m_Number = 0;
        // Made by Renderer3D when it first draws the material, and again when a texture changes.
        std::shared_ptr<const DescriptorSet> m_Textures;
        std::array<const Texture2D*, TextureCount> m_BoundTextures{};
        uint64_t m_CheckedFrame = 0;
    };

}
