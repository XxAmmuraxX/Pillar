#include "Pillar/Renderer/RayScene.h"
#include "Pillar/Renderer/Renderer.h"

namespace Pillar {

    bool RayScene::IsSupported()
    {
        const GraphicsDevice* device = Renderer::GetDevice();
        return device && device->SupportsRays();
    }

    std::shared_ptr<RayScene> RayScene::Create()
    {
        GraphicsDevice* device = Renderer::GetDevice();
        return device ? device->CreateRayScene() : nullptr;
    }

}
