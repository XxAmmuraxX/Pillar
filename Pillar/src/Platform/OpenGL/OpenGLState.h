#pragma once

#include <cstdint>

namespace Pillar {

    // Every binding and fixed-function setting that command lists change goes through here. It
    // remembers them, so that calls that would change nothing are skipped (RendererOptions::StateCache).
    // OpenGL gives the names of deleted objects to new ones: call Forget after deleting any that
    // could be bound.
    class OpenGLState
    {
    public:
        // Assume nothing from here on. Needed wherever other code may have used OpenGL.
        static void Forget();

        static void BindFramebuffer(uint32_t framebuffer);
        static void SetViewport(uint32_t width, uint32_t height);
        // GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_POLYGON_OFFSET_FILL, GL_SCISSOR_TEST or GL_STENCIL_TEST.
        static void Enable(uint32_t capability, bool enabled);
        static void SetScissor(int32_t x, int32_t y, int32_t width, int32_t height);

        static void SetColorWrite(bool enabled);
        static void SetBlendFactors(uint32_t source, uint32_t target, uint32_t sourceAlpha, uint32_t targetAlpha);
        static void SetDepthWrite(bool enabled);
        static void SetDepthCompare(uint32_t function);
        static void SetDepthBiasSlope(float slope);
        static void SetCullFace(uint32_t face);
        static void SetStencilOps(uint32_t fail, uint32_t depthFail, uint32_t pass);
        static void SetStencilTest(uint32_t function, uint32_t reference, uint32_t mask);
        static void SetStencilWriteMask(uint32_t mask);

        static void UseProgram(uint32_t program);
        static void BindVertexArray(uint32_t vertexArray);
        // Both belong to the bound vertex array.
        static void BindVertexBuffer(uint32_t slot, uint32_t buffer, uint32_t offset, uint32_t stride);
        static void BindIndexBuffer(uint32_t buffer);

        // Without a sampler object, the texture's own settings apply.
        static void BindTexture(uint32_t unit, uint32_t texture, uint32_t sampler = 0);
        static void BindUniforms(uint32_t slot, uint32_t buffer, uint32_t offset, uint32_t size);
        static void BindStorage(uint32_t slot, uint32_t buffer, uint32_t offset, uint32_t size);
    };

}
