#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cstdint>
#include <vector>

// The fingers of hands and the toes of feet. Only used inside the engine.
namespace Pillar {

	class Scene;

	// All fingers below one hand or foot. Every chain of two or more objects without a mesh of their own is a
	// finger: the bones of a model are such objects. How they lie when they are found is the pose they come back to.
	class Fingers
	{
	public:
		static constexpr uint32_t Most = 6, MostBones = 4;

		// Everything is seen from the hand, in its own size. The palm is the direction in which they close. The first
		// object that is left out is the sole of a foot.
		void Find(Scene& scene, entt::entity hand, entt::entity leftOut = entt::null);
		void SetPalm(const glm::vec3& palm);

		uint32_t GetCount() const { return static_cast<uint32_t>(m_Fingers.size()); }
		// Where the tip is, as it was built
		const glm::vec3& GetTip(uint32_t finger) const { return m_Fingers[finger].Places[m_Fingers[finger].Count]; }
		const glm::vec3& GetKnuckle(uint32_t finger) const { return m_Fingers[finger].Places[0]; }
		float GetLength(uint32_t finger) const { return m_Fingers[finger].Length; }
		// Which way the fingers point, and which way the palm looks, going by how they are bent. Zero if they don't say.
		glm::vec3 GuessWay() const;
		glm::vec3 GuessPalm() const;

		// How far a finger has to bend, in radians per joint, until its tip is this far from the hand in the direction of
		// the palm. Positive bends towards the palm.
		float Reach(uint32_t finger, float depth) const;
		// How far away from the hand the tip gets with that bend, in the direction of the palm
		float GetDepth(uint32_t finger, float bend) const;

		// Bends one finger. The spread moves it away from the middle of the hand; 0 leaves it as it was built.
		void Bend(entt::registry& registry, uint32_t finger, float bend, float spread) const;

		void AddBones(std::vector<entt::entity>& bones) const;

	private:
		struct Finger
		{
			uint32_t Count = 0;
			std::array<entt::entity, MostBones> Bones{};
			std::array<glm::quat, MostBones> Built{};       // As a transform has it
			std::array<glm::quat, MostBones> Turns{};       // Seen from the hand
			std::array<glm::vec3, MostBones + 1> Places{};  // Of the joints, and of the tip
			std::array<glm::vec3, MostBones> Axes{};        // That each bone bends around, as that bone sees it
			glm::vec3 Across{ 0.0f };                       // The same axis, as the hand sees it
			glm::vec3 SpreadAxis{ 0.0f };
			float Side = 0.0f;                              // How far it points away from the middle, in radians
			float Length = 0.0f;
		};
		// The joint at the hand and the last one bend a little less than the ones between them.
		static float ShareOf(const Finger& finger, uint32_t bone) { return bone == 0 ? 0.8f : bone + 1 == finger.Count ? 0.8f : 1.0f; }

		std::vector<Finger> m_Fingers;
		glm::vec3 m_Palm{ 0.0f, -1.0f, 0.0f };
	};

} // namespace Pillar
