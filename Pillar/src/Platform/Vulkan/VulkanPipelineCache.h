#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <filesystem>
#include <vector>

namespace Pillar::VK {

    // The driver's compiled pipelines, kept in a file so that later runs create them faster.
    // Every GPU has its own file, in PILLAR_CACHE_DIR or else in the user's local application
    // data. A missing, damaged or outdated file is ignored and replaced.
    class PipelineCache
    {
    public:
        void Create(VkDevice device, const VkPhysicalDeviceProperties& gpu);
        // Writes the file if this run compiled something new.
        void SaveAndDestroy(VkDevice device);

        // 0 if the file was missing or unusable.
        size_t GetLoadedBytes() const { return LoadedBytes; }

        VkPipelineCache Handle{};

        // Empty if there is nowhere to store the file.
        static std::filesystem::path FilePath(const VkPhysicalDeviceProperties& gpu);
        // Adds a checksum, because drivers may crash on data that was cut short or changed.
        static std::vector<uint8_t> Wrap(const std::vector<uint8_t>& data);
        // Returns nothing unless the file is intact and this GPU and driver wrote it.
        static std::vector<uint8_t> Unwrap(const std::vector<uint8_t>& file, const VkPhysicalDeviceProperties& gpu);

    private:
        std::filesystem::path Path;
        size_t LoadedBytes = 0;
        uint64_t LoadedHash = 0;
    };

}
