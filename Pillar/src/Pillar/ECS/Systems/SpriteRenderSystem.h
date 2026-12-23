#pragma once

#include "System.h"

namespace Pillar {

	// Draws the scene's sprites in the order of their ZIndex. Call it between
	// Renderer2D::BeginScene and EndScene. SceneRenderer draws meshes as well.
	class SpriteRenderSystem : public System
	{
	public:
		void OnUpdate(float dt) override;
	};

} // namespace Pillar
