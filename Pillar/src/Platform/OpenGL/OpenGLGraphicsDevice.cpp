#include "Platform/OpenGL/OpenGLGraphicsDevice.h"
#include "Platform/OpenGL/OpenGLBuffer.h"
#include "Platform/OpenGL/OpenGLCommandList.h"
#include "Platform/OpenGL/OpenGLFramebuffer.h"
#include "Platform/OpenGL/OpenGLPipeline.h"
#include "Platform/OpenGL/OpenGLShader.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Platform/OpenGL/OpenGLTexture.h"
#include "Platform/OpenGL/OpenGLUniformBuffer.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <algorithm>

namespace Pillar {

    OpenGLGraphicsDevice::OpenGLGraphicsDevice(Window& window)
        : m_Swapchain(window)
    {
        m_AdapterName = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        GLint depthBits = 0;
        glGetNamedFramebufferAttachmentParameteriv(0, GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE, &depthBits);
        PIL_CORE_INFO("Graphics device: {} (OpenGL {}, {}-bit window depth)", m_AdapterName,
            reinterpret_cast<const char*>(glGetString(GL_VERSION)), depthBits);

        // Match Vulkan clip space depth ([0, 1]); projections are built with GLM_FORCE_DEPTH_ZERO_TO_ONE.
        // The Y-up, bottom-left-origin convention stays OpenGL's native one (see RenderPassInfo).
        PIL_CORE_ASSERT(GLAD_GL_VERSION_4_5, "Pillar requires OpenGL 4.5 for glClipControl");
        glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);

