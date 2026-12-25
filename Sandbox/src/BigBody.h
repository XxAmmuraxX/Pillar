#pragma once

#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

// A giant with the skeleton of a model: a back of several bones, two huge legs and six thin ones that begin at
// different places along it, six arms with fingers, a neck of twelve bones and a belly. Its bones are ordinary
// objects without anything to see. They are turned like those of a model from Blender: Y points along the bone.
//
// It stands 15 metres high and looks along -Z. The demo dresses it, and tests let it walk as it is.
struct BigBody
{
	enum class Kind { Back, BigLeg, Stilt, Toe, Arm, Finger, Neck, Head, Belly };
	// Called for each bone, with its length and how thick it should be
	using Dresser = std::function<void(Pillar::Entity bone, float length, float thickness, Kind kind)>;

	Pillar::Entity Body, Hips, Chest, Head;
	std::vector<Pillar::Entity> Back, Neck; // From the body outwards
	std::vector<Pillar::Entity> Feet;       // The soles. The first two are the huge ones: front left and back left.
	std::vector<Pillar::Entity> Hands, Belly, Folds;
	std::vector<uint32_t> ArmParts;         // Of each hand

	static glm::quat Along(const glm::vec3& bone)
	{
		const glm::vec3 way = glm::normalize(bone), up(0.0f, 1.0f, 0.0f), axis = glm::cross(up, way);
		const float sine = glm::length(axis);
		if (sine < 1e-5f)
			return way.y < 0.0f ? glm::quat(0.0f, 1.0f, 0.0f, 0.0f) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		return glm::angleAxis(std::atan2(sine, way.y), axis / sine);
	}

	// A bone from one place to another. Both are seen from the ground below the middle of the body.
	Pillar::Entity AddBone(Pillar::Entity parent, const std::string& name, const glm::vec3& from, const glm::vec3& to, float thickness, Kind kind)
	{
		Pillar::Scene& scene = *Body.GetScene();
		Pillar::Entity bone = scene.CreateEntity(name);
		scene.SetParent(bone, parent, false);
		Pillar::TransformComponent seen;
		seen.Position = from - glm::vec3(0.0f, Height, 0.0f);
		seen.Rotation = Along(to - from);
		glm::mat4 above(1.0f);
		for (Pillar::Entity one = parent; one != Body; one = one.GetParent())
			above = one.GetComponent<Pillar::TransformComponent>().GetTransform() * above;
		auto& transform = bone.GetComponent<Pillar::TransformComponent>();
		transform.SetFromMatrix(glm::inverse(above) * seen.GetTransform());
		transform.Scale = glm::vec3(1.0f);
		if (Dress)
			Dress(bone, glm::distance(from, to), thickness, kind);
		return bone;
	}

	// A row of bones through these places. The last place is where the last bone ends.
	std::vector<Pillar::Entity> AddRow(Pillar::Entity parent, const std::string& name, const std::vector<glm::vec3>& places, float thick, float thin, Kind kind)
	{
		std::vector<Pillar::Entity> row;
		for (size_t i = 0; i + 1 < places.size(); ++i)
			row.push_back(parent = AddBone(parent, name + std::to_string(i + 1), places[i], places[i + 1], glm::mix(thick, thin, i / std::max(places.size() - 2.0f, 1.0f)), kind));
		return row;
	}

	// Fingers or toes in a fan. They bend a little towards the palm.
	void AddFingers(Pillar::Entity hand, const std::string& name, const glm::vec3& from, const glm::vec3& way, const glm::vec3& palm, int count, int bones, float length, float thickness, Kind kind)
	{
		const glm::vec3 ahead = glm::normalize(way - palm * glm::dot(way, palm));
		for (int i = 0; i < count; ++i)
		{
			const float side = count > 1 ? i / (count - 1.0f) - 0.5f : 0.0f;
			glm::vec3 now = glm::angleAxis(side * 1.4f, palm) * ahead;
			const glm::vec3 across = glm::cross(now, palm);
			std::vector<glm::vec3> places{ from + now * length * 0.25f };
			for (int bone = 0; bone < bones; ++bone)
			{
				places.push_back(places.back() + now * (length * 0.75f / bones));
				now = glm::angleAxis(0.12f, across) * now;
			}
			AddRow(hand, name + std::to_string(i + 1) + ".", places, thickness, thickness * 0.6f, kind);
		}
	}

