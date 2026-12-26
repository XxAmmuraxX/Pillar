#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/RenderFormat.h"
#include "Pillar/Renderer/Shader.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Pillar {

    enum class PrimitiveTopology
    {
        Triangles,
        TriangleStrip,
        Lines,
        Patches // Triangles that the shader cuts into smaller ones
    };

    enum class BlendMode
    {
        None,
        Alpha,         // src * srcAlpha + dst * (1 - srcAlpha)
        Premultiplied, // src + dst * (1 - srcAlpha), for colours already multiplied by their alpha
        Additive       // src + dst
    };

    enum class CullMode
    {
        None,
        Back,
        Front
    };

    enum class CompareOp
    {
        Never,
        Less,
        LessOrEqual,
        Equal,
        NotEqual,
        Greater,
        GreaterOrEqual,
        Always
    };

    enum class StencilOp
    {
        Keep,
        Zero,
        Replace,
        IncrementClamp,
        DecrementClamp,
        Invert,
        IncrementWrap,
        DecrementWrap
    };

    // The stencil reference value is dynamic state; set it with CommandList::SetStencilReference.
    struct StencilState
    {
        bool Enabled = false;
        CompareOp Compare = CompareOp::Always;
        StencilOp FailOp = StencilOp::Keep;
        StencilOp DepthFailOp = StencilOp::Keep;
        StencilOp PassOp = StencilOp::Keep;
        uint32_t ReadMask = 0xFF;
        uint32_t WriteMask = 0xFF;
    };

    // Immutable description of all fixed-function state used by a draw.
    // Mirrors a Vulkan graphics pipeline / D3D12 PSO so backends can bake it once.
    struct PipelineSpecification
    {
        static constexpr uint32_t MaxVertexBuffers = 4;

        std::shared_ptr<Shader> ShaderProgram;
        // Layout of the vertex buffer in slot 0, then of slots 1 and up. Shader input locations
        // count through the elements of every slot in order.
        BufferLayout VertexLayout;
        std::vector<BufferLayout> ExtraVertexLayouts;
        PipelineLayout Layout;

        PrimitiveTopology Topology = PrimitiveTopology::Triangles;
        BlendMode Blend = BlendMode::None;
        CullMode Cull = CullMode::None;

        bool DepthTest = false;
        bool DepthWrite = false;
        // Depth is reversed (near 1, far 0; see Projection.h), so the greater value is closer.
        CompareOp DepthCompare = CompareOp::Greater;

        // Added to the depth of every triangle, times how steeply its depth changes from pixel to
        // pixel. Below 0 pushes it away, which keeps surfaces from casting shadows on themselves.
        float DepthBiasSlope = 0.0f;
        bool ColorWrite = true;
        StencilState Stencil;

        // Formats of the targets this pipeline renders into (Vulkan bakes these into the pipeline).
        AttachmentFormats Attachments;

        std::string DebugName;

        uint32_t GetVertexBufferCount() const { return 1 + static_cast<uint32_t>(ExtraVertexLayouts.size()); }
        const BufferLayout& GetVertexLayout(uint32_t slot) const { return slot ? ExtraVertexLayouts[slot - 1] : VertexLayout; }
    };

    class PIL_API Pipeline
    {
    public:
        virtual ~Pipeline() = default;

        virtual const PipelineSpecification& GetSpecification() const = 0;

        bool IsCompatibleWith(const AttachmentFormats& target) const { return GetSpecification().Attachments == target; }

        // Each becomes the other. Whoever holds one of them draws with the other's shader from now on. Both have to be
        // from the same device, and it can't be while a command list is being recorded (see LiveShaders).
        virtual void Exchange(Pipeline& other) = 0;

        static std::shared_ptr<Pipeline> Create(const PipelineSpecification& spec);
    };

}
