#include "PersonBody.h"
#include "CreatureLegs.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/MotionSystem.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace Pillar {

	namespace {

		// Without everything that programs put around a name. "mixamorig:LeftUpLeg" is "upleg" on the left.
		struct BoneName
		{
			std::string Name;
			char Side = 0; // L or R

			explicit BoneName(const std::string& full)
			{
				const size_t colon = full.find_last_of(":|");
				std::string text = colon == std::string::npos ? full : full.substr(colon + 1);
				std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				const auto cut = [&](const std::string& what, char side, bool onlyAtEnd)
				{
					const size_t place = onlyAtEnd ? (text.size() > what.size() && text.compare(text.size() - what.size(), what.size(), what) == 0 ? text.size() - what.size() : std::string::npos) : text.find(what);
					if (Side || place == std::string::npos)
						return;
					Side = side;
					text.erase(place, what.size());
				};
				cut("left", 'L', false);
				cut("right", 'R', false);
				for (const char* gap : { ".", "_", "-", " " })
				{
					cut(std::string(gap) + "l", 'L', true);
					cut(std::string(gap) + "r", 'R', true);
				}
				if (text.compare(0, 4, "def-") == 0)
					text.erase(0, 4);
				for (const char c : text)
					if (std::isalnum(static_cast<unsigned char>(c)))
						Name += c;
			}
		};

		struct Bone
		{
			entt::entity Object;
			BoneName Name;
			int Parent = -1;
			glm::mat4 Rest{ 1.0f }; // In the space of the person
		};

		glm::quat TurnOf(const glm::mat4& matrix)
		{
			TransformComponent parts;
			parts.SetFromMatrix(matrix);
			return glm::normalize(parts.Rotation);
		}

	}

	uint32_t PersonBody::GetTwin(uint32_t part)
	{
		constexpr uint32_t twins[PartCount] = { Hips, Belly, Chest, Head, UpperArmR, LowerArmR, UpperArmL, LowerArmL, UpperLegR, LowerLegR, FootR, UpperLegL, LowerLegL, FootL };
		return twins[part];
	}

	std::string PersonBody::Measure(Scene& scene, entt::entity person, const RestOf& rest, float mass, Objects& objects)
	{
		const entt::registry& registry = scene.GetRegistry();
		std::vector<Bone> bones;
		for (const Entity below : scene.GetEntityAndDescendants(Entity(person, &scene)))
		{
			const entt::entity handle = below;
			if (handle == person)
				continue;
			Bone bone{ handle, BoneName(registry.get<TagComponent>(handle).Tag) };
			const entt::entity parent = Entity(handle, &scene).GetParent();
			for (size_t i = 0; i < bones.size(); ++i)
				if (bones[i].Object == parent)
					bone.Parent = static_cast<int>(i);
			bone.Rest = (bone.Parent >= 0 ? bones[bone.Parent].Rest : glm::mat4(1.0f)) * rest(handle).GetTransform();
			bones.push_back(bone);
		}

		const auto find = [&](char side, std::initializer_list<const char*> names)
		{
			for (const char* name : names) // The best name first
				for (size_t i = 0; i < bones.size(); ++i)
					if (bones[i].Name.Side == side && bones[i].Name.Name == name)
						return static_cast<int>(i);
			return -1;
		};
		std::array<int, PartCount> found;
		found.fill(-1);
		found[Hips] = find(0, { "hips", "pelvis", "hip" });
		for (const bool isLeft : { true, false })
		{
			const char side = isLeft ? 'L' : 'R';
			const uint32_t arm = isLeft ? UpperArmL : UpperArmR, leg = isLeft ? UpperLegL : UpperLegR;
			found[arm] = find(side, { "upperarm", "arm" });
			found[arm + 1] = find(side, { "lowerarm", "forearm" });
			found[leg] = find(side, { "upperleg", "upleg", "thigh" });
			found[leg + 1] = find(side, { "lowerleg", "shin", "calf", "leg" });
			found[leg + 2] = find(side, { "foot", "ankle" });
		}
		found[Head] = find(0, { "neck", "neck1", "neck01", "head" });

		// The chest is where both arms and the neck come together, and the belly is what comes after the hips.
		const auto isBelow = [&](int bone, int above) { while (bone >= 0 && bone != above) bone = bones[bone].Parent; return bone >= 0; };
		if (found[UpperArmL] >= 0 && found[UpperArmR] >= 0 && found[Head] >= 0 && found[Hips] >= 0)
		{
			int chest = bones[found[UpperArmL]].Parent;
			while (chest >= 0 && !(isBelow(found[UpperArmR], chest) && isBelow(found[Head], chest)))
				chest = bones[chest].Parent;
			found[Chest] = chest;
			for (int bone = chest; bone >= 0 && bone != found[Hips]; bone = bones[bone].Parent)
				if (bones[bone].Parent == found[Hips] && bone != chest)
					found[Belly] = bone;
		}

		constexpr const char* names[PartCount] = { "hips", "a bone between the hips and the chest", "a chest that carries the neck and both arms", "a neck", "a left upper arm", "a left lower arm", "a right upper arm", "a right lower arm",
			"a left upper leg", "a left lower leg", "a left foot", "a right upper leg", "a right lower leg", "a right foot" };
		constexpr uint32_t parents[PartCount] = { Hips, Hips, Belly, Chest, Chest, UpperArmL, Chest, UpperArmR, Hips, UpperLegL, LowerLegL, Hips, UpperLegR, LowerLegR };
		for (uint32_t i = 0; i < PartCount; ++i)
		{
			if (found[i] < 0)
				return std::string("This is not a person. The bones lack ") + names[i] + ".";
			if (i > 0 && !isBelow(found[i], found[parents[i]]))
				return "This is not a person. " + registry.get<TagComponent>(bones[found[i]].Object).Tag + " doesn't hang below " + registry.get<TagComponent>(bones[found[parents[i]]].Object).Tag + ".";
			objects[i] = bones[found[i]].Object;
		}

		// How everything lies at rest, in metres
		TransformComponent world;
		world.SetFromMatrix(scene.ComputeWorldTransform(person));
		const float scale = std::max((std::abs(world.Scale.x) + std::abs(world.Scale.y) + std::abs(world.Scale.z)) / 3.0f, 1e-4f);
		std::array<float, PartCount> size; // Of one unit in the bone's own space, in metres
		for (uint32_t i = 0; i < PartCount; ++i)
		{
			const glm::mat4& matrix = bones[found[i]].Rest;
			Parts[i] = Part();
			Parts[i].Parent = parents[i];
			Parts[i].Place = glm::vec3(matrix[3]) * scale;
			Parts[i].Turn = TurnOf(matrix);
			size[i] = std::max(glm::length(glm::vec3(matrix[0])), 1e-6f) * scale;
		}
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			const Part& above = Parts[parents[i]];
			Parts[i].Offset = glm::conjugate(above.Turn) * (Parts[i].Place - above.Place);
		}
		const auto childOf = [&](uint32_t part, std::initializer_list<const char*> wanted, const glm::vec3& otherwise)
		{
			for (const Bone& bone : bones)
				if (bone.Parent == found[part])
					for (const char* name : wanted)
						if (bone.Name.Name.compare(0, std::char_traits<char>::length(name), name) == 0)
							return glm::vec3(bone.Rest[3]) * scale;
			return otherwise;
		};

		const glm::vec3 up(0.0f, 1.0f, 0.0f), ahead(0.0f, 0.0f, -1.0f), right(1.0f, 0.0f, 0.0f);
		LegLength = 0.0f;
		for (const uint32_t leg : { UpperLegL, UpperLegR })
			LegLength += 0.5f * (glm::distance(Parts[leg].Place, Parts[leg + 1].Place) + glm::distance(Parts[leg + 1].Place, Parts[leg + 2].Place));
		if (!(LegLength > 1e-3f) || !std::isfinite(LegLength))
			return "This is not a person. Its legs have no length.";
		const float unit = LegLength / 0.831f; // Compared to somebody of 1.78 metres
		Height = 1.78f * unit;
		SoleHeight = 0.08f * unit;
		const float ground = 0.5f * (Parts[FootL].Place.y + Parts[FootR].Place.y) - SoleHeight;
		HipsHeight = Parts[Hips].Place.y - ground;
		Mass = mass > 0.0f ? mass : 75.0f * unit * unit * unit;

		// Shapes. Capsules lie along the bone, and boxes are straight at rest.
		const auto toOwn = [&](uint32_t i, Collider3DComponent collider, const glm::vec3& middle, const glm::quat& turn)
		{
			Part& part = Parts[i];
			part.Middle = glm::conjugate(part.Turn) * (middle - part.Place);
			collider.Offset = part.Middle / size[i];
			collider.Rotation = glm::normalize(glm::conjugate(part.Turn) * turn);
			collider.HalfExtents /= size[i];
			collider.Radius /= size[i];
			collider.Height /= size[i];
			collider.Friction = 0.9f;
			part.Collider = collider;
		};
		const auto capsule = [&](uint32_t i, const glm::vec3& end, float radius)
		{
			const glm::vec3 way = end - Parts[i].Place;
			const float length = glm::length(way);
			toOwn(i, Collider3DComponent::Capsule(radius * unit, length + radius * unit), Parts[i].Place + way * 0.5f, TurnBetween(up, NormalOr(way, -up)));
		};
		const auto box = [&](uint32_t i, const glm::vec3& middle, const glm::vec3& half) { toOwn(i, Collider3DComponent::Box(half), middle, glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); };
		box(Hips, Parts[Hips].Place + up * 0.01f * unit, glm::vec3(0.150f, 0.095f, 0.100f) * unit);
		{
			const glm::vec3 belly = Parts[Chest].Place - Parts[Belly].Place, chest = Parts[Head].Place - Parts[Chest].Place;
			box(Belly, Parts[Belly].Place + belly * 0.5f, { 0.130f * unit, glm::length(belly) * 0.5f, 0.090f * unit });
			box(Chest, Parts[Chest].Place + chest * 0.5f, { 0.155f * unit, glm::length(chest) * 0.5f, 0.110f * unit });
		}
		capsule(Head, Parts[Head].Place + (up * 0.27f + ahead * 0.02f) * unit, 0.085f);
		for (const uint32_t arm : { UpperArmL, UpperArmR })
		{
			capsule(arm, Parts[arm + 1].Place, 0.045f);
			const glm::vec3 way = NormalOr(Parts[arm + 1].Place - Parts[arm].Place, -up);
			const glm::vec3 hand = childOf(arm + 1, { "hand", "wrist" }, Parts[arm + 1].Place + way * 0.25f * unit);
			capsule(arm + 1, hand + NormalOr(hand - Parts[arm + 1].Place, way) * 0.09f * unit, 0.038f);
		}
		for (const uint32_t leg : { UpperLegL, UpperLegR })
		{
			capsule(leg, Parts[leg + 1].Place, 0.072f);
			capsule(leg + 1, Parts[leg + 2].Place, 0.050f);
			const glm::vec3 ankle = Parts[leg + 2].Place, toes = childOf(leg + 2, { "toe", "ball" }, ankle + ahead * 0.13f * unit);
			// From the heel to a little before the tips of the toes, which bend
			const glm::vec3 way = NormalOr({ toes.x - ankle.x, 0.0f, toes.z - ankle.z }, ahead);
			const float back = 0.065f * unit, front = glm::length(glm::vec2(toes.x - ankle.x, toes.z - ankle.z)) + 0.05f * unit;
			const glm::vec3 middle(ankle.x + way.x * (front - back) * 0.5f, ground + 0.035f * unit, ankle.z + way.z * (front - back) * 0.5f);
			toOwn(leg + 2, Collider3DComponent::Box({ 0.045f * unit, 0.035f * unit, (front + back) * 0.5f }), middle, TurnBetween(ahead, way));
		}

		// Weights, from tables of what people weigh where
		constexpr float shares[PartCount] = { 0.142f, 0.139f, 0.206f, 0.075f, 0.027f, 0.022f, 0.027f, 0.022f, 0.110f, 0.045f, 0.015f, 0.110f, 0.045f, 0.015f };
		for (uint32_t i = 0; i < PartCount; ++i)
			Parts[i].Mass = std::max(Mass * shares[i], 1e-3f);

		// Joints. How stiff and strong they are goes for somebody of 75 kilograms who is 1.78 metres tall.
		const float effort = Mass / 75.0f * unit;
		const auto joint = [&](uint32_t i, const glm::quat& middle, float strength, float stiffness)
		{
			Part& part = Parts[i];
			part.Zero = glm::normalize(middle * part.Turn);
			part.Rest = glm::normalize(glm::conjugate(Parts[part.Parent].Turn) * part.Zero);
			part.Strength = strength * effort;
			part.Stiffness = stiffness * effort;
			part.Brake = part.Stiffness * 0.08f * std::sqrt(unit); // Tall people move more slowly.
		};
		const auto ball = [&](uint32_t i, const glm::vec3& along, const glm::quat& middle, float swing, float twist, float strength, float stiffness)
		{
			joint(i, middle, strength, stiffness);
			Parts[i].Axis = glm::conjugate(Parts[i].Turn) * along;
			Parts[i].Swing = glm::radians(swing);
			Parts[i].Twist = glm::radians(twist);
		};
		// The lower part goes this way when it bends.
		const auto hinge = [&](uint32_t i, const glm::vec3& bends, float most, float strength, float stiffness)
		{
			joint(i, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), strength, stiffness);
			const glm::vec3 along = glm::normalize(Parts[i].Turn * Parts[i].Middle);
			Parts[i].IsHinge = true;
			Parts[i].Axis = glm::conjugate(Parts[i].Turn) * NormalOr(glm::cross(along, bends), right);
			Parts[i].Lower = glm::radians(-8.0f);
			Parts[i].Upper = glm::radians(most);
		};
		const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
		ball(Belly, up, none, 30.0f, 25.0f, 300.0f, 900.0f);
		ball(Chest, up, none, 30.0f, 25.0f, 300.0f, 900.0f);
		ball(Head, up, none, 50.0f, 55.0f, 60.0f, 120.0f);
		for (const bool isLeft : { true, false })
		{
			const uint32_t arm = isLeft ? UpperArmL : UpperArmR, leg = isLeft ? UpperLegL : UpperLegR;
			const float side = isLeft ? -1.0f : 1.0f;
			const glm::vec3 armWay = NormalOr(Parts[arm + 1].Place - Parts[arm].Place, -up), legWay = NormalOr(Parts[leg + 1].Place - Parts[leg].Place, -up);
			const glm::vec3 shin = NormalOr(Parts[leg + 2].Place - Parts[leg + 1].Place, -up);
			// Shoulders reach mostly forward and out, and hips forward.
			ball(arm, armWay, TurnBetween(armWay, glm::normalize(glm::vec3(side * 0.65f, -0.45f, -0.6f))), 100.0f, 80.0f, 110.0f, 250.0f);
			hinge(arm + 1, ahead, 145.0f, 80.0f, 150.0f);
			// In a deep crouch, the hips bend by 115 degrees and the ankles by 50. With less, the feet can't keep the balance.
			ball(leg, legWay, glm::angleAxis(glm::radians(46.0f), right) * TurnBetween(legWay, glm::normalize(glm::vec3(side * 0.12f, -1.0f, 0.0f))), 84.0f, 45.0f, 300.0f, 700.0f);
			hinge(leg + 1, -ahead, 150.0f, 300.0f, 700.0f);
			ball(leg + 2, shin, glm::angleAxis(glm::radians(6.0f), right), 52.0f, 25.0f, 180.0f, 450.0f);
		}
		return {};
	}

	glm::vec3 PersonBody::GetFoot(const PersonPose& pose, uint32_t upperLeg) const
	{
		const glm::quat upper = pose.Turns[Hips] * pose.Turns[upperLeg];
		return pose.Turns[Hips] * Parts[upperLeg].Offset + upper * (Parts[upperLeg + 1].Offset + pose.Turns[upperLeg + 1] * Parts[upperLeg + 2].Offset);
	}

	void PersonBody::PutFoot(PersonPose& pose, uint32_t upperLeg, const glm::vec3& there) const
	{
		const Part &shin = Parts[upperLeg + 1], &foot = Parts[upperLeg + 2];
		const glm::vec3 down(0.0f, -1.0f, 0.0f), way = there - pose.Turns[Hips] * Parts[upperLeg].Offset;
		const glm::quat upper = pose.Turns[Hips] * pose.Turns[upperLeg], lower = upper * pose.Turns[upperLeg + 1], footTurn = lower * pose.Turns[upperLeg + 2];
		const glm::vec3 knee = upper * shin.Offset;
		const auto bent = [&](float more) { return lower * glm::angleAxis(more, shin.Axis); };
		const auto reaches = [&](const glm::quat& turn) { return glm::length(knee + turn * foot.Offset); };
		const float a = glm::length(shin.Offset), b = glm::length(foot.Offset);
		const auto bend = [&](float reach) { return std::acos(glm::clamp((a * a + b * b - reach * reach) / (2.0f * a * b), -1.0f, 1.0f)); };
		const float side = reaches(bent(0.05f)) < reaches(bent(-0.05f)) ? 1.0f : -1.0f;
		const glm::quat newLower = bent(side * (bend(reaches(lower)) - bend(std::min(glm::length(way), (a + b) * 0.999f))));
		const glm::quat swing = TurnBetween(NormalOr(knee + newLower * foot.Offset, down), NormalOr(way, down));
		pose.Turns[upperLeg] = glm::normalize(glm::conjugate(pose.Turns[Hips]) * swing * upper);
		pose.Turns[upperLeg + 1] = glm::normalize(glm::conjugate(upper) * newLower);
		pose.Turns[upperLeg + 2] = glm::normalize(glm::conjugate(swing * newLower) * footTurn);
	}

	PersonPose PersonBody::GetCurled() const
	{
		PersonPose pose;
		pose.HipsHeight = HipsHeight * 0.5f;
		const auto degrees = [](float value) { return glm::radians(value); };
		// Around an axis to the right, legs and arms go forward, and what is above the hips goes back.
		const auto forward = [&](float angle) { return glm::angleAxis(degrees(angle), glm::vec3(1.0f, 0.0f, 0.0f)); };
		pose.Turns[Hips] = Parts[Hips].Turn;
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			const Part& part = Parts[i];
			if (part.IsHinge)
			{
				const bool isKnee = i == LowerLegL || i == LowerLegR;
				pose.Turns[i] = glm::normalize(part.Rest * glm::angleAxis(degrees(isKnee ? 55.0f : 70.0f), part.Axis));
				continue;
			}
			const float angle = i == Belly || i == Chest ? -14.0f : i == Head ? -22.0f : i == UpperArmL || i == UpperArmR ? 45.0f : i == UpperLegL || i == UpperLegR ? 48.0f : -10.0f;
			pose.Turns[i] = glm::normalize(glm::conjugate(Parts[part.Parent].Turn) * forward(angle) * part.Turn);
		}
		return pose;
	}

	void PersonReader::Start(Scene& scene, entt::entity person, const PersonBody::Objects& objects)
	{
		m_All.clear();
		for (const Entity below : scene.GetEntityAndDescendants(Entity(person, &scene)))
			if (static_cast<entt::entity>(below) != person)
				m_All.push_back(below);
		for (uint32_t i = 0; i < PersonBody::PartCount; ++i)
		{
			m_Chains[i].clear();
			for (Entity bone(objects[i], &scene); bone && static_cast<entt::entity>(bone) != person; bone = bone.GetParent())
			{
				if (i > 0 && bone != Entity(objects[i], &scene) && std::find(objects.begin(), objects.end(), static_cast<entt::entity>(bone)) != objects.end())
					break;
				m_Chains[i].insert(m_Chains[i].begin(), bone);
			}
		}
		TransformComponent world;
		world.SetFromMatrix(scene.ComputeWorldTransform(person));
		m_Scale = (std::abs(world.Scale.x) + std::abs(world.Scale.y) + std::abs(world.Scale.z)) / 3.0f;
	}

	PersonPose PersonReader::Read(const Scene& scene) const
	{
		const entt::registry& registry = scene.GetRegistry();
		const auto poseOf = [&](entt::entity bone) -> const TransformComponent&
		{
			const TransformComponent* wanted = MotionSystem::GetWantedPose(scene, bone);
			return wanted ? *wanted : registry.get<TransformComponent>(bone);
		};
		PersonPose pose;
		for (uint32_t i = 0; i < PersonBody::PartCount; ++i)
		{
			glm::quat turn(1.0f, 0.0f, 0.0f, 0.0f);
			glm::vec3 place(0.0f), scale(m_Scale);
			for (const entt::entity bone : m_Chains[i])
			{
				const TransformComponent& local = poseOf(bone);
				if (i == PersonBody::Hips)
				{
					place += turn * (local.Position * scale);
					scale *= local.Scale;
				}
				turn = turn * local.Rotation;
			}
			pose.Turns[i] = glm::normalize(turn);
			if (i == PersonBody::Hips)
			{
				pose.HipsHeight = place.y;
				pose.HipsAside = { place.x, place.z };
			}
		}
		return pose;
	}

	void PersonReader::Apply(Scene& scene) const
	{
		entt::registry& registry = scene.GetRegistry();
		for (const entt::entity bone : m_All)
			if (const TransformComponent* wanted = registry.valid(bone) ? MotionSystem::GetWantedPose(scene, bone) : nullptr)
				registry.get<TransformComponent>(bone) = *wanted;
	}

	void AddPersonBodies(Scene& scene, const PersonBody& body, const PersonBody::Objects& objects, uint16_t category, uint16_t mask, int16_t group)
	{
		entt::registry& registry = scene.GetRegistry();
		for (uint32_t i = 0; i < PersonBody::PartCount; ++i)
		{
			const PersonBody::Part& part = body.Parts[i];
			Collider3DComponent collider = part.Collider;
			collider.CategoryBits = category;
			collider.MaskBits = mask;
			collider.GroupIndex = group;
			registry.emplace_or_replace<Collider3DComponent>(objects[i], collider);
			Rigidbody3DComponent solid;
			solid.Mass = part.Mass;
			solid.AngularDamping = 0.1f;
			registry.emplace_or_replace<Rigidbody3DComponent>(objects[i], solid);
			if (i == PersonBody::Hips)
				continue;
			JointComponent joint = part.IsHinge ? JointComponent::Hinge(part.Axis).Between(part.Lower, part.Upper) : JointComponent::Ball(part.Axis, part.Swing, part.Twist);
			joint.HasRest = true;
			joint.Rest = part.Rest;
			joint.Friction = part.Strength * 0.01f;
			registry.emplace_or_replace<JointComponent>(objects[i], joint);
		}
	}

	void RemovePersonBodies(Scene& scene, const PersonBody::Objects& objects)
	{
		entt::registry& registry = scene.GetRegistry();
		for (const entt::entity object : objects)
			if (registry.valid(object))
				registry.remove<Rigidbody3DComponent, Collider3DComponent, JointComponent>(object);
	}

} // namespace Pillar