	Pillar::Entity AddLeg(Pillar::Entity back, const std::string& name, std::vector<glm::vec3> places, float thick, float thin, Kind kind)
	{
		const glm::vec3 sole = places.back(), ankle = places[places.size() - 2];
		auto row = AddRow(back, name, places, thick, thin, kind);
		Pillar::Entity foot = AddBone(row.back(), name + ".Sole", sole, sole + glm::vec3(0.0f, 0.0f, -0.1f), 0.0f, kind);
		auto& leg = foot.AddComponent<Pillar::LegComponent>();
		leg.Parts = static_cast<uint32_t>(row.size());
		leg.FootParts = 1;
		leg.LiesFlat = true;
		leg.Thickness = thin;
		const bool isBig = kind == Kind::BigLeg;
		AddFingers(row.back(), name + ".Toe", glm::vec3(ankle.x, thin * 0.35f, ankle.z), { 0.0f, 0.0f, -1.0f }, { 0.0f, -1.0f, 0.0f }, isBig ? 5 : 3, isBig ? 3 : 2, isBig ? 3.0f : 0.8f, thin * 0.35f, Kind::Toe);
		Feet.push_back(foot);
		return foot;
	}

	Pillar::Entity AddArm(Pillar::Entity back, const std::string& name, const std::vector<glm::vec3>& places, float thickness)
	{
		auto row = AddRow(back, name, places, thickness, thickness * 0.7f, Kind::Arm);
		const glm::vec3 wrist = places.back(), way = glm::normalize(wrist - places[places.size() - 2]);
		glm::vec3 palm = glm::vec3(0.0f, -1.0f, 0.0f) - way * -way.y;
		palm = glm::length(palm) > 0.2f ? glm::normalize(palm) : glm::vec3(0.0f, 0.0f, 1.0f);
		const float size = std::max(0.18f * [&] { float length = 0.0f; for (size_t i = 1; i < places.size(); ++i) length += glm::distance(places[i], places[i - 1]); return length; }(), 0.3f);
		Pillar::Entity hand = AddBone(row.back(), name + ".Hand", wrist, wrist + way * size * 0.5f, thickness * 0.8f, Kind::Arm);
		AddFingers(hand, name + ".Finger", wrist + way * size * 0.35f, way, palm, 5, 3, size, thickness * 0.35f, Kind::Finger);
		Hands.push_back(hand);
		ArmParts.push_back(static_cast<uint32_t>(row.size()));
		return hand;
	}

	Dresser Dress;
	static constexpr float Height = 12.0f; // Of the middle of the body above the ground

