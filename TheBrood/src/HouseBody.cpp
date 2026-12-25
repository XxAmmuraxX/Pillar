#include "HouseBody.h"

#include "MeshPieces.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Utils/AssetManager.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

using namespace Pillar;

namespace {

	const glm::vec3 kUp(0.0f, 1.0f, 0.0f);

	float Smooth(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	// "Door | Bedroom" is a Door called Bedroom.
	std::pair<std::string, std::string> Split(const std::string& tag)
	{
		const size_t line = tag.find(" | ");
		return line == std::string::npos ? std::pair(std::string(), tag) : std::pair(tag.substr(0, line), tag.substr(line + 3));
	}

	bool StartsWith(const std::string& text, const std::string& start) { return text.rfind(start, 0) == 0; }

	template<typename T>
	int FindName(const std::vector<T>& list, const std::string& name, const char* what)
	{
		for (size_t i = 0; i < list.size(); ++i)
			if (list[i].Name == name)
				return static_cast<int>(i);
		PIL_ERROR("The house has no {} called {}", what, name);
		return -1;
	}

	constexpr float kSlam = 0.5f;  // Seconds. Faster doors are slammed.
	constexpr float kCreaky = 1.0f; // Slower ones creak.
	constexpr float kHandle = 0.98f, kFromEdge = 0.055f;

}

bool HouseBody::Load(Scene& scene, const glm::vec3& place, float yaw)
{
	auto onSound = std::move(OnSound);
	auto stopsDoors = std::move(StopsDoors);
	*this = {};
	OnSound = std::move(onSound);
	StopsDoors = std::move(stopsDoors);

	const std::string file = AssetManager::GetAssetPath("models/House/House.prefab.json");
	Root = PrefabSerializer(&scene).DeserializeFromFile(file);
	if (!Root)
	{
		PIL_ERROR("Can't open {}. See Art/Brood/README.md for how it is made.", file);
		return false;
	}
	m_Scene = &scene;
	Turn = glm::angleAxis(yaw, kUp);
	auto& transform = Root.GetComponent<TransformComponent>();
	transform.Position = place;
	transform.Rotation = Turn;

	std::unordered_map<std::string, Entity> leaves;
	std::unordered_map<std::string, glm::mat4> opened;
	std::unordered_map<std::string, glm::vec3> enters, switches, stands;
	std::unordered_map<std::string, Entity> beams, sunlight;
	std::vector<Entity> lights;
	const int upstairs = 2; // Metres. What is higher belongs to the floor above.
	for (Entity entity : scene.GetEntityAndDescendants(Root))
	{
		const auto [kind, name] = Split(entity.GetComponent<TagComponent>().Tag);
		if (kind.empty())
			continue;
		const glm::mat4 world = scene.ComputeWorldTransform(entity);
		const glm::vec3 middle(world[3]);
		const glm::vec3 size(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])));
		const glm::vec3 ahead = glm::normalize(glm::vec3(world[2]));
		if (kind == "Door")
			leaves.emplace(name, entity);
		else if (kind == "Open")
			opened.emplace(name, world);
		else if (kind == "Room")
			m_Rooms.push_back({ name, middle, size * 0.5f, middle.y - size.y * 0.5f - place.y > upstairs ? 1 : 0, middle - kUp * size.y * 0.5f });
		else if (kind == "Window")
			m_Windows.push_back({ name, middle, ahead, { size.x, size.y }, middle.y - size.y * 0.5f - place.y > upstairs + 1.0f ? 1 : 0 });
		else if (kind == "Hide")
		{
			const auto [how, called] = Split(name);
			static const std::unordered_map<std::string, HidingKind> kinds = {
				{ "UnderTable", HidingKind::UnderTable }, { "UnderBed", HidingKind::UnderBed }, { "InWardrobe", HidingKind::InWardrobe },
				{ "InCloset", HidingKind::InCloset }, { "Behind", HidingKind::Behind }
			};
			const auto found = kinds.find(how);
			if (found == kinds.end())
			{
				PIL_ERROR("Nobody knows how to hide in {}", name);
				continue;
			}
			HidingPlace hiding;
			hiding.Name = called;
			hiding.Kind = found->second;
			hiding.Place = hiding.Enter = middle;
			hiding.Look = -ahead;
			hiding.Height = size.y;
			const float eyes = hiding.Kind == HidingKind::UnderBed ? 0.18f : hiding.Kind == HidingKind::UnderTable ? std::min(0.62f, size.y - 0.14f) : std::min(1.6f, size.y - 0.2f);
			hiding.Eyes = middle + kUp * eyes;
			m_HidingPlaces.push_back(hiding);
		}
		else if (kind == "Enter")
			enters.emplace(name, middle);
		else if (kind == "Stand")
			stands.emplace(name, middle);
		else if (kind == "Switch")
			switches.emplace(name, middle);
		else if (StartsWith(kind, "Light"))
			lights.push_back(entity);
		else if (kind == "Sunbeams")
			beams.emplace(name, entity);
		else if (kind == "Sunlight")
			sunlight.emplace(name, entity);
		else if (kind == "Prop")
			m_Things.push_back(entity);
	}

	MakeSolid();
	for (auto& [name, leaf] : leaves)
	{
		const auto open = opened.find(name);
		if (open == opened.end())
			PIL_ERROR("The model doesn't say how far the door {} opens", name);
		else
			AddDoor(leaf, name, scene.ComputeWorldTransform(leaf), open->second);
	}
	// In the same order every time
	std::vector<size_t> order(m_Doors.size());
	for (size_t i = 0; i < order.size(); ++i)
		order[i] = i;
	std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m_Doors[a].Name < m_Doors[b].Name; });
	std::vector<Door> doors;
	std::vector<Moving> moving;
	for (const size_t i : order)
	{
		doors.push_back(m_Doors[i]);
		moving.push_back(m_Moving[i]);
	}
	m_Doors = std::move(doors);
	m_Moving = std::move(moving);

	for (HidingPlace& hiding : m_HidingPlaces)
	{
		if (const auto enter = enters.find(hiding.Name); enter != enters.end())
			hiding.Enter = enter->second;
		if (hiding.Kind != HidingKind::InWardrobe && hiding.Kind != HidingKind::InCloset)
			continue;
		for (size_t i = 0; i < m_Doors.size(); ++i) // "Wardrobe left" and "Wardrobe right" belong to "Wardrobe".
			if (StartsWith(m_Doors[i].Name, hiding.Name))
				hiding.Doors.push_back(static_cast<int>(i));
	}
	glm::vec3 low(std::numeric_limits<float>::max()), high(-low);
	for (Room& room : m_Rooms)
	{
		if (const auto stand = stands.find(room.Name); stand != stands.end())
			room.Open = stand->second;
		const glm::vec3 center = glm::conjugate(Turn) * (room.Middle - place);
		low = glm::min(low, center - room.HalfSize);
		high = glm::max(high, center + room.HalfSize);
	}
	m_Middle = place + Turn * ((low + high) * 0.5f);
	m_HalfSize = (high - low) * 0.5f;
	for (size_t i = 0; i < m_Windows.size(); ++i)
	{
		if (const auto found = beams.find(m_Windows[i].Name); found != beams.end())
			m_Windows[i].Beams = found->second;
		if (const auto found = sunlight.find(m_Windows[i].Name); found != sunlight.end())
			AddSunlight(i, found->second);
	}
	for (const Entity& light : lights)
		AddLamp(light, Split(Entity(light).GetComponent<TagComponent>().Tag).second);
	for (Lamp& lamp : m_Lamps)
		if (const auto found = switches.find(lamp.Name); found != switches.end())
			lamp.Switch = found->second;
	if (m_Doors.empty() || m_Rooms.empty())
	{
		PIL_ERROR("{} has no doors or no rooms", file);
		return false;
	}
	return true;
}

