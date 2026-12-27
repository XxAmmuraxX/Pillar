#pragma once

#include "Pillar/Renderer/CornerShadePainter.h"
#include "Pillar/Renderer/Reflections.h"

#include <array>

namespace Pillar {

    class DescriptorSet;
    class DescriptorSetLayout;

    // Works out what Reflections asks for. Only for Renderer3D
    class ReflectionPainter
    {
    public:
        using GetTarget = CornerShadePainter::GetTarget;

        // The picture of all smooth surfaces. Renderer3D draws it.
        static constexpr AttachmentFormats SurfaceFormats{ RenderFormat::RGBA16F, RenderFormat::Depth };
        // The first six are the constants of the sky, for this camera.
        struct Constants
        {
            glm::vec4 Zenith, Horizon, Ground, Right, Up, Ahead, Lens, Mirror;
        };
        static_assert(sizeof(Constants) == 128, "All graphics cards allow this much, and some no more.");

        struct Scene
        {
            const Reflections& Look;
            const glm::mat4& Projection;
            std::array<glm::vec4, 6> Sky;
            bool HasSky, HasGlass, HasBulbs, SunHasShadows; // Whether there is glass for mirrors to show, and things that glow and have a lamp
            std::shared_ptr<const DescriptorSet> RaySet, WorkSet;
            const VertexBuffer& Triangle;
        };
        // Where in the picture smooth things are, in pixels from the lower left corner, and how rough the roughest of them is
        struct Area
        {
            glm::ivec2 Low{ 0 }, High{ 0 };
            float Roughest = 0.0f;
        };

        // Whether the shaders work here. The layout is that of RaySet.
        bool IsReady(const DescriptorSetLayout& rayLayout);
        static std::shared_ptr<Framebuffer> GetSurfaces(const GetTarget& getTarget, Extent2D size, bool isGlass);
        // What Draw will fill: the light that each pixel mirrors, and how far away the pixel is. 0 for those that mirror nothing.
        static std::shared_ptr<Framebuffer> GetResult(const GetTarget& getTarget, Extent2D size, bool isGlass);

        // In the pass that draws the smooth surfaces of glass, before anything else: keeps it from showing behind solid things.
        void DrawDepth(CommandList& commands, const std::shared_ptr<Framebuffer>& solid, const VertexBuffer& triangle);
        // Between passes. False if it didn't work.
        bool Draw(CommandList& commands, const Scene& scene, const std::shared_ptr<Framebuffer>& surfaces, bool isGlass, const Area& area, const GetTarget& getTarget);

    private:
        enum Step { Depth, Rays, Bulbs, Shrink, Spread, StepCount };
        std::shared_ptr<Pipeline> m_Pipelines[StepCount];
        bool m_HasTried = false;
    };

}
