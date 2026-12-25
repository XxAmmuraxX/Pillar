#include "Grip.h"

#include "BroodBody.h"
#include "Film.h"

#include "Pillar.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/TouchComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace
{
	constexpr float GetsIn = 1.2f, GetsOut = 0.8f; // Seconds
	bool IsRoomToStand(HouseBody::HidingKind kind) { return kind == HouseBody::HidingKind::InWardrobe || kind == HouseBody::HidingKind::InCloset || kind == HouseBody::HidingKind::Behind; }
}

void Grip::Wake(Stage& stage, Player& you)
{
	*this = {};
	m_Stage = &stage;
	m_You = &you;
	for (Entity thing : stage.House.GetThings())
		thing.AddComponent<TouchComponent>().OnBegin = [this](const ::Touch& touch) {
			if (m_Time < 2.0f || m_NextThud > 0.0f || touch.Speed < 0.9f) // At first everything only settles.
				return;
			m_NextThud = 0.09f;
			const float hard = std::min(touch.Speed / 7.0f, 1.0f);
			m_Stage->Sounds.Play("thing_hit", touch.Point, { 0.25f + 0.75f * hard, 1.12f - 0.2f * hard, 14.0f + 26.0f * hard });
			const bool isYours = m_Flies > 0.0f && m_Thrown && touch.Self == static_cast<entt::entity>(m_Thrown);
			m_Stage->MakeNoise(touch.Point, 5.0f + 25.0f * hard, Noise::Kind::Thing, isYours ? Noise::By::You : Noise::By::Nobody);
		};
}

float Grip::GetCover() const
{
	const HouseBody::HidingPlace* place = GetPlace();
	return place && place->Kind == HouseBody::HidingKind::Behind && !m_IsLeaving ? 0.93f * Smooth(m_PlaceTime / GetsIn) : 0.0f;
}

// What you look at most directly, of all that is close enough
Grip::Target Grip::Look() const
{
	const HouseBody& house = m_Stage->House;
	const glm::vec3 eyes = m_You->GetEyes(), ahead = m_You->GetAhead(), feet = m_You->GetFeet();
	Target best;
	float least = 1.0f;
	const auto consider = [&](Kind what, int number, const glm::vec3& point, float reach, float wide, bool canBeBehind) {
		const glm::vec3 way = point - eyes;
		const float distance = glm::length(way);
		if (distance > reach || distance < 1e-3f)
			return;
		const float off = std::acos(std::clamp(glm::dot(way, ahead) / distance, -1.0f, 1.0f));
		const float worth = 0.75f * off / wide + 0.25f * distance / reach;
		if (off > wide || worth >= least)
			return;
		if (!canBeBehind && m_Stage->Physics.Raycast(eyes, point - way / distance * 0.12f, Stage::GroundBit))
			return;
		least = worth;
		best = { what, number, point };
	};
	if (house)
	{
		std::vector<bool> isHidingDoor(house.GetDoors().size(), false);
		const auto& places = house.GetHidingPlaces();
		for (int i = 0; i < static_cast<int>(places.size()); ++i)
		{
			for (const int door : places[i].Doors)
				isHidingDoor[door] = true;
			const bool stands = IsRoomToStand(places[i].Kind);
			if (glm::distance(feet, places[i].Enter) < 1.25f)
				consider(Kind::Place, i, places[i].Place + glm::vec3(0.0f, stands ? 1.15f : 0.35f, 0.0f), 2.4f, stands ? 0.55f : 0.65f, true);
		}
		for (int i = 0; i < static_cast<int>(house.GetDoors().size()); ++i)
			if (!isHidingDoor[i])
			{
				const HouseBody::Door& door = house.GetDoors()[i];
				const glm::vec3 handle = house.GetHandle(i), hinge(door.Hinge.x, handle.y, door.Hinge.z);
				consider(Kind::Door, i, handle, 2.0f, 0.65f, true);
				consider(Kind::Door, i, glm::mix(hinge, handle, 0.55f), 1.8f, 0.60f, true);
			}
		for (int i = 0; i < static_cast<int>(house.GetLamps().size()); ++i)
		{
			consider(Kind::Lamp, i, house.GetLamps()[i].Switch, 1.6f, 0.30f, false);
			consider(Kind::Lamp, i, house.GetLamps()[i].Place, 1.5f, 0.35f, false);
		}
		for (int i = 0; i < static_cast<int>(house.GetThings().size()); ++i)
		{
			Entity thing = house.GetThings()[i];
			if (!thing.HasComponent<MeshRendererComponent>() || thing.GetComponent<MeshRendererComponent>().Visible)
				consider(Kind::Thing, i, m_Stage->Level.GetWorldPosition(thing) + glm::vec3(0.0f, 0.05f, 0.0f), 2.0f, 0.24f, false);
		}
	}
	if (m_Stage->Car && !m_Stage->HasAlarm())
		consider(Kind::Car, 0, m_Stage->Level.GetWorldPosition(m_Stage->Car) + glm::vec3(0.0f, 0.9f, 0.0f), 2.9f, 0.8f, true);
	return best;
}