// Everything gets the shape of its own mesh, but what is soft, what is only paint, and what moves.
void HouseBody::MakeSolid()
{
	for (Entity entity : m_Scene->GetEntityAndDescendants(Root))
	{
		auto* renderer = entity.TryGetComponent<MeshRendererComponent>();
		if (!renderer)
			continue;
		const std::string kind = Split(entity.GetComponent<TagComponent>().Tag).first;
		if (kind == "Shade" || kind == "Glass" || kind == "Sunbeams")
			renderer->CastsShadows = false;
		if (kind == "Shell" || kind == "Frame" || kind == "Outside" || kind == "Glass")
			entity.AddComponent<Collider3DComponent>(Collider3DComponent::Mesh()).CategoryBits = kind == "Glass" ? GlassBit : 0x0001;
	}
	const auto isSolid = [](Entity entity) {
		const std::string kind = Split(entity.GetComponent<TagComponent>().Tag).first;
		return kind != "Shade" && kind != "Loose" && kind != "Soft" && kind != "Carpet" && kind != "Sunbeams" && kind != "Door";
	};
	Pillar::MakeSolid(Root, isSolid);
	for (Entity thing : m_Things)
	{
		if (auto* collider = thing.TryGetComponent<Collider3DComponent>())
		{
			if (collider->Type == Collider3DType::Mesh) // Only scenery can have those.
				*collider = Collider3DComponent::Hull();
			collider->Density = 420.0f;
		}
		thing.AddComponent<Rigidbody3DComponent>();
	}
}

