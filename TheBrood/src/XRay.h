#pragma once

#include "Pillar/Renderer/Renderer3D.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include <deque>
#include <unordered_map>
#include <vector>

namespace Pillar { class Framebuffer; }
class Stage;

// Shows what the systems are doing, drawn over the finished picture: which limbs carry, whether the body is in balance,
// how a head stays where it is, and what every hand is after. It asks the scene itself, so it works for everybody in it.
class XRay
{
public:
	// The colors, and what they mean
	struct Ink
	{
		glm::vec3 Color{ 1.0f };
		const char* Meaning = "";
	};
	static constexpr Ink Carries{ { 0.35f, 1.0f, 0.50f }, "a limb that carries: the larger its dot, the more. And the area in which she is in balance" };
	static constexpr Ink Rests{ { 0.35f, 1.0f, 0.50f }, "the dot with a white middle: there rests all of her weight, and it pushes her along the dashes" };
	static constexpr Ink Moves{ { 1.0f, 1.0f, 1.0f }, "a limb in the air, or a head on its way" };
	static constexpr Ink IsStill{ { 0.30f, 0.95f, 1.0f }, "a head that is perfectly still, and what it looks at" };
	static constexpr Ink Feels{ { 1.0f, 0.42f, 0.78f }, "an arm that feels around. A dot: it touches something" };
	static constexpr Ink Wants{ { 1.0f, 0.95f, 0.25f }, "an arm that reaches for a place or holds on to it" };
	static constexpr Ink Goes{ { 0.72f, 0.60f, 1.0f }, "the way that somebody takes, and where the body has been" };
	static constexpr Ink You{ { 1.0f, 0.36f, 0.30f }, "you, and who sees you" };
	static constexpr Ink Noises{ { 1.0f, 0.72f, 0.35f }, "a noise. Whoever is inside of its ring hears it" };

	// What to show in this picture. Creatures first: that begins a new one. Noises are shown along with them.
	void AddCreatures(Stage& stage, float dt);
	// Without their skin, only the lines are left of them.
	static void ShowSkins(Stage& stage, bool visible);
	void AddLine(const glm::vec3& from, const glm::vec3& to, const Ink& ink, float pixels = 2.0f, float alpha = 1.0f);
	void AddDashes(const glm::vec3& from, const glm::vec3& to, const Ink& ink, float length);
	void AddDot(const glm::vec3& place, const Ink& ink, float pixels = 8.0f, float alpha = 1.0f);
	void AddWay(const std::vector<glm::vec3>& corners);
	void Forget() { m_Trails.clear(), m_Rings.clear(); } // Everybody has gone.

	// Over what is in the target by now. Null: over the window
	void Draw(const Pillar::SceneView& view, Pillar::Framebuffer* target) const;

	// The smallest area that has all points in it, counterclockwise. Two points are a line.
	static std::vector<glm::vec2> Hull(std::vector<glm::vec2> points);
	static bool IsWithin(const std::vector<glm::vec2>& hull, const glm::vec2& point);

private:
	struct Mark // A dot, or a line from A to B
	{
		glm::vec3 A{ 0.0f }, B{ 0.0f };
		glm::vec4 Color{ 1.0f };
		float Pixels = 2.0f; // Of a picture that is 900 high
		bool IsDot = false;
	};
	std::vector<Mark> m_Marks;

	struct Point
	{
		glm::vec3 Place{ 0.0f };
		float Age = 0.0f;
	};
	using Trail = std::deque<Point>;
	void Follow(entt::entity who, const glm::vec3& place, float dt, float seconds);
	void AddTrail(entt::entity who, const Ink& ink, float seconds);
	std::unordered_map<entt::entity, Trail> m_Trails;
	struct Ring
	{
		glm::vec3 Middle{ 0.0f };
		float Reach = 1.0f, Age = 0.0f;
	};
	std::vector<Ring> m_Rings;
};
