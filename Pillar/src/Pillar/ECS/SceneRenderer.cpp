#include "SceneRenderer.h"
#include "BoneFinder.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/FogComponent.h"
#include "Pillar/ECS/Components/Rendering/WetnessComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/SkyComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/WorldTransformSystem.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/SortKeys.h"
#include "Pillar/Renderer/ViewVolume.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

namespace Pillar {

	std::optional<SceneView> SceneRenderer::FindCamera(Scene& scene, float aspectRatio)
	{
		for (auto [entity, camera, transform] : scene.GetRegistry().view<CameraComponent, TransformComponent>().each())
			if (camera.Primary)
			{
				SceneView view(CameraComponent::GetViewMatrix(scene.ComputeWorldTransform(entity)), camera.GetProjectionMatrix(aspectRatio));
				view.Exposure = camera.Exposure;
				view.Finish = camera.Finish;
				view.Corners = camera.Corners;
				view.Mirrors = camera.Mirrors;
				view.Beams = camera.Beams;
				return view;
			}
		return std::nullopt;
	}

	// Only the sun has a shadow map, so a light without shadows is only the sun if there is no other. Of
	// equally strong ones, the one that was made first stays the sun.
	static entt::entity FindSun(Scene& scene)
	{
		entt::entity sun = entt::null;
		std::pair<bool, float> best;
		for (auto [entity, light, transform] : scene.GetRegistry().view<DirectionalLightComponent, TransformComponent>().each())
		{
			const std::pair<bool, float> own(light.CastsShadows, light.Intensity * std::max({ light.Color.r, light.Color.g, light.Color.b }));
			if (sun == entt::null || own > best || (own == best && entity < sun))
			{
				sun = entity;
				best = own;
			}
		}
		return sun;
	}

	SceneLight SceneRenderer::FindLight(Scene& scene)
	{
		SceneLight result;
		const entt::entity sun = FindSun(scene);
		if (sun != entt::null)
		{
			const auto& light = scene.GetRegistry().get<DirectionalLightComponent>(sun);
			result.Direction = -glm::vec3(scene.ComputeWorldTransform(sun)[2]);
			result.Color = light.Color;
			result.Intensity = light.Intensity;
			result.AmbientColor = light.AmbientColor;
			result.AmbientIntensity = light.AmbientIntensity;
			result.CastsShadows = light.CastsShadows;
			result.ShadowDistance = light.ShadowDistance;
		}
		return result;
	}

	void SceneRenderer::CollectLamps(Scene& scene)
	{
		auto& registry = scene.GetRegistry();
		for (auto [entity, light, transform] : registry.view<LampComponent, TransformComponent>().each())
		{
			const glm::mat4 world = scene.ComputeWorldTransform(entity);
			SceneLamp lamp;
			lamp.Position = world[3];
			lamp.Direction = -glm::vec3(world[2]);
			lamp.Color = light.Color;
			lamp.Intensity = light.Intensity;
			lamp.Range = light.Range;
			lamp.Size = light.Size;
			if (light.Shape == LampShape::Spot)
			{
				lamp.InnerAngle = light.InnerAngle;
				lamp.OuterAngle = std::max(light.OuterAngle, 0.001f); // 0 would mean all around
			}
			lamp.CastsShadows = light.CastsShadows;
			lamp.ShadowStart = light.ShadowStart;
			lamp.InAir = light.InAir;
			Renderer3D::AddLamp(lamp);
		}

		if (registry.storage<DirectionalLightComponent>().size() < 2)
			return;
		const entt::entity sun = FindSun(scene);
		for (auto [entity, light, transform] : registry.view<DirectionalLightComponent, TransformComponent>().each())
		{
			if (entity == sun)
				continue;
			SceneLamp lamp;
			lamp.HasPlace = false;
			lamp.Direction = -glm::vec3(scene.ComputeWorldTransform(entity)[2]);
			lamp.Color = light.Color;
			lamp.Intensity = light.Intensity;
			Renderer3D::AddLamp(lamp);
		}
	}

	void SceneRenderer::CollectAir(Scene& scene)
	{
		auto& registry = scene.GetRegistry();
		for (auto [entity, sky] : registry.view<SkyComponent>().each())
		{
			Renderer3D::SetSky({ sky.ZenithColor, sky.HorizonColor, sky.GroundColor, sky.Intensity, sky.SunSize, sky.SunBrightness,
			                     sky.SunGlow, sky.Clouds, sky.Time });
			break;
		}
		for (auto [entity, air, transform] : registry.view<FogComponent, TransformComponent>().each())
		{
			Renderer3D::SetFog({ air.Color, air.Intensity, air.Density, scene.ComputeWorldTransform(entity)[3].y, air.Falloff, air.Start,
			                     air.Most, air.SunGlow, air.SunFocus });
			break;
		}
		for (auto [entity, rain] : registry.view<WetnessComponent>().each())
		{
			Renderer3D::SetWetness({ rain.Amount, rain.Puddles, rain.PuddleSize });
			break;
		}
	}