        glCreateBuffers(1, &m_OnePushConstants);
        glNamedBufferData(m_OnePushConstants, CommandList::MaxPushConstantSize, nullptr, GL_DYNAMIC_DRAW);
    }

    OpenGLGraphicsDevice::~OpenGLGraphicsDevice()
    {
        for (GLsync end : m_FrameEnds)
            glDeleteSync(end);
        glDeleteBuffers(1, &m_OnePushConstants);
        glDeleteSamplers(1, &m_CompareSampler);
    }

    uint32_t OpenGLGraphicsDevice::GetCompareSampler()
    {
        if (!m_CompareSampler)
        {
            glCreateSamplers(1, &m_CompareSampler);
            glSamplerParameteri(m_CompareSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glSamplerParameteri(m_CompareSampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glSamplerParameteri(m_CompareSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glSamplerParameteri(m_CompareSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glSamplerParameteri(m_CompareSampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glSamplerParameteri(m_CompareSampler, GL_TEXTURE_COMPARE_FUNC, GL_GEQUAL);
        }
        return m_CompareSampler;
    }

    bool OpenGLGraphicsDevice::BeginFrame()
    {
        if (!m_Swapchain.MakeCurrent())
            return false;

        m_FramePart = (m_FramePart + 1) % FramesInFlight;
        if (GLsync& end = m_FrameEnds[m_FramePart])
        {
            constexpr GLuint64 second = 1'000'000'000;
            while (glClientWaitSync(end, GL_SYNC_FLUSH_COMMANDS_BIT, second) == GL_TIMEOUT_EXPIRED) {}
            glDeleteSync(end);
            end = nullptr;
        }
        m_PushConstantsUsed = 0;
        m_PixelReads.Poll();
        return true;
    }

    void OpenGLGraphicsDevice::MarkFrameEnd()
    {
        glDeleteSync(m_FrameEnds[m_FramePart]);
        m_FrameEnds[m_FramePart] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }

    void OpenGLGraphicsDevice::AbortFrame()
    {
        MarkFrameEnd();
        m_Timestamps.AbortFrame();
        m_PixelReads.AbortFrame();
    }

    bool OpenGLGraphicsDevice::EndFrame()
    {
        m_Timestamps.EndFrame(Renderer::GetFrameIndex());
        m_PixelReads.EndFrame();
        MarkFrameEnd();
        // Also issue offscreen work, which has no following swap to flush it.
        glFlush();
        return true;
    }

    void OpenGLGraphicsDevice::WaitIdle()
    {
        if (!m_Swapchain.MakeCurrent())
            return;
        glFinish();
        m_PixelReads.Poll();
    }

    void OpenGLGraphicsDevice::BindPushConstants(const void* data, uint32_t size)
    {
        if (!Renderer::GetFrameOptions().MappedBuffers)
        {
            glNamedBufferSubData(m_OnePushConstants, 0, size, data);
            OpenGLState::BindUniforms(OpenGLShader::PushConstantBinding, m_OnePushConstants, 0, CommandList::MaxPushConstantSize);
            return;
        }

        constexpr uint32_t stride = UniformBuffer::OffsetAlignment;
        const uint32_t capacity = m_PushConstants ? m_PushConstants->GetSize() : 0;
        if (m_PushConstantsUsed == capacity)
        {
            m_PushConstants = std::make_unique<OpenGLDynamicBuffer>(*this, std::max(capacity * 2, 256 * stride));
            m_PushConstantsUsed = 0;
        }
        m_PushConstants->Write(data, size, m_PushConstantsUsed);
        OpenGLState::BindUniforms(OpenGLShader::PushConstantBinding, m_PushConstants->GetID(),
            m_PushConstants->GetOffset() + m_PushConstantsUsed, CommandList::MaxPushConstantSize);
        m_PushConstantsUsed += stride;
    }

    VideoMemory OpenGLGraphicsDevice::QueryVideoMemory() const
    {
        if (!glfwExtensionSupported("GL_NVX_gpu_memory_info"))
            return {};
        constexpr GLenum totalAvailable = 0x9048, currentAvailable = 0x9049; // Both in KiB.
        GLint total = 0, available = 0;
        glGetIntegerv(totalAvailable, &total);
        glGetIntegerv(currentAvailable, &available);
        return { uint64_t(total - available) * 1024, uint64_t(total) * 1024 };
    }

    std::shared_ptr<VertexBuffer> OpenGLGraphicsDevice::CreateVertexBuffer(const void* vertices, uint32_t size)
    {
        return std::make_shared<OpenGLVertexBuffer>(vertices, size);
    }

    std::shared_ptr<VertexBuffer> OpenGLGraphicsDevice::CreateVertexBuffer(uint32_t size)
    {
        return std::make_shared<OpenGLVertexBuffer>(*this, size);
    }

    std::shared_ptr<IndexBuffer> OpenGLGraphicsDevice::CreateIndexBuffer(const uint32_t* indices, uint32_t count)
    {
        return std::make_shared<OpenGLIndexBuffer>(indices, count, 4);
    }

    std::shared_ptr<IndexBuffer> OpenGLGraphicsDevice::CreateIndexBuffer(const uint16_t* indices, uint32_t count)
    {
        return std::make_shared<OpenGLIndexBuffer>(indices, count, 2);
    }

    std::shared_ptr<UniformBuffer> OpenGLGraphicsDevice::CreateUniformBuffer(uint32_t size)
    {
        return std::make_shared<OpenGLUniformBuffer>(*this, size);
    }

    std::shared_ptr<StorageBuffer> OpenGLGraphicsDevice::CreateStorageBuffer(uint32_t size)
    {
        return size ? std::make_shared<OpenGLStorageBuffer>(*this, size) : nullptr;
    }

    std::shared_ptr<Texture2D> OpenGLGraphicsDevice::CreateTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings)
    {
        return std::make_shared<OpenGLTexture2D>(width, height, settings);
    }

    std::shared_ptr<Texture2D> OpenGLGraphicsDevice::CreateTextureImpl(const TextureImage& image, const TextureSettings& settings)
    {
        auto texture = std::make_shared<OpenGLTexture2D>(image.Width, image.Height, settings, image.Format);
        texture->SetLevels(image.Levels);
        return texture;
    }

    std::shared_ptr<Framebuffer> OpenGLGraphicsDevice::CreateFramebufferImpl(const FramebufferSpecification& spec)
    {
        return std::make_shared<OpenGLFramebuffer>(spec);
    }

    std::shared_ptr<Shader> OpenGLGraphicsDevice::CreateShader(const std::string& vertexSrc, const std::string& fragmentSrc)
    {
        auto shader = std::make_shared<OpenGLShader>(vertexSrc, fragmentSrc);
        return shader->GetProgramID() ? shader : nullptr;
    }

    std::shared_ptr<Pipeline> OpenGLGraphicsDevice::CreatePipelineImpl(const PipelineSpecification& spec)
    {
        const auto* shader = dynamic_cast<const OpenGLShader*>(spec.ShaderProgram.get());
        if (!shader || !shader->GetProgramID())
        {
            PIL_CORE_ERROR("Pipeline '{}' requires a valid OpenGL shader", spec.DebugName);
            return nullptr;
        }
        if (!shader->Matches(spec.Layout))
        {
            PIL_CORE_ERROR("Pipeline '{}' layout does not cover the shader resources", spec.DebugName);
            return nullptr;
        }
        return std::make_shared<OpenGLPipeline>(spec, shader->GetProgramID());
    }

    std::unique_ptr<CommandList> OpenGLGraphicsDevice::CreateCommandList()
    {
        return std::make_unique<OpenGLCommandList>(*this);
    }

}
