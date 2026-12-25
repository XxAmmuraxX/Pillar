#include "Fences.h"

#include "Stage.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Utils/Random.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace
{
	// A board with a pointed top. One unit wide and high, and as thick; its foot is at the origin.
	MeshData MakePicket()
	{
		const glm::vec2 outline[] = { { -0.5f, 0.0f }, { 0.5f, 0.0f }, { 0.5f, 0.88f }, { 0.0f, 1.0f }, { -0.5f, 0.88f } };
		std::vector<MeshVertex> vertices;
		std::vector<uint32_t> indices;
		for (const float side : { 0.5f, -0.5f })
		{
			const uint32_t first = static_cast<uint32_t>(vertices.size());
			for (const glm::vec2& p : outline)
				vertices.push_back({ { p.x, p.y, side }, { 0.0f, 0.0f, side * 2.0f }, p + glm::vec2(0.5f, 0.0f) });
			for (uint32_t i = 1; i + 1 < 5; ++i)
				if (side > 0.0f)
					indices.insert(indices.end(), { first, first + i, first + i + 1 });
				else
					indices.insert(indices.end(), { first, first + i + 1, first + i });
		}
		for (uint32_t i = 0; i < 5; ++i)
		{
			const glm::vec2 a = outline[i], b = outline[(i + 1) % 5];
			const glm::vec3 normal = glm::normalize(glm::vec3(b.y - a.y, a.x - b.x, 0.0f));
			const uint32_t first = static_cast<uint32_t>(vertices.size());
			for (const auto& [p, z] : { std::pair(a, 0.5f), std::pair(a, -0.5f), std::pair(b, -0.5f), std::pair(b, 0.5f) })
				vertices.push_back({ { p.x, p.y, z }, normal, { p.x + 0.5f, p.y } });
			indices.insert(indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
		}
		return MeshData::Pack(vertices, indices);
	}
}

void Fences::Add(Scene& scene, const glm::vec3& from, const glm::vec3& to)
{
	auto& assets = AssetRegistry::Get();
	if (!m_Picket)
	{
		m_Picket = assets.Add(MakePicket());
		MaterialData paint;
		paint.BaseColor = { 0.40f, 0.36f, 0.44f, 1.0f }; // Old white paint, grey by now
		paint.Roughness = 0.75f;
		m_Paint = assets.Add(Material::Create(paint));
	}
	const glm::vec3 way = to - from;
	const int count = std::max(static_cast<int>(std::round(glm::length(way) / 2.1f)), 1);
	const glm::vec3 along = glm::normalize(way), step = way / static_cast<float>(count);
	const glm::quat turned = glm::angleAxis(std::atan2(-along.z, along.x), glm::vec3(0.0f, 1.0f, 0.0f));
	const float length = glm::length(step);

	for (int i = 0; i < count; ++i)
	{
		Panel panel;
		panel.From = from + step * static_cast<float>(i);
		panel.To = panel.From + step;
		panel.Object = scene.CreateEntity("Fence");
		auto& place = panel.Object.GetComponent<TransformComponent>();
		place.Position = panel.From;
		place.Rotation = turned;
		auto& collider = panel.Object.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ length * 0.5f, 0.6f, 0.05f }));
		collider.Offset = { length * 0.5f, 0.6f, 0.0f };

		const auto board = [&](AssetID mesh, const glm::vec3& position, const glm::vec3& size, float leans) {
			Entity entity = scene.CreateEntity("Board");
			scene.SetParent(entity, panel.Object, false);
			auto& transform = entity.GetComponent<TransformComponent>();
			transform.Position = position;
			transform.Rotation = glm::angleAxis(leans, glm::vec3(0.0f, 0.0f, 1.0f));
			transform.Scale = size;
			entity.AddComponent<MeshRendererComponent>(mesh, m_Paint);
			panel.Boards.push_back(entity);
		};
		board(BuiltinAssets::Cube, { 0.0f, 0.62f, 0.0f }, { 0.11f, 1.24f, 0.11f }, Random::Float(-0.02f, 0.02f));
		if (i + 1 == count)
			board(BuiltinAssets::Cube, { length, 0.62f, 0.0f }, { 0.11f, 1.24f, 0.11f }, Random::Float(-0.02f, 0.02f));
		for (const float height : { 0.38f, 0.88f })
			board(BuiltinAssets::Cube, { length * 0.5f, height, 0.0f }, { length, 0.075f, 0.04f }, 0.0f);
		const int pickets = static_cast<int>(length / 0.225f);
		for (int k = 0; k < pickets; ++k)
		{
			const float dice = Random::Float(0.0f, 1.0f);
			if (dice < 0.03f) // Nobody has looked after these fences for a while.
				continue;
			const float height = dice < 0.07f ? Random::Float(0.55f, 0.85f) : Random::Float(1.06f, 1.12f);
			board(m_Picket, { (k + 0.5f) * length / pickets + Random::Float(-0.01f, 0.01f), 0.07f, -0.035f }, { 0.115f, height, 0.022f }, dice > 0.95f ? Random::Float(-0.12f, 0.12f) : Random::Float(-0.015f, 0.015f));
		}
		m_Panels.push_back(std::move(panel));
	}
}

int Fences::Break(PhysicsSystem& physics, const glm::vec3& place, float radius, const glm::vec3& push)
{
	int broken = 0;
	for (Panel& panel : m_Panels)
	{
		if (panel.IsBroken)
			continue;
		const glm::vec3 way = panel.To - panel.From;
		const float along = std::clamp(glm::dot(place - panel.From, way) / glm::dot(way, way), 0.0f, 1.0f);
		const glm::vec3 nearest = panel.From + way * along;
		if (glm::length(glm::vec2(place.x - nearest.x, place.z - nearest.z)) > radius || place.y > 1.6f)
			continue;
		panel.IsBroken = true;
		++broken;
		Scene& scene = *panel.Object.GetScene();
		for (Entity board : panel.Boards)
		{
			scene.SetParent(board, Entity(), true);
			auto& transform = board.GetComponent<TransformComponent>();
			const bool isPicket = board.GetComponent<MeshRendererComponent>().MeshID == m_Picket;
			// A little thicker than it is, so that the physics has something to hold on to
			const glm::vec3 half = glm::max(transform.Scale * 0.5f, glm::vec3(0.02f));
			auto& collider = board.AddComponent<Collider3DComponent>(Collider3DComponent::Box(half / transform.Scale));
			if (isPicket)
				collider.Offset.y = 0.5f;
			collider.CategoryBits = Stage::LooseBit;
			collider.Density = 450.0f;
			collider.Friction = 0.8f;
			auto& body = board.AddComponent<Rigidbody3DComponent>();
			body.LinearDamping = 0.2f;
			body.AngularDamping = 0.8f;
			// Those that are hit directly fly farther.
			const float near = std::exp(-glm::length(transform.Position - nearest) * 1.2f);
			physics.SetLinearVelocity(board, push * (0.35f + near) + glm::vec3(Random::Float(-1.0f, 1.0f), Random::Float(0.2f, 1.6f) + 1.6f * near, Random::Float(-1.0f, 1.0f)));
			physics.SetAngularVelocity(board, glm::vec3(Random::Float(-5.0f, 5.0f), Random::Float(-3.0f, 3.0f), Random::Float(-5.0f, 5.0f)));
		}
		scene.DestroyEntity(panel.Object);
	}
	return broken;
}