	void SceneRenderer::Render(Scene& scene, const SceneView& view, const RenderPassInfo& pass)
	{
		if (!Renderer::IsFrameActive())
		{
			PIL_CORE_ERROR("SceneRenderer::Render requires an active frame");
			return;
		}

		const Framebuffer* target = pass.Target ? pass.Target : Renderer::GetFrameTarget();
		const Extent2D size = target ? Extent2D{ target->GetWidth(), target->GetHeight() }
		                             : Extent2D{ Renderer::GetFrameWidth(), Renderer::GetFrameHeight() };
		const bool hasDepth = !target || IsDepthFormat(target->GetSpecification().Attachments.DepthStencil);

		auto commands = CommandList::Create();
		if (!commands || !commands->Begin())
			return;
		if (hasDepth)
			PrepareMeshes(scene, view, *commands, size);

		RenderPassInfo scenePass = pass;
		scenePass.ClearDepth = hasDepth;
		commands->BeginRenderPass(scenePass);
		const bool hasMeshes = hasDepth && Renderer3D::Composite(*commands);
		Renderer2D::BeginScene(view.GetViewProjection(), *commands);
		Renderer2D::SetDepthTest(hasMeshes);
		DrawSprites(scene, view);
		Renderer2D::EndScene();
		commands->EndRenderPass();
		commands->End();
		Renderer::Submit(*commands);
	}

	bool SceneRenderer::Render(Scene& scene, const glm::vec4& background)
	{
		const Framebuffer* target = Renderer::GetFrameTarget();
		const float width = static_cast<float>(target ? target->GetWidth() : Renderer::GetFrameWidth());
		const float height = static_cast<float>(target ? target->GetHeight() : Renderer::GetFrameHeight());
		if (width == 0.0f || height == 0.0f)
			return false; // Minimized

		RenderPassInfo pass;
		pass.Name = "Scene";
		pass.ClearColor = true;
		pass.ClearColorValue = background;
		if (const auto view = FindCamera(scene, width / height))
		{
			Render(scene, *view, pass);
			return true;
		}
		Scene nothing;
		Render(nothing, SceneView(), pass);
		return false;
	}

	void SceneRenderer::PrepareMeshes(Scene& scene, const SceneView& view, CommandList& commands, Extent2D size)
	{
		Renderer3D::BeginScene(view, FindLight(scene));
		CollectLamps(scene);
		CollectAir(scene);
		CollectMeshes(scene);
		Renderer3D::EndScene(commands, size);
	}

	void SceneRenderer::CollectMeshes(Scene& scene)
	{
		auto& registry = scene.GetRegistry();
		if (registry.storage<MeshRendererComponent>().empty())
			return;
		WorldTransformSystem::Update(scene);

		// Files can only be loaded on this thread. Whatever needs one waits here until the others are done.
		struct Unfinished { entt::entity Entity; uint32_t Part; };
		std::vector<Unfinished> unfinished;
		std::mutex unfinishedMutex;

		auto& assets = AssetRegistry::Get();
		const auto& renderers = registry.storage<MeshRendererComponent>();
		const auto& worlds = registry.storage<WorldTransformComponent>();
		BoneFinder finder(scene);
		scene.GetHierarchyVersion(); // Brings the parents up to date, which the other threads must not do.
		Renderer3D::DrawMeshes(renderers.size(), [&](MeshList& list, size_t begin, size_t end) {
			// Neighbours often look the same, and then there is no need to search again.
			AssetID meshID, materialID;
			const std::shared_ptr<Mesh>* mesh = nullptr;
			const std::shared_ptr<Material>* material = nullptr;
			std::vector<Renderer3D::Transform> bones;
			bool bends = false;
			for (size_t i = begin; i < end; ++i)
			{
				const entt::entity entity = renderers.data()[i];
				const MeshRendererComponent& renderer = renderers.rbegin()[i];
				if (!renderer.Visible || !renderer.MeshID || !worlds.contains(entity))
					continue;
				if (!mesh || renderer.MeshID != meshID)
				{
					meshID = renderer.MeshID;
					mesh = assets.FindLoadedMesh(meshID);
					bends = mesh && *mesh && (*mesh)->GetSkin();
				}
				if (mesh && !*mesh)
					continue;
				const uint32_t parts = mesh ? static_cast<uint32_t>((*mesh)->GetLevels()[0].SubMeshes.size()) : 0;
				const auto found = bends ? finder.Get(entity, **mesh, bones) : BoneFinder::Result::Missing;
				if (found == BoneFinder::Result::Found)
				{
					if (!Renderer3D::BeginBentObject(list, **mesh, parts, bones.data(), static_cast<uint32_t>(entity), renderer.CastsShadows))
						continue;
				}
				else if (mesh && found == BoneFinder::Result::Missing &&
				         !Renderer3D::BeginObject(list, **mesh, parts, worlds.get(entity).Rows, static_cast<uint32_t>(entity), renderer.CastsShadows))
					continue;

				uint32_t part = 0;
				for (; part < parts && found != BoneFinder::Result::Unknown; ++part)
				{
					const AssetID id = renderer.GetMaterial(part);
					if (!material || id != materialID)
					{
						materialID = id;
						material = assets.FindLoadedMaterial(id);
					}
					if (!material)
						break;
					if (*material)
						Renderer3D::DrawPart(list, part, **material);
				}
				if (!mesh || part < parts)
				{
					const std::lock_guard lock(unfinishedMutex);
					unfinished.push_back({ entity, part });
				}
			}
		}, finder.HasBones() ? 64 : 1024); // Bones take longer.

		std::vector<Renderer3D::Transform> bones;
		for (const auto [entity, firstPart] : unfinished)
		{
			const auto& renderer = renderers.get(entity);
			const auto& mesh = assets.GetMesh(renderer.MeshID);
			const uint32_t parts = mesh ? static_cast<uint32_t>(mesh->GetLevels()[0].SubMeshes.size()) : 0;
			auto found = BoneFinder::Result::Missing;
			if (mesh && mesh->GetSkin() && (found = finder.Get(entity, *mesh, bones)) == BoneFinder::Result::Unknown)
			{
				finder.Find(entity, *mesh);
				found = finder.Get(entity, *mesh, bones);
			}
			for (uint32_t part = firstPart; part < parts; ++part)
			{
				const auto& material = assets.GetMaterial(renderer.GetMaterial(part));
				if (!material)
					continue;
				if (found == BoneFinder::Result::Found)
					Renderer3D::DrawMesh(*mesh, part, *material, bones, static_cast<uint32_t>(entity), renderer.CastsShadows);
				else
					Renderer3D::DrawMesh(*mesh, part, *material, worlds.get(entity).Rows, static_cast<uint32_t>(entity), renderer.CastsShadows);
			}
		}
	}

