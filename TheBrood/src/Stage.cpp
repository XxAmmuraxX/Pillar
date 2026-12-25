#include "Stage.h"

#include "DuskSky.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"

#include <array>
#include <functional>
#include <map>
#include <unordered_map>
#include <utility>

using namespace Pillar;

namespace
{
	// The mesh without some of its loose pieces, such as the fences in the mesh of the pavement
	MeshData WithoutPieces(const MeshData& mesh, const std::function<bool(const glm::vec3& low, const glm::vec3& high)>& isGone)
	{
		// Vertices in the same place belong together, and so does what a triangle connects.
		std::map<std::array<int, 3>, uint32_t> places;
		std::vector<uint32_t> group(mesh.PositionStream.size());
		std::vector<glm::vec3> positions(group.size());
		for (uint32_t i = 0; i < group.size(); ++i)
		{
			positions[i] = mesh.Unpack(i).Position;
			const glm::ivec3 rounded(glm::round(positions[i] * 1000.0f));
			group[i] = places.try_emplace({ rounded.x, rounded.y, rounded.z }, i).first->second;
		}
		const auto find = [&](uint32_t i) {
			while (group[i] != i)
				i = group[i] = group[group[i]];
			return i;
		};
		const std::vector<SubMesh>& parts = mesh.Levels[0].SubMeshes;
		for (const SubMesh& part : parts)
			for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
				for (const uint32_t other : { mesh.Indices[i + 1], mesh.Indices[i + 2] })
					group[find(other)] = find(mesh.Indices[i]);
		std::unordered_map<uint32_t, std::pair<glm::vec3, glm::vec3>> boxes;
		for (uint32_t i = 0; i < group.size(); ++i)
		{
			auto [box, isNew] = boxes.try_emplace(find(i), positions[i], positions[i]);
			box->second = { glm::min(box->second.first, positions[i]), glm::max(box->second.second, positions[i]) };
		}

		std::vector<MeshVertex> vertices;
		std::vector<uint32_t> indices;
		std::vector<SubMesh> subMeshes;
		std::unordered_map<uint32_t, uint32_t> kept;
		for (const SubMesh& part : parts)
		{
			SubMesh left{ static_cast<uint32_t>(indices.size()), 0 };
			for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
			{
				const auto& box = boxes[find(mesh.Indices[i])];
				if (isGone(box.first, box.second))
					continue;
				for (int corner = 0; corner < 3; ++corner)
				{
					const uint32_t old = mesh.Indices[i + corner];
					const auto [index, isNew] = kept.try_emplace(old, static_cast<uint32_t>(vertices.size()));
					if (isNew)
						vertices.push_back(mesh.Unpack(old));
					indices.push_back(index->second);
				}
			}
			left.IndexCount = static_cast<uint32_t>(indices.size()) - left.FirstIndex;
			subMeshes.push_back(left);
		}
		return MeshData::Pack(vertices, std::move(indices), std::move(subMeshes));
	}
}

Stage::Stage()
{
	Physics.SetSmallSteps(5); // Someone who weighs twenty tons stands on things here.
	Physics.OnAttach(&Level);
	Creatures.OnAttach(&Level);
	Bodies.OnAttach(&Level);
	Effects.Backdrop = std::make_shared<SunsetBackdrop>(DuskSky);
	Effects.Init();
}

Stage::~Stage()
{
	Bodies.OnDetach();
	Creatures.OnDetach();
	Physics.OnDetach();
}

Entity Stage::AddBlock(const glm::vec3& middle, const glm::vec3& halfSize)
{
	Entity block = Level.CreateEntity("Block");
	block.GetComponent<TransformComponent>().Position = middle;
	block.AddComponent<Collider3DComponent>(Collider3DComponent::Box(halfSize));
	return block;
}