	// Stands with its feet on this place.
	static BigBody Make(Pillar::Scene& scene, const glm::vec3& ground, Dresser dresser = nullptr)
	{
		using namespace Pillar;
		BigBody big;
		big.Dress = std::move(dresser);
		big.Body = scene.CreateEntity("Big body");
		big.Body.GetComponent<TransformComponent>().Position = ground + glm::vec3(0.0f, Height, 0.0f);
		auto& collider = big.Body.AddComponent<Collider3DComponent>(Collider3DComponent::Capsule(1.5f, 9.0f));
		collider.Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f));
		collider.Offset = { 0.0f, 0.5f, 1.5f };
		collider.CategoryBits = 0x0002;
		big.Body.AddComponent<Rigidbody3DComponent>().Mass = 20000.0f;
		auto& creature = big.Body.AddComponent<CreatureComponent>();
		creature.GroundMask = static_cast<uint16_t>(~0x0002);
		creature.Firmness = 1.0f;
		creature.StepHeight = 0.14f;

		// The back goes both ways from the middle.
		big.Hips = big.AddBone(big.Body, "Hips", { 0.0f, 12.0f, 1.0f }, { 0.3f, 13.2f, 5.6f }, 1.3f, Kind::Back);
		big.Back = big.AddRow(big.Body, "Spine", { { 0.0f, 12.0f, 1.0f }, { 0.0f, 11.8f, -0.5f }, { 0.0f, 12.4f, -1.8f }, { 0.0f, 13.4f, -2.8f } }, 1.5f, 1.0f, Kind::Back);
		big.Chest = big.Back.back();

		const auto own = [](Entity foot, float time, float height, float share)
		{
			auto& leg = foot.GetComponent<LegComponent>();
			leg.StepTime = time;
			leg.StepHeight = height;
			leg.Share = share;
		};
		own(big.AddLeg(big.Back[1], "Giant.Front", { { -1.7f, 14.3f, -1.2f }, { -3.6f, 13.1f, -3.3f }, { -4.1f, 9.0f, -4.8f }, { -4.3f, 4.2f, -6.5f }, { -4.5f, 1.3f, -6.8f }, { -4.5f, 0.0f, -7.3f } }, 1.0f, 0.6f, Kind::BigLeg), 1.5f, 0.1f, 4.0f);
		own(big.AddLeg(big.Hips, "Giant.Back", { { 0.0f, 13.6f, 5.7f }, { -1.7f, 15.2f, 9.3f }, { -3.1f, 9.2f, 8.6f }, { -4.3f, 2.1f, 7.5f }, { -4.3f, 0.0f, 7.0f } }, 1.2f, 0.8f, Kind::BigLeg), 1.7f, 0.1f, 4.0f);
		const std::vector<std::vector<glm::vec3>> stilts{
			{ { 0.5f, 12.2f, -2.3f }, { 1.9f, 14.0f, -6.5f }, { 2.3f, 9.2f, -8.0f }, { 4.3f, 5.3f, -7.3f }, { 4.4f, 0.5f, -7.3f }, { 4.4f, 0.0f, -7.4f } },
			{ { 1.0f, 11.7f, -0.4f }, { 3.3f, 9.2f, -3.5f }, { 5.1f, 5.8f, -4.1f }, { 7.9f, 2.8f, -3.3f }, { 8.1f, 0.4f, -3.3f }, { 8.1f, 0.0f, -3.4f } },
			{ { 0.3f, 10.2f, 0.0f }, { 0.3f, 9.4f, 0.5f }, { 0.1f, 7.6f, 2.6f }, { 1.8f, 4.2f, 1.2f }, { 1.9f, 0.4f, 1.1f }, { 1.9f, 0.0f, 1.0f } },
			{ { 0.4f, 11.3f, 5.7f }, { 0.9f, 10.4f, 5.0f }, { 1.6f, 7.6f, 5.7f }, { 2.4f, 4.4f, 5.0f }, { 2.5f, 0.4f, 5.0f }, { 2.5f, 0.0f, 4.9f } },
			{ { 1.3f, 12.4f, 6.5f }, { -4.7f, 11.9f, 11.3f }, { -4.7f, 8.4f, 11.2f }, { -4.2f, 4.5f, 10.8f }, { -4.1f, 0.4f, 10.7f }, { -4.1f, 0.0f, 10.6f } },
			{ { 1.5f, 12.8f, 5.2f }, { 6.0f, 12.1f, 9.2f }, { 8.9f, 7.2f, 8.3f }, { 10.4f, 4.4f, 8.5f }, { 10.6f, 0.4f, 8.5f }, { 10.6f, 0.0f, 8.4f } } };
		const Entity roots[] = { big.Chest, big.Back[1], big.Back[0], big.Hips, big.Hips, big.Hips };
		for (int i = 0; i < 6; ++i)
			big.AddLeg(roots[i], "Stilt" + std::to_string(i + 1) + ".", stilts[i], 0.35f, 0.16f, Kind::Stilt);

		big.AddArm(big.Back[1], "Cradle.A", { { -1.5f, 12.4f, -1.0f }, { -3.9f, 11.4f, -0.4f }, { -5.0f, 10.6f, -2.2f } }, 0.3f);
		big.AddArm(big.Back[0], "Cradle.B", { { -1.1f, 10.4f, 0.2f }, { -3.6f, 9.7f, 0.9f }, { -4.6f, 9.3f, -1.2f } }, 0.28f);
		big.AddArm(big.Hips, "Dorsal", { { 0.3f, 14.2f, 5.4f }, { -1.5f, 15.4f, 4.6f }, { -2.6f, 15.8f, 3.0f } }, 0.25f);
		big.AddArm(big.Chest, "Eave", { { 0.6f, 12.6f, -2.8f }, { 0.9f, 10.6f, -6.4f }, { 0.2f, 7.6f, -8.0f } }, 0.4f);
		big.AddArm(big.Chest, "Feeler", { { 0.0f, 11.7f, -3.0f }, { -0.4f, 9.3f, -4.6f }, { -1.1f, 5.6f, -6.2f }, { -1.3f, 4.2f, -8.4f } }, 0.3f);
		big.AddArm(big.Back[1], "Vestige", { { 1.2f, 11.5f, -1.0f }, { 2.0f, 10.6f, -1.2f }, { 2.3f, 10.2f, -2.2f } }, 0.16f);

		// The neck: a smooth curve through a few places
		const std::vector<glm::vec3> spots{ { 0.0f, 12.4f, -1.9f }, { 0.0f, 13.4f, -2.8f }, { -0.4f, 15.4f, -5.0f }, { -0.9f, 15.4f, -7.8f }, { -1.0f, 13.6f, -9.6f }, { -1.0f, 12.0f, -10.0f } };
		std::vector<glm::vec3> curve;
		for (int i = 0; i <= 12; ++i)
		{
			const float place = 1.0f + i / 12.0f * 3.0f;
			const int spot = std::min(static_cast<int>(place), 3);
			const float t = place - spot;
			const glm::vec3 &a = spots[spot - 1], &b = spots[spot], &c = spots[spot + 1], &d = spots[spot + 2];
			curve.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t));
		}
		big.Neck = big.AddRow(big.Chest, "Neck", curve, 0.6f, 0.35f, Kind::Neck);
		big.Head = big.AddBone(big.Neck.back(), "Head", curve.back(), curve.back() + glm::vec3(0.0f, -0.7f, -1.4f), 0.55f, Kind::Head);

		// What swings: a heavy belly, and folds of skin below the back and along the legs
		for (int i = 0; i < 4; ++i)
		{
			const glm::vec3 place(i % 2 ? 0.7f : -0.7f, 11.2f, 0.2f + i / 2 * 2.6f);
			big.Belly.push_back(big.AddBone(i < 2 ? big.Back[0] : big.Hips, "Belly" + std::to_string(i + 1), place, place + glm::vec3(0.0f, -1.6f, 0.0f), 1.5f, Kind::Belly));
		}
		for (int i = 0; i < 16; ++i)
		{
			const glm::vec3 place((i % 2 ? 1.0f : -1.0f) * 1.2f, 11.4f, -1.4f + i / 2 * 0.9f);
			big.Folds.push_back(big.AddBone(i < 6 ? big.Back[0] : big.Hips, "Fold" + std::to_string(i + 1), place, place + glm::vec3(0.0f, -1.2f, 0.0f), 0.18f, Kind::Belly));
		}
		return big;
	}
};
