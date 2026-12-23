#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Logger.h"
#include <vector>

#ifdef PIL_WINDOWS
    #include <windows.h>
#endif

namespace Pillar {

    namespace
    {
        std::filesystem::path PathFromUtf8(const std::string& path)
        {
            return std::filesystem::u8path(path);
        }

        std::string PathToUtf8(const std::filesystem::path& path)
        {
            return path.u8string();
        }
    }

    std::filesystem::path AssetManager::s_AssetsDirectory = "";
    std::shared_ptr<Texture2D> AssetManager::s_MissingTexture = nullptr;

    std::filesystem::path AssetManager::GetExecutableDirectory()
    {
#ifdef PIL_WINDOWS
        wchar_t buffer[32768]{};
        GetModuleFileNameW(NULL, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])));
        std::filesystem::path exePath(buffer);
        return exePath.parent_path();
#else
        // For other platforms, implement platform-specific code
        return std::filesystem::current_path();
#endif
    }

    std::string AssetManager::GetAssetPath(const std::string& relativePath)
    {
        // Initialize assets directory if not set
        if (s_AssetsDirectory.empty())
        {
            // First try to find Sandbox/assets in the workspace (for development)
            std::filesystem::path exeDir = GetExecutableDirectory();
            
            // Navigate up to find workspace root: bin/Debug-x64/Sandbox -> ../../..
            std::filesystem::path workspaceRoot = exeDir.parent_path().parent_path().parent_path();
            std::filesystem::path sandboxAssets = workspaceRoot / "Sandbox" / "assets";
            
            if (std::filesystem::exists(sandboxAssets))
            {
                s_AssetsDirectory = sandboxAssets;
                PIL_CORE_INFO("AssetManager: Using workspace assets directory: {0}", s_AssetsDirectory.u8string());
            }
            else
            {
                // Fallback to assets next to executable (for distribution)
                s_AssetsDirectory = exeDir / "assets";
                PIL_CORE_INFO("AssetManager: Using executable assets directory: {0}", s_AssetsDirectory.u8string());
            }
        }

        // First, check if the path exists as-is (absolute or already correct relative)
        std::filesystem::path directPath = PathFromUtf8(relativePath);
        if (std::filesystem::exists(directPath))
        {
            PIL_CORE_TRACE("AssetManager: Found asset at direct path: {0}", directPath.u8string());
            return PathToUtf8(directPath);
        }

        // Check in assets directory
        std::filesystem::path assetsPath = s_AssetsDirectory / PathFromUtf8(relativePath);
        if (std::filesystem::exists(assetsPath))
        {
            PIL_CORE_TRACE("AssetManager: Found asset at: {0}", assetsPath.u8string());
            return PathToUtf8(assetsPath);
        }

        // If it's a texture, check in textures subdirectory
        std::filesystem::path texturesPath = s_AssetsDirectory / "textures" / PathFromUtf8(relativePath);
        if (std::filesystem::exists(texturesPath))
        {
            PIL_CORE_TRACE("AssetManager: Found texture at: {0}", texturesPath.u8string());
            return PathToUtf8(texturesPath);
        }

        // Asset not found, log warning and return original path
        PIL_CORE_WARN("AssetManager: Could not find asset '{0}'. Searched in:", relativePath);
        PIL_CORE_WARN("  - {0}", directPath.u8string());
        PIL_CORE_WARN("  - {0}", assetsPath.u8string());
        PIL_CORE_WARN("  - {0}", texturesPath.u8string());
        
        return relativePath;
    }

    std::string AssetManager::GetTexturePath(const std::string& textureName)
    {
        // Initialize assets directory if not set
        if (s_AssetsDirectory.empty())
        {
            // First try to find Sandbox/assets in the workspace (for development)
            std::filesystem::path exeDir = GetExecutableDirectory();
            
            // Navigate up to find workspace root: bin/Debug-x64/Sandbox -> ../../..
            std::filesystem::path workspaceRoot = exeDir.parent_path().parent_path().parent_path();
            std::filesystem::path sandboxAssets = workspaceRoot / "Sandbox" / "assets";
            
            if (std::filesystem::exists(sandboxAssets))
            {
                s_AssetsDirectory = sandboxAssets;
                PIL_CORE_INFO("AssetManager: Using workspace assets directory: {0}", s_AssetsDirectory.u8string());
            }
            else
            {
                // Fallback to assets next to executable (for distribution)
                s_AssetsDirectory = exeDir / "assets";
                PIL_CORE_INFO("AssetManager: Using executable assets directory: {0}", s_AssetsDirectory.u8string());
            }
        }

        // First check if the path exists as-is
        std::filesystem::path directPath = PathFromUtf8(textureName);
        if (std::filesystem::exists(directPath))
        {
            PIL_CORE_TRACE("AssetManager: Found texture at direct path: {0}", directPath.u8string());
            return PathToUtf8(directPath);
        }

        // Check in assets/textures directory
        std::filesystem::path texturesPath = s_AssetsDirectory / "textures" / PathFromUtf8(textureName);
        if (std::filesystem::exists(texturesPath))
        {
            PIL_CORE_TRACE("AssetManager: Found texture at: {0}", texturesPath.u8string());
            return PathToUtf8(texturesPath);
        }

        // Check in root assets directory as fallback
        std::filesystem::path assetsPath = s_AssetsDirectory / PathFromUtf8(textureName);
        if (std::filesystem::exists(assetsPath))
        {
            PIL_CORE_TRACE("AssetManager: Found texture at: {0}", assetsPath.u8string());
            return PathToUtf8(assetsPath);
        }

        // Texture not found
        PIL_CORE_WARN("AssetManager: Could not find texture '{0}'. Searched in:", textureName);
        PIL_CORE_WARN("  - {0}", directPath.u8string());
        PIL_CORE_WARN("  - {0}", texturesPath.u8string());
        PIL_CORE_WARN("  - {0}", assetsPath.u8string());
        
        return textureName;
    }

    std::string AssetManager::GetAudioPath(const std::string& audioName)
    {
        // Initialize assets directory if not set
        if (s_AssetsDirectory.empty())
        {
            std::filesystem::path exeDir = GetExecutableDirectory();
            std::filesystem::path workspaceRoot = exeDir.parent_path().parent_path().parent_path();
            std::filesystem::path sandboxAssets = workspaceRoot / "Sandbox" / "assets";

            if (std::filesystem::exists(sandboxAssets))
            {
                s_AssetsDirectory = sandboxAssets;
                PIL_CORE_INFO("AssetManager: Using workspace assets directory: {0}", s_AssetsDirectory.u8string());
            }
            else
            {
                s_AssetsDirectory = exeDir / "assets";
                PIL_CORE_INFO("AssetManager: Using executable assets directory: {0}", s_AssetsDirectory.u8string());
            }
        }

        std::filesystem::path directPath = PathFromUtf8(audioName);
        if (std::filesystem::exists(directPath))
        {
            PIL_CORE_TRACE("AssetManager: Found audio at direct path: {0}", directPath.u8string());
            return PathToUtf8(directPath);
        }

        std::filesystem::path audioPath = s_AssetsDirectory / "audio" / PathFromUtf8(audioName);
        if (std::filesystem::exists(audioPath))
        {
            PIL_CORE_TRACE("AssetManager: Found audio at: {0}", audioPath.u8string());
            return PathToUtf8(audioPath);
        }

        std::filesystem::path sfxPath = s_AssetsDirectory / "audio" / "sfx" / PathFromUtf8(audioName);
        if (std::filesystem::exists(sfxPath))
        {
            PIL_CORE_TRACE("AssetManager: Found audio at: {0}", sfxPath.u8string());
            return PathToUtf8(sfxPath);
        }

        std::filesystem::path musicPath = s_AssetsDirectory / "audio" / "music" / PathFromUtf8(audioName);
        if (std::filesystem::exists(musicPath))
        {
            PIL_CORE_TRACE("AssetManager: Found audio at: {0}", musicPath.u8string());
            return PathToUtf8(musicPath);
        }

        std::filesystem::path assetsPath = s_AssetsDirectory / PathFromUtf8(audioName);
        if (std::filesystem::exists(assetsPath))
        {
            PIL_CORE_TRACE("AssetManager: Found audio at: {0}", assetsPath.u8string());
            return PathToUtf8(assetsPath);
        }

        PIL_CORE_WARN("AssetManager: Could not find audio '{0}'. Searched in:", audioName);
        PIL_CORE_WARN("  - {0}", directPath.u8string());
        PIL_CORE_WARN("  - {0}", audioPath.u8string());
        PIL_CORE_WARN("  - {0}", sfxPath.u8string());
        PIL_CORE_WARN("  - {0}", musicPath.u8string());
        PIL_CORE_WARN("  - {0}", assetsPath.u8string());

        return audioName;
    }

    std::string AssetManager::GetSFXPath(const std::string& sfxName)
    {
        if (s_AssetsDirectory.empty())
        {
            GetAssetsDirectory();
        }

        std::filesystem::path directPath = PathFromUtf8(sfxName);
        if (std::filesystem::exists(directPath))
        {
            return PathToUtf8(directPath);
        }

        std::filesystem::path sfxPath = s_AssetsDirectory / "audio" / "sfx" / PathFromUtf8(sfxName);
        if (std::filesystem::exists(sfxPath))
        {
            PIL_CORE_TRACE("AssetManager: Found SFX at: {0}", sfxPath.u8string());
            return PathToUtf8(sfxPath);
        }

        return GetAudioPath(sfxName);
    }

    std::string AssetManager::GetMusicPath(const std::string& musicName)
    {
        if (s_AssetsDirectory.empty())
        {
            GetAssetsDirectory();
        }

        std::filesystem::path directPath = PathFromUtf8(musicName);
        if (std::filesystem::exists(directPath))
        {
            return PathToUtf8(directPath);
        }

        std::filesystem::path musicPath = s_AssetsDirectory / "audio" / "music" / PathFromUtf8(musicName);
        if (std::filesystem::exists(musicPath))
        {
            PIL_CORE_TRACE("AssetManager: Found music at: {0}", musicPath.u8string());
            return PathToUtf8(musicPath);
        }

        return GetAudioPath(musicName);
    }

    std::string AssetManager::GetShaderPath(const std::string& shaderName)
    {
        // For shaders, we need to check:
        // 1. Direct path (if absolute or already correct)
        // 2. Pillar/src/Pillar/Renderer/Shaders/ (source tree for development)
        // 3. assets/shaders/ relative to executable (for SDK distribution)
        // 4. assets/shaders/ via AssetManager (for Sandbox)
        
        std::filesystem::path directPath = PathFromUtf8(shaderName);
        if (std::filesystem::exists(directPath))
        {
            PIL_CORE_TRACE("AssetManager: Found shader at direct path: {0}", directPath.u8string());
            return PathToUtf8(directPath);
        }

        // Try source tree location (for development)
        std::filesystem::path exeDir = GetExecutableDirectory();
        std::filesystem::path workspaceRoot = exeDir.parent_path().parent_path().parent_path();
        std::filesystem::path sourceShaderPath = workspaceRoot / "Pillar" / "src" / "Pillar" / "Renderer" / "Shaders" / PathFromUtf8(shaderName);
        
        if (std::filesystem::exists(sourceShaderPath))
        {
            PIL_CORE_TRACE("AssetManager: Found shader in source tree: {0}", sourceShaderPath.u8string());
            return PathToUtf8(sourceShaderPath);
        }

        // Try SDK-style location: assets/ next to executable or one level up
        // For SDK: executable is at <SDK>/editor/PillarEditor.exe, shaders at <SDK>/assets/shaders/
        std::filesystem::path sdkShaderPath = exeDir.parent_path() / "assets" / "shaders" / PathFromUtf8(shaderName);
        if (std::filesystem::exists(sdkShaderPath))
        {
            PIL_CORE_TRACE("AssetManager: Found shader in SDK assets: {0}", sdkShaderPath.u8string());
            return PathToUtf8(sdkShaderPath);
        }

        // Try assets/shaders/ next to executable (alternative SDK layout)
        std::filesystem::path localShaderPath = exeDir / "assets" / "shaders" / PathFromUtf8(shaderName);
        if (std::filesystem::exists(localShaderPath))
        {
            PIL_CORE_TRACE("AssetManager: Found shader in local assets: {0}", localShaderPath.u8string());
            return PathToUtf8(localShaderPath);
        }

        // Try assets/shaders/ via standard AssetManager directory (for Sandbox)
        if (s_AssetsDirectory.empty())
        {
            GetAssetsDirectory();
        }

        std::filesystem::path assetsShaderPath = s_AssetsDirectory / "shaders" / PathFromUtf8(shaderName);
        if (std::filesystem::exists(assetsShaderPath))
        {
            PIL_CORE_TRACE("AssetManager: Found shader in assets: {0}", assetsShaderPath.u8string());
            return PathToUtf8(assetsShaderPath);
        }

        // Shader not found
        PIL_CORE_WARN("AssetManager: Could not find shader '{0}'. Searched in:", shaderName);
        PIL_CORE_WARN("  - {0}", directPath.u8string());
        PIL_CORE_WARN("  - {0}", sourceShaderPath.u8string());
        PIL_CORE_WARN("  - {0}", sdkShaderPath.u8string());
        PIL_CORE_WARN("  - {0}", localShaderPath.u8string());
        PIL_CORE_WARN("  - {0}", assetsShaderPath.u8string());

        return shaderName;
    }

    void AssetManager::SetAssetsDirectory(const std::string& path)
    {
        s_AssetsDirectory = PathFromUtf8(path);
        PIL_CORE_INFO("AssetManager: Assets directory changed to: {0}", s_AssetsDirectory.u8string());
        if (AssetRegistry::Get().IsOpen())
            AssetRegistry::Get().Open(s_AssetsDirectory);
    }

    std::string AssetManager::GetAssetsDirectory()
    {
        if (s_AssetsDirectory.empty())
        {
            // First try to find Sandbox/assets in the workspace (for development)
            std::filesystem::path exeDir = GetExecutableDirectory();
            
            // Navigate up to find workspace root: bin/Debug-x64/Sandbox -> ../../..
            std::filesystem::path workspaceRoot = exeDir.parent_path().parent_path().parent_path();
            std::filesystem::path sandboxAssets = workspaceRoot / "Sandbox" / "assets";
            
            if (std::filesystem::exists(sandboxAssets))
            {
                s_AssetsDirectory = sandboxAssets;
            }
            else
            {
                // Fallback to assets next to executable
                s_AssetsDirectory = exeDir / "assets";
            }
        }
        return PathToUtf8(s_AssetsDirectory);
    }

    void AssetManager::InitializeMissingTexture()
    {
        if (s_MissingTexture)
            return; // Already initialized

        PIL_CORE_INFO("AssetManager: Creating missing texture placeholder...");

        // Create 64x64 pink/black checkerboard texture
        const uint32_t width = 64;
        const uint32_t height = 64;
        const uint32_t checkSize = 8; // 8x8 pixel checks
        std::vector<uint8_t> pixels(width * height * 4);

        for (uint32_t y = 0; y < height; ++y)
        {
            for (uint32_t x = 0; x < width; ++x)
            {
                // Determine if this pixel is in a "pink" or "black" check
                bool isPink = ((x / checkSize) + (y / checkSize)) % 2 == 0;

                uint32_t index = (y * width + x) * 4;
                if (isPink)
                {
                    pixels[index + 0] = 255; // R
                    pixels[index + 1] = 0;   // G
                    pixels[index + 2] = 255; // B
                    pixels[index + 3] = 255; // A
                }
                else
                {
                    pixels[index + 0] = 0;   // R
                    pixels[index + 1] = 0;   // G
                    pixels[index + 2] = 0;   // B
                    pixels[index + 3] = 255; // A
                }
            }
        }

        // Create texture from pixel data
        s_MissingTexture = Texture2D::Create(width, height);
        if (!s_MissingTexture)
            return;
        s_MissingTexture->SetData(pixels.data(), width * height * 4);

        PIL_CORE_INFO("AssetManager: Missing texture created (64x64 pink/black checkerboard)");
    }

    void AssetManager::ReleaseMissingTexture()
    {
        // The registry's textures must be gone before the device is, too.
        AssetRegistry::Get().ReleaseGraphics();
        s_MissingTexture.reset();
    }

    std::shared_ptr<Texture2D> AssetManager::GetMissingTexture()
    {
        if (!s_MissingTexture)
        {
            InitializeMissingTexture();
        }
        return s_MissingTexture;
    }

}
