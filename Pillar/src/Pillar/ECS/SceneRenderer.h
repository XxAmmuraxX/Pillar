#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Renderer3D.h"

#include <entt/entt.hpp>

#include <optional>
#include <vector>

namespace Pillar {

	class Scene;

	// Draws the meshes and sprites of a scene together. The editor and games both use this, so
	// they show the same picture.
	//
	//   SceneRenderer::Render(scene, backgroundColor); // Through the scene's camera, to the window
	//
	// or, for another point of view or another target:
	//
	//   if (const auto view = SceneRenderer::FindCamera(scene, width / height))
	//       SceneRenderer::Render(scene, *view, pass);
	//
	// Sprites are drawn after the meshes and are hidden behind solid ones. An orthographic camera
	// shows sprites in the order of their ZIndex, as 2D games expect. A perspective camera shows
	// them from far to near, and ZIndex only decides between sprites at the same distance.
	// A sprite behind a see-through mesh covers it. The 2D lights only light sprites, and only
	// when they are drawn through Lighting2D.
	class PIL_API SceneRenderer
	{
	public:
		// What the first camera marked as primary sees.
		static std::optional<SceneView> FindCamera(Scene& scene, float aspectRatio);
		// The strongest DirectionalLightComponent that casts shadows. If none does: the strongest one, or
		// a light from above for a scene without any.
		static SceneLight FindLight(Scene& scene);

		// Records and submits everything. The pass gives the target and what to clear; its depth is
		// always cleared.
		static void Render(Scene& scene, const SceneView& view, const RenderPassInfo& pass = {});
		// Fills the window with what the scene's camera sees. Without a camera, only the background
		// is drawn, and the result is false.
		static bool Render(Scene& scene, const glm::vec4& background);

		// The steps of Render, for drawing something else in between.
		// 1. Between render passes: the meshes go into an image of the given size.
		static void PrepareMeshes(Scene& scene, const SceneView& view, CommandList& commands, Extent2D size);
		// 2. In the pass: Renderer3D::Composite.
		// 3. Inside Renderer2D::BeginScene, with Renderer2D::SetDepthTest if step 2 drew something.
		static void DrawSprites(Scene& scene, const SceneView& view);
		// The visible sprites in the order DrawSprites draws them, so the last one is on top.
		static std::vector<entt::entity> GetSpriteOrder(Scene& scene, const SceneView& view);

		// Gives the visible meshes to Renderer3D, with the number of their entity. PrepareMeshes
		// does this too. For drawing them some other way, such as Renderer3D::DrawObjectNumbers.
		static void CollectMeshes(Scene& scene);
		// Gives every LampComponent to Renderer3D, and every DirectionalLightComponent that is not
		// the sun.
		static void CollectLamps(Scene& scene);
		// Gives the SkyComponent, the FogComponent and the WetnessComponent to Renderer3D, if there are any.
		static void CollectAir(Scene& scene);
	};

} // namespace Pillar
