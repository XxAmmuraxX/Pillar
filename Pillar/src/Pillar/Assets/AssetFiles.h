#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// File helpers shared by the asset code. Not part of the public API.
namespace Pillar::AssetFiles {

    // 64-bit numbers as 16 lowercase hex digits.
    std::string ToHex(uint64_t value);
    std::optional<uint64_t> ParseHex(std::string_view text);

    std::string ToUtf8(const std::filesystem::path& path);
    // Puts the character U+FFFD in place of bytes that are not UTF-8.
    std::string ToValidUtf8(std::string_view text);

    // Upper case by the same simple rules Windows uses to compare file names.
    std::wstring FoldCase(std::wstring_view text);

    // std::filesystem has both of these, but on Windows GCC's version keeps a dot at the end
    // of a name and doesn't follow links.

    // The full path without what Windows ignores, such as a dot at the end.
    std::filesystem::path GetAbsolutePath(const std::filesystem::path& path);
    // The real place behind links and short 8.3 names. Empty when nothing is there.
    std::filesystem::path GetRealPath(const std::filesystem::path& path);

    // Empty when the file can't be read.
    std::optional<std::vector<uint8_t>> Read(const std::filesystem::path& file);

    // Writes a temporary file beside the target, then renames it over the target.
    // The target is always the old file or the whole new one, never a part.
    bool WriteAtomic(const std::filesystem::path& file, const void* data, size_t size);

    // Renames a file or folder. Never replaces anything at the target.
    bool Rename(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error);

    // Moves files and folders to the recycle bin in one step. Paths must be absolute.
    bool Recycle(const std::vector<std::filesystem::path>& paths);

    // Adds items to the end of a file's content, byte for byte.
    template <typename T>
    void Append(std::vector<uint8_t>& bytes, const T* items, size_t count)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* first = reinterpret_cast<const uint8_t*>(items);
        bytes.insert(bytes.end(), first, first + count * sizeof(T));
    }

    // Reads back what Append wrote. A call that asks for more than is left returns false and
    // reads nothing, so a wrong count in a damaged file can't make it allocate too much.
    class ByteReader
    {
    public:
        explicit ByteReader(const std::vector<uint8_t>& bytes) : m_Next(bytes.data()), m_Remaining(bytes.size()) {}

        template <typename T>
        bool Read(T* items, size_t count)
        {
            static_assert(std::is_trivially_copyable_v<T>);
            if (count > m_Remaining / sizeof(T))
                return false;
            if (count)
                std::memcpy(items, m_Next, count * sizeof(T));
            m_Next += count * sizeof(T);
            m_Remaining -= count * sizeof(T);
            return true;
        }

        template <typename T>
        bool Read(std::vector<T>& items, size_t count)
        {
            if (count > m_Remaining / sizeof(T))
                return false;
            items.resize(count);
            return Read(items.data(), count);
        }

        size_t GetRemaining() const { return m_Remaining; }

    private:
        const uint8_t* m_Next;
        size_t m_Remaining;
    };

}
