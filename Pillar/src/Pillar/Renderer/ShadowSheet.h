#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/SunShadows.h"

#include <array>
#include <cstdint>
#include <vector>

namespace Pillar {

    // A square image that many small square pictures share, and who has which part of it. Pictures stay
    // where they are for as long as possible, because one that is still right doesn't have to be drawn again.
    // Every size is a power of two: a square is cut into four until one piece is as small as it has to be,
    // and four free pieces become one again.
    class PIL_API ShadowSheet
    {
    public:
        static constexpr uint32_t MaxPictures = 6; // That belong together

        // The pictures of one lamp
        struct Entry
        {
            uint64_t Owner = 0;    // Any number that says whose they are. If the lamp moves, it is another one.
            uint32_t Size = 0;     // In pixels, of each picture
            uint32_t Count = 0;    // Of pictures. 0: nobody has this entry.
            uint64_t LastUsed = 0; // Which round
            std::array<SunShadows::Rect, MaxPictures> Places{};
            std::array<uint64_t, MaxPictures> Content{}; // What was drawn there. 0: something else, or nothing yet
            std::array<uint32_t, MaxPictures> Waits{};   // For how many rounds it should have been drawn again
        };
        struct Wish
        {
            uint64_t Owner = 0;
            uint32_t Size = 0, Count = 0;
            uint32_t Entry = 0; // The answer
        };

        // Forgets everything if the size is another one. It has to be a power of two.
        void Begin(uint32_t size);
        void Clear();
        // Finds an entry for each wish. The sizes must be powers of two, and all of them together no larger
        // than the image. Those who already have their pictures keep them. All others get those that nobody
        // has used for the longest time.
        void Place(std::vector<Wish>& wishes);

        uint32_t GetSize() const { return m_Size; }
        uint64_t GetRound() const { return m_Round; }
        Entry& GetEntry(uint32_t index) { return m_Entries[index]; }
        const Entry& GetEntry(uint32_t index) const { return m_Entries[index]; }
        // The pictures of this owner, whatever their size is, or null. If there are several, the last ones used.
        const Entry* Find(uint64_t owner, uint32_t count) const;
        // How often nothing fit any more, so that all had to move. Then everything has to be drawn again.
        uint32_t GetMoves() const { return m_Moves; }

    private:
        bool Take(uint32_t size, SunShadows::Rect& place);
        void Give(const SunShadows::Rect& place);
        bool Fill(Entry& entry);
        void Free(Entry& entry);
        uint32_t GetLevel(uint32_t size) const;

        uint32_t m_Size = 0;
        uint64_t m_Round = 0;
        uint32_t m_Moves = 0;
        std::vector<Entry> m_Entries;
        std::vector<std::vector<SunShadows::Rect>> m_Free; // By size, the whole image first
    };

}
