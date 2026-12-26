#include "Pillar/Renderer/ShadowSheet.h"

#include <algorithm>

namespace Pillar {

    // Pictures that nobody has asked for in this many rounds are free to take. A program can draw two or
    // three scenes in each frame, and all of them should keep theirs.
    static constexpr uint64_t KeptRounds = 8;

    void ShadowSheet::Begin(uint32_t size)
    {
        if (size == m_Size)
            return;
        m_Size = size;
        Clear();
    }

    void ShadowSheet::Clear()
    {
        m_Entries.clear();
        m_Free.assign(GetLevel(1) + 1, {});
        if (m_Size)
            m_Free[0].push_back({ 0, 0, m_Size });
    }

    uint32_t ShadowSheet::GetLevel(uint32_t size) const
    {
        uint32_t level = 0;
        while (m_Size >> level > size)
            ++level;
        return level;
    }

    bool ShadowSheet::Take(uint32_t size, SunShadows::Rect& place)
    {
        const uint32_t wanted = GetLevel(size);
        uint32_t level = wanted;
        while (m_Free[level].empty())
            if (level-- == 0)
                return false;
        place = m_Free[level].back();
        m_Free[level].pop_back();
        for (; level < wanted; ++level) // Keep one quarter, and give the others back.
        {
            const uint32_t half = place.Size / 2;
            const int32_t step = static_cast<int32_t>(half);
            m_Free[level + 1].push_back({ place.X + step, place.Y + step, half });
            m_Free[level + 1].push_back({ place.X, place.Y + step, half });
            m_Free[level + 1].push_back({ place.X + step, place.Y, half });
            place.Size = half;
        }
        return true;
    }

    void ShadowSheet::Give(const SunShadows::Rect& place)
    {
        SunShadows::Rect whole = place;
        for (uint32_t level = GetLevel(place.Size); level > 0; --level)
        {
            const int32_t mask = ~static_cast<int32_t>(whole.Size);
            const auto isBrother = [&](const SunShadows::Rect& other) { return (other.X & mask) == (whole.X & mask) && (other.Y & mask) == (whole.Y & mask); };
            auto& free = m_Free[level];
            if (std::count_if(free.begin(), free.end(), isBrother) < 3)
                return free.push_back(whole);
            free.erase(std::remove_if(free.begin(), free.end(), isBrother), free.end());
            whole = { whole.X & mask, whole.Y & mask, whole.Size * 2 };
        }
        m_Free[0].push_back(whole);
    }

    void ShadowSheet::Free(Entry& entry)
    {
        for (uint32_t i = 0; i < entry.Count; ++i)
            Give(entry.Places[i]);
        entry = {};
    }

    bool ShadowSheet::Fill(Entry& entry)
    {
        for (uint32_t i = 0; i < entry.Count; ++i)
            if (!Take(entry.Size, entry.Places[i]))
            {
                while (i-- > 0)
                    Give(entry.Places[i]);
                return false;
            }
        return true;
    }

    const ShadowSheet::Entry* ShadowSheet::Find(uint64_t owner, uint32_t count) const
    {
        const Entry* best = nullptr;
        for (const Entry& entry : m_Entries)
            if (entry.Count == count && entry.Owner == owner && (!best || entry.LastUsed > best->LastUsed))
                best = &entry;
        return best;
    }

    void ShadowSheet::Place(std::vector<Wish>& wishes)
    {
        constexpr uint32_t none = 0xffffffff;
        ++m_Round;
        for (Wish& wish : wishes)
        {
            wish.Entry = none;
            for (uint32_t i = 0; i < m_Entries.size() && wish.Entry == none; ++i)
                if (m_Entries[i].Owner == wish.Owner && m_Entries[i].Count == wish.Count && m_Entries[i].Size == wish.Size && m_Entries[i].LastUsed != m_Round)
                {
                    wish.Entry = i;
                    m_Entries[i].LastUsed = m_Round;
                }
        }

        std::vector<Wish*> open;
        for (Wish& wish : wishes)
            if (wish.Entry == none)
                open.push_back(&wish);
        std::stable_sort(open.begin(), open.end(), [](const Wish* a, const Wish* b) { return a->Size > b->Size; });

        // The one that nobody has used for the longest time
        const auto findOldest = [&](auto fits) {
            uint32_t oldest = none;
            for (uint32_t i = 0; i < m_Entries.size(); ++i)
                if (m_Entries[i].Count && m_Entries[i].LastUsed != m_Round && fits(m_Entries[i]) && (oldest == none || m_Entries[i].LastUsed < m_Entries[oldest].LastUsed))
                    oldest = i;
            return oldest;
        };
        const auto add = [&](const Wish& wish) {
            uint32_t index = 0;
            while (index < m_Entries.size() && m_Entries[index].Count)
                ++index;
            if (index == m_Entries.size())
                m_Entries.emplace_back();
            Entry& entry = m_Entries[index];
            entry = {};
            entry.Owner = wish.Owner;
            entry.Size = wish.Size;
            entry.Count = wish.Count;
            entry.LastUsed = m_Round;
            return index;
        };
        bool isFull = false;
        for (Wish* wish : open)
        {
            // A lamp that moves takes over the pictures it had a while ago, so it doesn't leave a trail.
            const auto isSame = [&](const Entry& entry) { return entry.Size == wish->Size && entry.Count == wish->Count; };
            uint32_t old = findOldest([&](const Entry& entry) { return isSame(entry) && entry.LastUsed + KeptRounds < m_Round; });
            if (old == none)
            {
                const uint32_t index = add(*wish);
                bool isPlaced = Fill(m_Entries[index]);
                if (!isPlaced && (old = findOldest(isSame)) == none)
                    for (uint32_t oldest; !isPlaced && (oldest = findOldest([](const Entry&) { return true; })) != none;)
                    {
                        Free(m_Entries[oldest]);
                        isPlaced = Fill(m_Entries[index]);
                    }
                if (isPlaced)
                {
                    wish->Entry = index;
                    continue;
                }
                m_Entries[index] = {};
            }
            if (old == none)
            {
                isFull = true;
                break;
            }
            Entry& entry = m_Entries[old];
            entry.Owner = wish->Owner;
            entry.LastUsed = m_Round;
            entry.Content = {};
            entry.Waits = {};
            wish->Entry = old;
        }
        if (!isFull)
            return;

        // There is enough room, but in pieces that are too small. From an empty image, and with the largest first, all fit.
        ++m_Moves;
        Clear();
        open.clear();
        for (Wish& wish : wishes)
            open.push_back(&wish);
        std::stable_sort(open.begin(), open.end(), [](const Wish* a, const Wish* b) { return a->Size > b->Size; });
        for (Wish* wish : open)
        {
            wish->Entry = add(*wish);
            Fill(m_Entries[wish->Entry]);
        }
    }

}
