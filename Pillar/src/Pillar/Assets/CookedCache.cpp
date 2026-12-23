#include "Pillar/Assets/CookedCache.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/Hash.h"
#include <cstring>
#include <string>

namespace Pillar {

    static constexpr char CookedExtension[] = ".cooked";

    // Written before the cooked bytes, to recognise a file that was cut short,
    // changed or renamed.
    struct CookedHeader
    {
        char Magic[4] = { 'P', 'I', 'L', 'C' };
        uint32_t FormatVersion = 1;
        uint64_t Asset = 0;
        uint64_t KeyHash = 0;
        uint64_t Size = 0;
        uint64_t Checksum = 0;
    };
    static_assert(sizeof(CookedHeader) == 40, "The header is written as is, so it can't have gaps");

    static std::filesystem::path GetCookedPath(const std::filesystem::path& folder, const CookedKey& key)
    {
        return folder / (key.Asset.ToString() + "-" + AssetFiles::ToHex(key.Hash) + CookedExtension);
    }

    CookedKey MakeCookedKey(const AssetMeta& meta, const std::vector<uint8_t>& source, uint32_t converterVersion)
    {
        const std::string settings = GetImportSettingsText(meta);
        // The length keeps the end of the settings apart from the start of the source.
        const uint64_t settingsSize = settings.size();
        uint64_t hash = HashBytes(&converterVersion, sizeof(converterVersion));
        hash = HashBytes(&settingsSize, sizeof(settingsSize), hash);
        hash = HashBytes(settings.data(), settings.size(), hash);
        hash = HashBytes(source.data(), source.size(), hash);
        return { meta.ID, hash };
    }

    std::vector<uint8_t> GetOrCook(const std::filesystem::path& folder, const CookedKey& key,
                                   const std::function<std::vector<uint8_t>()>& cook)
    {
        const auto path = GetCookedPath(folder, key);
        CookedHeader header;
        header.Asset = key.Asset.GetValue();
        header.KeyHash = key.Hash;

        if (auto file = AssetFiles::Read(path))
        {
            if (file->size() > sizeof(header))
            {
                header.Size = file->size() - sizeof(header);
                header.Checksum = HashBytes(file->data() + sizeof(header), file->size() - sizeof(header));
                if (std::memcmp(file->data(), &header, sizeof(header)) == 0)
                {
                    file->erase(file->begin(), file->begin() + sizeof(header));
                    return std::move(*file);
                }
            }
            PIL_CORE_WARN("Cooked file '{}' is damaged and will be made again", AssetFiles::ToUtf8(path));
        }

        std::vector<uint8_t> data = cook();
        if (data.empty())
            return data;

        header.Size = data.size();
        header.Checksum = HashBytes(data.data(), data.size());
        std::vector<uint8_t> file(sizeof(header) + data.size());
        std::memcpy(file.data(), &header, sizeof(header));
        std::memcpy(file.data() + sizeof(header), data.data(), data.size());

        std::error_code ignored;
        std::filesystem::create_directories(folder, ignored);
        if (!AssetFiles::WriteAtomic(path, file.data(), file.size()))
            PIL_CORE_WARN("Can't store cooked file '{}'", AssetFiles::ToUtf8(path));
        return data;
    }

    size_t PruneCooked(const std::filesystem::path& folder, const std::function<bool(const CookedKey&)>& keep)
    {
        size_t deleted = 0;
        std::error_code error;
        for (std::filesystem::directory_iterator file(folder, error), end; !error && file != end; file.increment(error))
        {
            // Names look like <asset>-<hash>.cooked, with .tmp added while being written.
            const std::string name = AssetFiles::ToUtf8(file->path().filename());
            if (name.size() < 33 || name[16] != '-')
                continue;
            const auto asset = AssetID::Parse(name.substr(0, 16));
            const auto hash = AssetFiles::ParseHex(name.substr(17, 16));
            const std::string ending = name.substr(33);
            const bool interrupted = ending == std::string(CookedExtension) + ".tmp";
            if (!asset || !hash || (ending != CookedExtension && !interrupted))
                continue;

            std::error_code ignored;
            if ((interrupted || !keep({ *asset, *hash })) && std::filesystem::remove(file->path(), ignored))
                ++deleted;
        }
        return deleted;
    }

}
