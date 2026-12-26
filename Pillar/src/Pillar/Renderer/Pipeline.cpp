#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/LiveShaders.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"

namespace Pillar {

    std::shared_ptr<Pipeline> Pipeline::Create(const PipelineSpecification& spec)
    {
        auto* device = Renderer::GetDevice();
        auto pipeline = device ? device->CreatePipeline(spec) : nullptr;
        LiveShaders::Remember(pipeline);
        return pipeline;
    }

    std::shared_ptr<Pipeline> GraphicsDevice::CreatePipeline(const PipelineSpecification& spec)
    {
        if (!spec.ShaderProgram)
        {
            PIL_CORE_ERROR("Pipeline '{}' requires a shader", spec.DebugName);
            return nullptr;
        }

        if (!spec.Layout.IsValid())
        {
            PIL_CORE_ERROR("Pipeline '{}' has an invalid resource layout", spec.DebugName);
            return nullptr;
        }

        if (spec.GetVertexBufferCount() > PipelineSpecification::MaxVertexBuffers)
        {
            PIL_CORE_ERROR("Pipeline '{}' reads more than {} vertex buffers", spec.DebugName, PipelineSpecification::MaxVertexBuffers);
            return nullptr;
        }
        for (uint32_t slot = 0; slot < spec.GetVertexBufferCount(); ++slot)
            for (const auto& element : spec.GetVertexLayout(slot))
                if (!SupportsVertexType(element.Type))
                {
                    PIL_CORE_ERROR("Pipeline '{}': this GPU cannot read the type of vertex element '{}'", spec.DebugName, element.Name);
                    return nullptr;
                }

        const bool usesDepthStencil = spec.DepthTest || spec.DepthWrite || spec.Stencil.Enabled;
        if (usesDepthStencil && spec.Attachments.DepthStencil == RenderFormat::None)
        {
            PIL_CORE_ERROR("Pipeline '{}' uses depth/stencil state but declares no depth-stencil attachment", spec.DebugName);
            return nullptr;
        }
        if (spec.Stencil.Enabled && spec.Attachments.DepthStencil != RenderFormat::DepthStencil)
        {
            PIL_CORE_ERROR("Pipeline '{}' uses stencil state but its depth attachment has no stencil", spec.DebugName);
            return nullptr;
        }

        if (spec.Blend != BlendMode::None && spec.Attachments.Color == RenderFormat::R32UInt)
        {
            PIL_CORE_ERROR("Pipeline '{}' cannot blend whole numbers", spec.DebugName);
            return nullptr;
        }

        return CreatePipelineImpl(spec);
    }

}
