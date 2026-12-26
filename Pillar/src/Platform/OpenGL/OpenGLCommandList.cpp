#include "Platform/OpenGL/OpenGLCommandList.h"

#include "Platform/OpenGL/OpenGLPipeline.h"
#include "Platform/OpenGL/OpenGLShader.h"
#include "Platform/OpenGL/OpenGLBuffer.h"
#include "Platform/OpenGL/OpenGLFramebuffer.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Platform/OpenGL/OpenGLUniformBuffer.h"
#include "Platform/OpenGL/OpenGLTexture.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Platform/OpenGL/OpenGLGraphicsDevice.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Logger.h"

#include <glad/gl.h>

namespace Pillar {

    OpenGLCommandList::OpenGLCommandList(OpenGLGraphicsDevice& device)
        : CommandList(device), m_OpenGL(device)
    {
    }

    void OpenGLCommandList::BeginRecording()
    {
        // Other code may have used OpenGL since the last list ended.
        OpenGLState::Forget();
        m_KeepsState = !Renderer::GetFrameOptions().StateCache;
        if (m_KeepsState)
            CaptureState();
        m_Pipeline = nullptr;
        m_VertexSources.fill({});
        m_IndexBufferID = 0;
    }

    void OpenGLCommandList::EndRecording()
    {
        if (m_KeepsState)
            RestoreState();
        m_Pipeline = nullptr;
    }

    void OpenGLCommandList::BeginPass(const RenderPassInfo& info)
    {
        m_DiscardDepth = info.DiscardDepth;
        m_PassFramebufferID = info.Target ? static_cast<OpenGLFramebuffer*>(info.Target)->GetOpenGLFramebufferID() : 0;
        m_PassFormats = GetTargetFormats();
        const Extent2D size = info.Target ? Extent2D{ info.Target->GetWidth(), info.Target->GetHeight() }
                                          : m_Device.GetSwapchain().GetExtent();
        OpenGLState::BindFramebuffer(m_PassFramebufferID);
        OpenGLState::SetViewport(size.Width, size.Height);
        OpenGLState::Enable(GL_SCISSOR_TEST, false);
        // Dear ImGui relies on these too: it draws with whatever is set.
        OpenGLState::SetColorWrite(true);
        OpenGLState::Enable(GL_POLYGON_OFFSET_FILL, false);

        GLbitfield clearMask = 0;
        if (info.ClearColor)
        {
            if (m_PassFormats.Color == RenderFormat::R32UInt)
            {
                const GLuint value[4] = { info.ClearIntegerValue };
                glClearBufferuiv(GL_COLOR, 0, value);
            }
            else
            {
                glClearColor(info.ClearColorValue.r, info.ClearColorValue.g, info.ClearColorValue.b, info.ClearColorValue.a);
                clearMask |= GL_COLOR_BUFFER_BIT;
            }
        }
        if (info.ClearDepth)
        {
            OpenGLState::SetDepthWrite(true);
            glClearDepth(info.ClearDepthValue);
            clearMask |= GL_DEPTH_BUFFER_BIT;
        }
        if (info.ClearStencil)
        {
            OpenGLState::SetStencilWriteMask(0xFF);
            glClearStencil((GLint)info.ClearStencilValue);
            clearMask |= GL_STENCIL_BUFFER_BIT;
        }
        if (clearMask)
            glClear(clearMask);

        // Pipelines must be (re)bound inside each render pass.
        m_Pipeline = nullptr;
    }

    void OpenGLCommandList::EndPass()
    {
        if (m_DiscardDepth && m_PassFormats.DepthStencil != RenderFormat::None)
        {
            // The window's own framebuffer uses different names for its buffers.
            const GLenum window[] = { GL_DEPTH, GL_STENCIL };
            const GLenum offscreen[] = { GL_DEPTH_ATTACHMENT, GL_STENCIL_ATTACHMENT };
            glInvalidateNamedFramebufferData(m_PassFramebufferID, m_PassFormats.DepthStencil == RenderFormat::DepthStencil ? 2 : 1,
                m_PassFramebufferID ? offscreen : window);
        }
        m_Pipeline = nullptr;
    }

    bool OpenGLCommandList::ApplyPipeline(const Pipeline& pipeline)
    {
        // OpenGL would render anyway; reject the mismatch so it surfaces before an explicit API backend exists.
        if (!pipeline.IsCompatibleWith(m_PassFormats))
        {
            PIL_CORE_ERROR("Pipeline '{}' attachment formats do not match the current render pass target",
                pipeline.GetSpecification().DebugName);
            m_Pipeline = nullptr;
            return false;
        }

        m_Pipeline = static_cast<const OpenGLPipeline*>(&pipeline);
        m_Pipeline->Apply(m_StencilReference);
        return true;
    }

