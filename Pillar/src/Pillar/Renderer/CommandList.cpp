#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Logger.h"

namespace Pillar {

    bool CommandList::Begin()
    {
        if (m_Recording || !Renderer::IsFrameActive() || Renderer::GetDevice() != &m_Device ||
            (m_Frame == Renderer::GetFrameIndex() && m_Sequence >= Renderer::s_Frame.Submitted))
        {
            PIL_CORE_ERROR("CommandList::Begin requires an active frame on the owning device and an idle list");
            return false;
        }

        m_Frame = Renderer::GetFrameIndex();
        m_Sequence = Renderer::s_Frame.Recorded++;
        m_Recording = true;
        m_VertexSlotsBound = 0;
        BeginRecording();
        return true;
    }

    void CommandList::End()
    {
        if (!m_Recording)
        {
            PIL_CORE_ERROR("CommandList::End called without Begin");
            return;
        }

        if (m_InPass)
            EndRenderPass();
        EndRecording();
        m_Recording = false;
    }

    void CommandList::BeginRenderPass(const RenderPassInfo& info)
    {
        if (!m_Recording)
        {
            PIL_CORE_ERROR("BeginRenderPass requires a recording command list");
            return;
        }
        if (m_InPass)
            EndRenderPass();
        RenderPassInfo pass = info;
        if (!pass.Target)
            pass.Target = Renderer::GetFrameTarget();
        m_Target = pass.Target;
        if (m_Target)
            m_Target->m_DepthReadable = !pass.DiscardDepth;

        BeginWork(pass.Name);
        BeginPass(pass);
        m_InPass = true;
    }

    void CommandList::BeginWork(const char* name)
    {
        auto& passes = Renderer::s_Profiler.Current.Passes;
        m_PassTimestamp = static_cast<uint32_t>(passes.size()) * 2;
        passes.push_back({ name ? name : "" });
        if (m_PassTimestamp + 1 < GraphicsDevice::MaxTimestamps)
            WriteTimestamp(m_PassTimestamp);
    }

    void CommandList::EndWork()
    {
        if (m_PassTimestamp + 1 < GraphicsDevice::MaxTimestamps)
            WriteTimestamp(m_PassTimestamp + 1);
    }

    void CommandList::EndRenderPass()
    {
        if (!m_InPass)
            return;
        EndPass();
        EndWork();
        m_InPass = false;
        m_Layout = nullptr;
        m_Target = nullptr;
    }

    AttachmentFormats CommandList::GetTargetFormats() const
    {
        return m_Target ? m_Target->GetSpecification().Attachments : WindowAttachmentFormats;
    }

    void CommandList::BindPipeline(const Pipeline& pipeline)
    {
        m_Layout = nullptr;
        if (!m_InPass || !ApplyPipeline(pipeline))
            return;

        ++Renderer::s_Profiler.Current.PipelineBinds;
        const auto& spec = pipeline.GetSpecification();
        m_Layout = &spec.Layout;
        m_Topology = spec.Topology;
        m_VertexSlotsUsed = 0;
        for (uint32_t slot = 0; slot < spec.GetVertexBufferCount(); ++slot)
            if (spec.GetVertexLayout(slot).GetStride())
                m_VertexSlotsUsed |= 1u << slot;
        m_MissingSets = 0;
        for (uint32_t set = 0; set < m_Layout->Sets.size(); ++set)
            if (!m_Layout->Sets[set].GetBindings().empty())
                m_MissingSets |= 1u << set;
        m_MissingPushConstants = m_Layout->PushConstants.Size != 0;
    }

    bool CommandList::BindDescriptorSet(uint32_t set, const std::shared_ptr<const DescriptorSet>& descriptors)
    {
        if (!Renderer::IsFrameActive() || m_Frame != Renderer::GetFrameIndex() ||
            !m_Layout || set >= m_Layout->Sets.size() || m_Layout->Sets[set].GetBindings().empty())
        {
            PIL_CORE_ERROR("No active pipeline layout for descriptor set {}", set);
            return false;
        }

        // A failed replacement must never leave the old set available to a draw.
        m_MissingSets |= 1u << set;
        if (!descriptors || descriptors->m_Device != &m_Device || !(m_Layout->Sets[set] == descriptors->GetLayout()))
        {
            PIL_CORE_ERROR("Descriptor set {} is incompatible with the active pipeline", set);
            return false;
        }
        for (const auto& write : descriptors->GetWrites())
        {
            if (m_Target && write.FramebufferSource.get() == m_Target)
            {
                PIL_CORE_ERROR("Cannot sample a framebuffer while rendering into it");
                return false;
            }
            if (write.Depth && !write.FramebufferSource->m_DepthReadable)
            {
                PIL_CORE_ERROR("Cannot sample depth that no pass has written, or that the last pass discarded");
                return false;
            }
        }
        if (!ApplyDescriptors(set, *descriptors))
            return false;

        auto& retained = Renderer::s_Frame.Descriptors;
        if (retained.empty() || retained.back() != descriptors)
            retained.push_back(descriptors);
        ++Renderer::s_Profiler.Current.DescriptorBinds;
        m_MissingSets &= ~(1u << set);
        return true;
    }

