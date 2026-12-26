#include "VulkanDescriptorCache.h"
#include "VulkanDevice.h"
#include "VulkanPipeline.h"

#include <iterator>

namespace Pillar::VK {

    // Frames a set stays reserved for its contents. The GPU must be done with a set before it is
    // refilled; the extra frames keep sets that are bound only now and then.
    static constexpr uint64_t KeepFrames = 8;
    static_assert(KeepFrames >= FramesInFlight);

    size_t DescriptorCache::KeyHash::operator()(const Key& key) const
    {
        uint64_t hash = 14695981039346656037ull;
        for (uint64_t value : key)
        {
            hash = (hash ^ value) * 1099511628211ull;
            hash ^= hash >> 32;
        }
        return static_cast<size_t>(hash);
    }

    VkDescriptorSetLayout DescriptorCache::GetLayout(const DescriptorSetLayout& layout)
    {
        for (const auto& [known, handle] : Layouts)
            if (known == layout)
                return handle;

        std::vector<VkDescriptorSetLayoutBinding> bindings;
        for (const auto& b : layout.GetBindings())
            bindings.push_back({ b.Binding, DescriptorKind(b.Type), b.Count, StageFlags(b.Stages), nullptr });
        VkDescriptorSetLayoutCreateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        VkDescriptorSetLayout handle{};
        Check(vkCreateDescriptorSetLayout(GPU.Handle, &info, nullptr, &handle), "vkCreateDescriptorSetLayout");
        Layouts.emplace_back(layout, handle);
        return handle;
    }

    VkDescriptorSet DescriptorCache::GetSet(VkDescriptorSetLayout layout, const std::vector<Descriptor>& contents)
    {
        Wanted.clear();
        for (const auto& d : contents)
            Wanted.insert(Wanted.end(), { uint64_t(d.Compare) << 63 | uint64_t(d.Binding) << 32 | d.Element, d.Resource, d.Buffer.offset, d.Buffer.range });

        auto& [sets, byAge] = Groups[layout];
        if (auto found = sets.find(Wanted); found != sets.end())
        {
            auto& cached = found->second;
            cached.LastUse = GPU.Submissions;
            byAge.splice(byAge.end(), byAge, cached.Age);
            return cached.Handle;
        }

        CachedSet cached;
        auto oldest = byAge.empty() ? sets.end() : sets.find(*byAge.front());
        if (oldest != sets.end() && oldest->second.LastUse + KeepFrames <= GPU.Submissions)
        {
            cached.Handle = oldest->second.Handle;
            byAge.pop_front();
            sets.erase(oldest);
        }
        else
            cached.Handle = Allocate(layout);
        Fill(cached.Handle, contents);

        cached.LastUse = GPU.Submissions;
        auto added = sets.emplace(Wanted, cached).first;
        added->second.Age = byAge.insert(byAge.end(), &added->first);
        return cached.Handle;
    }

    VkDescriptorSet DescriptorCache::Allocate(VkDescriptorSetLayout layout)
    {
        for (bool fresh = Pools.empty();; fresh = true)
        {
            if (fresh)
            {
                // The last one is only allowed if the device can do it.
                VkDescriptorPoolSize capacities[] = {
                    { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096 },
                    { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1024 },
                    { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 256 },
                    { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 64 }
                };
                VkDescriptorPoolCreateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
                info.maxSets = 1024;
                info.poolSizeCount = GPU.RayTracing ? 4 : 3;
                info.pPoolSizes = capacities;
                VkDescriptorPool pool{};
                Check(vkCreateDescriptorPool(GPU.Handle, &info, nullptr, &pool), "vkCreateDescriptorPool");
                Pools.push_back(pool);
            }
            VkDescriptorSetAllocateInfo alloc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            alloc.descriptorPool = Pools.back();
            alloc.descriptorSetCount = 1;
            alloc.pSetLayouts = &layout;
            VkDescriptorSet set{};
            const auto result = vkAllocateDescriptorSets(GPU.Handle, &alloc, &set);
            if (result == VK_SUCCESS)
            {
                ++SetCount;
                return set;
            }
            if (fresh || (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL))
                Check(result, "vkAllocateDescriptorSets");
        }
    }

    void DescriptorCache::Fill(VkDescriptorSet set, const std::vector<Descriptor>& contents)
    {
        std::vector<VkWriteDescriptorSet> writes;
        writes.reserve(contents.size());
        std::vector<VkWriteDescriptorSetAccelerationStructureKHR> rays;
        rays.reserve(contents.size());
        for (const auto& d : contents)
        {
            const bool image = d.Image.imageView != VK_NULL_HANDLE;
            VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            write.dstSet = set;
            write.dstBinding = d.Binding;
            write.dstArrayElement = d.Element;
            write.descriptorCount = 1;
            write.descriptorType = image ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER :
                                   d.Storage ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            write.pImageInfo = image ? &d.Image : nullptr;
            write.pBufferInfo = image ? nullptr : &d.Buffer;
            if (d.Rays)
            {
                rays.push_back({ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR, nullptr, 1, &d.Rays });
                write.pNext = &rays.back();
                write.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
                write.pBufferInfo = nullptr;
            }
            writes.push_back(write);
        }
        vkUpdateDescriptorSets(GPU.Handle, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
        ++FillCount;
    }

    void DescriptorCache::Destroy()
    {
        for (auto pool : Pools)
            vkDestroyDescriptorPool(GPU.Handle, pool, nullptr);
        for (const auto& [layout, handle] : Layouts)
            vkDestroyDescriptorSetLayout(GPU.Handle, handle, nullptr);
        Pools.clear();
        Layouts.clear();
        Groups.clear();
    }

}