void Stage::Light(const WarmWindow& warm)
{
	const glm::vec2 size = warm.Size;
	const glm::vec3 out = glm::normalize(warm.Normal), side = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out));
	// The bars of the window stand out, so the pane is as deep as the deepest place here.
	float depth = -10.0f;
	for (const float x : { -0.31f, -0.17f, 0.17f, 0.31f })
		for (const float y : { -0.36f, -0.13f, 0.13f, 0.36f })
		{
			const glm::vec3 from = warm.Place + side * (x * size.x) + glm::vec3(0.0f, y * size.y, 0.0f) + out;
			if (const auto hit = Physics.Raycast(from, from - out * 2.0f, GroundBit))
				depth = std::max(depth, hit.Distance);
		}
	if (depth < 0.0f)
		return;
	const glm::vec3 pane = warm.Place + out * (1.0f - depth + 0.012f);

	auto& assets = AssetRegistry::Get();
	if (!m_WarmGlass)
	{
		MaterialData glass;
		glass.BaseColor = { 0.0f, 0.0f, 0.0f, 1.0f };
		glass.Roughness = 1.0f;
		glass.Emissive = { 1.0f, 0.74f, 0.32f };
		glass.EmissiveStrength = 1.5f;
		m_WarmGlass = assets.Add(Material::Create(glass));
	}
	Entity window = Level.CreateEntity("Window with light");
	auto& transform = window.GetComponent<TransformComponent>();
	transform.Position = pane;
	transform.Rotation = glm::quatLookAt(-out, glm::vec3(0.0f, 1.0f, 0.0f));
	transform.Scale = { size.x, size.y, 0.004f };
	auto& mesh = window.AddComponent<MeshRendererComponent>();
	mesh.MeshID = BuiltinAssets::Cube;
	mesh.MaterialIDs = { m_WarmGlass };
	mesh.CastsShadows = false;
	Entity light = Level.CreateEntity("Light from the window");
	light.GetComponent<TransformComponent>().Position = pane + out * 0.6f;
	auto& lamp = light.AddComponent<LampComponent>();
	lamp.Color = { 1.0f, 0.66f, 0.30f };
	lamp.Intensity = 9.0f;
	lamp.Range = 13.0f;
	lamp.Size = 1.1f;
}

bool Stage::LoadStreet()
{
	HasStreet = Street.Load(Level, false);
	if (!HasStreet)
		return false;
	Effects.Backdrop->SetEnabled(true);
	AddBlock({ 0.0f, -1.0f, 0.0f }, { 400.0f, 1.0f, 400.0f }); // The road

	BuildFences();

	// The car is one thing of a ton and a half, with a few simple shapes. The other parts are only drawn.
	for (Entity entity : Level.GetEntityAndDescendants(Street.Models.back()))
	{
		const std::string& name = entity.GetComponent<TagComponent>().Tag;
		if (name.rfind("Sedan | 1978", 0) == 0)
			Car = entity;
	}
	if (Car)
	{
		auto& body = Car.AddComponent<Rigidbody3DComponent>();
		body.Mass = 1600.0f;
		body.LinearDamping = 0.4f;
		body.AngularDamping = 0.6f;
		auto& assets = AssetRegistry::Get();
		for (Entity part : Level.GetEntityAndDescendants(Car))
		{
			const std::string& name = part.GetComponent<TagComponent>().Tag;
			const bool isBody = name.find("Coachwork") != std::string::npos || name.find("Greenhouse") != std::string::npos, isTyre = name.find("tyre") != std::string::npos;
			if (!isBody && !isTyre || !part.HasComponent<MeshRendererComponent>())
				continue;
			const auto mesh = assets.GetMeshData(part.GetComponent<MeshRendererComponent>().MeshID);
			if (!mesh)
				continue;
			auto& collider = part.AddComponent<Collider3DComponent>(Pillar::SuggestCollider(*mesh));
			if (collider.UsesMesh())
				collider.Type = Collider3DType::Hull;
			collider.CategoryBits = LooseBit;
			collider.Friction = isTyre ? 0.9f : 0.4f;
		}
	}
	// Everything else is scenery, but for leaves and what is only painted far away.
	Street.MakeSolid();
	// That gave shapes to the small parts of the car as well, such as its mirrors.
	if (Car)
		for (Entity part : Level.GetEntityAndDescendants(Car))
			if (part.HasComponent<Collider3DComponent>() && part.GetComponent<Collider3DComponent>().CategoryBits != LooseBit)
				part.RemoveComponent<Collider3DComponent>();
	return true;
}

