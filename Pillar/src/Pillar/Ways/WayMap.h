#pragma once

#include "Pillar/Core.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace Pillar {

	class PhysicsSystem;

	// Who walks, and in which part of the world
	struct WayMapSettings
	{
		glm::vec3 Low{ -50.0f, -1.0f, -50.0f }, High{ 50.0f, 20.0f, 50.0f }; // The box that the map covers
		float CellSize = 0.4f; // The map's grid, in metres. Doors should be at least two cells wide.

		float Radius = 0.35f;  // How much room it needs to each side
		float Height = 1.8f;   // How much room it needs above the ground
		float StepUp = 0.4f;   // The highest step that it takes. Something that climbs can have 10 metres here.
		float StepDown = 0.6f; // How far it lets itself down
		float MaxSlope = 0.87f; // The steepest ground that it stands on, in radians
		// What a metre up or down costs, compared to a metre of level ground. High for those who climb a
		// house only if the way around it is long.
		float ClimbCost = 1.5f;
		// For giants, who step on things and never under them: only the highest ground of each place counts.
		bool OnlyTop = false;

		uint16_t Mask = 0xFFFF; // The categories of things that are ground or in the way
		std::vector<entt::entity> Ignored; // Such as whoever walks, and what moves out of the way
	};

	// A map of where something can walk. It feels the scene once, from above, with everything that has a
	// collider, and then finds ways in a fraction of a millisecond: along streets, through rooms, up stairs,
	// and over roofs for those who climb. Places can lie above each other.
	//
	//   WayMap map;
	//   map.Build(physics, settings); // After the scene's first update. A street takes a few tenths of a second.
	//   for (const glm::vec3& corner : map.Find(from, to))
	//       ...
	//
	// It doesn't notice when the scene changes. Doors and the like are what Mark is for.
	class PIL_API WayMap
	{
	public:
		// False if nothing in the box can be walked on.
		bool Build(const PhysicsSystem& physics, const WayMapSettings& settings);
		bool IsEmpty() const { return m_Nodes.empty(); }
		size_t GetPlaceCount() const { return m_Nodes.size(); }
		const WayMapSettings& GetSettings() const { return m_Settings; }

		// The corners of the shortest way, with its start and its end. Empty if there is none. Start and end
		// may lie a little beside the map: the nearest places count, up to `reach` away.
		// A cost makes places longer than they are: 1 is as usual, 3 is avoided, below 0 is closed.
		std::vector<glm::vec3> Find(const glm::vec3& from, const glm::vec3& to, float reach = 2.0f,
		                            const std::function<float(const glm::vec3&)>& cost = {}) const;

		// The nearest place to stand
		std::optional<glm::vec3> FindNearest(const glm::vec3& place, float reach = 2.0f) const;
		// Whether it can go from one place to the other in a straight line
		bool IsStraight(const glm::vec3& from, const glm::vec3& to) const;
		// All places within this distance on foot, in no order. For choosing where to look or to hide
		std::vector<glm::vec3> FindAround(const glm::vec3& place, float distance) const;

		// Changes what the places in a box cost, until the next Mark there: 1 is as usual, 5 is avoided, and
		// below 0 nobody gets through, such as a door that is shut.
		void Mark(const glm::vec3& low, const glm::vec3& high, float cost);

		// The middle of every place, for drawing the map
		std::vector<glm::vec3> GetPlaces() const;

	private:
		struct Node
		{
			glm::vec3 Place{ 0.0f };
			float Cost = 1.0f;
			int Next[8] = { -1, -1, -1, -1, -1, -1, -1, -1 }; // Right, ahead, left, back, and the four between them
			int Column = 0;
		};

		int GetColumn(const glm::vec3& place) const; // -1 outside of the map
		int FindNode(const glm::vec3& place, float reach) const;
		bool IsStraight(int from, int to, const std::vector<float>& extra, float& cost) const;

		WayMapSettings m_Settings;
		int m_CountX = 0, m_CountZ = 0;
		std::vector<Node> m_Nodes;
		std::vector<int> m_First; // Of each column, where its nodes begin, from high to low. One more at the end
	};

} // namespace Pillar
