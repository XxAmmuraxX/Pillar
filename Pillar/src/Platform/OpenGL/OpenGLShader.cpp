#include "Platform/OpenGL/OpenGLShader.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/ShaderSource.h"
#include <glad/gl.h>
#include <vector>

namespace Pillar {

    namespace {

        // Encode (set, binding) in the initial GLSL binding. Once linked, reflection
        // maps active resources to dense, non-overlapping native slots. In particular
        // a sampler array at binding 0 must not consume logical binding 1.
        const std::string& OpenGLPreamble()
        {
            static const std::string preamble =
                "#define PIL_OPENGL 1\n"
                "#define PIL_SET_COUNT " + std::to_string(PipelineLayout::MaxSets) + "\n"
                "#define PIL_TAG(s,b) (((s) >= 0 && (s) < PIL_SET_COUNT && (b) >= 0) ? ((b)*PIL_SET_COUNT+(s)) : -2)\n"
                "#define PIL_PUSH_CONSTANTS layout(std140, binding = " + std::to_string(OpenGLShader::PushConstantBinding) + ") uniform\n"
                "#define PIL_UNIFORM_BUFFER(s,b) layout(std140, binding = 1+PIL_TAG(s,b)) uniform\n"
                "#define PIL_STORAGE_BUFFER(s,b) layout(std430, binding = PIL_TAG(s,b)) readonly buffer\n"
                "#define PIL_TEXTURE(s,b) layout(binding = PIL_TAG(s,b)) uniform\n"
                "#define PIL_NONUNIFORM(index_) (index_)\n"
                "#define PIL_VERTEX_INDEX gl_VertexID\n";
            return preamble;
        }

        constexpr GLenum StageProps[] = { GL_REFERENCED_BY_VERTEX_SHADER, GL_REFERENCED_BY_FRAGMENT_SHADER, GL_REFERENCED_BY_TESS_CONTROL_SHADER,
                                          GL_REFERENCED_BY_TESS_EVALUATION_SHADER };
        // Which of them use it, in the order of the bits of ShaderStage
        ShaderStage FindStages(GLuint program, GLenum kind, GLuint index)
        {
            GLint values[4]{};
            glGetProgramResourceiv(program, kind, index, 4, StageProps, 4, nullptr, values);
            return static_cast<ShaderStage>((values[0] ? 1 : 0) | (values[1] ? 2 : 0) | (values[2] ? 4 : 0) | (values[3] ? 8 : 0));
        }

        bool Covers(ShaderStage declared, ShaderStage used)
        {
            return (static_cast<uint8_t>(declared) & static_cast<uint8_t>(used)) == static_cast<uint8_t>(used);
        }

    }

    bool OpenGLShader::ReflectResources()
    {
        constexpr uint32_t sets = PipelineLayout::MaxSets;
        GLint blocks = 0;
        glGetProgramInterfaceiv(m_RendererID, GL_UNIFORM_BLOCK, GL_ACTIVE_RESOURCES, &blocks);
        GLint maxBuffers = 0;
        glGetIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBuffers);
        GLuint bufferSlot = PushConstantBinding + 1;
        for (GLint i = 0; i < blocks; ++i)
        {
            constexpr GLenum props[] = { GL_BUFFER_BINDING, GL_BUFFER_DATA_SIZE };
            GLint values[2]{};
            glGetProgramResourceiv(m_RendererID, GL_UNIFORM_BLOCK, i, 2, props, 2, nullptr, values);
            const auto stages = FindStages(m_RendererID, GL_UNIFORM_BLOCK, i);
            const auto size = static_cast<uint32_t>(values[1]);
            if (values[0] == PushConstantBinding)
            {
                if (m_PushConstants.Size || size > PipelineLayout::MaxPushConstantSize)
                    return false;
                m_PushConstants = { size, stages };
                continue;
            }

            if (bufferSlot >= static_cast<uint32_t>(maxBuffers))
                return false;
            const auto tag = static_cast<uint32_t>(values[0] - 1);
            m_Resources.push_back({ tag % sets, tag / sets, DescriptorType::UniformBuffer, stages, bufferSlot, 1, size });
            glUniformBlockBinding(m_RendererID, i, bufferSlot++);
        }

        GLint lists = 0;
        glGetProgramInterfaceiv(m_RendererID, GL_SHADER_STORAGE_BLOCK, GL_ACTIVE_RESOURCES, &lists);
        for (GLint i = 0; i < lists; ++i)
        {
            constexpr GLenum props[] = { GL_BUFFER_BINDING, GL_BUFFER_DATA_SIZE };
            GLint values[2]{};
            glGetProgramResourceiv(m_RendererID, GL_SHADER_STORAGE_BLOCK, i, 2, props, 2, nullptr, values);
            const auto tag = static_cast<uint32_t>(values[0]);
            m_Resources.push_back({ tag % sets, tag / sets, DescriptorType::StorageBuffer, FindStages(m_RendererID, GL_SHADER_STORAGE_BLOCK, i),
                                    static_cast<uint32_t>(i), 1, static_cast<uint32_t>(values[1]) });
            glShaderStorageBlockBinding(m_RendererID, i, i);
        }