void HouseBody::AddDoor(Entity leaf, const std::string& name, const glm::mat4& shut, const glm::mat4& open)
{
	Door door;
	Moving moving;
	door.Name = name;
	door.Leaf = leaf;
	door.Hinge = glm::vec3(shut[3]);
	door.Size = { glm::length(glm::vec3(open[0])), glm::length(glm::vec3(open[1])) };
	const float thick = glm::length(glm::vec3(open[2]));
	const glm::vec3 right = glm::normalize(glm::vec3(shut[0]));
	door.Normal = glm::normalize(glm::vec3(shut[2]));
	// From the one to the other, around Y
	const glm::vec3 turned = glm::normalize(glm::vec3(open[0]));
	moving.Widest = std::atan2(-glm::dot(turned, door.Normal), glm::dot(turned, right));
	const float hand = moving.Widest > 0.0f ? -1.0f : 1.0f; // Which way the leaf reaches from its hinge
	door.Middle = door.Hinge + right * (hand * door.Size.x * 0.5f);
	door.Front = door.Middle + door.Normal * std::max(door.Size.x + 0.15f, 0.9f);
	door.Behind = door.Middle - door.Normal * 0.75f;
	door.Kind = door.Size.x < 0.95f || door.Size.y < 2.1f ? DoorKind::Cupboard : FindRoomAt(door.Front + kUp) < 0 || FindRoomAt(door.Behind + kUp) < 0 ? DoorKind::Outer : DoorKind::Room;

	moving.Shut = leaf.GetComponent<TransformComponent>().Rotation;
	moving.Half = { door.Size.x * 0.5f - 0.008f, door.Size.y * 0.5f - 0.01f, thick * 0.5f };
	moving.Middle = { hand * door.Size.x * 0.5f, door.Size.y * 0.5f, -0.012f - thick * 0.5f };
	auto& collider = leaf.AddComponent<Collider3DComponent>(Collider3DComponent::Box(moving.Half));
	collider.Offset = moving.Middle;
	collider.CategoryBits = DoorBit;
	leaf.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
	m_Doors.push_back(door);
	m_Moving.push_back(moving);
}

int HouseBody::FindDoor(const std::string& name) const { return FindName(m_Doors, name, "door"); }
int HouseBody::FindLamp(const std::string& name) const { return FindName(m_Lamps, name, "lamp"); }
int HouseBody::FindRoom(const std::string& name) const { return FindName(m_Rooms, name, "room"); }
int HouseBody::FindWindow(const std::string& name) const { return FindName(m_Windows, name, "window"); }

glm::vec3 HouseBody::GetHandle(size_t door) const
{
	const Door& it = m_Doors.at(door);
	const Moving& moving = m_Moving[door];
	const float hand = moving.Widest > 0.0f ? -1.0f : 1.0f;
	const glm::quat turn = Turn * moving.Shut * glm::angleAxis(moving.Widest * it.Share, kUp);
	return it.Hinge + turn * glm::vec3(hand * (it.Size.x - kFromEdge), std::min(kHandle, it.Size.y * 0.5f), moving.Middle.z);
}

