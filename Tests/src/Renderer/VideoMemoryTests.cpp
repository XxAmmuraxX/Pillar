// The GPU memory query on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/Texture.h"

#include <string>

using namespace Pillar;
using namespace BackendTests;

namespace {

    class VideoMemoryTest : public BackendTest {};

    TEST_P(VideoMemoryTest, UseIsWithinTheBudgetAndGrowsWithTextures)
    {
        const auto* device = Renderer::GetDevice();
        const VideoMemory before = device->QueryVideoMemory();
        if (GetParam() == RendererAPI::OpenGL && !before.Used)
        {
            EXPECT_EQ(before.Budget, 0u);
            GTEST_SKIP() << "this OpenGL driver does not tell";
        }
        EXPECT_GT(before.Used, 0u);
        if (before.Budget)
            EXPECT_GT(before.Budget, before.Used);
        if (GetParam() == RendererAPI::OpenGL)
            return; // Other programs change the number too.
        // Vulkan without a graphics card reports the memory of the whole computer, and a texture
        // only counts once something is written into it.
        if (device->GetAdapterName().find("llvmpipe") != std::string::npos)
            return;

        constexpr uint64_t textureBytes = 4096ull * 4096 * 4;
        auto texture = Texture2D::Create(4096, 4096);
        ASSERT_TRUE(texture);
        EXPECT_GE(device->QueryVideoMemory().Used, before.Used + textureBytes);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, VideoMemoryTest, ::testing::ValuesIn(Backends()), BackendName);

}
