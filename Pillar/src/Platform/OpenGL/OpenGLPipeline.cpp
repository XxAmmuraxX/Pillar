#include "Platform/OpenGL/OpenGLPipeline.h"
#include "Platform/OpenGL/OpenGLState.h"

#include <glad/gl.h>

#include <utility>

namespace Pillar {

    namespace {

        GLenum ToGLCompare(CompareOp op)
        {
            switch (op)
            {
                case CompareOp::Never:          return GL_NEVER;
                case CompareOp::Less:           return GL_LESS;
                case CompareOp::LessOrEqual:    return GL_LEQUAL;
                case CompareOp::Equal:          return GL_EQUAL;
                case CompareOp::NotEqual:       return GL_NOTEQUAL;
                case CompareOp::Greater:        return GL_GREATER;
                case CompareOp::GreaterOrEqual: return GL_GEQUAL;
                case CompareOp::Always:         return GL_ALWAYS;
            }
            return GL_ALWAYS;
        }

        GLenum ToGLStencilOp(StencilOp op)
        {
            switch (op)
            {
                case StencilOp::Keep:           return GL_KEEP;
                case StencilOp::Zero:           return GL_ZERO;
                case StencilOp::Replace:        return GL_REPLACE;
                case StencilOp::IncrementClamp: return GL_INCR;
                case StencilOp::DecrementClamp: return GL_DECR;
                case StencilOp::Invert:         return GL_INVERT;
                case StencilOp::IncrementWrap:  return GL_INCR_WRAP;
                case StencilOp::DecrementWrap:  return GL_DECR_WRAP;
            }
            return GL_KEEP;
        }

        GLenum ToGLType(ShaderDataType type)
        {
            switch (type)
            {
                case ShaderDataType::Int:
                case ShaderDataType::Int2:
                case ShaderDataType::Int3:
                case ShaderDataType::Int4:    return GL_INT;
                case ShaderDataType::Bool:
                case ShaderDataType::UByte4:  return GL_UNSIGNED_BYTE;
                case ShaderDataType::Byte4:   return GL_BYTE;
                case ShaderDataType::Short4:  return GL_SHORT;
                case ShaderDataType::UShort2:
                case ShaderDataType::UShort4: return GL_UNSIGNED_SHORT;
                case ShaderDataType::Half2:
                case ShaderDataType::Half4:   return GL_HALF_FLOAT;
                case ShaderDataType::Packed10_10_10_2: return GL_INT_2_10_10_10_REV;
                default:                      return GL_FLOAT;
            }
        }

        // True if the shader declares the input as an int or uint.
        bool IsIntegerInput(const BufferElement& element)
        {
            switch (element.Type)
            {
                case ShaderDataType::Int:
                case ShaderDataType::Int2:
                case ShaderDataType::Int3:
                case ShaderDataType::Int4:
                case ShaderDataType::Bool:
                    return true;
                case ShaderDataType::Byte4:
                case ShaderDataType::UByte4:
                case ShaderDataType::Short4:
                case ShaderDataType::UShort2:
                case ShaderDataType::UShort4:
                    return !element.Normalized;
                default:
                    return false;
            }
        }

    }

    OpenGLPipeline::OpenGLPipeline(const PipelineSpecification& spec, uint32_t programID)
        : m_Specification(spec), m_ProgramID(programID)
    {
        glCreateVertexArrays(1, &m_VertexArrayID);

        // Intel's Windows driver ignores glVertexArrayAttribIFormat, so integer inputs need the
        // array bound. A pipeline can be created while a command list records; put its array back.
        GLint previousArray = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousArray);
        glBindVertexArray(m_VertexArrayID);

