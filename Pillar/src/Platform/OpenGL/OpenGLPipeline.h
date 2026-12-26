#pragma once

#include "Pillar/Renderer/Pipeline.h"

#include <cstdint>

namespace Pillar {

    class OpenGLPipeline : public Pipeline
    {
    public:
        OpenGLPipeline(const PipelineSpecification& spec, uint32_t programID);
        ~OpenGLPipeline() override;

        OpenGLPipeline(const OpenGLPipeline&) = delete;
        OpenGLPipeline& operator=(const OpenGLPipeline&) = delete;

        const PipelineSpecification& GetSpecification() const override { return m_Specification; }
        void Exchange(Pipeline& other) override;

        // Applies all fixed-function state, binds the shader and the pipeline's vertex array.
        void Apply(uint32_t stencilReference) const;
        void ApplyStencilReference(uint32_t stencilReference) const;

        uint32_t GetVertexArrayID() const { return m_VertexArrayID; }
        uint32_t GetPrimitiveMode() const;

    private:
        PipelineSpecification m_Specification;
        uint32_t m_ProgramID; // Owned by m_Specification.ShaderProgram.
        uint32_t m_VertexArrayID = 0;
    };

}
