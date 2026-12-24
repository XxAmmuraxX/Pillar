#include "Pillar/Assets/ImportFolder.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/Hash.h"
#include <algorithm>
#include <cstring>
#include <cwchar>
#include <tuple>

namespace Pillar {

    // The object in a .meta file that says where the asset came from. The last field is the hash
    // of the file as the import wrote it.
    static constexpr char RecordKey[] = "importedFrom", ModelKey[] = "model", PartKey[] = "part", HashKey[] = "hash";

    // Empty if it isn't there.
    static std::string ReadRecord(const AssetMeta& meta, const char* key)
    {
        const auto record = meta.Json.find(RecordKey);
        const auto text = record != meta.Json.end() && record->is_object() ? record->value(key, nlohmann::ordered_json()) : nullptr;
        return text.is_string() ? text.get<std::string>() : std::string();
    }

    // Git can change the line endings of a text file on its way to another computer. Nobody has
    // changed the file then, so they don't count.
    static std::string HashContent(std::vector<uint8_t> content, const std::string& extension)
    {
        const std::string_view text = ".json";
        if (extension.size() >= text.size() && extension.compare(extension.size() - text.size(), text.size(), text) == 0)
            content.erase(std::remove(content.begin(), content.end(), static_cast<uint8_t>('\r')), content.end());
        return AssetFiles::ToHex(HashBytes(content.data(), content.size()));
    }

    static bool Exists(const std::filesystem::path& path)
    {
        std::error_code error;
        return std::filesystem::exists(path, error) || error; // When in doubt, the name is taken.
    }

    // The closest name that Windows accepts, also with an extension behind it.
    static std::string MakeFileName(const std::string& name)
    {
        std::string safe = AssetFiles::ToValidUtf8(name);
        for (char& c : safe)
            if (static_cast<unsigned char>(c) < ' ' || std::strchr("<>:\"/\\|?*", c))
                c = '_';

        // Leaves room for the longest ending. A cut must not split a character.
        constexpr size_t MaxSize = 100;
        if (safe.size() > MaxSize)
        {
            size_t size = MaxSize;
            while ((safe[size] & 0xC0) == 0x80)
                --size;
            safe.resize(size);
        }
        safe.erase(0, safe.find_first_not_of(' '));
        safe.erase(safe.find_last_not_of(" .") + 1);

        // These mean devices, whatever follows the dot.
        std::wstring device = AssetFiles::FoldCase(std::filesystem::u8path(safe.substr(0, safe.find('.'))).native());
        device.erase(device.find_last_not_of(L' ') + 1);
        const bool isNumbered = device.size() == 4 && (device.substr(0, 3) == L"COM" || device.substr(0, 3) == L"LPT") &&
                                std::wcschr(L"0123456789\u00B9\u00B2\u00B3", device[3]);
        if (safe.empty() || isNumbered || device == L"CON" || device == L"PRN" || device == L"AUX" || device == L"NUL")
            safe.insert(0, "_");
        return safe;
    }

    ImportFolder::ImportFolder(const std::filesystem::path& folder, const std::string& modelFile)
        : m_Folder(folder), m_ModelFile(modelFile)
    {
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        for (std::filesystem::directory_iterator file(folder, error), end; !error && file != end; file.increment(error))
        {
            std::filesystem::path path = file->path();
            if (AssetFiles::FoldCase(path.extension().native()) != L".META")
                continue;
            path.replace_extension();
            auto meta = LoadAssetMeta(path);
            const std::string part = meta && ReadRecord(*meta, ModelKey) == modelFile ? ReadRecord(*meta, PartKey) : "";
            if (part.empty())
                continue;

            // Of a file and its copy, the registry also takes the shorter name for the original.
            const auto rank = [](const std::filesystem::path& p) { return std::make_tuple(!Exists(p), p.native().size(), p.native()); };
            const auto [asset, added] = m_Earlier.try_emplace(part, Asset{ path, *meta });
            if (!added && rank(path) < rank(asset->second.Path))
                asset->second = { path, std::move(*meta) };
        }
        if (error)
            PIL_CORE_ERROR("Can't read the folder '{}': {}", AssetFiles::ToUtf8(folder), error.message());
    }

    std::filesystem::path ImportFolder::FindFreePath(const std::string& name, const std::string& extension) const
    {
        const std::string safe = MakeFileName(name);
        for (int number = 1;; ++number)
        {
            const std::string end = (number > 1 ? " " + std::to_string(number) : "") + extension;
            const auto path = m_Folder / std::filesystem::u8path(safe + end);
            // A .meta file alone keeps the name for an asset that may come back.
            if (!Exists(path) && !Exists(GetMetaPath(path)))
                return path;
        }
    }

    AssetID ImportFolder::Write(const std::string& name, const std::string& extension, const std::vector<uint8_t>& content,
                                const TextureImportSettings& texture)
    {
        // An image that is used as colours and as data becomes two assets. Their order can change
        // between imports, so the use is a part of what tells them apart.
        std::string part = AssetFiles::ToValidUtf8(name) + extension;
        if (texture.Usage != TextureUsage::Color)
            part += texture.Usage == TextureUsage::Data ? " (data)" : " (normal map)";
        const std::string first = part;
        for (int number = 2; !m_Written.insert(part).second; ++number)
            part = first + " " + std::to_string(number);

        const std::string hash = HashContent(content, extension);
        const auto save = [&](const std::filesystem::path& path, AssetMeta& meta, bool replace) {
            const auto writeFile = [&] {
                if (AssetFiles::WriteAtomic(path, content.data(), content.size()))
                    return true;
                PIL_CORE_ERROR("Can't write '{}'", AssetFiles::ToUtf8(path));
                return false;
            };
            // In this order, being interrupted never leaves a file that looks like someone else's.
            meta.Json[RecordKey] = { { ModelKey, m_ModelFile }, { PartKey, part }, { HashKey, hash } };
            const bool saved = replace ? writeFile() && SaveAssetMeta(path, meta) : SaveAssetMeta(path, meta) && writeFile();
            return saved ? meta.ID : AssetID();
        };

        const auto earlier = m_Earlier.find(part);
        if (earlier == m_Earlier.end())
        {
            AssetMeta meta;
            meta.ID = AssetID::Generate();
            meta.Texture = texture;
            const auto path = FindFreePath(name, extension);
            meta.Type = GetAssetTypeFromName(path);
            return save(path, meta, false);
        }

        auto& [path, meta] = earlier->second;
        if (!Exists(path))
            return save(path, meta, false);
        auto current = AssetFiles::Read(path);
        const std::string currentHash = current ? HashContent(std::move(*current), extension) : "";
        const std::string lastHash = ReadRecord(meta, HashKey);
        if (currentHash == hash && lastHash == hash)
            return meta.ID;
        if (currentHash != hash && currentHash != lastHash)
        {
            m_Warnings.push_back("'" + AssetFiles::ToUtf8(path.filename()) + "' was changed after the last import and is left as "
                                 "it is. To get the model's version, delete it and import again");
            return meta.ID;
        }
        return save(path, meta, true);
    }

    ImportedAssets WriteMeshesAndImages(const ImportedModel& model, ImportFolder& folder)
    {
        ImportedAssets assets;
        for (const ImportedMesh& mesh : model.Meshes)
            assets.Meshes.push_back(folder.Write(mesh.Name, ".mesh", SerializeMesh(mesh.Data)));
        for (const ImportedImage& image : model.Images)
            assets.Images.push_back(folder.Write(image.Name, image.Extension, image.File, image.Settings));
        return assets;
    }

}
