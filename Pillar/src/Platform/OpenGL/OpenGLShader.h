#pragma once

#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include <cstdint>

namespace Pillar {

    class OpenGLShader final : public Shader
    {
    public:
        // OpenGL emulates push constants with a dedicated std140 uniform block.
        static constexpr uint32_t PushConstantBinding = 0;

        struct Resource
        {
            uint32_t Set;
            uint32_t Binding;
            DescriptorType Type;
            ShaderStage Stages;
            uint32_t Slot;
            uint32_t Count;
            uint32_t BlockSize;
        };

        const std::vector<Resource>& GetResources() const { return m_Resources; }
        bool Matches(const PipelineLayout& layout) const;

        OpenGLShader(const std::string& vertexSrc, const std::string& fragmentSrc);
        ~OpenGLShader() override;

        OpenGLShader(const OpenGLShader&) = delete;
        OpenGLShader& operator=(const OpenGLShader&) = delete;

        uint32_t GetProgramID() const { return m_RendererID; }

    private:
        bool ReflectResources();
        std::vector<Resource> m_Resources;
        PushConstantRange m_PushConstants;
        uint32_t m_RendererID = 0;
    };

}