    void OpenGLCommandList::SetScissor(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        OpenGLState::Enable(GL_SCISSOR_TEST, true);
        OpenGLState::SetScissor(x, y, static_cast<int32_t>(width), static_cast<int32_t>(height));
    }

    void OpenGLCommandList::ResetScissor()
    {
        OpenGLState::Enable(GL_SCISSOR_TEST, false);
    }

    void OpenGLCommandList::SetStencilReference(uint32_t reference)
    {
        m_StencilReference = reference;
        if (m_Pipeline)
            m_Pipeline->ApplyStencilReference(reference);
    }

    void OpenGLCommandList::ClearStencil(uint32_t value)
    {
        OpenGLState::SetStencilWriteMask(0xFF);
        glClearStencil((GLint)value);
        glClear(GL_STENCIL_BUFFER_BIT);

        if (m_Pipeline && m_Pipeline->GetSpecification().Stencil.Enabled)
            OpenGLState::SetStencilWriteMask(m_Pipeline->GetSpecification().Stencil.WriteMask);
    }

    void OpenGLCommandList::ClearDepth(float value)
    {
        OpenGLState::SetDepthWrite(true);
        glClearDepth(value);
        glClear(GL_DEPTH_BUFFER_BIT);
        if (m_Pipeline)
            OpenGLState::SetDepthWrite(m_Pipeline->GetSpecification().DepthWrite);
    }

    void OpenGLCommandList::ApplyVertexBuffer(const VertexBuffer& buffer, uint32_t slot)
    {
        const auto& vertices = static_cast<const OpenGLVertexBuffer&>(buffer);
        m_VertexSources[slot] = { vertices.GetRendererID(), vertices.GetOffset() };
    }

    void OpenGLCommandList::BindIndexBuffer(const IndexBuffer& buffer)
    {
        m_IndexBufferID = static_cast<const OpenGLIndexBuffer&>(buffer).GetRendererID();
        m_IndexSize = buffer.GetIndexSize();
    }

    bool OpenGLCommandList::ApplyDescriptors(uint32_t set, const DescriptorSet& descriptors)
    {
        const auto& shader = static_cast<const OpenGLShader&>(*m_Pipeline->GetSpecification().ShaderProgram);
        for (const auto& resource : shader.GetResources())
        {
            if (resource.Set != set)
                continue;

            for (const auto& write : descriptors.GetWrites())
            {
                if (write.Binding != resource.Binding || write.Element >= resource.Count)
                    continue;

                const uint32_t slot = resource.Slot + write.Element;
                if (resource.Type == DescriptorType::UniformBuffer)
                {
                    const auto* buffer = dynamic_cast<const OpenGLUniformBuffer*>(write.Buffer.get());
                    if (!buffer || write.Size < resource.BlockSize)
                    {
                        PIL_CORE_ERROR("Invalid uniform block at set {}, binding {} (requires {} bytes)",
                            set, write.Binding, resource.BlockSize);
                        return false;
                    }
                    if (m_KeepsState)
                        SaveUniformBinding(slot);
                    OpenGLState::BindUniforms(slot, buffer->GetData().GetID(),
                        buffer->GetData().GetOffset() + write.Offset, write.Size);
                }
                else if (resource.Type == DescriptorType::StorageBuffer)
                {
                    const auto* buffer = dynamic_cast<const OpenGLStorageBuffer*>(write.Storage.get());
                    if (!buffer || write.Size < resource.BlockSize)
                    {
                        PIL_CORE_ERROR("Invalid storage buffer at set {}, binding {}", set, write.Binding);
                        return false;
                    }
                    // Nothing outside the engine uses these slots, so there is no state to put back.
                    OpenGLState::BindStorage(slot, buffer->GetData().GetID(),
                        buffer->GetData().GetOffset() + write.Offset, write.Size);
                }
                else
                {
                    const auto* texture = dynamic_cast<const OpenGLTexture2D*>(write.Texture.get());
                    const auto* framebuffer = dynamic_cast<const OpenGLFramebuffer*>(write.FramebufferSource.get());
                    GLuint image = 0;
                    if (texture)
                        image = texture->GetOpenGLTextureID();
                    else if (framebuffer)
                        image = write.Depth ? framebuffer->GetOpenGLDepthAttachmentID() : framebuffer->GetOpenGLColorAttachmentID();
                    if (!image)
                        return false;
                    if (m_KeepsState)
                        SaveTextureUnit(slot);
                    OpenGLState::BindTexture(slot, image, write.Compare ? m_OpenGL.GetCompareSampler() : 0);
                }
            }
        }
        return true;
    }

