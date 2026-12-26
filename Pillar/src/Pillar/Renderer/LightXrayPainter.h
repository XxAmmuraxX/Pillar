#pragma once

#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/LightXray.h"
#include "Pillar/Renderer/RenderFormat.h"

#include <glm/glm.hpp>

#include <array>
#include <memory>
#include <vector>

namespace Pillar {

    class BounceLight;
    class CommandList;
    class Framebuffer;
    class Pipeline;
    class Texture2D;
    class UniformBuffer;
    class VertexBuffer;
    struct SceneLamp;

    // Draws what LightXray asks for. Only for Renderer3D
    class LightXrayPainter
    {
    public:
        struct Scene
        {
            const LightXray& Look;
            std::shared_ptr<const DescriptorSet> RaySet, WorkSet; // Null where there are no rays
            const DescriptorSetLayout& RayLayout;
            std::shared_ptr<UniformBuffer> Constants, Boxes, Work, Lamps, Own; // Own has GetSize bytes.
            const BounceLight* Bounces;
            const std::vector<SceneLamp>& AllLamps; // In the order of Lamps
            glm::vec3 Eye, Forward;
            float Exposure;
            Extent2D Size;
            std::shared_ptr<Texture2D> White;
            const VertexBuffer& Triangle;
        };
        static uint32_t GetSize();

        // Between passes: finds out where the light goes.
        void Prepare(CommandList& commands, const Scene& scene);
        // In the pass that has the finished picture and its depth
        void Draw(CommandList& commands, const VertexBuffer& triangle);
        void Forget() { m_Set = m_BoxSet = nullptr; }

    private:
        enum Kind { Dim, LinesBehind, LinesInFront, BallsBehind, BallsInFront, KindCount };
        struct Set
        {
            AttachmentFormats Formats;
            std::array<std::shared_ptr<Pipeline>, KindCount> Pipelines;
        };
        const Set* GetPipelines(const AttachmentFormats& formats);

        std::vector<Set> m_Pipelines; // One for each format of the picture
        std::shared_ptr<Pipeline> m_TracePaths, m_TraceSpot;
        std::shared_ptr<Framebuffer> m_Paths, m_Spot;
        bool m_HasTried = false;

        LightXray m_Look; // Of the picture that comes next
        std::shared_ptr<const DescriptorSet> m_BoxSet, m_Set;
        uint32_t m_LampCount = 0, m_PathCount = 0, m_RayCount = 0, m_BoxCount = 0;
    };

}