    void CommandList::BindVertexBuffer(const VertexBuffer& buffer, uint32_t slot)
    {
        if (!m_Recording || slot >= PipelineSpecification::MaxVertexBuffers)
        {
            PIL_CORE_ERROR("BindVertexBuffer requires a recording command list and a slot below {}",
                PipelineSpecification::MaxVertexBuffers);
            return;
        }
        ApplyVertexBuffer(buffer, slot);
        m_VertexSlotsBound |= 1u << slot;
    }

    bool CommandList::PushConstants(const void* data, uint32_t size)
    {
        if (!m_Layout || !data || !size || size != m_Layout->PushConstants.Size)
        {
            PIL_CORE_ERROR("Push constants do not match the active pipeline range");
            m_MissingPushConstants = true;
            return false;
        }
        ApplyPushConstants(data, size);
        m_MissingPushConstants = false;
        return true;
    }

    bool CommandList::ResourcesReady() const
    {
        if (!Renderer::IsFrameActive() || m_Frame != Renderer::GetFrameIndex() ||
            !m_Layout || m_MissingSets || m_MissingPushConstants)
        {
            PIL_CORE_ERROR("Draw requires a pipeline and all declared descriptor sets and push constants");
            return false;
        }
        if (m_VertexSlotsUsed & ~m_VertexSlotsBound)
        {
            PIL_CORE_ERROR("Draw requires a vertex buffer for every slot the pipeline reads");
            return false;
        }
        return true;
    }

    void CommandList::CountDraw(uint32_t vertexCount, uint32_t instanceCount) const
    {
        auto& stats = Renderer::s_Profiler.Current;
        ++stats.DrawCalls;
        if (m_Topology == PrimitiveTopology::Triangles || m_Topology == PrimitiveTopology::Patches)
            stats.Triangles += uint64_t(vertexCount / 3) * instanceCount;
        else if (m_Topology == PrimitiveTopology::TriangleStrip && vertexCount > 2)
            stats.Triangles += uint64_t(vertexCount - 2) * instanceCount;
    }

    void CommandList::Draw(uint32_t vertexCount, uint32_t firstVertex)
    {
        if (!ResourcesReady())
            return;
        CountDraw(vertexCount, 1);
        DrawImpl(vertexCount, firstVertex);
    }

    void CommandList::DrawIndexed(uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset,
                                  uint32_t instanceCount, uint32_t firstInstance)
    {
        if (!ResourcesReady())
            return;
        CountDraw(indexCount, instanceCount);
        DrawIndexedImpl(indexCount, firstIndex, vertexOffset, instanceCount, firstInstance);
    }

    std::shared_ptr<const PixelReadback> CommandList::ReadPixels(const Framebuffer& source, uint32_t x, uint32_t y,
                                                                 uint32_t width, uint32_t height)
    {
        if (!m_Recording || m_InPass)
        {
            PIL_CORE_ERROR("ReadPixels requires a recording command list outside a render pass");
            return nullptr;
        }
        const RenderFormat format = source.GetSpecification().Attachments.Color;
        if (source.GetSpecification().Attachments.Samples != 1)
        {
            PIL_CORE_ERROR("ReadPixels cannot read a framebuffer with several samples per pixel");
            return nullptr;
        }
        if (format == RenderFormat::None || !width || !height ||
            uint64_t(x) + width > source.GetWidth() || uint64_t(y) + height > source.GetHeight())
        {
            PIL_CORE_ERROR("ReadPixels: {}x{} pixels at ({}, {}) are not inside the framebuffer's colour attachment",
                width, height, x, y);
            return nullptr;
        }

        auto result = std::make_shared<PixelReadback>();
        result->Format = format;
        result->Size = { width, height };
        CopyPixels(source, x, y, result);
        return result;
    }

    std::unique_ptr<CommandList> CommandList::Create()
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateCommandList() : nullptr;
    }

}