void Stage::BuildFences()
{
	auto& assets = AssetRegistry::Get();
	for (Entity part : Level.GetEntityAndDescendants(Street.Models.back()))
	{
		const std::string& name = part.GetComponent<TagComponent>().Tag;
		if (name.rfind("Sidewalk |", 0) != 0 || !part.HasComponent<MeshRendererComponent>())
			continue;
		auto& renderer = part.GetComponent<MeshRendererComponent>();
		if (const auto mesh = assets.GetMeshData(renderer.MeshID))
		{
			MeshData paved = WithoutPieces(*mesh, [](const glm::vec3& low, const glm::vec3& high) {
				const float middle = std::abs(low.x + high.x) * 0.5f;
				return high.x - low.x < 0.35f && middle > 10.3f && middle < 11.0f && high.y - low.y > 0.03f;
			});
			if (paved.IsValid())
				renderer.MeshID = assets.Add(std::move(paved));
		}
	}
	// In front of every garden, with a gap for the path to the door
	for (Entity part : Level.GetEntityAndDescendants(Street.Models.back()))
	{
		const std::string& name = part.GetComponent<TagComponent>().Tag;
		const bool isWest = name.rfind("West | House", 0) == 0, isEast = name.rfind("East | House", 0) == 0;
		if (!isWest && !isEast)
			continue;
		const float side = isWest ? -1.0f : 1.0f, middle = part.GetComponent<TransformComponent>().Position.z;
		Garden.Add(Level, { side * 10.66f, 0.05f, middle - 6.4f }, { side * 10.66f, 0.05f, middle - 1.1f });
		Garden.Add(Level, { side * 10.66f, 0.05f, middle + 1.1f }, { side * 10.66f, 0.05f, middle + 6.4f });
	}
}

void Stage::Update(float dt)
{
	m_Seconds += dt;
	m_Noises = std::exchange(m_NewNoises, {});
	Footfalls.clear();
	Physics.OnUpdate(dt);
	for (const WarmWindow& window : std::exchange(m_Windows, {}))
		Light(window);
	Creatures.OnUpdate(dt);
	Bodies.OnUpdate(dt);
	Level.OnUpdate(dt);
	for (const Footfall& step : Footfalls)
		if (step.Weight > 0.1f && Garden.Break(Physics, step.Place, 0.35f + 1.6f * step.Weight, glm::vec3(0.0f, 0.5f, 0.0f)) > 0)
			Sounds.Play("fence_break", step.Place, { 0.8f, 1.0f, 70.0f });
}

void Stage::ShowAsDrawing(bool on, const glm::vec3& sunlight)
{
	Effects.Gradient->SetEnabled(false);
	Effects.Stipple->SetEnabled(on);
	Effects.InkLines->SetEnabled(on);
	StippleLook look = Effects.Stipple->GetLook();
	look.DotSize = 0.6f;
	Effects.Stipple->SetLook(look);
	if (!HasStreet)
		return;
	Street.SwitchFillLamps(!on);
	Street.SetSundownLight(on);
	Street.SetRoadRoughness(on ? 0.55f : 0.26f); // The sun would burn a hole into the picture.
	if (!on)
		return;
	// Soft enough that a round belly goes from cream over orange to violet, and isn't cream all over
	Street.Sun.GetComponent<DirectionalLightComponent>().Intensity = 1.7f;
	if (glm::length(sunlight) > 0.0f)
		Street.Sun.GetComponent<TransformComponent>().Rotation = glm::quatLookAt(glm::normalize(sunlight), glm::vec3(0.0f, 1.0f, 0.0f));
}

void Stage::Render(const SceneView& view)
{
	Effects.Backdrop->SetView(view, HasStreet, m_Seconds);
	Effects.Render(Level, view, glm::vec4(0.02f, 0.02f, 0.03f, 1.0f));
}
