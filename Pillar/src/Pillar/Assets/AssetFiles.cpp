#include "Pillar/Assets/AssetFiles.h"
#include <charconv>
#include <cstdio>
#include <fstream>
#include <io.h>
#include <share.h>
#include <system_error>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

namespace Pillar::AssetFiles {

    std::string ToHex(uint64_t value)
    {
        char text[17];
        std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
        return text;
    }

    std::optional<uint64_t> ParseHex(std::string_view text)
    {
        uint64_t value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
        if (text.size() != 16 || error != std::errc() || end != text.data() + text.size())
            return std::nullopt;
        return value;
    }

    std::string ToUtf8(const std::filesystem::path& path)
    {
        return path.generic_u8string();
    }

    std::string ToValidUtf8(std::string_view text)
    {
        // Converting there and back replaces them.
        std::wstring wide(text.size(), L'\0');
        wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(),
                                        static_cast<int>(wide.size())));
        std::string valid(wide.size() * 3, '\0');
        valid.resize(WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), valid.data(),
                                         static_cast<int>(valid.size()), nullptr, nullptr));
        return valid;
    }

    std::wstring FoldCase(std::wstring_view text)
    {
        std::wstring upper(text);
        if (!upper.empty())
            LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, text.data(), static_cast<int>(text.size()),
                          upper.data(), static_cast<int>(upper.size()), nullptr, nullptr, 0);
        return upper;
    }

    std::filesystem::path GetAbsolutePath(const std::filesystem::path& path)
    {
        // The first call returns the size with the null at the end, the second one without it.
        std::wstring full(GetFullPathNameW(path.c_str(), 0, nullptr, nullptr), L'\0');
        full.resize(GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr));
        return full;
    }

    std::filesystem::path GetRealPath(const std::filesystem::path& path)
    {
        // Asks for no access, so it also works for files that others have locked.
        const HANDLE file = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS /* folders too */, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return {};
        std::wstring real(GetFinalPathNameByHandleW(file, nullptr, 0, 0), L'\0');
        real.resize(GetFinalPathNameByHandleW(file, real.data(), static_cast<DWORD>(real.size()), 0));
        CloseHandle(file);

        // It comes as "\\?\C:\folder" or "\\?\UNC\server\folder".
        if (real.rfind(L"\\\\?\\UNC\\", 0) == 0)
            real.replace(0, 8, L"\\\\");
        else if (real.rfind(L"\\\\?\\", 0) == 0)
            real.erase(0, 4);
        return real;
    }

    std::optional<std::vector<uint8_t>> Read(const std::filesystem::path& file)
    {
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        if (!in)
            return std::nullopt;
        std::vector<uint8_t> data(static_cast<size_t>(in.tellg()));
        in.seekg(0);
        if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
            return std::nullopt;
        return data;
    }

    bool WriteAtomic(const std::filesystem::path& file, const void* data, size_t size)
    {
        std::filesystem::path temporary = file;
        temporary += ".tmp";

        // A second writer fails here instead of mixing its bytes into this file.
        FILE* out = _wfsopen(temporary.c_str(), L"wb", _SH_DENYRW);
        if (!out)
            return false;

        // The bytes must be on the disk before the rename is, or losing power
        // could leave the new name on an empty file.
        bool written = std::fwrite(data, 1, size, out) == size && std::fflush(out) == 0 && _commit(_fileno(out)) == 0;
        written = std::fclose(out) == 0 && written;
        if (written && MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;

        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return false;
    }

    bool Rename(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error)
    {
        // std::filesystem::rename would replace an existing target.
        if (MoveFileExW(from.c_str(), to.c_str(), 0))
            return true;
        error = std::error_code(static_cast<int>(GetLastError()), std::system_category()).message();
        return false;
    }

    bool Recycle(const std::vector<std::filesystem::path>& paths)
    {
        std::wstring list; // Each path ends in a null, and one more ends the list.
        for (std::filesystem::path path : paths)
            list += path.make_preferred().native() + L'\0';

        SHFILEOPSTRUCTW operation{};
        operation.wFunc = FO_DELETE;
        operation.pFrom = list.c_str();
        operation.fFlags = FOF_ALLOWUNDO | FOF_NO_UI;
        return SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
    }

}
