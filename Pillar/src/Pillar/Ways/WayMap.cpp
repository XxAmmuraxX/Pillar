#include "Pillar/Ways/WayMap.h"

#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/Logger.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace Pillar {

	namespace {

		// Right, ahead (-Z), left, back, and the four between them
		constexpr int kStepX[] = { 1, 0, -1, 0, 1, -1, -1, 1 };
		constexpr int kStepZ[] = { 0, -1, 0, 1, -1, -1, 1, 1 };
		constexpr int kMostLayers = 12; // Floors above each other

	}

	bool WayMap::Build(const PhysicsSystem& physics, const WayMapSettings& settings)
	{
		m_Settings = settings;
		m_Nodes.clear();
		m_First.clear();
		const glm::vec3 size = settings.High - settings.Low;
		if (!(settings.CellSize > 0.0f) || !(size.x > 0.0f) || !(size.y > 0.0f) || !(size.z > 0.0f))
		{
			PIL_CORE_ERROR("A way map needs a box with a size, and cells with a size");
			return false;
		}
		const float cell = settings.CellSize;
		m_CountX = std::max(static_cast<int>(std::ceil(size.x / cell)), 1);
		m_CountZ = std::max(static_cast<int>(std::ceil(size.z / cell)), 1);
		const float flattest = std::cos(settings.MaxSlope);
		const auto isIgnored = [&](entt::entity entity) { return std::find(settings.Ignored.begin(), settings.Ignored.end(), entity) != settings.Ignored.end(); };

		// Every column from above: each floor that the line meets, if there is room to stand on it
		m_First.reserve(static_cast<size_t>(m_CountX) * m_CountZ + 1);
		for (int z = 0; z < m_CountZ; ++z)
		{
			for (int x = 0; x < m_CountX; ++x)
			{
				m_First.push_back(static_cast<int>(m_Nodes.size()));
				glm::vec3 from(settings.Low.x + (x + 0.5f) * cell, settings.High.y, settings.Low.z + (z + 0.5f) * cell);
				const glm::vec3 to(from.x, settings.Low.y, from.z);
				for (int layer = 0; layer < kMostLayers && from.y > to.y; ++layer)
				{
					const RaycastHit hit = physics.Raycast(from, to, settings.Mask, settings.Ignored);
					if (!hit)
						break;
					from.y = hit.Point.y - 0.02f; // What a line starts in doesn't stop it, so this goes on below.
					const float room = std::max(settings.Height - settings.StepUp, 0.1f);
					bool isFree = hit.Normal.y >= flattest;
					if (isFree && !settings.OnlyTop)
					{
						const float low = std::min(settings.StepUp, settings.Height - 0.1f) + 0.02f;
						const glm::vec3 middle = hit.Point + glm::vec3(0.0f, low + room * 0.5f, 0.0f);
						const float around = std::max(settings.Radius * 0.85f, 0.02f); // A box reaches farther at its corners than a round body.
						for (const entt::entity entity : physics.FindInBox(middle, { around, room * 0.5f, around }, settings.Mask))
							if (!isIgnored(entity))
							{
								isFree = false;
								break;
							}
					}
					if (isFree)
					{
						Node node;
						node.Place = hit.Point;
						node.Column = z * m_CountX + x;
						m_Nodes.push_back(node);
					}
					if (settings.OnlyTop)
						break;
				}
			}
		}
		m_First.push_back(static_cast<int>(m_Nodes.size()));

		// Which place each one leads to. Steep ground goes up by more than one step in a cell.
		const auto find = [&](const Node& node, int direction) {
			const int x = node.Column % m_CountX + kStepX[direction], z = node.Column / m_CountX + kStepZ[direction];
			if (x < 0 || z < 0 || x >= m_CountX || z >= m_CountZ)
				return -1;
			int best = -1;
			float least = std::numeric_limits<float>::max();
			const float slope = cell * std::tan(std::min(settings.MaxSlope, 1.4f));
			for (int other = m_First[z * m_CountX + x]; other < m_First[z * m_CountX + x + 1]; ++other)
			{
				const float up = m_Nodes[other].Place.y - node.Place.y;
				if (up <= std::max(settings.StepUp, slope) && -up <= std::max(settings.StepDown, slope) && std::abs(up) < least)
				{
					best = other;
					least = std::abs(up);
				}
			}
			return best;
		};
		for (Node& node : m_Nodes)
			for (int direction = 0; direction < 4; ++direction)
				node.Next[direction] = find(node, direction);
		// Across a corner only if both ways around it are free and lead to the same place
		for (Node& node : m_Nodes)
			for (int direction = 0; direction < 4; ++direction)
			{
				const int a = node.Next[direction], b = node.Next[(direction + 1) % 4];
				if (a < 0 || b < 0)
					continue;
				const int across = m_Nodes[a].Next[(direction + 1) % 4];
				if (across >= 0 && across == m_Nodes[b].Next[direction])
					node.Next[direction + 4] = across;
			}
		return !m_Nodes.empty();
	}

	int WayMap::GetColumn(const glm::vec3& place) const
	{
		const int x = static_cast<int>(std::floor((place.x - m_Settings.Low.x) / m_Settings.CellSize)), z = static_cast<int>(std::floor((place.z - m_Settings.Low.z) / m_Settings.CellSize));
		return x < 0 || z < 0 || x >= m_CountX || z >= m_CountZ ? -1 : z * m_CountX + x;
	}

	int WayMap::FindNode(const glm::vec3& place, float reach) const
	{
		if (m_Nodes.empty())
			return -1;
		const int around = static_cast<int>(std::ceil(reach / m_Settings.CellSize));
		const int middleX = static_cast<int>(std::floor((place.x - m_Settings.Low.x) / m_Settings.CellSize)), middleZ = static_cast<int>(std::floor((place.z - m_Settings.Low.z) / m_Settings.CellSize));
		int best = -1;
		float least = std::numeric_limits<float>::max();
		for (int z = std::max(middleZ - around, 0); z <= std::min(middleZ + around, m_CountZ - 1); ++z)
			for (int x = std::max(middleX - around, 0); x <= std::min(middleX + around, m_CountX - 1); ++x)
				for (int node = m_First[z * m_CountX + x]; node < m_First[z * m_CountX + x + 1]; ++node)
				{
					if (m_Nodes[node].Cost < 0.0f)
						continue;
					const glm::vec3 off = m_Nodes[node].Place - place;
					// Somebody who stands in the air or in the ground a bit still means the floor below them.
					const float distance = std::sqrt(off.x * off.x + off.z * off.z) + 1.5f * std::max(std::abs(off.y) - 0.3f, 0.0f);
					if (distance < least)
					{
						best = node;
						least = distance;
					}
				}
		return least <= reach + m_Settings.CellSize ? best : -1;
	}

	std::optional<glm::vec3> WayMap::FindNearest(const glm::vec3& place, float reach) const
	{
		const int node = FindNode(place, reach);
		if (node < 0)
			return std::nullopt;
		return m_Nodes[node].Place;
	}

	bool WayMap::IsStraight(const glm::vec3& from, const glm::vec3& to) const
	{
		const int a = FindNode(from, m_Settings.CellSize), b = FindNode(to, m_Settings.CellSize);
		float cost = 0.0f;
		return a >= 0 && b >= 0 && IsStraight(a, b, {}, cost);
	}

	// Goes from cell to cell along the line. cost becomes what that way costs, with what a search adds in extra.
	bool WayMap::IsStraight(int from, int to, const std::vector<float>& extra, float& cost) const
	{
		cost = 0.0f;
		const glm::vec3 start = m_Nodes[from].Place, way = m_Nodes[to].Place - start;
		const float length = std::sqrt(way.x * way.x + way.z * way.z);
		const float uneven = std::max(0.5f, m_Settings.CellSize); // The ground may lie this far off the line. A roof must keep its edges.
		int node = from;
		const int steps = static_cast<int>(length / (m_Settings.CellSize * 0.25f)) + 1;
		for (int i = 1; i <= steps; ++i)
		{
			const glm::vec3 place = start + way * (float(i) / steps);
			const int column = GetColumn(place);
			if (column != m_Nodes[node].Column)
			{
				const int stepX = column % m_CountX - m_Nodes[node].Column % m_CountX, stepZ = column / m_CountX - m_Nodes[node].Column / m_CountX;
				int next = -1;
				for (int direction = 0; direction < 8; ++direction)
					if (kStepX[direction] == stepX && kStepZ[direction] == stepZ)
						next = m_Nodes[node].Next[direction];
				if (next < 0 || m_Nodes[next].Cost < 0.0f || std::abs(m_Nodes[next].Place.y - place.y) > uneven)
					return false;
				cost += std::abs(m_Nodes[next].Place.y - m_Nodes[node].Place.y) * m_Settings.ClimbCost;
				node = next;
			}
			cost += length / steps * m_Nodes[node].Cost * (extra.empty() ? 1.0f : std::max(extra[node], 1.0f));
		}
		return node == to;
	}

	std::vector<glm::vec3> WayMap::Find(const glm::vec3& from, const glm::vec3& to, float reach, const std::function<float(const glm::vec3&)>& extra) const
	{
		const int start = FindNode(from, reach), end = FindNode(to, reach);
		if (start < 0 || end < 0)
			return {};
		if (start == end)
			return { m_Nodes[start].Place, m_Nodes[end].Place };

		// A*: always goes on from the place that promises the shortest way in all.
		constexpr float far = std::numeric_limits<float>::max();
		std::vector<float> went(m_Nodes.size(), far);
		std::vector<int> before(m_Nodes.size(), -1);
		std::vector<float> costs; // What the caller adds, asked once per place
		if (extra)
			costs.assign(m_Nodes.size(), 0.0f);
		using Entry = std::pair<float, int>;
		std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
		const auto left = [&](int node) {
			const glm::vec3 off = m_Nodes[end].Place - m_Nodes[node].Place;
			return std::sqrt(off.x * off.x + off.z * off.z);
		};
		went[start] = 0.0f;
		open.push({ left(start), start });
		while (!open.empty())
		{
			const auto [promise, node] = open.top();
			open.pop();
			if (node == end)
				break;
			if (promise > went[node] + left(node) + 1e-3f)
				continue; // Was found again on a shorter way
			for (int direction = 0; direction < 8; ++direction)
			{
				const int next = m_Nodes[node].Next[direction];
				if (next < 0 || m_Nodes[next].Cost < 0.0f)
					continue;
				float cost = m_Nodes[next].Cost;
				if (extra)
				{
					if (costs[next] == 0.0f)
						costs[next] = extra(m_Nodes[next].Place);
					if (costs[next] < 0.0f)
						continue;
					cost *= std::max(costs[next], 1.0f);
				}
				const float step = (direction < 4 ? 1.0f : 1.41421356f) * m_Settings.CellSize + std::abs(m_Nodes[next].Place.y - m_Nodes[node].Place.y) * m_Settings.ClimbCost;
				const float total = went[node] + step * std::max(cost, 1.0f);
				if (total < went[next])
				{
					went[next] = total;
					before[next] = node;
					open.push({ total + left(next), next });
				}
			}
		}
		if (before[end] < 0)
			return {};

		std::vector<int> nodes;
		for (int node = end; node >= 0; node = before[node])
			nodes.push_back(node);
		std::reverse(nodes.begin(), nodes.end());

		// Pulls the string tight: leaves out every corner that a straight line can do without.
		std::vector<glm::vec3> way{ m_Nodes[start].Place };
		for (size_t at = 0; at + 1 < nodes.size();)
		{
			const auto canSkip = [&](size_t to) {
				float cost = 0.0f;
				// Not if the straight way costs more than the way that was found around something
				return IsStraight(nodes[at], nodes[to], costs, cost) && cost <= (went[nodes[to]] - went[nodes[at]]) * 1.02f + 0.01f;
			};
			// Looks for a far one in big jumps, and from there for the farthest.
			size_t best = at + 1, tooFar = nodes.size();
			for (size_t jump = nodes.size() - 1 - at; jump > 1; jump = jump * 2 / 3)
			{
				if (canSkip(at + jump))
				{
					best = at + jump;
					break;
				}
				tooFar = at + jump;
			}
			while (best + 1 < tooFar && canSkip(best + 1))
				++best;
			at = best;
			way.push_back(m_Nodes[nodes[at]].Place);
		}
		return way;
	}

	std::vector<glm::vec3> WayMap::FindAround(const glm::vec3& place, float distance) const
	{
		const int start = FindNode(place, 2.0f);
		if (start < 0)
			return {};
		std::vector<float> went(m_Nodes.size(), std::numeric_limits<float>::max());
		using Entry = std::pair<float, int>;
		std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
		std::vector<glm::vec3> found;
		went[start] = 0.0f;
		open.push({ 0.0f, start });
		while (!open.empty())
		{
			const auto [far, node] = open.top();
			open.pop();
			if (far > went[node])
				continue;
			found.push_back(m_Nodes[node].Place);
			for (int direction = 0; direction < 8; ++direction)
			{
				const int next = m_Nodes[node].Next[direction];
				if (next < 0 || m_Nodes[next].Cost < 0.0f)
					continue;
				const float total = far + glm::distance(m_Nodes[next].Place, m_Nodes[node].Place) * std::max(m_Nodes[next].Cost, 1.0f);
				if (total <= distance && total < went[next])
				{
					went[next] = total;
					open.push({ total, next });
				}
			}
		}
		return found;
	}

	void WayMap::Mark(const glm::vec3& low, const glm::vec3& high, float cost)
	{
		for (Node& node : m_Nodes)
			if (glm::all(glm::greaterThanEqual(node.Place, low)) && glm::all(glm::lessThanEqual(node.Place, high)))
				node.Cost = cost < 0.0f ? -1.0f : std::max(cost, 1.0f);
	}

	std::vector<glm::vec3> WayMap::GetPlaces() const
	{
		std::vector<glm::vec3> places;
		places.reserve(m_Nodes.size());
		for (const Node& node : m_Nodes)
			places.push_back(node.Place);
		return places;
	}

} // namespace Pillar
