#include "XRay.h"

#include "BroodBody.h"
#include "Stage.h"

#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace
{
	// From the end of a limb up to where it begins
	std::vector<glm::vec3> GetLimb(Scene& scene, entt::entity end, uint32_t parts)
	{
		std::vector<glm::vec3> joints{ scene.GetWorldPosition(end) };
		Entity at(end, &scene);
		for (uint32_t i = 0; i < (parts > 0 ? parts : 16u); ++i)
		{
			at = at.GetParent();
			if (!at || at.HasComponent<CreatureComponent>())
				break;
			joints.push_back(scene.GetWorldPosition(at));
		}
		return joints;
	}

	entt::entity GetCreature(Scene& scene, entt::entity part)
	{
		for (Entity at(part, &scene); at; at = at.GetParent())
			if (at.HasComponent<CreatureComponent>())
				return at;
		return entt::null;
	}
}

std::vector<glm::vec2> XRay::Hull(std::vector<glm::vec2> points)
{
	std::sort(points.begin(), points.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
	points.erase(std::unique(points.begin(), points.end()), points.end());
	if (points.size() < 3)
		return points;
	// Once along the lower side, and once back along the upper one
	const auto turnsRight = [](const glm::vec2& a, const glm::vec2& b, const glm::vec2& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) <= 0.0f; };
	std::vector<glm::vec2> hull;
	for (int side = 0; side < 2; ++side)
	{
		const size_t begin = hull.size();
		for (const glm::vec2& point : points)
		{
			while (hull.size() >= begin + 2 && turnsRight(hull[hull.size() - 2], hull.back(), point))
				hull.pop_back();
			hull.push_back(point);
		}
		hull.pop_back(); // The other side begins with it.
		std::reverse(points.begin(), points.end());
	}
	return hull;
}

bool XRay::IsWithin(const std::vector<glm::vec2>& hull, const glm::vec2& point)
{
	if (hull.size() < 3)
		return false;
	for (size_t i = 0; i < hull.size(); ++i)
	{
		const glm::vec2 a = hull[i], b = hull[(i + 1) % hull.size()];
		if ((b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x) < 0.0f)
			return false;
	}
	return true;
}

void XRay::AddLine(const glm::vec3& from, const glm::vec3& to, const Ink& ink, float pixels, float alpha)
{
	m_Marks.push_back({ from, to, glm::vec4(ink.Color, alpha), pixels, false });
}

void XRay::AddDashes(const glm::vec3& from, const glm::vec3& to, const Ink& ink, float length)
{
	const float distance = glm::distance(from, to);
	const int count = std::clamp(static_cast<int>(distance / (2.0f * length)), 1, 60);
	for (int i = 0; i < count; ++i)
		AddLine(glm::mix(from, to, static_cast<float>(i) / count), glm::mix(from, to, (i + 0.5f) / count), ink, 2.2f, 0.9f);
}

void XRay::AddDot(const glm::vec3& place, const Ink& ink, float pixels, float alpha)
{
	m_Marks.push_back({ place, place, glm::vec4(ink.Color, alpha), pixels, true });
}

void XRay::AddWay(const std::vector<glm::vec3>& corners)
{
	const glm::vec3 above(0.0f, 0.12f, 0.0f);
	for (size_t i = 1; i < corners.size(); ++i)
		AddDashes(corners[i - 1] + above, corners[i] + above, Goes, 0.18f);
	for (const glm::vec3& corner : corners)
		AddDot(corner + above, Goes, 6.0f);
}

void XRay::Follow(entt::entity who, const glm::vec3& place, float dt, float seconds)
{
	Trail& trail = m_Trails[who];
	for (Point& point : trail)
		point.Age += dt;
	while (!trail.empty() && trail.front().Age > seconds)
		trail.pop_front();
	if (!trail.empty() && glm::distance(trail.back().Place, place) > 8.0f) // It has been put somewhere else.
		trail.clear();
	if (trail.empty() || trail.back().Age > 0.05f)
		trail.push_back({ place, 0.0f });
}

void XRay::AddTrail(entt::entity who, const Ink& ink, float seconds)
{
	const Trail& trail = m_Trails[who];
	for (size_t i = 1; i < trail.size(); ++i)
		AddLine(trail[i - 1].Place, trail[i].Place, ink, 2.4f, 0.9f * (1.0f - trail[i].Age / seconds));
}

