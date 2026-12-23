#include "Pillar/ECS/Systems/Lighting2DSystem.h"

#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/Light2DComponent.h"
#include "Pillar/ECS/Components/Rendering/ShadowCaster2DComponent.h"
#include "Pillar/Renderer/Lighting2D.h"

namespace Pillar
{
	void Lighting2DSystem::OnUpdate(float dt)
	{
		if (!m_Scene)
			return;

		auto& registry = m_Scene->GetRegistry();

		// Submit lights
		{
			auto view = registry.view<TransformComponent, Light2DComponent>();
			for (auto entity : view)
			{
				auto& lightComp = view.get<Light2DComponent>(entity);

				Light2DSubmit light;
				light.Type = lightComp.Type;
				light.Position = glm::vec2(m_Scene->GetWorldPosition(entity));
				light.Direction = Transform2D::Forward(m_Scene->GetWorldRotationZ(entity));
				light.Color = lightComp.Color;
				light.Intensity = lightComp.Intensity;
				light.Radius = lightComp.Radius;
				light.InnerAngleRadians = lightComp.InnerAngleRadians;
				light.OuterAngleRadians = lightComp.OuterAngleRadians;
				light.CastShadows = lightComp.CastShadows;
				light.ShadowStrength = lightComp.ShadowStrength;
				light.LayerMask = lightComp.LayerMask;

				Lighting2D::SubmitLight(light);
			}
		}

		// Submit shadow casters
		{
			auto view = registry.view<TransformComponent, ShadowCaster2DComponent>();
			for (auto entity : view)
			{
				auto& casterComp = view.get<ShadowCaster2DComponent>(entity);
				if (casterComp.Points.size() < 2)
					continue;

				ShadowCaster2DSubmit caster;
				caster.Closed = casterComp.Closed;
				caster.TwoSided = casterComp.TwoSided;
				caster.LayerMask = casterComp.LayerMask;
				caster.WorldPoints.reserve(casterComp.Points.size());

				const glm::mat4 world = m_Scene->ComputeWorldTransform(entity);
				for (const auto& local : casterComp.Points)
					caster.WorldPoints.push_back(glm::vec2(world * glm::vec4(local, 0.0f, 1.0f)));

				Lighting2D::SubmitShadowCaster(caster);
			}
		}
	}
}
