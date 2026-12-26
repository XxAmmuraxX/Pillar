#pragma once

#include "Pillar/Renderer/CornerShadePainter.h"
#include "Pillar/Renderer/LightBeams.h"

namespace Pillar {

    class DescriptorSet;
    class DescriptorSetLayout;
    class LampGrid;

    // Works out what LightBeams asks for. Only for Renderer3D
    class BeamPainter
    {
    public:
        using GetTarget = CornerShadePainter::GetTarget;

        struct Scene
        {
            const LightBeams& Look;
            const glm::mat4& Projection;
            glm::vec4 Right, Up, Ahead; // Of the picture, as for the sky
            glm::vec3 Eye;
            const LampGrid& Lamps;
            uint32_t ShadowCount;       // How many of them have shadows. They are the first ones.
            bool SunShines, LampsSendRays;
            std::shared_ptr<const DescriptorSet> Set; // Of the scene, with rays if the lamps send some
            const VertexBuffer& Triangle;
        };

        // Whether the shaders work here. The layouts are those of the scene's set, without and with rays.
        bool IsReady(const DescriptorSetLayout& layout, const DescriptorSetLayout& rayLayout);
        // What Draw will fill, both half as large as the picture. The light that the air in front of each pixel throws back, and how far
        // away it does so on average; and how far away the first thing is.
        static std::shared_ptr<Framebuffer> GetResult(const GetTarget& getTarget, Extent2D size);
        static std::shared_ptr<Framebuffer> GetDistances(const GetTarget& getTarget, Extent2D size);
        // Between passes. Depth has that of everything solid. Returns for how many lamps it had to look, with the sun.
        uint32_t Draw(CommandList& commands, const Scene& scene, const std::shared_ptr<Framebuffer>& depth, const GetTarget& getTarget);

    private:
        enum Step { PickSample, PickOnly, Lamp, LampRays, Sun, Smooth, StepCount };
        std::shared_ptr<Pipeline> m_Pipelines[StepCount];
        bool m_HasTried = false;
    };

}
