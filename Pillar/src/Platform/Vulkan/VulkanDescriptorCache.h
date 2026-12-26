#pragma once

#include <vulkan/vulkan.h>
#include "Pillar/Renderer/DescriptorSet.h"

#include <cstdint>
#include <list>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Pillar::VK {

    class Device;

    // What one descriptor in a set points at: a buffer range or an image.
    struct Descriptor
    {
        uint32_t Binding = 0;
        uint32_t Element = 0;
        uint64_t Resource = 0; // Buffer::Id or Image::Id
        VkDescriptorBufferInfo Buffer{};
        VkDescriptorImageInfo Image{};
        bool Compare = false; // Read the image through the sampler that compares depths.
        bool Storage = false; // The buffer is a StorageBuffer.
        VkAccelerationStructureKHR Rays{}; // Neither a buffer nor an image, but what rays can hit
    };

    // Hands out filled descriptor sets, the same one again when the same contents come back.
    //
    // Contents are compared by resource id. Ids are never used twice, so the set of a destroyed
    // resource cannot be found again, even if Vulkan gives a new resource the old handle. Sets
    // that nobody asked for in a while are refilled with other contents.
    class DescriptorCache
    {
    public:
        explicit DescriptorCache(Device& device) : GPU(device) {}

        // Layouts live until shutdown and equal ones share a handle, so pipelines share sets too.
        VkDescriptorSetLayout GetLayout(const DescriptorSetLayout& layout);
        // The set stays valid for the frame being recorded.
        VkDescriptorSet GetSet(VkDescriptorSetLayout layout, const std::vector<Descriptor>& contents);
        void Destroy();

        // For tests: sets allocated, and how often one was filled.
        uint64_t SetCount = 0;
        uint64_t FillCount = 0;

    private:
        using Key = std::vector<uint64_t>;
        struct KeyHash
        {
            size_t operator()(const Key& key) const;
        };
        struct CachedSet
        {
            VkDescriptorSet Handle{};
            uint64_t LastUse = 0; // Device::Submissions while it was last bound.
            std::list<const Key*>::iterator Age;
        };
        struct Group
        {
            std::unordered_map<Key, CachedSet, KeyHash> Sets;
            std::list<const Key*> ByAge; // Least recently used first.
        };

        VkDescriptorSet Allocate(VkDescriptorSetLayout layout);
        void Fill(VkDescriptorSet set, const std::vector<Descriptor>& contents);

        Device& GPU;
        std::vector<std::pair<DescriptorSetLayout, VkDescriptorSetLayout>> Layouts;
        std::unordered_map<VkDescriptorSetLayout, Group> Groups;
        std::vector<VkDescriptorPool> Pools; // Only the last one has room left.
        Key Wanted;
    };

}