	namespace {

		struct SpriteItem
		{
			entt::entity Entity;
			const TransformComponent* Transform;
			const SpriteComponent* Sprite;
			int32_t Matrix; // Into Matrices, or -1 for a sprite without a parent
		};

		// Working memory, kept from frame to frame.
		struct SpriteList
		{
			std::vector<SpriteItem> Items;
			std::vector<glm::mat4> Matrices;
			std::vector<SortItem> Order, Scratch;
		};

		// Fills in the sprites to draw, and their order. Without a volume, nothing is out of view.
		void SortSprites(Scene& scene, const SceneView& view, const ViewVolume* volume, SpriteList& list)
		{
			list.Items.clear();
			list.Matrices.clear();
			list.Order.clear();

			const auto& children = scene.GetRegistry().storage<HierarchyComponent>();
			const bool perspective = view.IsPerspective();
			const glm::vec3 eye = view.GetPosition(), forward = view.GetForward();
			for (auto [entity, transform, sprite] : scene.GetRegistry().view<const TransformComponent, const SpriteComponent>().each())
			{
				if (!sprite.Visible)
					continue;

				SpriteItem item{ entity, &transform, &sprite, -1 };
				glm::vec3 position = transform.Position;
				glm::vec2 size = glm::vec2(transform.Scale) * sprite.Size;
				if (children.contains(entity))
				{
					item.Matrix = static_cast<int32_t>(list.Matrices.size());
					const glm::mat4& world = list.Matrices.emplace_back(scene.ComputeWorldTransform(entity));
					position = world[3];
					// Added up, because a slanted sprite reaches farther than its sides are long.
					size = glm::vec2(glm::length(glm::vec3(world[0])) * std::abs(sprite.Size.x) +
					                 glm::length(glm::vec3(world[1])) * std::abs(sprite.Size.y), 0.0f);
				}
				if (volume && !volume->Touches(position, 0.5f * glm::length(size)))
					continue;

				uint64_t key = ToOrderedBits(static_cast<float>(sprite.GetFinalZIndex()));
				if (perspective) // From far to near
					key |= uint64_t(0xffffffffu - ToOrderedBits(glm::dot(position - eye, forward))) << 32;
				list.Order.push_back({ key, static_cast<uint32_t>(list.Items.size()) });
				list.Items.push_back(item);
			}
			// Sprites that tie keep their order from frame to frame, or they would flicker.
			SortByKey(list.Order, list.Scratch);
		}

	}

	std::vector<entt::entity> SceneRenderer::GetSpriteOrder(Scene& scene, const SceneView& view)
	{
		SpriteList list;
		SortSprites(scene, view, nullptr, list);
		std::vector<entt::entity> order;
		order.reserve(list.Order.size());
		for (const SortItem& item : list.Order)
			order.push_back(list.Items[item.Index].Entity);
		return order;
	}

	void SceneRenderer::DrawSprites(Scene& scene, const SceneView& view)
	{
		static SpriteList list;
		const ViewVolume volume(Renderer2D::GetViewProjection());
		SortSprites(scene, view, Renderer3D::GetOptions().Culling ? &volume : nullptr, list);
		for (const SortItem& ordered : list.Order)
		{
			const SpriteItem& item = list.Items[ordered.Index];
			if (item.Matrix >= 0)
				Renderer2D::DrawSprite(list.Matrices[item.Matrix], *item.Sprite);
			else
				Renderer2D::DrawSprite(*item.Transform, *item.Sprite);
		}
	}

} // namespace Pillar
