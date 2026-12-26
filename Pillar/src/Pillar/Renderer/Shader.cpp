#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/LiveShaders.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/AssetManager.h"
#include <fstream>

namespace Pillar {

    static std::string ReadFileToString(const std::string& filepath)
    {
        std::string result;
        std::ifstream in(filepath, std::ios::in | std::ios::binary);
        if (in)
        {
            in.seekg(0, std::ios::end);
            size_t size = in.tellg();
            if (size != -1)
            {
                result.resize(size);
                in.seekg(0, std::ios::beg);
                in.read(&result[0], size);
            }
            else
            {
                PIL_CORE_ERROR("Could not read from file '{0}'", filepath);
            }
        }
        else
        {
            PIL_CORE_ERROR("Could not open file '{0}'", filepath);
        }
        return result;
    }

    std::shared_ptr<Shader> Shader::Create(const std::string& vertexSrc, const std::string& fragmentSrc)
    {
        auto* device = Renderer::GetDevice();
        auto shader = device ? device->CreateShader(LiveShaders::GetNewest(vertexSrc), LiveShaders::GetNewest(fragmentSrc)) : nullptr;
        LiveShaders::Remember(shader, vertexSrc, fragmentSrc);
        return shader;
    }

    std::shared_ptr<Shader> Shader::CreateFromFile(const std::string& vertexPath, const std::string& fragmentPath)
    {
        if (!Renderer::IsInitialized())
            return nullptr;

        // Resolve paths using AssetManager's shader-specific path resolution
        std::string vertexFullPath = AssetManager::GetShaderPath(vertexPath);
        std::string fragmentFullPath = AssetManager::GetShaderPath(fragmentPath);

        PIL_CORE_INFO("Loading vertex shader from: {0}", vertexFullPath);
        PIL_CORE_INFO("Loading fragment shader from: {0}", fragmentFullPath);

        std::string vertexSrc = ReadFileToString(vertexFullPath);
        std::string fragmentSrc = ReadFileToString(fragmentFullPath);

        if (vertexSrc.empty() || fragmentSrc.empty())
        {
            PIL_CORE_ERROR("Failed to load shader files!");
            return nullptr;
        }

        return Create(vertexSrc, fragmentSrc);
    }

}