int HouseBody::FindDoorNear(const glm::vec3& point, float reach) const
{
	int best = -1;
	for (size_t i = 0; i < m_Doors.size(); ++i)
	{
		// An open one can be taken anywhere at its leaf.
		const glm::vec3 handle = GetHandle(i), hinge = m_Doors[i].Hinge + kUp * (handle.y - m_Doors[i].Hinge.y), way = handle - hinge;
		const glm::vec3 nearest = hinge + way * std::clamp(glm::dot(point - hinge, way) / glm::dot(way, way), 0.3f, 1.0f);
		const float distance = glm::distance(point, nearest);
		if (distance < reach)
		{
			reach = distance;
			best = static_cast<int>(i);
		}
	}
	return best;
}

void HouseBody::Open(size_t door, bool open, float seconds)
{
	Door& it = m_Doors.at(door);
	Moving& moving = m_Moving[door];
	const float to = open ? 1.0f : 0.0f;
	it.IsOpen = open;
	if (std::abs(it.Share - to) < 1e-4f)
	{
		moving.IsMoving = false;
		return;
	}
	if (open && it.Share < 1e-4f)
		Say(door, DoorSound::Handle);
	moving.From = it.Share;
	moving.To = to;
	moving.Time = 0.0f;
	moving.Seconds = std::max(seconds, 0.05f) * std::max(std::abs(to - it.Share), 0.2f);
	moving.Creaks = 0;
	moving.IsMoving = true;
}

void HouseBody::SetDoor(size_t door, float share)
{
	Door& it = m_Doors.at(door);
	it.IsOpen = share > 0.5f;
	it.IsBlocked = false;
	it.Speed = 0.0f;
	m_Moving[door].IsMoving = false;
	Place(door, std::clamp(share, 0.0f, 1.0f));
}

void HouseBody::Place(size_t door, float share)
{
	m_Doors[door].Share = share;
	const Moving& moving = m_Moving[door];
	m_Doors[door].Leaf.GetComponent<TransformComponent>().Rotation = moving.Shut * glm::angleAxis(moving.Widest * share, kUp);
}

void HouseBody::Say(size_t door, DoorSound sound) const
{
	if (OnSound)
		OnSound(m_Doors[door], sound);
}

// Whether nobody stands where the leaf would be next. Only what is ahead of it counts, not who leans on its back.
bool HouseBody::IsFree(size_t door, float share) const
{
	const PhysicsSystem* physics = m_Scene ? m_Scene->GetPhysicsSystem() : nullptr;
	const Door& it = m_Doors[door];
	const Moving& moving = m_Moving[door];
	if (!physics || std::abs(share - it.Share) < 1e-6f)
		return true;
	const glm::quat turn = Turn * moving.Shut * glm::angleAxis(moving.Widest * share, kUp);
	const float side = share > it.Share ? 1.0f : -1.0f; // It opens to its own +Z.
	constexpr float ahead = 0.02f;
	glm::vec3 middle = moving.Middle + glm::vec3(0.0f, 0.0f, side * (moving.Half.z + ahead));
	glm::vec3 half(moving.Half.x - 0.04f, moving.Half.y - 0.04f, ahead);
	for (const entt::entity found : physics->FindInBox(it.Hinge + turn * middle, half, static_cast<uint16_t>(~(DoorBit | GlassBit)), turn))
	{
		Entity entity(found, m_Scene);
		if (StopsDoors)
		{
			if (StopsDoors(entity))
				return false;
			continue;
		}
		const auto* body = entity.TryGetComponent<Rigidbody3DComponent>();
		if (entity.HasComponent<CharacterComponent>() || (body && body->Type == BodyType::Dynamic && physics->GetMass(found) > 8.0f))
			return false;
	}
	return true;
}