        GLint uniforms = 0;
        glGetProgramInterfaceiv(m_RendererID, GL_UNIFORM, GL_ACTIVE_RESOURCES, &uniforms);
        GLint nextUnit = 0;
        for (GLint i = 0; i < uniforms; ++i)
        {
            constexpr GLenum props[] = { GL_BLOCK_INDEX, GL_TYPE, GL_LOCATION, GL_ARRAY_SIZE };
            GLint values[4]{};
            glGetProgramResourceiv(m_RendererID, GL_UNIFORM, i, 4, props, 4, nullptr, values);
            if (values[0] != -1)
                continue; // Block members were reflected above.
            if ((values[1] != GL_SAMPLER_2D && values[1] != GL_SAMPLER_2D_SHADOW && values[1] != GL_SAMPLER_2D_MULTISAMPLE) || values[2] < 0)
                return false;

            GLint initialUnit = 0;
            glGetUniformiv(m_RendererID, values[2], &initialUnit);
            const auto tag = static_cast<uint32_t>(initialUnit);
            const auto count = static_cast<uint32_t>(values[3]);
            m_Resources.push_back({ tag % sets, tag / sets, DescriptorType::SampledTexture, FindStages(m_RendererID, GL_UNIFORM, i),
                                    static_cast<uint32_t>(nextUnit), count, 0 });
            std::vector<GLint> units(count);
            for (auto& unit : units)
                unit = nextUnit++;
            glProgramUniform1iv(m_RendererID, values[2], values[3], units.data());
        }

        for (size_t i = 0; i < m_Resources.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                if (m_Resources[i].Set == m_Resources[j].Set && m_Resources[i].Binding == m_Resources[j].Binding)
                    return false;
        return true;
    }

    bool OpenGLShader::Matches(const PipelineLayout& layout) const
    {
        // OpenGL reports the size of a std140 block rounded up to 16 bytes.
        if (m_PushConstants.Size > (layout.PushConstants.Size + 15) / 16 * 16 ||
            !Covers(layout.PushConstants.Stages, m_PushConstants.Stages))
            return false;

        for (const auto& resource : m_Resources)
        {
            if (resource.Set >= layout.Sets.size())
                return false;
            const auto* binding = layout.Sets[resource.Set].Find(resource.Binding);
            // Drivers may optimize unused trailing elements out of sampler arrays.
            if (!binding || resource.Type != binding->Type || binding->Count < resource.Count ||
                !Covers(binding->Stages, resource.Stages))
                return false;
        }
        return true;
    }

    // Returns 0 if it isn't valid.
    static GLuint Compile(GLenum stage, const char* name, const std::string& text)
    {
        const std::string prepared = ShaderSource::InjectPreamble(text, OpenGLPreamble());
        const GLuint shader = glCreateShader(stage);
        const GLchar* source = prepared.c_str();
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);

        GLint isCompiled = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &isCompiled);
        if (isCompiled == GL_TRUE)
            return shader;
        GLint maxLength = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &maxLength);
        std::vector<GLchar> infoLog(maxLength + 1);
        glGetShaderInfoLog(shader, maxLength, &maxLength, infoLog.data());
        glDeleteShader(shader);
        PIL_CORE_ERROR("{} shader compilation failed!", name);
        PIL_CORE_ERROR("{0}", infoLog.data());
        return 0;
    }

    OpenGLShader::OpenGLShader(const ShaderText& text)
    {
        const struct { GLenum Stage; const char* Name; const std::string& Text; } stages[] = {
            { GL_VERTEX_SHADER, "Vertex", text.Vertex },
            { GL_TESS_CONTROL_SHADER, "Control", text.Control },
            { GL_TESS_EVALUATION_SHADER, "Evaluation", text.Evaluation },
            { GL_FRAGMENT_SHADER, "Fragment", text.Fragment },
        };
        const GLuint program = glCreateProgram();
        bool isValid = true;
        for (const auto& stage : stages)
        {
            if (stage.Text.empty() && stage.Stage != GL_VERTEX_SHADER && stage.Stage != GL_FRAGMENT_SHADER)
                continue;
            const GLuint shader = Compile(stage.Stage, stage.Name, stage.Text);
            if (!shader)
            {
                isValid = false;
                break;
            }
            glAttachShader(program, shader);
            glDeleteShader(shader); // As soon as the program no longer needs it
        }
        if (!isValid)
        {
            glDeleteProgram(program);
            return;
        }
        glLinkProgram(program);

        GLint isLinked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
        GLuint attached[4];
        GLsizei count = 0;
        glGetAttachedShaders(program, 4, &count, attached);
        for (GLsizei i = 0; i < count; ++i)
            glDetachShader(program, attached[i]);
        if (isLinked == GL_FALSE)
        {
            GLint maxLength = 0;
            glGetProgramiv(program, GL_INFO_LOG_LENGTH, &maxLength);
            std::vector<GLchar> infoLog(maxLength + 1);
            glGetProgramInfoLog(program, maxLength, &maxLength, infoLog.data());
            glDeleteProgram(program);
            PIL_CORE_ERROR("Shader link failed!");
            PIL_CORE_ERROR("{0}", infoLog.data());
            return;
        }

        m_RendererID = program;
        if (!ReflectResources())
        {
            PIL_CORE_ERROR("Shader has conflicting bindings or unsupported resources");
            glDeleteProgram(m_RendererID);
            m_RendererID = 0;
            return;
        }

        PIL_CORE_INFO("OpenGL Shader created successfully (ID: {0})", m_RendererID);
    }

    OpenGLShader::~OpenGLShader()
    {
        glDeleteProgram(m_RendererID);
    }

}