void Grip::Update(float dt, bool isFree)
{
	m_Hint.clear();
	m_Time += dt;
	m_Flies = std::max(m_Flies - dt, 0.0f);
	m_NextThud = std::max(m_NextThud - dt, 0.0f);
	if ((m_TouchTime -= dt) < 0.0f)
		m_Touch.reset();
	if (m_ThrowSteps > 0 && m_Thrown) // The physics gets it back, and then its speed.
	{
		--m_ThrowSteps;
		m_Stage->Physics.SetLinearVelocity(m_Thrown, m_Throw);
		m_Stage->Physics.SetAngularVelocity(m_Thrown, glm::vec3(5.0f, 3.0f, -4.0f));
	}
	const bool uses = isFree && Keys::JustPressed(PIL_KEY_F);
	if (IsHiding())
	{
		Hide(dt, uses);
		return;
	}
	if (!isFree)
		return;
	if (m_Held)
	{
		m_Hint = "throw it";
		if (uses || (Input::GetCursorMode() == CursorMode::Locked && Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT)))
			Throw();
		return;
	}
	const Target target = Look();
	const HouseBody& house = m_Stage->House;
	switch (target.What)
	{
	case Kind::Nothing: return;
	case Kind::Door: m_Hint = house.GetDoors()[target.Number].IsOpen ? "shut the door" : "open the door"; break;
	case Kind::Lamp: m_Hint = house.GetLamps()[target.Number].IsOn ? "switch the lamp off" : "switch the lamp on"; break;
	case Kind::Thing: m_Hint = Entity(house.GetThings()[target.Number]).GetComponent<TagComponent>().Tag == "Prop | Torch" ? "take the torch" : "pick it up"; break;
	case Kind::Car: m_Hint = "shake the car"; break;
	case Kind::Place:
		switch (house.GetHidingPlaces()[target.Number].Kind)
		{
		case HouseBody::HidingKind::UnderTable: m_Hint = "hide under the table"; break;
		case HouseBody::HidingKind::UnderBed: m_Hint = "hide under the bed"; break;
		case HouseBody::HidingKind::Behind: m_Hint = "hide behind it"; break;
		default: m_Hint = "hide in there"; break;
		}
		break;
	}
	if (uses)
		Use(target);
}

void Grip::Use(const Target& target)
{
	HouseBody& house = m_Stage->House;
	Touch(target.Point, 0.7f);
	switch (target.What)
	{
	case Kind::Nothing: break;
	case Kind::Door:
	{
		// Whoever runs, slams it. Whoever is low, takes their time, and only the hinges can be heard.
		const bool opens = !house.GetDoors()[target.Number].IsOpen;
		house.Open(target.Number, opens, m_You->GetSpeed() > 3.5f ? 0.34f : m_You->GetCrouch() > 0.5f ? 2.6f : 0.9f);
		m_You->Write(opens ? Deed::OpensDoor : Deed::ShutsDoor, target.Number);
		break;
	}
	case Kind::Lamp:
	{
		const bool on = !house.GetLamps()[target.Number].IsOn;
		house.Switch(target.Number, on);
		m_Stage->Sounds.Play("torch_click", target.Point, { 0.8f, 0.8f, 12.0f });
		m_You->Write(on ? Deed::LightOn : Deed::LightOff);
		break;
	}
	case Kind::Thing:
	{
		Entity thing = house.GetThings()[target.Number];
		m_Stage->Sounds.PlayInside("player_cloth", 0.4f);
		if (thing.GetComponent<TagComponent>().Tag == "Prop | Torch")
		{
			m_You->HasTorch = true;
			thing.GetComponent<MeshRendererComponent>().Visible = false;
			thing.GetComponent<Rigidbody3DComponent>().IsEnabled = false;
			break;
		}
		m_Held = thing;
		if (thing.GetParent())
			m_Stage->Level.SetParent(thing, {}, true);
		thing.GetComponent<Rigidbody3DComponent>().IsEnabled = false;
		break;
	}
	case Kind::Car:
		m_Stage->SetOffAlarm();
		break;
	case Kind::Place:
		m_Place = target.Number;
		m_PlaceTime = 0.0f;
		m_IsLeaving = m_HasShut = false;
		m_From = m_You->GetEyes();
		m_You->HasHands = false;
		m_Stage->Sounds.PlayInside("player_cloth", 0.5f);
		m_You->Write(IsRoomToStand(house.GetHidingPlaces()[m_Place].Kind) ? Deed::OpensDoor : Deed::Crouches);
		for (const int door : house.GetHidingPlaces()[m_Place].Doors)
			house.Open(door, true, 0.6f);
		break;
	}
}

