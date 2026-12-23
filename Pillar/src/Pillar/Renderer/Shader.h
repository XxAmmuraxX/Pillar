#pragma once

#include "Pillar/Core.h"
#include <string>
#include <memory>

namespace Pillar {

    // Compiled shader stages. Pipelines own shader selection and vertex layout.
    class PIL_API Shader
    {
    public:
        virtual ~Shader() = default;

        // Create shader from source strings
        static std::shared_ptr<Shader> Create(const std::string& vertexSrc, const std::string& fragmentSrc);
        
        // Create shader from file paths
        static std::shared_ptr<Shader> CreateFromFile(const std::string& vertexPath, const std::string& fragmentPath);

    protected:
        Shader() = default;
    };

}
