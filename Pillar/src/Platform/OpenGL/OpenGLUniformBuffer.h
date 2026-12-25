#pragma once

#include "Pillar/Renderer/StorageBuffer.h"
#include "Pillar/Renderer/UniformBuffer.h"
#include "Platform/OpenGL/OpenGLDynamicBuffer.h"
#include <cstdint>

namespace Pillar {

    class OpenGLUniformBuffer : public UniformBuffer
    {
    public:
        OpenGLUniformBuffer(OpenGLGraphicsDevice& device, uint32_t size) : m_Data(device, size) {}

        void SetData(const void* data, uint32_t size, uint32_t offset = 0) override;

        uint32_t GetSize() const override { return m_Data.GetSize(); }
        const OpenGLDynamicBuffer& GetData() const { return m_Data; }

    private:
        OpenGLDynamicBuffer m_Data;
    };

    class OpenGLStorageBuffer : public StorageBuffer
    {
    public:
        OpenGLStorageBuffer(OpenGLGraphicsDevice& device, uint32_t size) : m_Data(device, size) {}

        void SetData(const void* data, uint32_t size, uint32_t offset = 0) override;

        uint32_t GetSize() const override { return m_Data.GetSize(); }
        const OpenGLDynamicBuffer& GetData() const { return m_Data; }

    private:
        OpenGLDynamicBuffer m_Data;
    };

}
