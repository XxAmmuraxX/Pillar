#include "VulkanPipelineCache.h"
#include "VulkanDevice.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/Hash.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <random>
#include <string>

namespace Pillar::VK {

    namespace {

        // A larger file has collected years of old shaders. Starting over is cheaper than loading it.
        constexpr uintmax_t MaxFileSize = 64 * 1024 * 1024;

        struct FileHeader
        {
            char Magic[8];
            uint64_t DataSize;
            uint64_t DataHash;
        };
        constexpr char Magic[8] = { 'P', 'I', 'L', 'P', 'I', 'P', 'E', '1' };

        // Wide, because the narrow variables lose letters of some user names.
        std::filesystem::path ReadEnvironmentPath(const wchar_t* name)
        {
            wchar_t* value = nullptr;
            _wdupenv_s(&value, nullptr, name);
            std::unique_ptr<wchar_t, decltype(&std::free)> storage(value, &std::free);
            return value ? value : L"";
        }

        std::vector<uint8_t> ReadFile(const std::filesystem::path& path)
        {
            std::error_code error;
            const auto size = std::filesystem::file_size(path, error);
            if (error || !size || size > MaxFileSize)
                return {};
            std::vector<uint8_t> bytes(static_cast<size_t>(size));
            std::ifstream file(path, std::ios::binary);
            if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
                return {};
            return bytes;
        }

        // Replaces the file in one step. Another game that reads or writes it at the same time
        // sees either the old or the new contents, never a mix.
        bool ReplaceFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes)
        {
            std::error_code error;
            std::filesystem::create_directories(path.parent_path(), error);
            auto temporary = path;
            temporary += "." + std::to_string(std::random_device{}()) + ".tmp";
            {
                std::ofstream file(temporary, std::ios::binary);
                file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                file.close();
                if (!file)
                    error = std::make_error_code(std::errc::io_error);
                else
                    std::filesystem::rename(temporary, path, error);
            }
            if (!error)
                return true;
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return false;
        }

    }

    std::filesystem::path PipelineCache::FilePath(const VkPhysicalDeviceProperties& gpu)
    {
        auto folder = ReadEnvironmentPath(L"PILLAR_CACHE_DIR");
        if (folder.empty())
        {
            folder = ReadEnvironmentPath(L"LOCALAPPDATA");
            if (folder.empty())
                return {};
            folder /= "Pillar";
        }
        char name[48];
        std::snprintf(name, sizeof(name), "pipelines-%04x-%04x.bin", gpu.vendorID, gpu.deviceID);
        return folder / name;
    }

    std::vector<uint8_t> PipelineCache::Wrap(const std::vector<uint8_t>& data)
    {
        FileHeader header{};
        std::memcpy(header.Magic, Magic, sizeof(Magic));
        header.DataSize = data.size();
        header.DataHash = HashBytes(data.data(), data.size());
        const auto* bytes = reinterpret_cast<const uint8_t*>(&header);
        std::vector<uint8_t> file(bytes, bytes + sizeof(header));
        file.insert(file.end(), data.begin(), data.end());
        return file;
    }

    std::vector<uint8_t> PipelineCache::Unwrap(const std::vector<uint8_t>& file, const VkPhysicalDeviceProperties& gpu)
    {
        FileHeader header;
        VkPipelineCacheHeaderVersionOne driver;
        if (file.size() < sizeof(header) + sizeof(driver))
            return {};
        std::memcpy(&header, file.data(), sizeof(header));
        const uint8_t* data = file.data() + sizeof(header);
        const size_t size = file.size() - sizeof(header);
        if (std::memcmp(header.Magic, Magic, sizeof(Magic)) != 0 || header.DataSize != size || header.DataHash != HashBytes(data, size))
            return {};

        // Drivers check this too, but not all of them do it well. The UUID changes with the driver version.
        std::memcpy(&driver, data, sizeof(driver));
        if (driver.headerVersion != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || driver.vendorID != gpu.vendorID ||
            driver.deviceID != gpu.deviceID || std::memcmp(driver.pipelineCacheUUID, gpu.pipelineCacheUUID, VK_UUID_SIZE) != 0)
            return {};
        return { data, data + size };
    }

    void PipelineCache::Create(VkDevice device, const VkPhysicalDeviceProperties& gpu)
    {
        Path = FilePath(gpu);
        const auto data = Unwrap(ReadFile(Path), gpu);

        VkPipelineCacheCreateInfo info{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
        info.initialDataSize = data.size();
        info.pInitialData = data.data();
        if (!data.empty() && vkCreatePipelineCache(device, &info, nullptr, &Handle) == VK_SUCCESS)
        {
            LoadedBytes = data.size();
            LoadedHash = HashBytes(data.data(), data.size());
            return;
        }
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        Check(vkCreatePipelineCache(device, &info, nullptr, &Handle), "vkCreatePipelineCache");
    }

    void PipelineCache::SaveAndDestroy(VkDevice device)
    {
        if (!Handle)
            return;
        size_t size = 0;
        std::vector<uint8_t> data;
        if (!Path.empty() && vkGetPipelineCacheData(device, Handle, &size, nullptr) == VK_SUCCESS)
        {
            data.resize(size);
            if (vkGetPipelineCacheData(device, Handle, &size, data.data()) != VK_SUCCESS)
                size = 0;
            data.resize(size);
        }
        vkDestroyPipelineCache(device, Handle, nullptr);
        Handle = VK_NULL_HANDLE;

        if (data.empty() || HashBytes(data.data(), data.size()) == LoadedHash)
            return;
        if (!ReplaceFile(Path, Wrap(data)))
            PIL_CORE_WARN("Could not save the Vulkan pipeline cache to {}", Path.u8string());
    }

}