        GLuint attrib = 0;
        for (GLuint slot = 0; slot < m_Specification.GetVertexBufferCount(); ++slot)
        {
            const BufferLayout& layout = m_Specification.GetVertexLayout(slot);
            glVertexArrayBindingDivisor(m_VertexArrayID, slot, layout.GetRate() == VertexRate::PerInstance ? 1 : 0);

            for (const auto& element : layout)
            {
                const GLuint columns = element.Type == ShaderDataType::Mat4 ? 4 : element.Type == ShaderDataType::Mat3 ? 3 : 1;
                const auto components = static_cast<GLint>(element.GetComponentCount() / columns);
                const GLenum type = ToGLType(element.Type);
                // Packed 10-10-10-2 values are always normalized; the flag means nothing for floats.
                const GLboolean normalized = element.Normalized || type == GL_INT_2_10_10_10_REV;
                for (GLuint c = 0; c < columns; ++c, ++attrib)
                {
                    const GLuint offset = element.Offset + c * (element.Size / columns);
                    glEnableVertexArrayAttrib(m_VertexArrayID, attrib);
                    if (IsIntegerInput(element))
                        glVertexAttribIFormat(attrib, components, type, offset);
                    else
                        glVertexArrayAttribFormat(m_VertexArrayID, attrib, components, type, normalized, offset);
                    glVertexArrayAttribBinding(m_VertexArrayID, attrib, slot);
                }
            }
        }
        glBindVertexArray(static_cast<GLuint>(previousArray));
    }

    OpenGLPipeline::~OpenGLPipeline()
    {
        glDeleteVertexArrays(1, &m_VertexArrayID);
        OpenGLState::Forget();
    }

    void OpenGLPipeline::Exchange(Pipeline& other)
    {
        auto& pipeline = static_cast<OpenGLPipeline&>(other);
        std::swap(m_Specification, pipeline.m_Specification);
        std::swap(m_ProgramID, pipeline.m_ProgramID);
        std::swap(m_VertexArrayID, pipeline.m_VertexArrayID);
    }

    uint32_t OpenGLPipeline::GetPrimitiveMode() const
    {
        switch (m_Specification.Topology)
        {
            case PrimitiveTopology::Triangles:     return GL_TRIANGLES;
            case PrimitiveTopology::TriangleStrip: return GL_TRIANGLE_STRIP;
            case PrimitiveTopology::Lines:         return GL_LINES;
            case PrimitiveTopology::Patches:       return GL_PATCHES; // Of three corners, unless somebody asks for another number
        }
        return GL_TRIANGLES;
    }

    void OpenGLPipeline::Apply(uint32_t stencilReference) const
    {
        const auto& s = m_Specification;

        OpenGLState::UseProgram(m_ProgramID);
        OpenGLState::SetColorWrite(s.ColorWrite);

        OpenGLState::Enable(GL_BLEND, s.Blend != BlendMode::None);
        switch (s.Blend)
        {
            case BlendMode::None:
                break;
            case BlendMode::Alpha:
                // Alpha itself is added in full, so that the target ends up with the area covered.
                OpenGLState::SetBlendFactors(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                break;
            case BlendMode::Premultiplied:
                OpenGLState::SetBlendFactors(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                break;
            case BlendMode::Additive:
                OpenGLState::SetBlendFactors(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
                break;
        }

        OpenGLState::Enable(GL_DEPTH_TEST, s.DepthTest);
        if (s.DepthTest)
            OpenGLState::SetDepthCompare(ToGLCompare(s.DepthCompare));
        OpenGLState::SetDepthWrite(s.DepthWrite);

        OpenGLState::Enable(GL_POLYGON_OFFSET_FILL, s.DepthBiasSlope != 0.0f);
        if (s.DepthBiasSlope != 0.0f)
            OpenGLState::SetDepthBiasSlope(s.DepthBiasSlope);

        OpenGLState::Enable(GL_CULL_FACE, s.Cull != CullMode::None);
        if (s.Cull != CullMode::None)
            OpenGLState::SetCullFace(s.Cull == CullMode::Back ? GL_BACK : GL_FRONT);

        OpenGLState::Enable(GL_STENCIL_TEST, s.Stencil.Enabled);
        if (s.Stencil.Enabled)
        {
            OpenGLState::SetStencilOps(ToGLStencilOp(s.Stencil.FailOp), ToGLStencilOp(s.Stencil.DepthFailOp), ToGLStencilOp(s.Stencil.PassOp));
            OpenGLState::SetStencilWriteMask(s.Stencil.WriteMask);
            ApplyStencilReference(stencilReference);
        }

        OpenGLState::BindVertexArray(m_VertexArrayID);
    }

    void OpenGLPipeline::ApplyStencilReference(uint32_t stencilReference) const
    {
        if (m_Specification.Stencil.Enabled)
            OpenGLState::SetStencilTest(ToGLCompare(m_Specification.Stencil.Compare), stencilReference, m_Specification.Stencil.ReadMask);
    }

}