    void OpenGLCommandList::ApplyPushConstants(const void* data, uint32_t size)
    {
        if (m_KeepsState)
            SaveUniformBinding(OpenGLShader::PushConstantBinding);
        m_OpenGL.BindPushConstants(data, size);
    }

    void OpenGLCommandList::WriteTimestamp(uint32_t index)
    {
        m_OpenGL.WriteTimestamp(index);
    }

    void OpenGLCommandList::CopyPixels(const Framebuffer& source, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result)
    {
        m_OpenGL.GetPixelReads().Copy(
            static_cast<const OpenGLFramebuffer&>(source).GetOpenGLFramebufferID(), x, y, std::move(result));
    }

    void OpenGLCommandList::PrepareDraw()
    {
        OpenGLState::BindVertexArray(m_Pipeline->GetVertexArrayID());
        const auto& spec = m_Pipeline->GetSpecification();
        for (uint32_t slot = 0; slot < spec.GetVertexBufferCount(); ++slot)
            if (const uint32_t stride = spec.GetVertexLayout(slot).GetStride())
                OpenGLState::BindVertexBuffer(slot, m_VertexSources[slot].Buffer, m_VertexSources[slot].Offset, stride);
        OpenGLState::BindIndexBuffer(m_IndexBufferID);
    }

    void OpenGLCommandList::DrawImpl(uint32_t vertexCount, uint32_t firstVertex)
    {
        PrepareDraw();
        glDrawArrays(m_Pipeline->GetPrimitiveMode(), (GLint)firstVertex, (GLsizei)vertexCount);
    }

    void OpenGLCommandList::DrawIndexedImpl(uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset,
                                            uint32_t instanceCount, uint32_t firstInstance)
    {
        PrepareDraw();
        if (m_IndexBufferID == 0)
        {
            PIL_CORE_ERROR("CommandList::DrawIndexed issued without a bound index buffer");
            return;
        }
        glDrawElementsInstancedBaseVertexBaseInstance(m_Pipeline->GetPrimitiveMode(), (GLsizei)indexCount,
            m_IndexSize == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
            reinterpret_cast<const void*>(static_cast<uintptr_t>(firstIndex) * m_IndexSize), (GLsizei)instanceCount,
            (GLint)vertexOffset, firstInstance);
    }