void HouseBody::Update(float dt)
{
	if (!m_Scene || dt <= 0.0f)
		return;
	m_Time += dt;
	for (size_t i = 0; i < m_Doors.size(); ++i)
	{
		Door& door = m_Doors[i];
		Moving& moving = m_Moving[i];
		door.Speed = 0.0f;
		if (!moving.IsMoving)
		{
			door.IsBlocked = false;
			continue;
		}
		const float time = std::min(moving.Time + dt, moving.Seconds), part = time / moving.Seconds;
		const bool isSlammed = moving.Seconds < kSlam * std::max(std::abs(moving.To - moving.From), 0.2f);
		const bool isCreaky = moving.Seconds > kCreaky * std::max(std::abs(moving.To - moving.From), 0.2f);
		float eased = isSlammed ? part * part : Smooth(part);
		if (isCreaky) // It sticks and comes loose again.
		{
			const float groans = std::max(std::round(moving.Seconds * 2.2f), 2.0f), turns = glm::two_pi<float>() * groans;
			eased = glm::mix(part, part - std::sin(turns * part) / turns, 0.85f) * 0.6f + eased * 0.4f;
		}
		float share = glm::mix(moving.From, moving.To, eased);
		if (!IsFree(i, share))
		{
			if (!door.IsBlocked)
				Say(i, DoorSound::Stop);
			door.IsBlocked = true;
			continue;
		}
		door.IsBlocked = false;
		if (isCreaky)
		{
			const int groan = static_cast<int>(time * 2.2f + 0.5f);
			if (groan > moving.Creaks)
				Say(i, DoorSound::Creak);
			moving.Creaks = groan;
		}
		moving.Time = time;
		door.Speed = std::abs((share - door.Share) * moving.Widest) / dt;
		Place(i, share);
		if (part >= 1.0f)
		{
			moving.IsMoving = false;
			Say(i, moving.To > 0.0f ? DoorSound::Stop : isSlammed ? DoorSound::Slam : DoorSound::Shut);
		}
	}

	for (size_t i = 0; i < m_Lamps.size(); ++i)
	{
		Lamp& lamp = m_Lamps[i];
		if (!lamp.IsOn || lamp.Flicker <= 0.0f)
			continue;
		// Mostly steady, with short drops
		const float t = m_Time * 7.0f + 13.7f * i;
		const float drop = Smooth((std::sin(t) + std::sin(t * 2.63f + 1.0f) + std::sin(t * 0.37f)) * 0.5f - 0.35f);
		const float share = 1.0f - std::min(lamp.Flicker, 1.0f) * drop;
		const glm::vec3 strength = lamp.Body.GetComponent<TransformComponent>().Scale;
		lamp.Beam.GetComponent<LampComponent>().Intensity = strength.x * share;
		lamp.Glow.GetComponent<LampComponent>().Intensity = strength.x * 0.12f * share;
	}
}

// The renderer knows no light that comes back from a floor, so a lamp stands in for it. Its mark says how strong it is, and how far
// it reaches.
void HouseBody::AddSunlight(size_t number, Entity mark)
{
	Window& window = m_Windows[number];
	const glm::mat4 world = m_Scene->ComputeWorldTransform(mark);
	window.Sunlight = m_Scene->CreateEntity("Sunlight of " + window.Name);
	window.Sunlight.GetComponent<TransformComponent>().Position = glm::vec3(world[3]);
	auto& light = window.Sunlight.AddComponent<LampComponent>();
	light.Color = { 1.0f, 0.62f, 0.30f };
	light.Intensity = glm::length(glm::vec3(world[0]));
	light.Range = glm::length(glm::vec3(world[1]));
	window.Sunlight.SetParent(Root);

	Beam beam;
	beam.Window = number;
	beam.From = window.Middle;
	beam.To = glm::vec3(world[3]);
	beam.Radius = std::max(window.Size.x, window.Size.y) * 0.5f;
	beam.Strength = light.Intensity;
	if (window.Beams)
		for (AssetID& material : window.Beams.GetComponent<MeshRendererComponent>().MaterialIDs)
			if (const std::shared_ptr<Material> shared = AssetRegistry::Get().GetMaterial(material))
			{
				const std::shared_ptr<Material> own = Material::Create(shared->GetData());
				material = AssetRegistry::Get().Add(own);
				beam.Materials.push_back({ own, own->GetData().BaseColor.a });
			}
	m_Beams.push_back(std::move(beam));
}

