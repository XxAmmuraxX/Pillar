#include "Stage.h"

#include "DuskSky.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <unordered_map>
#include <utility>

using namespace Pillar;

namespace
{
	// The loose pieces that a mesh is made of, such as the boards of a fence
	struct Pieces
	{
		std::vector<uint32_t> Of; // Which piece each vertex belongs to
		std::unordered_map<uint32_t, std::pair<glm::vec3, glm::vec3>> Boxes; // The smallest and the largest corner of each
	};
	Pieces FindPieces(const MeshData& mesh)
	{
		// Vertices in the same place belong together, and so does what a triangle connects.
		std::map<std::array<int, 3>, uint32_t> places;
		Pieces pieces;
		std::vector<uint32_t>& group = pieces.Of;
		group.resize(mesh.PositionStream.size());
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
		for (const SubMesh& part : mesh.Levels[0].SubMeshes)
			for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
				for (const uint32_t other : { mesh.Indices[i + 1], mesh.Indices[i + 2] })
					group[find(other)] = find(mesh.Indices[i]);
		for (uint32_t i = 0; i < group.size(); ++i)
			group[i] = find(i);
		for (uint32_t i = 0; i < group.size(); ++i)
		{
			auto [box, isNew] = pieces.Boxes.try_emplace(group[i], positions[i], positions[i]);
			box->second = { glm::min(box->second.first, positions[i]), glm::max(box->second.second, positions[i]) };
		}
		return pieces;
	}

