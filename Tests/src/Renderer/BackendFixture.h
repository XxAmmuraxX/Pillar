#pragma once
// Runs a renderer test once per built backend and reads back pixels.

#include <gtest/gtest.h>

#include "Pillar/Window.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Platform/OpenGL/OpenGLFramebuffer.h"
#ifdef PIL_VULKAN
#include "Platform/Vulkan/VulkanResources.h"
#endif

#include <glad/gl.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace BackendTests {

    using Color = std::array<uint8_t, 4>;

    // Both framebuffer and pixel coordinates have a bottom-left origin.
    inline Color ReadPixel(Pillar::Framebuffer& target, int x, int y)
    {
        using namespace Pillar;
        Color pixel{};
        if (Renderer::GetAPI() == RendererAPI::OpenGL)
        {
            std::vector<Color> data(target.GetWidth() * target.GetHeight());
            glGetTextureImage(static_cast<OpenGLFramebuffer&>(target).GetOpenGLColorAttachmentID(), 0, GL_RGBA,
                GL_UNSIGNED_BYTE, static_cast<GLsizei>(data.size() * sizeof(Color)), data.data());
            return data[y * target.GetWidth() + x];
        }
#ifdef PIL_VULKAN
        auto& image = *static_cast<VK::Target&>(target).Color;
        auto& gpu = image.GPU;
        VK::Buffer readback(gpu, VK_BUFFER_USAGE_TRANSFER_DST_BIT, sizeof(Color));
        {
            auto cmd = gpu.UploadCommands();
            VK::Transition(cmd, image.Handle, VK_IMAGE_ASPECT_COLOR_BIT,
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            VkBufferImageCopy copy{};
            copy.imageOffset = { x, y, 0 };
            copy.imageExtent = { 1, 1, 1 };
            copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            vkCmdCopyImageToBuffer(cmd, image.Handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.Handle, 1, &copy);
            VK::Transition(cmd, image.Handle, VK_IMAGE_ASPECT_COLOR_BIT,
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        gpu.WaitIdle();
        readback.Read(pixel.data(), sizeof(Color));
#endif
        return pixel;
    }

    inline std::vector<Pillar::RendererAPI> Backends()
    {
        std::vector<Pillar::RendererAPI> backends{ Pillar::RendererAPI::OpenGL };
        if (Pillar::GraphicsDevice::IsBackendBuilt(Pillar::RendererAPI::Vulkan))
            backends.push_back(Pillar::RendererAPI::Vulkan);
        return backends;
    }

    inline std::string BackendName(const ::testing::TestParamInfo<Pillar::RendererAPI>& info)
    {
        return info.param == Pillar::RendererAPI::Vulkan ? "Vulkan" : "OpenGL";
    }

    class BackendTest : public ::testing::TestWithParam<Pillar::RendererAPI>
    {
    protected:
        std::unique_ptr<Pillar::Window> Host;

        void SetUp() override
        {
            Pillar::WindowProps props("Pillar backend test", 160, 128, false);
            props.API = GetParam();
#ifdef PIL_VULKAN
            Pillar::VK::Device::ValidationErrors = 0;
#endif
            Host = Pillar::Window::Create(props);
            ASSERT_TRUE(Host);
            ASSERT_TRUE(Pillar::Renderer::Init(*Host));
        }

        void TearDown() override
        {
            Pillar::Renderer::Shutdown();
            Host.reset();
#ifdef PIL_VULKAN
            EXPECT_EQ(Pillar::VK::Device::ValidationErrors.load(), 0u);
#endif
        }
    };

}
