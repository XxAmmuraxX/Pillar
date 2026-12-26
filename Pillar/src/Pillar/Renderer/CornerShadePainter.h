#pragma once

#include "Pillar/Renderer/CornerShade.h"
#include "Pillar/Renderer/RenderFormat.h"

#include <glm/glm.hpp>

#include <functional>
#include <memory>

namespace Pillar {

    class CommandList;
    class Framebuffer;
    class Pipeline;
    class VertexBuffer;

    // Works out what CornerShade asks for. Only for Renderer3D
    class CornerShadePainter
    {
    public:
        // Which is a number from 0 on that tells pictures of the same size apart.
        using GetTarget = std::function<std::shared_ptr<Framebuffer>(Extent2D size, const AttachmentFormats& formats, uint32_t which)>;

        // Whether the shaders work here
        bool IsReady();
        // What Draw will fill: how much light from all around reaches each pixel, from 0 to 1, and how far away the pixel is
        static std::shared_ptr<Framebuffer> GetResult(const GetTarget& getTarget, Extent2D size);
        // Between passes. Depth has that of the scene, seen through this projection.
        void Draw(CommandList& commands, const CornerShade& look, const glm::mat4& projection, const std::shared_ptr<Framebuffer>& depth,
                  const GetTarget& getTarget, const VertexBuffer& triangle);

    private:
        enum Step { PickSample, PickOnly, Shrink, Shade, Smooth, StepCount };
        std::shared_ptr<Pipeline> m_Pipelines[StepCount];
        bool m_HasTried = false;
    };

}
