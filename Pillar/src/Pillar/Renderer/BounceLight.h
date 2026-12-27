#pragma once

#include "Pillar/Core.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace Pillar {

    class CommandList;
    class DescriptorSet;
    class DescriptorSetLayout;
    class Framebuffer;
    class Pipeline;
    class Texture2D;
    class UniformBuffer;
    class VertexBuffer;
    struct SceneLamp;

    // Light that bounces off walls. Without it, a place that no lamp reaches gets the same flat light everywhere.
    //
    // Small measuring points stand all around the camera, in boxes: close together in the first box, and twice as far apart in
    // each next one. Every point sends rays in all directions, finds out how much light comes from where, and remembers it. A
    // surface then asks the eight points around it. What a point sees is lit by lamps and by what the points knew before, so
    // the light bounces as often as it likes. It needs a graphics card that can send rays, and Vulkan.
    //
    // Each camera needs one of its own, because it remembers what it has seen.
    //
    //   bounces.Use = settings;
    //   view.Bounces = &bounces; // Renderer3D does the rest.
    class PIL_API BounceLight
    {
    public:
        struct Settings
        {
            float Strength = 1.0f; // 1 is as much as there really would be.
            // The flat light (SceneLight::AmbientColor) stands for the sky now: it only gets to where one can see the sky from.
            // This much of it comes on top everywhere, as before.
            float Flat = 0.0f;
            float Spacing = 0.7f;  // How far the points close to the camera are apart, in metres
            uint32_t Boxes = 4;    // Each one is twice as large as the one before.
            uint32_t Rays = 64;    // How many each point sends for each picture: 16, 32 or 64. More is smoother.
            bool operator==(const Settings& other) const
            {
                return Strength == other.Strength && Flat == other.Flat && Spacing == other.Spacing && Boxes == other.Boxes && Rays == other.Rays;
            }
            bool operator!=(const Settings& other) const { return !(*this == other); }
        };

        static constexpr uint32_t MaxBoxes = 4;
        static constexpr glm::ivec3 Points{ 16, 8, 16 }; // In each box. Powers of two
        static constexpr uint32_t PointsPerBox = 16 * 8 * 16;
        // A point has looked in all directions after so many pictures. It sends a part of its rays for each of them, always in
        // the same directions. So where nothing changes, the light doesn't flicker at all.
        static constexpr uint32_t Rounds = 8;
        static constexpr uint32_t MaxRays = 64 * Rounds;

        BounceLight();
        ~BounceLight();
        BounceLight(BounceLight&&) noexcept;
        BounceLight& operator=(BounceLight&&) noexcept;

        static bool IsSupported();

        Settings Use;

        // Everything the points know belongs to somewhere else now. They find it out again at once.
        void Forget();

        // The same as in the shaders: Bounce
        struct Constants
        {
            glm::vec4 Info{ 0.0f }; // No boxes: no bounced light
            glm::vec4 Boxes[MaxBoxes]{};
        };

        // --- For Renderer3D ---

        // Shared by all
        struct Tools
        {
            std::shared_ptr<Pipeline> Places, Rays, Light, Distances, Near;
            bool AreMade = false;
        };
        struct Scene
        {
            std::shared_ptr<const DescriptorSet> Set, WorkSet; // With everything that the shaders of meshes know, and with rays
            std::shared_ptr<UniformBuffer> Boxes, Work; // Boxes has GetConstants.
            std::shared_ptr<Framebuffer> Averages;
            const VertexBuffer& Triangle;
        };
        // What rays have to know about lamps and walls. LightXray uses it too, so there may be no BounceLight.
        static const DescriptorSetLayout& GetWorkLayout();
        static uint32_t GetWorkSize();
        static uint32_t GetLampsSize();
        // For each lamp, maps has the number of its shadow maps, or below 0, and one bit for each of them that is there. It may be empty.
        static void Upload(const BounceLight* bounces, const std::vector<SceneLamp>& all, const std::vector<glm::vec2>& maps, const std::vector<glm::vec4>& bulbs, uint64_t parts, UniformBuffer& work, UniformBuffer& lamps);
        // Those of all lamps that matter to anything here, as many as fit. Numbers gets which ones those are.
        static std::vector<SceneLamp> FindLamps(const BounceLight* bounces, const std::vector<SceneLamp>& all, std::vector<uint32_t>* numbers = nullptr);

        // Moves the boxes to the camera. Call this first, once for each picture. False if there is nothing to work with.
        bool Begin(const glm::vec3& eye);
        // Whether something is close enough to matter
        bool Touches(const glm::vec3& center, float radius) const;
        Constants GetConstants() const;
        const std::shared_ptr<Framebuffer>& GetLight() const { return m_Light; }
        const std::shared_ptr<Framebuffer>& GetDistances() const { return m_Distances; }
        const std::shared_ptr<Framebuffer>& GetPlaces() const { return m_Places; }
        const std::shared_ptr<Framebuffer>& GetRays() const { return m_Rays; }
        uint32_t GetRayCount() const { return m_RayCount; }
        // Sends the rays of this picture. False if it didn't work.
        bool Update(CommandList& commands, Tools& tools, const Scene& scene, const DescriptorSetLayout& sceneLayout);
        uint32_t GetRaysSent() const { return m_Sent; } // Of the last picture

        // Where the ways of all rays go: evenly spread over a ball, and each round on its own as well.
        static glm::vec3 GetWay(uint32_t ray, uint32_t count);

        struct Box
        {
            glm::ivec3 Low{ 0 }; // The point with the lowest numbers
            float Spacing = 0.0f;
            glm::uvec3 New{ 0 }; // One bit for each slice of points that has come in since Update
            uint32_t Round = 0, Hurry = 0;
            bool IsPlaced = false;
        };
        const Box& GetBox(uint32_t box) const { return m_Boxes[box]; }

    private:
        std::array<Box, MaxBoxes> m_Boxes;
        uint32_t m_BoxCount = 0, m_RayCount = 0, m_Picture = 0, m_Sent = 0;
        glm::vec3 m_Eye{ 0.0f };
        std::shared_ptr<Framebuffer> m_Rays, m_Light, m_Distances, m_Places, m_Near;
        bool m_IsEmpty = true; // The images have never been drawn into.
    };

}
