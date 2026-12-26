#pragma once

#include "Pillar/Core.h"
#include <string>
#include <memory>

namespace Pillar {

    // The source of every stage. Those that cut triangles into smaller ones can be missing, but only both.
    struct ShaderText
    {
        std::string Vertex, Control, Evaluation, Fragment;
    };

    // Compiled shader stages. Pipelines own shader selection and vertex layout.
    class PIL_API Shader
    {
    public:
        virtual ~Shader() = default;

        // Create shader from source strings
        static std::shared_ptr<Shader> Create(const std::string& vertexSrc, const std::string& fragmentSrc);
        // With Control and Evaluation, the pipeline has to use PrimitiveTopology::Patches (see GraphicsDevice::SupportsTessellation).
        static std::shared_ptr<Shader> Create(const ShaderText& text);
        
        // Create shader from file paths
        static std::shared_ptr<Shader> CreateFromFile(const std::string& vertexPath, const std::string& fragmentPath);

    protected:
        Shader() = default;
    };

}
