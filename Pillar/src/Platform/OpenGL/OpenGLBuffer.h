#pragma once

#include "Pillar/Renderer/Buffer.h"
#include "Platform/OpenGL/OpenGLDynamicBuffer.h"
#include <cstdint>
#include <memory>

namespace Pillar {

    class OpenGLVertexBuffer : public VertexBuffer
    {
    public:
        OpenGLVertexBuffer(const void* vertices, uint32_t size);
        OpenGLVertexBuffer(OpenGLGraphicsDevice& device, uint32_t size);
        virtual ~OpenGLVertexBuffer();

        virtual void SetData(const void* data, uint32_t size, uint32_t offset = 0) override;

        virtual uint32_t GetSize() const override { return m_Size; }
        virtual bool IsDynamic() const override { return m_Dynamic != nullptr; }

        uint32_t GetRendererID() const { return m_Dynamic ? m_Dynamic->GetID() : m_RendererID; }
        // Where the vertices start for the current frame.
        uint32_t GetOffset() const { return m_Dynamic ? m_Dynamic->GetOffset() : 0; }

    private:
        uint32_t m_RendererID = 0; // Vertices that never change.
        uint32_t m_Size = 0;
        std::unique_ptr<OpenGLDynamicBuffer> m_Dynamic;
    };

    class OpenGLIndexBuffer : public IndexBuffer
    {
    public:
        OpenGLIndexBuffer(const void* indices, uint32_t count, uint32_t indexSize);
        virtual ~OpenGLIndexBuffer();

        virtual uint32_t GetCount() const override { return m_Count; }
        virtual uint32_t GetIndexSize() const override { return m_IndexSize; }

        uint32_t GetRendererID() const { return m_RendererID; }

    private:
        uint32_t m_RendererID;
        uint32_t m_Count;
        uint32_t m_IndexSize;
    };

}
