#include "Copycat.h"

#include <algorithm>
#include <cmath>

const char* GetName(Deed deed)
{
	static const char* names[] = { "crouches", "stands up", "jumps", "coughs", "runs", "opens a door", "shuts a door", "switches a light on", "switches a light off" };
	return deed < Deed::Count ? names[static_cast<size_t>(deed)] : "";
}

bool Copycat::Notice(Deed what, float time, float seen, float heard, int thing)
{
	// A cough can be copied from another room. Crouching has to be seen.
	const bool isLoud = what == Deed::Coughs || what == Deed::OpensDoor || what == Deed::ShutsDoor || what == Deed::Jumps || what == Deed::Runs;
	const float clear = std::max(seen, isLoud ? heard : 0.0f);
	if (clear < 0.12f)
		return false;
	// The same thing again only reminds it.
	const auto known = std::find_if(m_Wishes.begin(), m_Wishes.end(), [&](const Wish& wish) { return wish.What == what && !wish.IsMemory; });
	if (known != m_Wishes.end())
	{
		known->Thing = thing;
		return true;
	}
	if (m_Wishes.size() >= MostWishes)
		m_Wishes.erase(std::min_element(m_Wishes.begin(), m_Wishes.end(), [](const Wish& a, const Wish& b) { return a.IsMemory != b.IsMemory ? a.IsMemory : a.When < b.When; }));
	const float soon = what == Deed::Coughs ? 0.7f : 1.0f;
	m_Wishes.push_back({ what, thing, time + soon * Pick(2.0f, 8.0f), false });
	return true;
}

float Copycat::GetSkill(Deed what) const
{
	return 1.0f - 0.7f * std::pow(0.72f, static_cast<float>(m_Tried[static_cast<size_t>(what)]));
}

std::optional<Copycat::Try> Copycat::Next(float time)
{
	const auto next = std::min_element(m_Wishes.begin(), m_Wishes.end(), [](const Wish& a, const Wish& b) { return a.When < b.When; });
	if (next == m_Wishes.end() || next->When > time)
		return {};
	const Wish wish = *next;
	m_Wishes.erase(next);
	Try now;
	now.What = wish.What;
	now.Thing = wish.Thing;
	now.IsMemory = wish.IsMemory;
	now.Skill = std::clamp(GetSkill(wish.What) + Pick(-0.15f, 0.15f), 0.0f, 1.0f);
	now.Times = wish.What == Deed::Coughs || wish.What == Deed::Jumps ? 1u + static_cast<uint32_t>(Pick(0.0f, 2.99f)) : 1u;
	++m_Tried[static_cast<size_t>(wish.What)];
	// Doors and lights belong to a place, but a cough can come back at any time.
	const bool lasts = wish.What == Deed::Coughs || wish.What == Deed::Crouches || wish.What == Deed::Rises;
	if (lasts && Pick(0.0f, 1.0f) < (wish.IsMemory ? 0.35f : 0.6f) && m_Wishes.size() < MostWishes)
		m_Wishes.push_back({ wish.What, wish.Thing, time + Pick(25.0f, 90.0f), true });
	return now;
}