	// The mesh without some of its pieces, such as the fences in the mesh of the pavement
	MeshData WithoutPieces(const MeshData& mesh, const std::function<bool(const glm::vec3& low, const glm::vec3& high)>& isGone)
	{
		Pieces pieces = FindPieces(mesh);
		const std::vector<SubMesh>& parts = mesh.Levels[0].SubMeshes;
		std::vector<MeshVertex> vertices;
		std::vector<uint32_t> indices;
		std::vector<SubMesh> subMeshes;
		std::unordered_map<uint32_t, uint32_t> kept;
		for (const SubMesh& part : parts)
		{
			SubMesh left{ static_cast<uint32_t>(indices.size()), 0 };
			for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
			{
				const auto& box = pieces.Boxes[pieces.Of[mesh.Indices[i]]];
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

const Stage::Pane* Stage::FindPane(const glm::vec3& place) const
{
	const auto nearest = std::min_element(Panes.begin(), Panes.end(), [&](const Pane& a, const Pane& b) { return glm::distance(a.Place, place) < glm::distance(b.Place, place); });
	return nearest != Panes.end() ? &*nearest : nullptr;
}

void Stage::LightWindow(const Pane& window)
{
	const glm::vec2 size = window.Size;
	const glm::vec3 out = window.Normal, pane = window.Place + out * 0.032f;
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
	Entity sheet = Level.CreateEntity("Window with light");
	auto& transform = sheet.GetComponent<TransformComponent>();
	transform.Position = pane;
	transform.Rotation = glm::quatLookAt(-out, glm::vec3(0.0f, 1.0f, 0.0f));
	transform.Scale = { size.x, size.y, 0.004f };
	auto& mesh = sheet.AddComponent<MeshRendererComponent>();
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
	BuildHouse();
	FindPanes();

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

// The first house on the left has rooms. All others are only made to be looked at.
void Stage::BuildHouse()
{
	if (!House.Load(Level, HouseBody::PlaceInStreet()))
		return;
	Street.Remove(Level, "West | House 01");
	Street.Remove(Level, "Roof glint"); // This lamp was made for the old roof, and would shine on the new wall.
	House.OnSound = [this](const HouseBody::Door& door, HouseBody::DoorSound sound) {
		const glm::vec3 place = door.Middle + glm::vec3(0.0f, 1.1f, 0.0f);
		const bool isSmall = door.Kind == HouseBody::DoorKind::Cupboard;
		switch (sound)
		{
		case HouseBody::DoorSound::Handle: Sounds.Play(isSmall ? "wardrobe" : "door_open", place, { 0.7f, 1.0f, 26.0f }); break;
		case HouseBody::DoorSound::Creak: Sounds.Play("board_creak", place, { 0.30f, 1.15f, 18.0f }); break;
		case HouseBody::DoorSound::Stop: break;
		case HouseBody::DoorSound::Shut: Sounds.Play(isSmall ? "wardrobe" : "door_shut", place, { 0.6f, 1.0f, 26.0f }); break;
		case HouseBody::DoorSound::Slam: Sounds.Play("door_shut", place, { 1.3f, 0.9f, 60.0f }); break;
		}
		const float reach = sound == HouseBody::DoorSound::Slam ? 30.0f : sound == HouseBody::DoorSound::Stop ? 0.0f : 9.0f;
		if (reach > 0.0f)
			MakeNoise(place, reach, Noise::Kind::Thing, Noise::By::Nobody);
	};
	m_Shaded.assign(House.GetWindows().size(), 1.0f);
}

// When she stands in front of a window, it gets dark in the room. That is how you know.
void Stage::ShadeWindows(float dt)
{
	const auto& windows = House.GetWindows();
	if (windows.empty() || !Street.Sun)
		return;
	const glm::vec3 toSun = -glm::normalize(Street.Sun.GetComponent<TransformComponent>().Rotation * glm::vec3(0.0f, 0.0f, -1.0f));
	// One window is looked at in every picture.
	m_NextWindow = (m_NextWindow + 1) % windows.size();
	const HouseBody::Window& window = windows[m_NextWindow];
	const glm::vec3 from = window.Middle + window.Normal * 0.4f;
	const glm::vec3 way = glm::normalize(toSun + window.Normal * 0.6f);
	const float wanted = Physics.Raycast(from, from + way * 40.0f, MotherBit) ? 0.12f : 1.0f;
	float& shaded = m_Shaded[m_NextWindow];
	shaded += (wanted - shaded) * (1.0f - std::exp(-dt * 4.0f * static_cast<float>(windows.size())));
	if (std::abs(shaded - window.Sun) > 0.004f)
		House.SetSun(m_NextWindow, shaded);
}

void Stage::SetEye(const glm::vec3& eye, float dt)
{
	StippleLook look = Effects.Stipple->GetLook();
	if (House)
	{
		if (m_LampsOutside.empty())
			for (const entt::entity handle : Level.GetRegistry().view<LampComponent>())
			{
				Entity lamp(handle, &Level);
				const std::string& name = lamp.GetComponent<TagComponent>().Tag;
				if (name == "Light from the window")
					m_LampsOutside.push_back({ lamp, lamp.GetComponent<LampComponent>().Intensity });
			}
		m_Inside += ((IsInside(eye) ? 1.0f : 0.0f) - m_Inside) * (1.0f - std::exp(-dt * 3.0f));
		House.SetEye(eye);
		if (m_SkyLight >= 0.0f)
		{
			Street.Sun.GetComponent<DirectionalLightComponent>().AmbientIntensity = m_SkyLight * glm::mix(1.0f, 0.5f, m_Inside);
			Street.GetRim().GetComponent<DirectionalLightComponent>().Intensity = m_RimLight * (1.0f - 0.92f * m_Inside);
		}
		for (auto& [lamp, strength] : m_LampsOutside)
			lamp.GetComponent<LampComponent>().Intensity = strength * (1.0f - m_Inside);
	}
	const float exposure = (1.0f - m_Dark) * glm::mix(1.0f, 2.6f, m_Inside);
	if (std::abs(look.Exposure - exposure) > 1e-4f)
	{
		look.Exposure = exposure;
		Effects.Stipple->SetLook(look);
	}
}

void Stage::FindPanes()
{
	auto& assets = AssetRegistry::Get();
	for (Entity house : Level.GetEntityAndDescendants(Street.Models.back()))
	{
		const std::string& name = house.GetComponent<TagComponent>().Tag;
		const bool isWest = name.rfind("West | House", 0) == 0;
		if ((!isWest && name.rfind("East | House", 0) != 0) || !house.HasComponent<MeshRendererComponent>())
			continue;
		const auto mesh = assets.GetMeshData(house.GetComponent<MeshRendererComponent>().MeshID);
		if (!mesh)
			continue;
		const glm::mat4 toWorld = Level.ComputeWorldTransform(house);
		for (const auto& [piece, box] : FindPieces(*mesh).Boxes)
		{
			const glm::vec3 a = toWorld * glm::vec4(box.first, 1.0f), b = toWorld * glm::vec4(box.second, 1.0f), size = glm::abs(b - a);
			// Thin sheets of about the size of a grown-up's upper body. Doors are higher.
			if (size.x < 0.07f && size.y > 1.3f && size.y < 1.75f && size.z > 0.9f && size.z < 1.6f)
				Panes.push_back({ (a + b) * 0.5f, { isWest ? 1.0f : -1.0f, 0.0f, 0.0f }, { size.z, size.y } });
		}
	}
	std::sort(Panes.begin(), Panes.end(), [](const Pane& x, const Pane& y) { return x.Place.z != y.Place.z ? x.Place.z > y.Place.z : x.Place.y < y.Place.y; });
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
	if (House)
	{
		House.Update(dt);
		ShadeWindows(dt);
	}
	Physics.OnUpdate(dt);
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
	m_SkyLight = -1.0f;
	if (!HasStreet)
		return;
	Street.SwitchFillLamps(!on);
	Street.SetSundownLight(on);
	Street.SetRoadRoughness(on ? 0.75f : 0.26f); // The sun would burn a hole into the picture.
	if (!on)
		return;
	// Soft enough that a round belly goes from cream over orange to violet, and isn't cream all over
	Street.Sun.GetComponent<DirectionalLightComponent>().Intensity = 1.7f;
	m_SkyLight = Street.Sun.GetComponent<DirectionalLightComponent>().AmbientIntensity;
	m_RimLight = Street.GetRim().GetComponent<DirectionalLightComponent>().Intensity;
	if (glm::length(sunlight) > 0.0f)
		Street.Sun.GetComponent<TransformComponent>().Rotation = glm::quatLookAt(glm::normalize(sunlight), glm::vec3(0.0f, 1.0f, 0.0f));
}

void Stage::Render(const SceneView& view)
{
	Effects.Backdrop->SetView(view, HasStreet, m_Seconds);
	Effects.Render(Level, view, glm::vec4(0.02f, 0.02f, 0.03f, 1.0f));
}
