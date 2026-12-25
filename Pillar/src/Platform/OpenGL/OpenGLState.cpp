#include "Platform/OpenGL/OpenGLState.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Renderer.h"

#include <glad/gl.h>
#include <array>
#include <cstring>
#include <optional>
#include <vector>

namespace Pillar {

    namespace {

        template<size_t Count>
        using Values = std::optional<std::array<uint32_t, Count>>;

        // Empty means not known.
        struct Memory
        {
            Values<1> Framebuffer, ColorWrite, DepthWrite, DepthCompare, CullFace, StencilWriteMask, Program, VertexArray, IndexBuffer;
            Values<1> Blend, Cull, DepthTest, ScissorTest, StencilTest, DepthBias, DepthBiasSlope;
            Values<2> Viewport;
            Values<3> StencilOps, StencilFunction;
            Values<4> Scissor, BlendFactors;
            std::array<Values<3>, PipelineSpecification::MaxVertexBuffers> VertexBuffers;
        };
        Memory s_Known;
        std::vector<Values<2>> s_Textures;
        std::vector<Values<3>> s_Uniforms, s_Storage;

        // True if OpenGL has to be told.
        template<size_t Count>
        bool Changes(Values<Count>& known, const std::array<uint32_t, Count>& value)
        {
            if (known == value && Renderer::GetFrameOptions().StateCache)
                return false;
            known = value;
            return true;
        }

        template<typename T>
        T& At(std::vector<T>& values, uint32_t index)
        {
            if (index >= values.size())
                values.resize(index + 1);
            return values[index];
        }

        Values<1>& Capability(uint32_t capability)
        {
            switch (capability)
            {
                case GL_BLEND:        return s_Known.Blend;
                case GL_CULL_FACE:    return s_Known.Cull;
                case GL_DEPTH_TEST:   return s_Known.DepthTest;
                case GL_SCISSOR_TEST: return s_Known.ScissorTest;
                case GL_POLYGON_OFFSET_FILL: return s_Known.DepthBias;
                default:              return s_Known.StencilTest;
            }
        }

    }

    void OpenGLState::Forget()
    {
        s_Known = {};
        s_Textures.clear();
        s_Uniforms.clear();
        s_Storage.clear();
    }

    void OpenGLState::BindFramebuffer(uint32_t framebuffer)
    {
        if (Changes(s_Known.Framebuffer, { framebuffer }))
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    }

    void OpenGLState::SetViewport(uint32_t width, uint32_t height)
    {
        if (Changes(s_Known.Viewport, { width, height }))
            glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    void OpenGLState::Enable(uint32_t capability, bool enabled)
    {
        if (Changes(Capability(capability), { enabled }))
            enabled ? glEnable(capability) : glDisable(capability);
    }

    void OpenGLState::SetScissor(int32_t x, int32_t y, int32_t width, int32_t height)
    {
        if (Changes(s_Known.Scissor, { uint32_t(x), uint32_t(y), uint32_t(width), uint32_t(height) }))
            glScissor(x, y, width, height);
    }

    void OpenGLState::SetColorWrite(bool enabled)
    {
        if (Changes(s_Known.ColorWrite, { enabled }))
            glColorMask(enabled, enabled, enabled, enabled);
    }

    void OpenGLState::SetBlendFactors(uint32_t source, uint32_t target, uint32_t sourceAlpha, uint32_t targetAlpha)
    {
        if (!Changes(s_Known.BlendFactors, { source, target, sourceAlpha, targetAlpha }))
            return;
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(source, target, sourceAlpha, targetAlpha);
    }

    void OpenGLState::SetDepthWrite(bool enabled)
    {
        if (Changes(s_Known.DepthWrite, { enabled }))
            glDepthMask(enabled);
    }

    void OpenGLState::SetDepthCompare(uint32_t function)
    {
        if (Changes(s_Known.DepthCompare, { function }))
            glDepthFunc(function);
    }

    void OpenGLState::SetDepthBiasSlope(float slope)
    {
        uint32_t bits = 0;
        std::memcpy(&bits, &slope, sizeof(bits));
        if (Changes(s_Known.DepthBiasSlope, { bits }))
            glPolygonOffset(slope, 0.0f);
    }

    void OpenGLState::SetCullFace(uint32_t face)
    {
        if (Changes(s_Known.CullFace, { face }))
            glCullFace(face);
    }

    void OpenGLState::SetStencilOps(uint32_t fail, uint32_t depthFail, uint32_t pass)
    {
        if (Changes(s_Known.StencilOps, { fail, depthFail, pass }))
            glStencilOp(fail, depthFail, pass);
    }

    void OpenGLState::SetStencilTest(uint32_t function, uint32_t reference, uint32_t mask)
    {
        if (Changes(s_Known.StencilFunction, { function, reference, mask }))
            glStencilFunc(function, static_cast<GLint>(reference), mask);
    }

    void OpenGLState::SetStencilWriteMask(uint32_t mask)
    {
        if (Changes(s_Known.StencilWriteMask, { mask }))
            glStencilMask(mask);
    }

    void OpenGLState::UseProgram(uint32_t program)
    {
        if (Changes(s_Known.Program, { program }))
            glUseProgram(program);
    }

    void OpenGLState::BindVertexArray(uint32_t vertexArray)
    {
        if (!Changes(s_Known.VertexArray, { vertexArray }))
            return;
        glBindVertexArray(vertexArray);
        s_Known.VertexBuffers = {};
        s_Known.IndexBuffer = {};
    }

    void OpenGLState::BindVertexBuffer(uint32_t slot, uint32_t buffer, uint32_t offset, uint32_t stride)
    {
        if (Changes(s_Known.VertexBuffers[slot], { buffer, offset, stride }))
            glBindVertexBuffer(slot, buffer, offset, static_cast<GLsizei>(stride));
    }

    void OpenGLState::BindIndexBuffer(uint32_t buffer)
    {
        if (Changes(s_Known.IndexBuffer, { buffer }))
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffer);
    }

    void OpenGLState::BindTexture(uint32_t unit, uint32_t texture, uint32_t sampler)
    {
        if (!Changes(At(s_Textures, unit), { texture, sampler }))
            return;
        glBindSampler(unit, sampler);
        glBindTextureUnit(unit, texture);
    }

    void OpenGLState::BindUniforms(uint32_t slot, uint32_t buffer, uint32_t offset, uint32_t size)
    {
        if (Changes(At(s_Uniforms, slot), { buffer, offset, size }))
            glBindBufferRange(GL_UNIFORM_BUFFER, slot, buffer, offset, size);
    }

    void OpenGLState::BindStorage(uint32_t slot, uint32_t buffer, uint32_t offset, uint32_t size)
    {
        if (Changes(At(s_Storage, slot), { buffer, offset, size }))
            glBindBufferRange(GL_SHADER_STORAGE_BUFFER, slot, buffer, offset, size);
    }

}
