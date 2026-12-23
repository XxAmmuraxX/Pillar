#include "SceneRenderer.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/WorldTransformSystem.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/SortKeys.h"
#include "Pillar/Renderer/ViewVolume.h"

#include <cmath>
#include <vector>

namespace Pillar {

	std::optional<SceneView> SceneRenderer::FindCamera(Scene& scene, float aspectRatio)
	{
		for (auto [entity, camera, transform] : scene.GetRegistry().view<CameraComponent, TransformComponent>().each())
			if (camera.Primary)
				return SceneView(CameraComponent::GetViewMatrix(scene.ComputeWorldTransform(entity)), camera.GetProjectionMatrix(aspectRatio));
		return std::nullopt;
	}

	SceneLight SceneRenderer::FindLight(Scene& scene)
	{
		SceneLight result;
		for (auto [entity, light, transform] : scene.GetRegistry().view<DirectionalLightComponent, TransformComponent>().each())
		{
			result.Direction = -glm::vec3(scene.ComputeWorldTransform(entity)[2]);
			result.Color = light.Color;
			result.Intensity = light.Intensity;
			result.AmbientColor = light.AmbientColor;
			result.AmbientIntensity = light.AmbientIntensity;
			break;
		}
		return result;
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

	void SceneRenderer::PrepareMeshes(Scene& scene, const SceneView& view, CommandList& commands, Extent2D size)
	{
		Renderer3D::BeginScene(view, FindLight(scene));
		CollectMeshes(scene);
		Renderer3D::EndScene(commands, size);
	}

	void SceneRenderer::CollectMeshes(Scene& scene)
	{
		auto& registry = scene.GetRegistry();
		if (registry.storage<MeshRendererComponent>().empty())
			return;
		WorldTransformSystem::Update(scene);

		auto& assets = AssetRegistry::Get();
		for (auto [entity, renderer, world] : registry.view<const MeshRendererComponent, const WorldTransformComponent>().each())
		{
			if (!renderer.Visible)
				continue;
			const auto& mesh = assets.GetMesh(renderer.MeshID);
			if (!mesh)
				continue;
			const uint32_t parts = static_cast<uint32_t>(mesh->GetLevels()[0].SubMeshes.size());
			for (uint32_t part = 0; part < parts; ++part)
			{
				if (const auto& material = assets.GetMaterial(renderer.GetMaterial(part)))
					Renderer3D::DrawMesh(*mesh, part, *material, world.Rows, static_cast<uint32_t>(entity));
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
