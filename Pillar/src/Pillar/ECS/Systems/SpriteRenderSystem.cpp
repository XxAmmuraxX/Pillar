#include "SpriteRenderSystem.h"
#include "Pillar/ECS/SceneRenderer.h"

namespace Pillar {

	void SpriteRenderSystem::OnUpdate(float /*dt*/)
	{
		SceneRenderer::DrawSprites(*m_Scene, SceneView());
	}

} // namespace Pillar