void HouseBody::Show(const Beam& beam)
{
	Window& window = m_Windows[beam.Window];
	window.Sunlight.GetComponent<LampComponent>().Intensity = beam.Strength * window.Sun;
	if (!window.Beams)
		return;
	const float share = window.Sun * beam.Near;
	window.Beams.GetComponent<MeshRendererComponent>().Visible = share > 0.01f;
	for (const auto& [material, solid] : beam.Materials)
	{
		MaterialData data = material->GetData();
		data.BaseColor.a = solid * share;
		material->SetData(data);
	}
}

void HouseBody::SetSun(size_t window, float share)
{
	m_Windows.at(window).Sun = std::clamp(share, 0.0f, 1.0f);
	for (const Beam& beam : m_Beams)
		if (beam.Window == window)
			Show(beam);
}

void HouseBody::BreakWindow(size_t number)
{
	Window& window = m_Windows.at(number);
	if (window.IsBroken)
		return;
	window.IsBroken = true;
	AssetRegistry& assets = AssetRegistry::Get();
	const glm::vec3 half = glm::abs(glm::conjugate(Turn) * window.Normal) * 0.09f + glm::vec3(0.0f, window.Size.y * 0.5f, 0.0f) + glm::abs(glm::conjugate(Turn) * glm::cross(kUp, window.Normal)) * (window.Size.x * 0.5f) + 0.004f;
	for (Entity part : m_Scene->GetEntityAndDescendants(Root))
	{
		const std::string& name = part.GetComponent<TagComponent>().Tag;
		if ((!StartsWith(name, "Glass | ") && !StartsWith(name, "Frame | Windows")) || !part.HasComponent<MeshRendererComponent>())
			continue;
		auto& renderer = part.GetComponent<MeshRendererComponent>();
		const auto mesh = assets.GetMeshData(renderer.MeshID);
		if (!mesh)
			continue;
		const glm::vec3 middle = glm::inverse(m_Scene->ComputeWorldTransform(part)) * glm::vec4(window.Middle, 1.0f);
		size_t gone = 0;
		MeshData left = WithoutPieces(*mesh, [&](const glm::vec3& low, const glm::vec3& high) {
			const bool isIn = glm::all(glm::greaterThan(low, middle - half)) && glm::all(glm::lessThan(high, middle + half));
			gone += isIn;
			return isIn;
		});
		if (gone == 0)
			continue;
		const uint16_t bits = part.GetComponent<Collider3DComponent>().CategoryBits;
		part.RemoveComponent<Collider3DComponent>();
		if (!left.IsValid()) // Nothing is left of it.
		{
			renderer.Visible = false;
			continue;
		}
		renderer.MeshID = assets.Add(std::move(left));
		part.AddComponent<Collider3DComponent>(Collider3DComponent::Mesh()).CategoryBits = bits;
	}
}

void HouseBody::SetEye(const glm::vec3& eye)
{
	for (Beam& beam : m_Beams)
	{
		const glm::vec3 way = beam.To - beam.From;
		const float along = std::clamp(glm::dot(eye - beam.From, way) / glm::dot(way, way), 0.0f, 1.0f);
		const float near = Smooth((glm::distance(eye, beam.From + way * along) - beam.Radius * 0.7f) / 1.2f);
		if (std::abs(near - beam.Near) < 0.004f && (near > 0.0f || beam.Near == 0.0f))
			continue;
		beam.Near = near;
		Show(beam);
	}
}