void XRay::ShowSkins(Stage& stage, bool visible)
{
	for (const entt::entity head : stage.Level.GetRegistry().view<NeckComponent>())
	{
		Entity top(head, &stage.Level);
		while (Entity parent = top.GetParent())
			top = parent;
		for (Entity part : stage.Level.GetEntityAndDescendants(top))
			if (part.HasComponent<MeshRendererComponent>())
				part.GetComponent<MeshRendererComponent>().Visible = visible;
	}
}

void XRay::AddCreatures(Stage& stage, float dt)
{
	m_Marks.clear();
	Scene& scene = stage.Level;
	entt::registry& registry = scene.GetRegistry();

	// A noise spreads out until nobody can hear it any more.
	constexpr float spreads = 0.9f;
	for (Ring& ring : m_Rings)
		ring.Age += dt;
	m_Rings.erase(std::remove_if(m_Rings.begin(), m_Rings.end(), [&](const Ring& ring) { return ring.Age > 1.4f * spreads; }), m_Rings.end());
	for (const Noise& noise : stage.GetNoises())
		m_Rings.push_back({ noise.Place, noise.Reach, 0.0f });
	for (const Ring& ring : m_Rings)
	{
		const float radius = ring.Reach * Smooth(ring.Age / spreads), alpha = 1.0f - Smooth((ring.Age - 0.6f * spreads) / (0.8f * spreads));
		constexpr int parts = 56;
		const auto at = [&](int i) { const float angle = glm::two_pi<float>() * i / parts; return ring.Middle + glm::vec3(std::cos(angle) * radius, 0.06f, std::sin(angle) * radius); };
		for (int i = 0; i < parts; ++i)
			AddLine(at(i), at(i + 1), Noises, 3.0f, 0.9f * alpha);
	}

	struct Stand
	{
		std::vector<glm::vec2> Feet;
		float Height = 0.0f;
		glm::vec3 Rests{ 0.0f }; // In the middle of all feet, by how much they carry
		float Load = 0.0f;
	};
	std::unordered_map<entt::entity, Stand> stands;
	for (const entt::entity foot : registry.view<LegComponent>())
	{
		const LegComponent& leg = registry.get<LegComponent>(foot);
		const entt::entity creature = GetCreature(scene, foot);
		if (leg.IsFree || creature == entt::null)
			continue;
		const bool carries = stage.Creatures.IsPlanted(foot);
		const std::vector<glm::vec3> limb = GetLimb(scene, foot, leg.Parts);
		const Ink& ink = carries ? Carries : Moves;
		for (size_t i = 1; i < limb.size(); ++i)
		{
			AddLine(limb[i - 1], limb[i], ink, 3.4f);
			AddDot(limb[i], ink, 7.0f);
		}
		const float load = stage.Creatures.GetLoad(foot);
		AddDot(limb[0], ink, carries ? 9.0f + 34.0f * std::sqrt(load) : 9.0f);
		Follow(foot, limb[0], dt, 1.2f);
		if (!carries)
			AddTrail(foot, Moves, 1.2f);
		else
		{
			Stand& stand = stands[creature];
			stand.Feet.push_back({ limb[0].x, limb[0].z });
			stand.Height += limb[0].y;
			stand.Rests += limb[0] * load;
			stand.Load += load;
		}
	}

	for (const entt::entity creature : registry.view<CreatureComponent>())
	{
		const glm::vec3 middle = scene.GetWorldPosition(creature);
		Follow(creature, middle, dt, 5.0f);
		AddTrail(creature, Goes, 5.0f);
		AddDot(middle, Goes, 9.0f);
		const auto stand = stands.find(creature);
		if (stand == stands.end())
			continue;
		const float height = stand->second.Height / static_cast<float>(stand->second.Feet.size()) + 0.08f;
		const std::vector<glm::vec2> area = Hull(stand->second.Feet);
		for (size_t i = 0; i < area.size() && area.size() > 1; ++i)
		{
			const glm::vec2 a = area[i], b = area[(i + 1) % area.size()];
			AddLine({ a.x, height, a.y }, { b.x, height, b.y }, Carries, 2.4f, 0.9f);
		}
		// Whatever has its middle above that area doesn't fall over.
		const glm::vec3 below(middle.x, height, middle.z);
		const Ink& ink = IsWithin(area, { middle.x, middle.z }) ? Carries : Moves;
		AddLine(middle, below, ink, 1.6f, 0.7f);
		AddDot(below, ink, 9.0f);
		if (stand->second.Load < 0.5f)
			continue;
		const glm::vec3 rests = stand->second.Rests / stand->second.Load + glm::vec3(0.0f, 0.1f, 0.0f);
		AddDashes(rests, middle, Rests, 0.25f);
		AddDot(rests, Rests, 26.0f);
		AddDot(rests, Moves, 11.0f);
	}

	for (const entt::entity head : registry.view<NeckComponent>())
	{
		const NeckComponent& neck = registry.get<NeckComponent>(head);
		const NeckState state = stage.Bodies.GetNeck(head);
		const Ink& ink = state.IsGliding ? Moves : IsStill;
		const std::vector<glm::vec3> limb = GetLimb(scene, head, neck.Parts);
		for (size_t i = 1; i < limb.size(); ++i)
		{
			AddLine(limb[i - 1], limb[i], ink, 3.8f);
			AddDot(limb[i], ink, 7.0f);
		}
		AddDot(limb[0], ink, 16.0f);
		Follow(head, limb[0], dt, 5.0f);
		AddTrail(head, IsStill, 5.0f);
		if (neck.Looks && neck.LookAtUUID == 0)
			AddDashes(limb[0], neck.LookAt, IsStill, 0.35f);
	}

	for (const entt::entity hand : registry.view<ArmComponent>())
	{
		const ArmComponent& arm = registry.get<ArmComponent>(hand);
		const ArmState state = stage.Bodies.GetArm(hand);
		if (state.IsOff)
			continue;
		const bool wants = arm.Mode == ArmMode::Holds || arm.Mode == ArmMode::Reaches;
		const Ink& ink = wants ? Wants : Feels;
		const std::vector<glm::vec3> limb = GetLimb(scene, hand, arm.Parts);
		for (size_t i = 1; i < limb.size(); ++i)
			AddLine(limb[i - 1], limb[i], ink, 3.0f);
		AddLine(limb[0], state.Position, ink, 3.0f);
		AddDot(state.Position, ink, state.IsTouching || (wants && state.HasArrived) ? 14.0f : 7.0f);
	}
}

