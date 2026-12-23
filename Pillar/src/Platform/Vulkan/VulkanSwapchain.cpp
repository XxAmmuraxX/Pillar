#include "VulkanResources.h"
#include "Pillar/Window.h"
#include <algorithm>

namespace Pillar::VK {

    WindowChain::WindowChain(Device& gpu, Window& window) : GPU(gpu), Host(window)
    {
        uint32_t count = 0;
        Check(vkGetPhysicalDeviceSurfaceFormatsKHR(GPU.Physical, GPU.Surface, &count, nullptr), "surface formats");
        std::vector<VkSurfaceFormatKHR> formats(count);
        Check(vkGetPhysicalDeviceSurfaceFormatsKHR(GPU.Physical, GPU.Surface, &count, formats.data()), "surface formats");
        for (auto format : formats)
        {
            if (format.format == VK_FORMAT_B8G8R8A8_UNORM || format.format == VK_FORMAT_R8G8B8A8_UNORM)
            {
                Format = format.format;
                ColorSpace = format.colorSpace;
                break;
            }
        }
        if (Format == VK_FORMAT_UNDEFINED)
            throw std::runtime_error("Vulkan requires an RGBA8 or BGRA8 UNORM surface");
        try { Rebuild(); }
        catch (...) { Release(); throw; }
    }

    WindowChain::~WindowChain() { Release(); }

    void WindowChain::Release()
    {
        Depth.clear();
        for (auto view : Views)
            vkDestroyImageView(GPU.Handle, view, nullptr);
        for (auto semaphore : Finished)
            vkDestroySemaphore(GPU.Handle, semaphore, nullptr);
        for (auto semaphore : Available)
            vkDestroySemaphore(GPU.Handle, semaphore, nullptr);
        vkDestroySwapchainKHR(GPU.Handle, Handle, nullptr);
        Handle = VK_NULL_HANDLE;
        Available.fill(VK_NULL_HANDLE);
        Finished.clear();
        Views.clear();
        Images.clear();
    }

    static VkPresentModeKHR ChooseMode(const Device& gpu, std::initializer_list<VkPresentModeKHR> bestFirst)
    {
        uint32_t count = 0;
        Check(vkGetPhysicalDeviceSurfacePresentModesKHR(gpu.Physical, gpu.Surface, &count, nullptr), "present modes");
        std::vector<VkPresentModeKHR> modes(count);
        Check(vkGetPhysicalDeviceSurfacePresentModesKHR(gpu.Physical, gpu.Surface, &count, modes.data()), "present modes");
        for (auto mode : bestFirst)
            if (std::find(modes.begin(), modes.end(), mode) != modes.end())
                return mode;
        return VK_PRESENT_MODE_FIFO_KHR; // The only one that every GPU has.
    }

    PresentMode WindowChain::GetPresentMode() const
    {
        switch (Mode)
        {
            case VK_PRESENT_MODE_IMMEDIATE_KHR: return PresentMode::Immediate;
            case VK_PRESENT_MODE_MAILBOX_KHR: return PresentMode::Mailbox;
            default: return PresentMode::VSync;
        }
    }

    bool WindowChain::Rebuild()
    {
        auto size = Host.GetFramebufferSize();
        if (size.IsEmpty())
            return false;
        VkSurfaceCapabilitiesKHR caps{};
        Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(GPU.Physical, GPU.Surface, &caps), "surface capabilities");
        if (caps.currentExtent.width == UINT32_MAX)
        {
            size.Width = std::clamp(size.Width, caps.minImageExtent.width, caps.maxImageExtent.width);
            size.Height = std::clamp(size.Height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        else
            size = { caps.currentExtent.width, caps.currentExtent.height };
        if (size.IsEmpty())
            return false;

        GPU.WaitIdle();
        Release();
        VSync = Host.IsVSync();
        Uncapped = m_Uncapped;
        if (Uncapped)
            Mode = ChooseMode(GPU, { VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR });
        else if (VSync)
            Mode = VK_PRESENT_MODE_FIFO_KHR;
        else
            Mode = ChooseMode(GPU, { VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR });
        MinImages = std::max(2u, caps.minImageCount);
        uint32_t count = MinImages + 1;
        if (caps.maxImageCount)
            count = std::min(count, caps.maxImageCount);

        VkSwapchainCreateInfoKHR info{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
        info.surface = GPU.Surface;
        info.minImageCount = count;
        info.imageFormat = Format;
        info.imageColorSpace = ColorSpace;
        info.imageExtent = { size.Width, size.Height };
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = Mode;
        info.clipped = VK_TRUE;

        Check(vkCreateSwapchainKHR(GPU.Handle, &info, nullptr, &Handle), "vkCreateSwapchainKHR");
        Check(vkGetSwapchainImagesKHR(GPU.Handle, Handle, &count, nullptr), "swapchain images");
        Images.resize(count);
        Check(vkGetSwapchainImagesKHR(GPU.Handle, Handle, &count, Images.data()), "swapchain images");
        VkSemaphoreCreateInfo semaphore{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        for (auto& available : Available)
            Check(vkCreateSemaphore(GPU.Handle, &semaphore, nullptr, &available), "vkCreateSemaphore");
        Finished.resize(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            Views.push_back(CreateView(GPU, Images[i], Format, VK_IMAGE_ASPECT_COLOR_BIT));
            Check(vkCreateSemaphore(GPU.Handle, &semaphore, nullptr, &Finished[i]), "vkCreateSemaphore");
        }
        for (uint32_t i = 0; i < count; ++i)
            Depth.push_back(std::make_unique<Image>(GPU, size, GPU.FormatOf(GetFormats().DepthStencil),
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_NULL_HANDLE));
        Extent = size;
        Dirty = false;
        return true;
    }

    FrameResult WindowChain::Acquire()
    {
        const auto size = Host.GetFramebufferSize();
        if (size.IsEmpty())
            return FrameResult::Skipped;
        if (Dirty || VSync != Host.IsVSync() || Uncapped != m_Uncapped || size.Width != Extent.Width || size.Height != Extent.Height)
        {
            if (!Rebuild())
                return FrameResult::Skipped;
        }
        const auto result = vkAcquireNextImageKHR(GPU.Handle, Handle, UINT64_MAX, Available[GPU.FrameIndex()], VK_NULL_HANDLE, &Index);
        Dirty = result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR;
        if (result == VK_ERROR_OUT_OF_DATE_KHR)
            return FrameResult::Skipped;
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
            return FrameResult::Error;
        FirstPass = true;
        Acquired = true;
        return FrameResult::Success;
    }

    FrameResult WindowChain::Present()
    {
        if (!Acquired)
            return FrameResult::Error;
        VkPresentInfoKHR info{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &Finished[Index];
        info.swapchainCount = 1;
        info.pSwapchains = &Handle;
        info.pImageIndices = &Index;
        auto result = vkQueuePresentKHR(GPU.Queue, &info);
        Acquired = false;
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        {
            Dirty = true;
            return FrameResult::Skipped;
        }
        return result == VK_SUCCESS ? FrameResult::Success : FrameResult::Error;
    }

    void WindowChain::Abort()
    {
        // Recreate the acquired image and its signaled semaphore before reusing either.
        Acquired = false;
        Dirty = true;
    }

}