// The mark of a lamp says how strong it is, how far it shines, and how wide its beam is.
void HouseBody::AddLamp(Entity mark, const std::string& name)
{
	const glm::vec3 strength = mark.GetComponent<TransformComponent>().Scale;
	const glm::mat4 world = m_Scene->ComputeWorldTransform(mark);
	Lamp lamp;
	lamp.Name = name;
	lamp.Body = mark;
	lamp.Place = lamp.Switch = glm::vec3(world[3]);
	const glm::quat turn = glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(world[0])), glm::normalize(glm::vec3(world[1])), glm::normalize(glm::vec3(world[2])))));
	const auto add = [&](const char* kind) {
		Entity light = m_Scene->CreateEntity(kind + name);
		auto& transform = light.GetComponent<TransformComponent>();
		transform.Position = lamp.Place;
		transform.Rotation = turn;
		light.AddComponent<LampComponent>().Color = { 1.0f, 0.70f, 0.38f };
		light.SetParent(Root);
		return light;
	};
	lamp.Beam = add("Beam of ");
	auto& beam = lamp.Beam.GetComponent<LampComponent>();
	beam.Shape = LampShape::Spot;
	beam.Range = strength.y;
	beam.OuterAngle = strength.z;
	beam.InnerAngle = strength.z * 0.35f;
	lamp.Glow = add("Glow of ");
	auto& glow = lamp.Glow.GetComponent<LampComponent>();
	glow.Shape = LampShape::Point;
	glow.Range = std::min(strength.y * 0.5f, 2.2f);
	m_Lamps.push_back(lamp);
	Switch(m_Lamps.size() - 1, StartsWith(mark.GetComponent<TagComponent>().Tag, "Light on"));
}

void HouseBody::Switch(size_t number, bool on)
{
	Lamp& lamp = m_Lamps.at(number);
	lamp.IsOn = on;
	const float strength = on ? lamp.Body.GetComponent<TransformComponent>().Scale.x : 0.0f;
	lamp.Beam.GetComponent<LampComponent>().Intensity = strength;
	lamp.Glow.GetComponent<LampComponent>().Intensity = strength * 0.12f;

	// Its glass and its shade glow. All lamps that are off share their materials, and so do those that are on.
	AssetRegistry& assets = AssetRegistry::Get();
	if (m_Glowing.empty())
		for (const auto& [name, brightness] : { std::pair("Lamp glass", 2.6f), std::pair("Lamp shade", 0.75f) })
			if (const AssetID dark = assets.FindByPath(std::string("models/House/") + name + ".material.json"))
				if (const std::shared_ptr<Material> material = assets.GetMaterial(dark))
				{
					MaterialData data = material->GetData();
					data.Emissive = { 1.0f, 0.60f, 0.26f };
					data.EmissiveStrength = brightness;
					m_Glowing.push_back({ dark, assets.Add(Material::Create(data)) });
				}
	for (Entity entity : m_Scene->GetEntityAndDescendants(Root))
		if (entity.GetComponent<TagComponent>().Tag == "Lamp | " + lamp.Name)
			if (auto* renderer = entity.TryGetComponent<MeshRendererComponent>())
				for (AssetID& material : renderer->MaterialIDs)
					for (const auto& [dark, glowing] : m_Glowing)
						if (material == dark || material == glowing)
						{
							material = on ? glowing : dark;
							break;
						}
}

int HouseBody::FindLampNear(const glm::vec3& point, float reach) const
{
	int best = -1;
	for (size_t i = 0; i < m_Lamps.size(); ++i)
	{
		const float distance = std::min(glm::distance(point, m_Lamps[i].Switch), glm::distance(point, m_Lamps[i].Place));
		if (distance < reach)
		{
			reach = distance;
			best = static_cast<int>(i);
		}
	}
	return best;
}

bool HouseBody::IsInside(const glm::vec3& point) const
{
	return m_Scene && glm::all(glm::lessThanEqual(glm::abs(glm::conjugate(Turn) * (point - m_Middle)), m_HalfSize));
}

int HouseBody::FindRoomAt(const glm::vec3& point) const
{
	// The smallest one counts: the cupboard under the stairs lies in the box of the stairs.
	int best = -1;
	float least = std::numeric_limits<float>::max();
	for (size_t i = 0; i < m_Rooms.size(); ++i)
	{
		const glm::vec3 way = glm::abs(glm::conjugate(Turn) * (point - m_Rooms[i].Middle)), half = m_Rooms[i].HalfSize;
		if (glm::all(glm::lessThanEqual(way, half)) && half.x * half.y * half.z < least)
		{
			least = half.x * half.y * half.z;
			best = static_cast<int>(i);
		}
	}
	return best;
}
