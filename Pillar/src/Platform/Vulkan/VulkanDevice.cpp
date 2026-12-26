#include "VulkanDevice.h"
#include "VulkanRays.h"
#include "VulkanCommandList.h"
#include "VulkanResources.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Window.h"
#include "Pillar/Logger.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstring>
#include "Platform/Environment.h"

namespace Pillar::VK {

    static VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data, void*)
    {
        if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        {
            ++Device::ValidationErrors;
            PIL_CORE_ERROR("Vulkan validation: {}", data->pMessage);
        }
        else
            PIL_CORE_WARN("Vulkan validation: {}", data->pMessage);
        return VK_FALSE;
    }

    Device::Device(Window& window)
    {
        try { Initialize(window); }
        catch (...) { Destroy(); throw; }
    }

    DepthFormats ChooseDepthFormats(const std::function<bool(VkFormat)>& supported)
    {
        auto first = [&](VkFormat preferred, VkFormat fallback) {
            return supported(preferred) ? preferred : supported(fallback) ? fallback : VK_FORMAT_UNDEFINED;
        };
        return { first(VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32),
                 first(VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT) };
    }

    void Device::Initialize(Window& window)
    {
        uint32_t count = 0;
        auto required = glfwGetRequiredInstanceExtensions(&count);
        if (!required)
            throw std::runtime_error("GLFW could not find a Vulkan surface provider");

        std::vector<const char*> extensions(required, required + count);
        const char* validation = "VK_LAYER_KHRONOS_validation";
        const bool validate = ReadEnvironmentVariable("PILLAR_VULKAN_VALIDATION") == "1";
        if (validate)
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

        VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
        app.pApplicationName = "Pillar";
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo instance{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        instance.pApplicationInfo = &app;
        instance.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        instance.ppEnabledExtensionNames = extensions.data();
        instance.enabledLayerCount = validate ? 1 : 0;
        instance.ppEnabledLayerNames = &validation;
        Check(vkCreateInstance(&instance, nullptr, &Instance), "vkCreateInstance");
        if (validate)
        {
            VkDebugUtilsMessengerCreateInfoEXT info{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
            info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                               VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            info.pfnUserCallback = DebugMessage;
            auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(Instance, "vkCreateDebugUtilsMessengerEXT"));
            if (!create)
                throw std::runtime_error("Vulkan debug utils unavailable");
            Check(create(Instance, &info, nullptr, &Debug), "vkCreateDebugUtilsMessengerEXT");
        }
        Check(glfwCreateWindowSurface(Instance, static_cast<GLFWwindow*>(window.GetNativeWindow()), nullptr, &Surface),
              "glfwCreateWindowSurface");

        Check(vkEnumeratePhysicalDevices(Instance, &count, nullptr), "vkEnumeratePhysicalDevices");
        std::vector<VkPhysicalDevice> devices(count);
        Check(vkEnumeratePhysicalDevices(Instance, &count, devices.data()), "vkEnumeratePhysicalDevices");
        std::vector<const char*> deviceExtensions{ VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME };
        const auto preferred = PrefersIntegratedGpu() ? VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU
                                                      : VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        int best = 0;
        for (auto gpu : devices)
        {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(gpu, &props);
            if (props.apiVersion < VK_API_VERSION_1_3 || props.limits.maxPerStageDescriptorSamplers < 32 ||
                props.limits.maxPerStageDescriptorSampledImages < 32 || props.limits.minUniformBufferOffsetAlignment > 256 ||
                props.limits.minStorageBufferOffsetAlignment > 256)
                continue;
            VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
            VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13 };
            VkPhysicalDeviceFeatures2 features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f12 };
            vkGetPhysicalDeviceFeatures2(gpu, &features);
            if (!f13.dynamicRendering || !f12.shaderSampledImageArrayNonUniformIndexing ||
                !features.features.shaderSampledImageArrayDynamicIndexing)
                continue;

            const auto supports = [gpu](VkFormat format, VkFormatFeatureFlags uses) {
                VkFormatProperties properties{};
                vkGetPhysicalDeviceFormatProperties(gpu, format, &properties);
                return (properties.optimalTilingFeatures & uses) == uses;
            };
            const auto depths = ChooseDepthFormats([&](VkFormat format) {
                return supports(format, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT);
            });
            // Drawing into R11G11B10F is optional in Vulkan, though every desktop GPU can.
            if (!depths.Depth || !depths.DepthStencil ||
                !supports(FormatOf(RenderFormat::R11G11B10F), VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT))
                continue;
            vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr);
            std::vector<VkExtensionProperties> available(count);
            vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, available.data());
            const auto offers = [&](const char* name) {
                return std::any_of(available.begin(), available.end(),
                    [&](const auto& extension) { return std::strcmp(name, extension.extensionName) == 0; });
            };
            if (!std::all_of(deviceExtensions.begin(), deviceExtensions.end(), offers))
                continue;

            vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
            std::vector<VkQueueFamilyProperties> families(count);
            vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());
            for (uint32_t i = 0; i < count; ++i)
            {
                VkBool32 present = false;
                vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, Surface, &present);
                int score = props.deviceType == preferred ? 2 : 1;
                if (present && (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && score > best)
                {
                    Physical = gpu;
                    Family = i;
                    Depths = depths;
                    TimestampBits = families[i].timestampValidBits;
                    MemoryBudget = offers(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
                    RayTracing = offers(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && offers(VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
                                 offers(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
                    best = score;
                }
            }
        }
        if (!Physical)
            throw std::runtime_error("No compatible Vulkan 1.3 graphics and presentation device");
        VkPhysicalDeviceDriverProperties driver{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
        VkPhysicalDeviceProperties2 props{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver };
        vkGetPhysicalDeviceProperties2(Physical, &props);
        Limits = props.properties.limits;
        AdapterName = props.properties.deviceName;
        VkFormatProperties packed{};
        vkGetPhysicalDeviceFormatProperties(Physical, VK_FORMAT_A2B10G10R10_SNORM_PACK32, &packed);
        PackedNormals = (packed.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT) != 0;
        PIL_CORE_INFO("Graphics device: {} (Vulkan, {} {})", AdapterName, driver.driverName, driver.driverInfo);

        const float priority = 1.0f;
        VkDeviceQueueCreateInfo queue{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
        queue.queueFamilyIndex = Family;
        queue.queueCount = 1;
        queue.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
        f13.dynamicRendering = true;
        f13.shaderDemoteToHelperInvocation = true; // What "discard" in a shader compiles to
        VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13 };
        f12.shaderSampledImageArrayNonUniformIndexing = true;
        VkPhysicalDeviceFeatures base{};
        base.shaderSampledImageArrayDynamicIndexing = true;
        VkPhysicalDeviceFeatures available{};
        vkGetPhysicalDeviceFeatures(Physical, &available);
        base.samplerAnisotropy = available.samplerAnisotropy;
        Anisotropy = available.samplerAnisotropy;
        base.tessellationShader = available.tessellationShader;
        Tessellation = available.tessellationShader;
        base.textureCompressionBC = available.textureCompressionBC;
        CompressedTextures = available.textureCompressionBC;
        VkPhysicalDeviceRayQueryFeaturesKHR rayQueries{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
        VkPhysicalDeviceAccelerationStructureFeaturesKHR boxes{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &rayQueries };
        if (RayTracing)
        {
            VkPhysicalDeviceVulkan12Features offered{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &boxes };
            VkPhysicalDeviceFeatures2 features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &offered };
            vkGetPhysicalDeviceFeatures2(Physical, &features);
            // Turning them off is for finding out what a game looks like on other graphics cards.
            RayTracing = boxes.accelerationStructure && rayQueries.rayQuery && offered.bufferDeviceAddress && ReadEnvironmentVariable("PILLAR_RAYS") != "0";
            VkPhysicalDeviceAccelerationStructurePropertiesKHR limits{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR };
            VkPhysicalDeviceProperties2 properties{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &limits };
            vkGetPhysicalDeviceProperties2(Physical, &properties);
            RayScratchAlignment = std::max<VkDeviceSize>(limits.minAccelerationStructureScratchOffsetAlignment, 16);
        }
        if (RayTracing)
        {
            f12.bufferDeviceAddress = true;
            boxes = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR, &rayQueries };
            boxes.accelerationStructure = true;
            f13.pNext = &boxes;
            for (const char* name : { VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, VK_KHR_RAY_QUERY_EXTENSION_NAME, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME })
                deviceExtensions.push_back(name);
        }
        VkDeviceCreateInfo device{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f12 };
        device.pEnabledFeatures = &base;
        device.queueCreateInfoCount = 1;
        device.pQueueCreateInfos = &queue;
        if (MemoryBudget)
            deviceExtensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        device.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
        device.ppEnabledExtensionNames = deviceExtensions.data();
        Check(vkCreateDevice(Physical, &device, nullptr, &Handle), "vkCreateDevice");
        vkGetDeviceQueue(Handle, Family, 0, &Queue);
        Pipelines.Create(Handle, props.properties);

        VkCommandPoolCreateInfo pool{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
        pool.queueFamilyIndex = Family;
        CreateAllocator();
        if (RayTracing)
            RayParts = std::make_unique<RayMeshes>(*this);
        VkFenceCreateInfo fence{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        VkQueryPoolCreateInfo queries{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
        queries.queryType = VK_QUERY_TYPE_TIMESTAMP;
        queries.queryCount = MaxTimestamps;
        for (auto& frame : Frames)
        {
            Check(vkCreateQueryPool(Handle, &queries, nullptr, &frame.Timestamps), "vkCreateQueryPool");
            Check(vkCreateCommandPool(Handle, &pool, nullptr, &frame.Pool), "vkCreateCommandPool");
            Check(vkCreateFence(Handle, &fence, nullptr, &frame.Fence), "vkCreateFence");
        }
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        Check(vkCreateCommandPool(Handle, &pool, nullptr, &UploadPool), "vkCreateCommandPool");

        Chain = std::make_unique<WindowChain>(*this, window);
    }

    Device::~Device() { Destroy(); }

    void Device::Destroy()
    {
        if (Handle)
        {
            // Unsubmitted work has no consumers left at shutdown.
            Recording = false;
            Page.reset();
            Upload = VK_NULL_HANDLE;
            vkDeviceWaitIdle(Handle);
            RayParts.reset();
            WaitIdle();
            Chain.reset();
            for (auto& frame : Frames)
            {
                vkDestroyQueryPool(Handle, frame.Timestamps, nullptr);
                vkDestroyFence(Handle, frame.Fence, nullptr);
                vkDestroyCommandPool(Handle, frame.Pool, nullptr);
            }
            Descriptors.Destroy();
            Pipelines.SaveAndDestroy(Handle);
            for (auto& [settings, sampler] : Samplers)
                vkDestroySampler(Handle, sampler, nullptr);
            for (auto& [filter, sampler] : TargetSamplers)
                vkDestroySampler(Handle, sampler, nullptr);
            vkDestroySampler(Handle, CompareSampler, nullptr);
            vkDestroyCommandPool(Handle, UploadPool, nullptr);
            DestroyAllocator();
            vkDestroyDevice(Handle, nullptr);
        }
        if (Surface)
            vkDestroySurfaceKHR(Instance, Surface, nullptr);
        if (Debug)
        {
            auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(Instance, "vkDestroyDebugUtilsMessengerEXT"));
            destroy(Instance, Debug, nullptr);
        }
        if (Instance)
            vkDestroyInstance(Instance, nullptr);
    }

    static VkCommandBuffer Allocate(VkDevice device, VkCommandPool pool)
    {
        VkCommandBufferAllocateInfo info{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        info.commandPool = pool;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        info.commandBufferCount = 1;
        VkCommandBuffer result{};
        Check(vkAllocateCommandBuffers(device, &info, &result), "vkAllocateCommandBuffers");
        return result;
    }

    VkCommandBuffer Device::UploadCommands()
    {
        if (!Upload)
        {
            auto cmd = Allocate(Handle, UploadPool);
            VkCommandBufferBeginInfo begin{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            Check(vkBeginCommandBuffer(cmd, &begin), "begin uploads");
            Upload = cmd;
        }
        return Upload;
    }

    VkCommandBuffer Device::FinishUploads()
    {
        auto cmd = Upload;
        if (cmd)
        {
            Check(vkEndCommandBuffer(cmd), "end uploads");
            // Queue both the page and the command buffer for the same fence as their consumers.
            Page.reset();
            PageUsed = 0;
            PendingRetired.emplace_back([this, cmd] { vkFreeCommandBuffers(Handle, UploadPool, 1, &cmd); });
            Upload = VK_NULL_HANDLE;
        }
        return cmd;
    }

    static void ReleaseRetired(std::vector<std::function<void()>>& retired)
    {
        for (auto& destroy : retired)
            destroy();
        retired.clear();
    }

    void Device::Complete(Frame& frame)
    {
        if (!frame.Pending)
            return;
        Check(vkWaitForFences(Handle, 1, &frame.Fence, VK_TRUE, UINT64_MAX), "wait for frame");
        Finish(frame);
    }

    // The GPU no longer uses anything that belongs to the frame.
    void Device::Finish(Frame& frame)
    {
        frame.Pending = false;
        for (auto& [memory, result] : frame.PixelReads)
        {
            result->Data.resize(memory->Size);
            memory->Read(result->Data.data(), memory->Size);
        }
        frame.PixelReads.clear();
        ReleaseRetired(frame.Retired);
    }

    void Device::ReadAfterFrame(std::unique_ptr<Buffer> memory, std::shared_ptr<PixelReadback> result)
    {
        PendingPixelReads.push_back({ std::move(memory), std::move(result) });
    }

    void Device::WaitForFrames()
    {
        for (auto& frame : Frames)
            Complete(frame);
    }

    bool Device::BeginFrame()
    {
        auto& frame = Frames[Current];
        Complete(frame);
        frame.NextCommand = 0;
        frame.TimestampCount = 0;
        Check(vkResetCommandPool(Handle, frame.Pool, 0), "vkResetCommandPool");
        Recording = true;
        return true;
    }

    void Device::WriteTimestamp(VkCommandBuffer commands, uint32_t index)
    {
        if (!TimestampBits)
            return;
        auto& frame = Frames[Current];
        // The renderer's opening pass writes first and is submitted first, so the reset
        // runs before every other write in this frame.
        if (!frame.TimestampCount)
            vkCmdResetQueryPool(commands, frame.Timestamps, 0, MaxTimestamps);
        vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, frame.Timestamps, index);
        frame.TimestampCount = std::max(frame.TimestampCount, index + 1);
    }

    bool Device::PollTimestamps(GpuTimestamps& result)
    {
        // BeginFrame already waited for this slot's previous frame, so its results are ready.
        auto& frame = Frames[Current];
        if (!frame.TimedFrame)
            return false;

        std::vector<uint64_t> ticks(frame.TimedCount);
        const auto status = vkGetQueryPoolResults(Handle, frame.Timestamps, 0, frame.TimedCount,
            ticks.size() * sizeof(uint64_t), ticks.data(), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        result.Frame = frame.TimedFrame;
        frame.TimedFrame = 0;
        if (status != VK_SUCCESS)
            return false;

        // Only the low TimestampBits count, and they may wrap around during the frame.
        const uint64_t mask = TimestampBits >= 64 ? UINT64_MAX : (uint64_t(1) << TimestampBits) - 1;
        result.Milliseconds.resize(ticks.size());
        for (size_t i = 0; i < ticks.size(); ++i)
            result.Milliseconds[i] = static_cast<double>((ticks[i] - ticks[0]) & mask) * Limits.timestampPeriod * 1e-6;
        return true;
    }

    VkCommandBuffer Device::Commands()
    {
        auto& frame = Frames[Current];
        if (frame.NextCommand == frame.Commands.size())
            frame.Commands.push_back(Allocate(Handle, frame.Pool));
        return frame.Commands[frame.NextCommand++];
    }

    bool Device::Submit(CommandList& commands)
    {
        Submitted.push_back(static_cast<VulkanCommandList&>(commands).Handle);
        return true;
    }

    bool Device::EndFrame()
    {
        auto& frame = Frames[Current];
        // All transfers precede drawing on the same queue. Their barriers also order
        // repeated updates against reads from earlier frames.
        VkSubmitInfo batches[2]{};
        uint32_t count = 0;
        auto uploads = FinishUploads();
        if (uploads)
        {
            // Uploads do not depend on swapchain acquisition.
            auto& transfers = batches[count++];
            transfers.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            transfers.commandBufferCount = 1;
            transfers.pCommandBuffers = &uploads;
        }

        auto& info = batches[count++];
        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        info.commandBufferCount = static_cast<uint32_t>(Submitted.size());
        info.pCommandBuffers = Submitted.data();
        // Only writing pixels has to wait for the window's image. Vertex work can start before that.
        VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        if (Chain->Acquired)
        {
            info.waitSemaphoreCount = info.signalSemaphoreCount = 1;
            info.pWaitSemaphores = &Chain->Available[Current];
            info.pWaitDstStageMask = &stage;
            info.pSignalSemaphores = &Chain->Finished[Chain->Index];
        }

        // Reset only when submitting. A skipped or aborted acquisition never leaves
        // the next BeginFrame waiting for a fence that nobody will signal.
        if (vkResetFences(Handle, 1, &frame.Fence) != VK_SUCCESS ||
            vkQueueSubmit(Queue, count, batches, AfterSubmit ? VK_NULL_HANDLE : frame.Fence) != VK_SUCCESS)
            return false;
        if (AfterSubmit)
        {
            // ImGui submits detached viewports on this queue. Include their texture
            // reads in the lifetime of this frame without waiting on the CPU.
            AfterSubmit();
            AfterSubmit = {};
            if (vkQueueSubmit(Queue, 0, nullptr, frame.Fence) != VK_SUCCESS)
                return false;
        }

        ++Submissions;
        Submitted.clear();
        frame.Retired.swap(PendingRetired);
        frame.PixelReads.swap(PendingPixelReads);
        frame.Pending = true;
        frame.TimedCount = frame.TimestampCount;
        frame.TimedFrame = frame.TimedCount ? Renderer::GetFrameIndex() : 0;
        Recording = false;
        Current = (Current + 1) % FramesInFlight;
        return true;
    }

    void Device::AbortFrame()
    {
        AfterSubmit = {};
        Submitted.clear();
        PendingPixelReads.clear();
        Recording = false;
        if (Chain->Acquired)
            Chain->Abort();
        // Keep resource initialization even when the draw lists are discarded.
        // A minimized window with no work does not need a device-wide wait.
        if (Upload || !PendingRetired.empty())
            WaitIdle();
    }

    void Device::Retire(std::function<void()> destroy)
    {
        // Renderer releases descriptor snapshots after EndFrame. Those late releases
        // still belong to the most recently submitted frame on the graphics queue.
        auto& last = Frames[(Current + FramesInFlight - 1) % FramesInFlight];
        if (Recording || Upload)
            PendingRetired.push_back(std::move(destroy));
        else if (last.Pending)
            last.Retired.push_back(std::move(destroy));
        else
            destroy();
    }

    void Device::WaitIdle()
    {
        if (auto cmd = FinishUploads())
        {
            VkSubmitInfo info{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
            info.commandBufferCount = 1;
            info.pCommandBuffers = &cmd;
            Check(vkQueueSubmit(Queue, 1, &info, VK_NULL_HANDLE), "submit pending uploads");
        }
        vkDeviceWaitIdle(Handle);
        for (auto& frame : Frames)
            Finish(frame);
        if (!Recording)
            ReleaseRetired(PendingRetired);
    }

}