    void OpenGLCommandList::CaptureState()
    {
        StateSnapshot& s = m_Saved;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s.Framebuffer);
        glGetIntegerv(GL_VIEWPORT, s.Viewport.data());
        glGetIntegerv(GL_SCISSOR_BOX, s.ScissorBox.data());
        s.BlendEnabled = glIsEnabled(GL_BLEND) == GL_TRUE;
        s.DepthTestEnabled = glIsEnabled(GL_DEPTH_TEST) == GL_TRUE;
        s.ScissorEnabled = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
        s.StencilEnabled = glIsEnabled(GL_STENCIL_TEST) == GL_TRUE;
        s.CullEnabled = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
        s.DepthBiasEnabled = glIsEnabled(GL_POLYGON_OFFSET_FILL) == GL_TRUE;
        glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &s.DepthBiasSlope);
        glGetFloatv(GL_POLYGON_OFFSET_UNITS, &s.DepthBiasUnits);

        glGetIntegerv(GL_BLEND_SRC_RGB, &s.BlendSrcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &s.BlendDstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.BlendSrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &s.BlendDstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.BlendEqRGB);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.BlendEqAlpha);
        glGetBooleanv(GL_COLOR_WRITEMASK, s.ColorMask.data());

        glGetBooleanv(GL_DEPTH_WRITEMASK, &s.DepthWriteMask);
        glGetIntegerv(GL_DEPTH_FUNC, &s.DepthFunc);
        glGetIntegerv(GL_CULL_FACE_MODE, &s.CullFaceMode);

        glGetIntegerv(GL_STENCIL_FUNC, &s.StencilFunc);
        glGetIntegerv(GL_STENCIL_REF, &s.StencilRef);
        glGetIntegerv(GL_STENCIL_VALUE_MASK, &s.StencilValueMask);
        glGetIntegerv(GL_STENCIL_WRITEMASK, &s.StencilWriteMask);
        glGetIntegerv(GL_STENCIL_FAIL, &s.StencilFail);
        glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL, &s.StencilPassDepthFail);
        glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS, &s.StencilPassDepthPass);

        glGetIntegerv(GL_CURRENT_PROGRAM, &s.CurrentProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.VertexArrayBinding);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.ArrayBufferBinding);
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.ElementArrayBufferBinding);

        glGetIntegerv(GL_ACTIVE_TEXTURE, &s.ActiveTexture);
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &s.UniformBuffer);
        s.Textures.clear();
        s.Uniforms.clear();
    }

    // Capture lazily, once per list. Native slots are dense even for sparse logical sets.
    void OpenGLCommandList::SaveTextureUnit(uint32_t unit)
    {
        while (m_Saved.Textures.size() <= unit)
        {
            const auto i = static_cast<GLuint>(m_Saved.Textures.size());
            auto& state = m_Saved.Textures.emplace_back();
            glGetIntegeri_v(GL_TEXTURE_BINDING_2D, i, &state.Texture);
            glGetIntegeri_v(GL_SAMPLER_BINDING, i, &state.Sampler);
        }
    }

    void OpenGLCommandList::SaveUniformBinding(uint32_t slot)
    {
        while (m_Saved.Uniforms.size() <= slot)
        {
            const auto i = static_cast<GLuint>(m_Saved.Uniforms.size());
            auto& state = m_Saved.Uniforms.emplace_back();
            glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, i, &state.Buffer);
            glGetInteger64i_v(GL_UNIFORM_BUFFER_START, i, &state.Offset);
            glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE, i, &state.Size);
        }
    }

    void OpenGLCommandList::RestoreState() const
    {
        const StateSnapshot& s = m_Saved;
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)s.Framebuffer);
        glViewport(s.Viewport[0], s.Viewport[1], s.Viewport[2], s.Viewport[3]);
        glScissor(s.ScissorBox[0], s.ScissorBox[1], s.ScissorBox[2], s.ScissorBox[3]);
        if (s.BlendEnabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        if (s.DepthTestEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        if (s.ScissorEnabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
        if (s.StencilEnabled) glEnable(GL_STENCIL_TEST); else glDisable(GL_STENCIL_TEST);
        if (s.CullEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
        if (s.DepthBiasEnabled) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(s.DepthBiasSlope, s.DepthBiasUnits);

        glBlendFuncSeparate((GLenum)s.BlendSrcRGB, (GLenum)s.BlendDstRGB, (GLenum)s.BlendSrcAlpha, (GLenum)s.BlendDstAlpha);
        glBlendEquationSeparate((GLenum)s.BlendEqRGB, (GLenum)s.BlendEqAlpha);
        glColorMask(s.ColorMask[0], s.ColorMask[1], s.ColorMask[2], s.ColorMask[3]);
        glDepthMask(s.DepthWriteMask);
        glDepthFunc((GLenum)s.DepthFunc);
        glCullFace((GLenum)s.CullFaceMode);

        glStencilFunc((GLenum)s.StencilFunc, s.StencilRef, (GLuint)s.StencilValueMask);
        glStencilMask((GLuint)s.StencilWriteMask);
        glStencilOp((GLenum)s.StencilFail, (GLenum)s.StencilPassDepthFail, (GLenum)s.StencilPassDepthPass);

        glUseProgram((GLuint)s.CurrentProgram);
        glBindVertexArray((GLuint)s.VertexArrayBinding);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)s.ArrayBufferBinding);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)s.ElementArrayBufferBinding);

        for (uint32_t slot = 0; slot < s.Uniforms.size(); ++slot)
        {
            const auto& state = s.Uniforms[slot];
            if (state.Buffer && state.Size)
                glBindBufferRange(GL_UNIFORM_BUFFER, slot, state.Buffer, state.Offset, state.Size);
            else
                glBindBufferBase(GL_UNIFORM_BUFFER, slot, state.Buffer);
        }
        glBindBuffer(GL_UNIFORM_BUFFER, s.UniformBuffer);

        for (uint32_t unit = 0; unit < s.Textures.size(); ++unit)
        {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, s.Textures[unit].Texture);
            glBindSampler(unit, s.Textures[unit].Sampler);
        }
        glActiveTexture((GLenum)s.ActiveTexture);
    }

}
