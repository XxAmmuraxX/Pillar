// How finished frames reach the window, on every backend.

#include "BackendFixture.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Swapchain.h"

using namespace Pillar;
using namespace BackendTests;

namespace {

    class PresentModeTest : public BackendTest
    {
    protected:
        PresentMode ModeOfNextFrame()
        {
            EXPECT_EQ(Renderer::BeginFrame({ nullptr, true }), FrameResult::Success);
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return Renderer::GetDevice()->GetSwapchain().GetPresentMode();
        }

        // The first of these that the window can show.
        PresentMode FirstOffered(std::initializer_list<PresentMode> modes)
        {
#ifdef PIL_VULKAN
            if (GetParam() == RendererAPI::Vulkan)
            {
                auto& gpu = static_cast<VK::Device&>(*Renderer::GetDevice());
                uint32_t count = 0;
                vkGetPhysicalDeviceSurfacePresentModesKHR(gpu.Physical, gpu.Surface, &count, nullptr);
                std::vector<VkPresentModeKHR> offered(count);
                vkGetPhysicalDeviceSurfacePresentModesKHR(gpu.Physical, gpu.Surface, &count, offered.data());
                for (auto mode : modes)
                    for (auto native : offered)
                        if (native == (mode == PresentMode::Mailbox ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_IMMEDIATE_KHR))
                            return mode;
                return PresentMode::VSync;
            }
#endif
            return PresentMode::Immediate;
        }
    };

    TEST_P(PresentModeTest, FollowsVSyncUnlessUncapped)
    {
        auto& swapchain = Renderer::GetDevice()->GetSwapchain();
        const auto withoutVSync = FirstOffered({ PresentMode::Mailbox, PresentMode::Immediate });
        const auto uncapped = FirstOffered({ PresentMode::Immediate, PresentMode::Mailbox });

        Host->SetVSync(true);
        EXPECT_EQ(ModeOfNextFrame(), PresentMode::VSync);
        swapchain.SetUncapped(true);
        EXPECT_EQ(ModeOfNextFrame(), uncapped);
        Host->SetVSync(false);
        EXPECT_EQ(ModeOfNextFrame(), uncapped);
        swapchain.SetUncapped(false);
        EXPECT_EQ(ModeOfNextFrame(), withoutVSync);
        Host->SetVSync(true);
        EXPECT_EQ(ModeOfNextFrame(), PresentMode::VSync);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, PresentModeTest, ::testing::ValuesIn(Backends()), BackendName);

}