void Grip::Throw()
{
	const glm::vec3 ahead = m_You->GetAhead();
	m_Thrown = m_Held;
	m_Held = {};
	m_Thrown.GetComponent<Rigidbody3DComponent>().IsEnabled = true;
	m_Throw = ahead * 10.5f + glm::vec3(0.0f, 2.4f, 0.0f) + m_You->GetVelocity();
	m_ThrowSteps = 2;
	m_Flies = 4.0f;
	m_Stage->Sounds.PlayInside("player_cloth", 0.6f, 1.2f);
	Touch(m_You->GetEyes() + ahead * 0.7f, 0.25f);
}

void Grip::Hide(float dt, bool uses)
{
	HouseBody& house = m_Stage->House;
	const HouseBody::HidingPlace& place = house.GetHidingPlaces()[m_Place];
	m_PlaceTime += dt;
	const float wait = place.Doors.empty() ? 0.0f : 0.45f; // Until a door is open
	if (!m_IsLeaving)
	{
		const float share = Smooth((m_PlaceTime - wait) / GetsIn);
		// Down first, and then in
		const glm::vec3 before = place.Enter + glm::vec3(0.0f, place.Eyes.y - place.Place.y + 0.15f, 0.0f);
		m_You->Carried = glm::mix(glm::mix(m_From, before, share), glm::mix(before, place.Eyes, share), share);
		if (share < 1.0f)
			m_You->LookTo(m_You->GetEyes() + place.Look, 1.0f - std::exp(-dt * 4.5f));
		m_You->Toward = place.Look;
		m_You->Turns = place.Kind == HouseBody::HidingKind::InWardrobe ? 0.5f : 1.0f;
		if (m_PlaceTime > wait + GetsIn && !m_HasShut)
		{
			m_HasShut = true;
			for (const int door : place.Doors)
				house.Open(door, false, 0.9f);
			m_You->PutBody(place.Place);
		}
		if (m_PlaceTime > wait + GetsIn)
			m_Hint = "come out";
		if (uses && m_PlaceTime > wait + GetsIn)
		{
			m_IsLeaving = true;
			m_PlaceTime = 0.0f;
			m_From = place.Eyes;
			m_Stage->Sounds.PlayInside("player_cloth", 0.5f);
			m_You->Write(IsRoomToStand(place.Kind) ? Deed::OpensDoor : Deed::Rises);
			for (const int door : place.Doors)
				house.Open(door, true, 0.6f);
		}
		return;
	}
	const float height = place.Eyes.y - place.Place.y;
	m_You->Carried = glm::mix(m_From, place.Enter + glm::vec3(0.0f, height, 0.0f), Smooth((m_PlaceTime - wait) / GetsOut));
	m_You->Turns = 0.0f;
	if (m_PlaceTime > wait + GetsOut)
	{
		m_You->HasHands = true;
		m_You->PutAt(place.Enter + glm::vec3(0.0f, 0.02f, 0.0f), std::atan2(m_You->GetAhead().x, -m_You->GetAhead().z), height);
		m_Place = -1;
	}
}

void Grip::LetGo()
{
	if (m_Held)
	{
		m_Held.GetComponent<Rigidbody3DComponent>().IsEnabled = true;
		m_Held = {};
	}
	m_Place = -1;
	m_Touch.reset();
	m_Hint.clear();
	m_You->Turns = 0.0f;
}

void Grip::Follow(float)
{
	if (!m_Held)
		return;
	// In your left hand, a little below your eyes
	const glm::vec3 ahead = m_You->GetAhead(), right = glm::normalize(glm::cross(ahead, glm::vec3(0.0f, 1.0f, 0.0f))), up = glm::cross(right, ahead);
	auto& transform = m_Held.GetComponent<TransformComponent>();
	transform.Position = m_You->GetEyes() + ahead * 0.52f - right * 0.24f - up * 0.24f;
	transform.Rotation = glm::quatLookAt(ahead, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(0.5f, glm::vec3(0.0f, 0.0f, 1.0f));
}