void XRay::Draw(const SceneView& view, Framebuffer* target) const
{
	const glm::vec2 size = target ? glm::vec2(target->GetWidth(), target->GetHeight()) : glm::vec2(Renderer::GetFrameWidth(), Renderer::GetFrameHeight());
	if (m_Marks.empty() || size.x < 1.0f || size.y < 1.0f)
		return;
	const float grows = size.y / 900.0f;
	const glm::mat4 toClip = view.Projection * view.View;
	const auto toScreen = [&](const glm::vec4& clip) { return (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * size; };
	constexpr float closest = 0.05f; // In front of the eye, in metres

	RenderPassInfo pass;
	pass.Target = target;
	pass.Name = "X-ray";
	Renderer2D::BeginScene(OrthographicProjection(0.0f, size.x, 0.0f, size.y, -1.0f, 1.0f), pass);
	for (const bool isRim : { true, false }) // First something dark around everything, so that it can be seen on light skin
		for (const Mark& mark : m_Marks)
		{
			glm::vec4 a = toClip * glm::vec4(mark.A, 1.0f), b = toClip * glm::vec4(mark.B, 1.0f);
			if (a.w < closest && b.w < closest)
				continue;
			if (a.w < closest)
				a = glm::mix(a, b, (closest - a.w) / (b.w - a.w));
			else if (b.w < closest)
				b = glm::mix(b, a, (closest - b.w) / (a.w - b.w));
			const glm::vec4 color = isRim ? glm::vec4(0.05f, 0.02f, 0.15f, 0.55f * mark.Color.a) : mark.Color;
			const float pixels = (mark.Pixels + (isRim ? 2.5f : 0.0f)) * grows;
			if (mark.IsDot) // A ring that is as thick as half of its width has no hole.
				Renderer2D::DrawCircle(toScreen(a), pixels * 0.25f, color, mark.Pixels > 12.0f ? 40 : 12, pixels * 0.5f);
			else
				Renderer2D::DrawLine(toScreen(a), toScreen(b), color, pixels);
		}
	Renderer2D::EndScene();
}
