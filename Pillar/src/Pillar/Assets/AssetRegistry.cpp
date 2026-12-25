#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Assets/BackgroundLoader.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Assets/TextureCooker.h"
#include "Pillar/Audio/AudioBuffer.h"
#include "Pillar/Audio/AudioEngine.h"
#include "Pillar/Assets/MotionFile.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/ECS/Components/Rendering/AnimationClip.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Utils/AnimationLoader.h"
#include "Pillar/Utils/AssetManager.h"
#include <algorithm>
#include <regex>
#include <tuple>
#include <vector>

namespace Pillar {

    static constexpr std::wstring_view MetaExtension = L".META";

    static bool IsMetaFile(const std::wstring& key)
    {
        return key.size() > MetaExtension.size() &&
               key.compare(key.size() - MetaExtension.size(), MetaExtension.size(), MetaExtension) == 0;
    }

    // Works on any thread, like LoadMesh.
    static DecodedAsset ReadTexture(const std::string& path, const std::filesystem::path& cookedFolder, const GraphicsDevice& device)
    {
        const auto file = std::filesystem::u8path(path);
        const auto meta = LoadAssetMeta(file);
        DecodedTexture texture;
        if (meta && meta->Texture.Style == TextureStyle::Smooth)
        {
            texture.Settings.Magnification = TextureFilter::Linear;
            texture.Settings.Mipmaps = true;
            texture.Settings.MaxAnisotropy = 8;
        }
        std::optional<TextureImage> image;
        if (meta && NeedsCooking(meta->Texture))
            image = LoadCookedTexture(file, cookedFolder);
        if (!image || !device.SupportsTextureFormat(image->Format))
            image = Texture2D::ReadImage(path);
        if (!image)
            return {};
        texture.Image = std::move(*image);
        return texture;
    }

    static std::shared_ptr<Texture2D> CreateTexture(const DecodedTexture& texture)
    {
        const TextureImage& image = texture.Image;
        if (image.Levels.size() > 1 || image.Format != TextureFormat::RGBA8)
            return Texture2D::Create(image, texture.Settings);
        // Straight from an image file: the GPU makes the smaller copies, if it should have any.
        auto created = Texture2D::Create(image.Width, image.Height, texture.Settings);
        if (created)
            created->SetData(image.Levels[0].data(), static_cast<uint32_t>(image.Levels[0].size()));
        return created;
    }

    struct BuiltinAsset
    {
        AssetID ID;
        AssetType Type;
        const char* Name;
    };
    static constexpr BuiltinAsset Builtins[] = {
        { BuiltinAssets::Cube, AssetType::Mesh, "Cube" },
        { BuiltinAssets::Sphere, AssetType::Mesh, "Sphere" },
        { BuiltinAssets::Capsule, AssetType::Mesh, "Capsule" },
        { BuiltinAssets::Cylinder, AssetType::Mesh, "Cylinder" },
        { BuiltinAssets::Plane, AssetType::Mesh, "Plane" },
        { BuiltinAssets::DefaultMaterial, AssetType::Material, "Default" },
    };

    static const BuiltinAsset* FindBuiltin(AssetID id)
    {
        for (const auto& builtin : Builtins)
            if (builtin.ID == id)
                return &builtin;
        return nullptr;
    }

    AssetRegistry::AssetRegistry() : m_Background(std::make_unique<BackgroundLoader>()) {}
    AssetRegistry::~AssetRegistry() = default;

    AssetRegistry& AssetRegistry::Get()
    {
        static AssetRegistry registry;
        return registry;
    }

    bool AssetRegistry::Open(const std::filesystem::path& root)
    {
        const auto missing = std::move(m_Missing);
        Close();
        m_Missing = missing; // Code may name files before the folder is opened.
        m_Root = AssetFiles::GetAbsolutePath(root).lexically_normal();
        if (!m_Root.has_filename()) // "assets/" and "assets" are the same folder
            m_Root = m_Root.parent_path();
        if (Scan())
            return true;
        Close();
        return false;
    }

    void AssetRegistry::Close()
    {
        m_Root.clear();
        m_Files.clear();
        m_IDs.clear();
        m_Missing.clear();
        ReleaseGraphics();
        m_MadeInCode.clear();
        m_MeshDataMadeInCode.clear();
        m_MeshData.clear();
        m_Sounds.clear();
        m_Animations.clear();
        m_Brains.clear();
        m_Motions.clear();
    }

    bool AssetRegistry::Scan()
    {
        std::map<std::wstring, File> files;
        std::vector<std::wstring> metaKeys;

        std::error_code error;
        std::filesystem::recursive_directory_iterator entry(
            m_Root, std::filesystem::directory_options::skip_permission_denied, error);
        for (const std::filesystem::recursive_directory_iterator end; !error && entry != end; entry.increment(error))
        {
            std::error_code ignored;
            if (!entry->is_regular_file(ignored))
                continue;

            std::wstring path = entry->path().lexically_relative(m_Root).generic_wstring();
            std::wstring key = AssetFiles::FoldCase(path);
            const bool isMeta = IsMetaFile(key);
            if (isMeta)
            {
                path.resize(path.size() - MetaExtension.size());
                key.resize(key.size() - MetaExtension.size());
            }

            std::string name;
            try
            {
                name = AssetFiles::ToUtf8(path);
            }
            catch (const std::system_error&)
            {
                PIL_CORE_WARN("A file in '{}' is skipped because its name is not valid Unicode", AssetFiles::ToUtf8(m_Root));
                continue;
            }

            File& file = files[key];
            // The asset's own spelling wins over the one in its .meta file's name.
            if (file.Path.empty() || !isMeta)
                file.Path = std::move(name);
            file.Exists |= !isMeta;
            file.Modified[isMeta] = entry->last_write_time(ignored);
            if (isMeta)
                metaKeys.push_back(std::move(key));
        }
        if (error)
        {
            PIL_CORE_ERROR("Can't read the asset folder '{}': {}", AssetFiles::ToUtf8(m_Root), error.message());
            return false;
        }

        for (auto& [key, file] : files)
            file.Type = GetAssetTypeFromName(key);

        std::unordered_map<AssetID, std::wstring> ids;
        // The smallest claim keeps the ID: a file that exists, then the one that had
        // it before this scan, then the shortest path (copies mostly get longer
        // names), then the first by name. File times differ between machines, so
        // they aren't used.
        const auto claim = [&](AssetID id, const std::wstring& key) {
            const auto previous = m_IDs.find(id);
            return std::make_tuple(!files[key].Exists, previous == m_IDs.end() || previous->second != key, key.size(), key);
        };
        for (const auto& key : metaKeys)
        {
            const auto meta = LoadAssetMeta(m_Root / std::filesystem::u8path(files[key].Path));
            if (!meta)
                continue;
            files[key].Type = meta->Type;
            files[key].ID = meta->ID;
            const auto [holder, added] = ids.emplace(meta->ID, key);
            if (!added && claim(meta->ID, key) < claim(meta->ID, holder->second))
                holder->second = key;
        }

        size_t assets = 0, withoutID = 0;
        for (auto file = files.begin(); file != files.end();)
        {
            auto& [key, asset] = *file;
            const auto holder = ids.find(asset.ID);
            const bool isCopy = holder != ids.end() && holder->second != key;
            if (!asset.Exists)
                PIL_CORE_WARN("'{}.meta' has no asset beside it. It is kept in case the file comes back", asset.Path);
            else if (isCopy)
                PIL_CORE_WARN("'{}' and '{}' have the same ID {}. The first keeps it; the second is taken for a copy and "
                              "needs an ID of its own", files[holder->second].Path, asset.Path, asset.ID.ToString());
            if (isCopy)
                asset.ID = AssetID();

            const bool isAsset = asset.Exists && (asset.ID || isCopy || asset.Type != AssetType::Unknown);
            if (!isAsset && !asset.ID)
            {
                file = files.erase(file);
                continue;
            }
            assets += isAsset;
            withoutID += isAsset && !asset.ID;
            ++file;
        }

        for (const auto& [id, key] : m_IDs)
            if (!ids.count(id))
                m_Missing.emplace(id, m_Files.at(key).Path);
        for (const auto& [id, key] : ids)
        {
            m_Missing.erase(id);
            const File* before = Find(id);
            if (before && before->Modified != files[key].Modified)
                Reload(id);
        }
        m_Files = std::move(files);
        m_IDs = std::move(ids);
        PIL_CORE_INFO("Asset folder '{}': {} assets, {} without an ID", AssetFiles::ToUtf8(m_Root), assets, withoutID);

        const auto forget = [this](auto& loaded, const auto& failed) {
            for (auto it = loaded.begin(); it != loaded.end();)
            {
                const File* file = Find(it->first);
                const bool isGone = (!file || !file->Exists) && !m_MadeInCode.count(it->first);
                it = isGone || !it->second || it->second == failed ? loaded.erase(it) : std::next(it);
            }
        };
        forget(m_Textures, m_Textures.empty() ? nullptr : AssetManager::GetMissingTexture());
        forget(m_Sounds, nullptr);
        forget(m_Animations, nullptr);
        forget(m_Brains, nullptr);
        forget(m_Motions, nullptr);
        return true;
    }

    size_t AssetRegistry::AssignMissingIDs()
    {
        size_t assigned = 0;
        for (auto& [key, file] : m_Files)
        {
            if (file.ID || !file.Exists)
                continue;

            const auto path = GetFullPath(file);
            std::error_code error;
            if (!std::filesystem::exists(path, error)) // Deleted since the scan
                continue;

            AssetMeta meta;
            meta.Type = file.Type;
            if (std::filesystem::exists(GetMetaPath(path), error) || error)
            {
                // A damaged file is left for its owner to repair. Replacing it would
                // lose the ID that scenes refer to.
                const auto existing = LoadAssetMeta(path);
                if (!existing)
                    continue;
                meta = *existing;
            }

            // A copy keeps its import settings. It needs its own ID, and importing a model again
            // must replace the original only (see ImportFolder.h).
            meta.Json.erase("importedFrom");
            while (!meta.ID || m_IDs.count(meta.ID))
                meta.ID = AssetID::Generate();
            if (!SaveAssetMeta(path, meta))
                continue;
            file.ID = meta.ID;
            m_IDs.emplace(meta.ID, key);
            ++assigned;
        }
        return assigned;
    }

    std::filesystem::path AssetRegistry::GetFullPath(const File& file) const
    {
        return m_Root / std::filesystem::u8path(file.Path);
    }

    // Empty for the root itself and for anything outside it.
    static std::wstring GetPathInside(const std::filesystem::path& root, const std::filesystem::path& path)
    {
        std::wstring prefix = root.generic_wstring();
        if (prefix.empty())
            return {};
        if (prefix.back() != L'/')
            prefix += L'/';
        const std::wstring text = path.generic_wstring();
        if (AssetFiles::FoldCase(text.substr(0, prefix.size())) != AssetFiles::FoldCase(prefix))
            return {};
        return text.substr(prefix.size());
    }

    std::wstring AssetRegistry::GetRelativePath(const std::filesystem::path& path) const
    {
        auto full = AssetFiles::GetAbsolutePath(m_Root / path).lexically_normal();
        if (!full.has_filename()) // "textures/"
            full = full.parent_path();
        const std::wstring relative = GetPathInside(m_Root, full);
        if (!relative.empty())
            return relative;

        // The same folder may be reached through a link or a short 8.3 name.
        const auto folder = AssetFiles::GetRealPath(full.parent_path());
        if (folder.empty())
            return {};
        return GetPathInside(AssetFiles::GetRealPath(m_Root), folder / full.filename());
    }

    const AssetRegistry::File* AssetRegistry::Find(AssetID id) const
    {
        const auto key = m_IDs.find(id);
        return key == m_IDs.end() ? nullptr : &m_Files.at(key->second);
    }

    AssetID AssetRegistry::FindByPath(const std::filesystem::path& path) const
    {
        const auto file = m_Files.find(AssetFiles::FoldCase(GetRelativePath(path)));
        return file == m_Files.end() ? AssetID() : file->second.ID;
    }

    AssetID AssetRegistry::FindByStoredPath(const std::string& storedPath) const
    {
        std::filesystem::path path;
        try
        {
            path = std::filesystem::u8path(storedPath);
        }
        catch (const std::system_error&)
        {
            return {}; // Not UTF-8
        }

        // As written first: absolute, or relative to the working folder.
        std::vector<std::filesystem::path> candidates{ AssetFiles::GetAbsolutePath(path) };
        switch (GetAssetTypeFromName(path))
        {
        case AssetType::Texture:
            candidates.insert(candidates.end(), { "textures" / path, path });
            break;
        case AssetType::Audio:
            candidates.insert(candidates.end(), { "audio" / path, "audio/sfx" / path, "audio/music" / path, path });
            break;
        default:
            candidates.insert(candidates.end(), { path, "textures" / path });
            break;
        }

        // An asset whose file is gone only matches when no other file does.
        AssetID missing;
        for (const auto& candidate : candidates)
        {
            const auto file = m_Files.find(AssetFiles::FoldCase(GetRelativePath(candidate)));
            if (file == m_Files.end())
                continue;
            if (file->second.Exists)
                return file->second.ID;
            if (!missing)
                missing = file->second.ID;
        }
        return missing;
    }

    AssetID AssetRegistry::Resolve(AssetID id, const std::string& storedPath)
    {
        if (storedPath.empty() || Find(id) || FindBuiltin(id))
            return id;

        if (const AssetID found = FindByStoredPath(storedPath))
        {
            if (id && m_Missing.emplace(id, storedPath).second)
                PIL_CORE_WARN("No asset has the ID {} any more. The file at its old path '{}' is used instead", id.ToString(), storedPath);
            return found;
        }

        if (!id)
        {
            const auto known = std::find_if(m_Missing.begin(), m_Missing.end(),
                                            [&](const auto& missing) { return missing.second == storedPath; });
            if (known != m_Missing.end())
                return known->first;
            id = AssetID::Generate();
        }
        m_Missing.emplace(id, storedPath);
        return id;
    }

    std::string AssetRegistry::GetPath(AssetID id) const
    {
        if (const File* file = Find(id))
            return file->Path;
        if (const auto* builtin = FindBuiltin(id))
            return builtin->Name;
        const auto missing = m_Missing.find(id);
        return missing == m_Missing.end() ? std::string() : missing->second;
    }

    AssetType AssetRegistry::GetType(AssetID id) const
    {
        const File* file = Find(id);
        const auto* builtin = file ? nullptr : FindBuiltin(id);
        return file ? file->Type : builtin ? builtin->Type : AssetType::Unknown;
    }

    std::vector<AssetID> AssetRegistry::List(AssetType type) const
    {
        std::vector<AssetID> assets;
        for (const auto& builtin : Builtins)
            if (builtin.Type == type)
                assets.push_back(builtin.ID);
        for (const auto& [key, file] : m_Files)
            if (file.Type == type && file.Exists && file.ID)
                assets.push_back(file.ID);
        return assets;
    }

    bool AssetRegistry::Move(const std::filesystem::path& from, const std::filesystem::path& to)
    {
        const std::wstring source = GetRelativePath(from);
        const std::wstring target = GetRelativePath(to);
        const std::wstring sourceKey = AssetFiles::FoldCase(source);
        const std::wstring targetKey = AssetFiles::FoldCase(target);
        const auto fail = [&](const std::string& reason) {
            PIL_CORE_ERROR("Can't move '{}' to '{}': {}", AssetFiles::ToUtf8(from), AssetFiles::ToUtf8(to), reason);
            return false;
        };
        if (source.empty() || target.empty())
            return fail("both must be inside the asset folder");
        if (IsMetaFile(sourceKey) || IsMetaFile(targetKey))
            return fail("move the asset, and its .meta file follows");

        const auto oldPath = m_Root / source;
        const auto newPath = m_Root / target;
        std::error_code ignored;
        const bool hasMeta = std::filesystem::is_regular_file(GetMetaPath(oldPath), ignored) &&
                             !std::filesystem::is_directory(oldPath, ignored);
        // A .meta file left at the target belongs to another asset, so it can't be replaced or taken over.
        if (sourceKey != targetKey && std::filesystem::exists(GetMetaPath(newPath), ignored))
            return fail("a .meta file is already there");

        m_Background->Clear(); // Windows can't rename a file while a thread reads it

        std::string error;
        if (!AssetFiles::Rename(oldPath, newPath, error))
            return fail(error);
        if (hasMeta && !AssetFiles::Rename(GetMetaPath(oldPath), GetMetaPath(newPath), error))
        {
            std::string undoError;
            if (!AssetFiles::Rename(newPath, oldPath, undoError))
                PIL_CORE_ERROR("'{}' could not be moved back: {}", AssetFiles::ToUtf8(newPath), undoError);
            return fail("its .meta file could not be moved: " + error);
        }

        // The moved file, or everything in the moved folder.
        std::vector<std::map<std::wstring, File>::node_type> moved;
        for (auto file = m_Files.lower_bound(sourceKey);
             file != m_Files.end() && file->first.compare(0, sourceKey.size(), sourceKey) == 0;)
        {
            const auto next = std::next(file);
            if (file->first.size() == sourceKey.size() || file->first[sourceKey.size()] == L'/')
                moved.push_back(m_Files.extract(file));
            file = next;
        }
        for (auto& file : moved)
        {
            const std::wstring oldName = std::filesystem::u8path(file.mapped().Path).generic_wstring();
            file.mapped().Path = AssetFiles::ToUtf8(target + oldName.substr(source.size()));
            file.key() = targetKey + file.key().substr(sourceKey.size());
            // Nothing was at the target on disk, so an entry there is out of date.
            if (const auto old = m_Files.find(file.key()); old != m_Files.end())
            {
                m_IDs.erase(old->second.ID);
                m_Files.erase(old);
            }
            if (file.mapped().ID)
                m_IDs[file.mapped().ID] = file.key();
            m_Files.insert(std::move(file));
        }
        return true;
    }

    int AssetRegistry::AddIDsToFile(const std::filesystem::path& file) const
    {
        const auto data = AssetFiles::Read(file);
        if (!data)
            return 0;
        const std::string text(data->begin(), data->end());

        static const std::regex pattern(R"re((\s*)"(texture|audio)(?:Path|File)"\s*:\s*("(?:[^"\\]|\\.)*"))re");
        static const std::regex hasID(R"re("(?:texture|audio)"\s*:\s*"[0-9a-f]{16}"\s*,$)re");
        std::string result;
        size_t copied = 0;
        int added = 0;
        for (std::sregex_iterator match(text.begin(), text.end(), pattern), end; match != end; ++match)
        {
            // An ID that is already there stands right before the path.
            const size_t start = match->position();
            const size_t before = start > 64 ? start - 64 : 0;
            if (std::regex_search(text.begin() + before, text.begin() + start, hasID))
                continue;
            const auto path = nlohmann::json::parse((*match)[3].str(), nullptr, false);
            const AssetID id = path.is_string() ? FindByStoredPath(path.get<std::string>()) : AssetID();
            if (!id)
                continue;
            result.append(text, copied, start - copied);
            result += (*match)[1].str() + '"' + (*match)[2].str() + "\": \"" + id.ToString() + "\",";
            copied = start;
            ++added;
        }
        if (added == 0)
            return 0;
        result.append(text, copied);

        if (nlohmann::json::accept(result) && AssetFiles::WriteAtomic(file, result.data(), result.size()))
            return added;
        PIL_CORE_ERROR("Can't add asset IDs to '{}'", AssetFiles::ToUtf8(file));
        return 0;
    }

    bool AssetRegistry::Recycle(const std::filesystem::path& path)
    {
        const std::wstring relative = GetRelativePath(path);
        const std::wstring key = AssetFiles::FoldCase(relative);
        if (relative.empty() || IsMetaFile(key))
        {
            PIL_CORE_ERROR("Can't delete '{}': it is not a file or folder inside the asset folder", AssetFiles::ToUtf8(path));
            return false;
        }

        std::vector<std::filesystem::path> targets{ m_Root / relative };
        std::error_code ignored;
        if (std::filesystem::is_regular_file(GetMetaPath(targets[0]), ignored))
            targets.push_back(GetMetaPath(targets[0]));
        if (!AssetFiles::Recycle(targets))
        {
            PIL_CORE_ERROR("Can't delete '{}'", AssetFiles::ToUtf8(targets[0]));
            return false;
        }
        return Scan();
    }

    // Where to load an asset from, or empty after logging why it can't be loaded.
    std::string AssetRegistry::LocateForLoading(AssetID id, AssetType type) const
    {
        const File* file = Find(id);
        if (const auto missing = m_Missing.find(id); !file && missing != m_Missing.end())
        {
            // It may lie outside the asset folder, or have appeared since it was asked for.
            file = Find(FindByStoredPath(missing->second));
            if (!file)
            {
                const std::string path = type == AssetType::Texture ? AssetManager::GetTexturePath(missing->second)
                                       : type == AssetType::Audio   ? AssetManager::GetAudioPath(missing->second)
                                                                    : AssetManager::GetAssetPath(missing->second);
                std::error_code error;
                if (std::filesystem::is_regular_file(std::filesystem::u8path(path), error))
                    return path;
                PIL_CORE_ERROR("Asset {} not found: there is no file '{}'", id.ToString(), missing->second);
                return {};
            }
        }
        if (!file)
            PIL_CORE_ERROR("Asset {} not found: no .meta file in '{}' has this ID", id.ToString(), AssetFiles::ToUtf8(m_Root));
        else if (!file->Exists)
            PIL_CORE_ERROR("Asset {} not found: '{}' is missing", id.ToString(), file->Path);
        else if (file->Type != type)
            PIL_CORE_ERROR("Asset {} ('{}') is used as a different type of asset than it is", id.ToString(), file->Path);
        else
            return AssetFiles::ToUtf8(GetFullPath(*file));
        return {};
    }

    const std::shared_ptr<Texture2D>& AssetRegistry::GetTexture(AssetID id)
    {
        // Without a device nothing can be loaded yet, which says nothing about the asset.
        static const std::shared_ptr<Texture2D> none;
        if (!id || !Renderer::GetDevice())
            return none;

        const auto [texture, added] = m_Textures.try_emplace(id);
        if (added)
        {
            auto content = m_Background->Take(id);
            const std::string path = content ? std::string() : LocateForLoading(id, AssetType::Texture);
            try
            {
                if (!path.empty())
                    content = ReadTexture(path, GetCookedFolder(), *Renderer::GetDevice());
                if (const auto* decoded = content ? std::get_if<DecodedTexture>(&*content) : nullptr)
                    texture->second = CreateTexture(*decoded);
            }
            catch (const std::exception& e)
            {
                PIL_CORE_ERROR("{}", e.what());
            }
            if (!texture->second && (content || !path.empty()))
                PIL_CORE_ERROR("Asset {} ('{}') can't be loaded", id.ToString(), GetPath(id));
            if (!texture->second)
                texture->second = AssetManager::GetMissingTexture();
        }
        return texture->second;
    }

    std::shared_ptr<AudioBuffer> AssetRegistry::GetAudio(AssetID id)
    {
        if (!id || !AudioEngine::IsInitialized())
            return nullptr;

        const auto [sound, added] = m_Sounds.try_emplace(id);
        // Buffers stop working when the audio engine is shut down, even if it starts again.
        const bool stale = sound->second && !sound->second->GetBufferID();
        if (added || stale)
        {
            const std::string path = LocateForLoading(id, AssetType::Audio);
            sound->second = path.empty() ? nullptr : AudioBuffer::Create(path);
            if (!path.empty() && !sound->second)
                PIL_CORE_ERROR("Asset {} ('{}') can't be loaded", id.ToString(), GetPath(id));
        }
        return sound->second;
    }

    std::shared_ptr<const AnimationClip> AssetRegistry::GetAnimation(AssetID id)
    {
        if (!id)
            return nullptr;

        const auto [animation, added] = m_Animations.try_emplace(id);
        if (added)
        {
            const std::string path = LocateForLoading(id, AssetType::Animation);
            if (!path.empty())
            {
                AnimationClip clip = AnimationLoader::LoadFromJSON(path);
                if (clip.IsValid())
                    animation->second = std::make_shared<const AnimationClip>(std::move(clip));
                else
                    PIL_CORE_ERROR("Asset {} ('{}') can't be loaded", id.ToString(), GetPath(id));
            }
        }
        return animation->second;
    }

    std::shared_ptr<const Brain> AssetRegistry::GetBrain(AssetID id)
    {
        if (!id)
            return nullptr;

        const auto [brain, added] = m_Brains.try_emplace(id);
        if (added)
        {
            const std::string path = LocateForLoading(id, AssetType::Brain);
            if (!path.empty())
                brain->second = Brain::Load(std::filesystem::u8path(path)); // It reports what went wrong.
        }
        return brain->second;
    }

    static MeshData MakeBuiltinMesh(AssetID id)
    {
        return id == BuiltinAssets::Cube       ? MeshData::CreateCube()
               : id == BuiltinAssets::Sphere   ? MeshData::CreateSphere()
               : id == BuiltinAssets::Capsule  ? MeshData::CreateCapsule()
               : id == BuiltinAssets::Cylinder ? MeshData::CreateCylinder()
               : id == BuiltinAssets::Plane    ? MeshData::CreatePlane()
                                               : MeshData();
    }

    std::shared_ptr<const Motion> AssetRegistry::GetMotion(AssetID id)
    {
        if (!id)
            return nullptr;

        const auto [motion, added] = m_Motions.try_emplace(id);
        if (added)
        {
            const std::string path = LocateForLoading(id, AssetType::Motion);
            if (!path.empty())
                motion->second = MotionFile::Load(std::filesystem::u8path(path)); // It reports what went wrong.
        }
        return motion->second;
    }

    const std::shared_ptr<Mesh>& AssetRegistry::GetMesh(AssetID id)
    {
        static const std::shared_ptr<Mesh> none;
        if (!id || !Renderer::GetDevice())
            return none;

        const auto [mesh, added] = m_Meshes.try_emplace(id);
        if (!added)
            return mesh->second;

        if (FindBuiltin(id))
            mesh->second = Mesh::Create(MakeBuiltinMesh(id));
        else if (const auto kept = m_MeshDataMadeInCode.find(id); kept != m_MeshDataMadeInCode.end())
            mesh->second = Mesh::Create(*kept->second);
        else
        {
            auto content = m_Background->Take(id);
            if (!content)
            {
                const std::string path = LocateForLoading(id, AssetType::Mesh);
                if (path.empty())
                    return mesh->second;
                content = LoadMesh(std::filesystem::u8path(path));
            }
            if (const auto* data = std::get_if<MeshData>(&*content); data && data->IsValid())
                mesh->second = Mesh::Create(*data);
            if (!mesh->second)
                PIL_CORE_ERROR("Asset {} ('{}') can't be loaded", id.ToString(), GetPath(id));
        }
        return mesh->second;
    }

    std::shared_ptr<const MeshData> AssetRegistry::GetMeshData(AssetID id)
    {
        if (!id)
            return nullptr;
        if (const auto kept = m_MeshDataMadeInCode.find(id); kept != m_MeshDataMadeInCode.end())
            return kept->second;
        const auto known = m_MeshData.find(id);
        if (auto data = known != m_MeshData.end() ? known->second.lock() : nullptr)
            return data;

        MeshData data;
        if (FindBuiltin(id))
            data = MakeBuiltinMesh(id);
        else if (m_MadeInCode.count(id))
            PIL_CORE_ERROR("A mesh that was made in code has no triangles that the engine can read. Add it to the registry as MeshData.");
        else if (const std::string path = LocateForLoading(id, AssetType::Mesh); !path.empty())
            data = LoadMesh(std::filesystem::u8path(path)); // It reports what went wrong.
        if (!data.IsValid())
            return nullptr;
        auto shared = std::make_shared<const MeshData>(std::move(data));
        m_MeshData[id] = shared;
        return shared;
    }

    const std::shared_ptr<Mesh>* AssetRegistry::FindLoadedMesh(AssetID id) const
    {
        const auto mesh = m_Meshes.find(id);
        return mesh != m_Meshes.end() ? &mesh->second : nullptr;
    }

    const std::shared_ptr<Material>* AssetRegistry::FindLoadedMaterial(AssetID id) const
    {
        const auto material = m_Materials.find(id);
        return material != m_Materials.end() ? &material->second : nullptr;
    }

    const std::shared_ptr<Material>& AssetRegistry::GetMaterial(AssetID id)
    {
        static const std::shared_ptr<Material> none;
        if (!id || !Renderer::GetDevice())
            return none;

        const auto [material, added] = m_Materials.try_emplace(id);
        if (!added)
            return material->second;

        std::optional<MaterialData> data;
        if (id == BuiltinAssets::DefaultMaterial)
        {
            data = MaterialData();
            data->BaseColor = { 0.4f, 0.4f, 0.4f, 1.0f }; // A light grey, so white things still stand out
        }
        else if (const std::string path = LocateForLoading(id, AssetType::Material); !path.empty())
            data = LoadMaterial(std::filesystem::u8path(path));
        // Its own copy, so that repairing the file and reloading it changes only this one.
        material->second = Material::Create(data.value_or(MaterialData()));
        return material->second;
    }

    void AssetRegistry::Preload(const std::vector<AssetID>& ids)
    {
        const GraphicsDevice* device = Renderer::GetDevice();
        if (!device)
            return;

        for (const AssetID id : ids)
        {
            // A file that is gone is reported when something uses it.
            const File* file = Find(id);
            if (!file || !file->Exists)
                continue;
            const auto path = GetFullPath(*file);
            if (file->Type == AssetType::Texture && !m_Textures.count(id))
            {
                m_Background->Add(id, [path = AssetFiles::ToUtf8(path), folder = GetCookedFolder(), device] {
                    return ReadTexture(path, folder, *device);
                });
            }
            else if (file->Type == AssetType::Mesh && !m_Meshes.count(id))
            {
                m_Background->Add(id, [path] { return DecodedAsset(LoadMesh(path)); });
            }
            else if (file->Type == AssetType::Material)
            {
                const MaterialData& data = GetMaterial(id)->GetData();
                Preload({ data.BaseColorTexture, data.MetallicRoughnessTexture, data.NormalTexture, data.EmissiveTexture, data.DetailNormalTexture });
            }
            else if (file->Type == AssetType::Animation)
            {
                std::vector<AssetID> textures;
                if (const auto clip = GetAnimation(id))
                    for (const AnimationFrame& frame : clip->Frames)
                        textures.push_back(frame.TextureID);
                Preload(textures);
            }
        }
    }

    void AssetRegistry::FinishPreloads()
    {
        // More would hold up the frame, which is what loading ahead is there to avoid.
        constexpr size_t bytesPerFrame = 8u << 20;
        for (size_t bytes = 0; bytes < bytesPerFrame;)
        {
            const auto finished = m_Background->FindFinished();
            if (!finished)
                return;
            bytes += finished->Bytes;
            if (GetType(finished->ID) == AssetType::Texture)
                GetTexture(finished->ID);
            else if (GetType(finished->ID) == AssetType::Mesh)
                GetMesh(finished->ID);
            m_Background->Remove(finished->ID); // If the file disappeared in the meantime
        }
    }

    size_t AssetRegistry::GetPreloadCount() const { return m_Background->GetCount(); }

    template <typename T>
    AssetID AssetRegistry::AddTo(std::unordered_map<AssetID, std::shared_ptr<T>>& loaded, std::shared_ptr<T> asset)
    {
        if (!asset)
            return {};
        const AssetID id = AssetID::Generate();
        m_MadeInCode.insert(id);
        loaded[id] = std::move(asset);
        return id;
    }

    AssetID AssetRegistry::Add(std::shared_ptr<Texture2D> texture) { return AddTo(m_Textures, std::move(texture)); }
    AssetID AssetRegistry::Add(std::shared_ptr<Mesh> mesh) { return AddTo(m_Meshes, std::move(mesh)); }
    AssetID AssetRegistry::Add(MeshData mesh) { return mesh.IsValid() ? AddTo(m_MeshDataMadeInCode, std::shared_ptr<const MeshData>(std::make_shared<MeshData>(std::move(mesh)))) : AssetID(); }
    AssetID AssetRegistry::Add(std::shared_ptr<Material> material) { return AddTo(m_Materials, std::move(material)); }
    AssetID AssetRegistry::Add(std::shared_ptr<const Motion> motion) { return AddTo(m_Motions, std::move(motion)); }

    void AssetRegistry::Reload(AssetID id)
    {
        if (m_MadeInCode.count(id))
            return;
        m_Background->Remove(id);
        m_MeshData.erase(id);
        m_Meshes.erase(id);
        m_Materials.erase(id);
        m_Textures.erase(id);
        m_Sounds.erase(id);
        m_Animations.erase(id);
        m_Brains.erase(id);
        m_Motions.erase(id);
    }

    void AssetRegistry::ReleaseUnused()
    {
        const auto release = [this](auto& loaded) {
            for (auto it = loaded.begin(); it != loaded.end();)
                it = it->second.use_count() == 1 && !m_MadeInCode.count(it->first) ? loaded.erase(it) : std::next(it);
        };
        release(m_Meshes);
        for (auto it = m_MeshData.begin(); it != m_MeshData.end();)
            it = it->second.expired() ? m_MeshData.erase(it) : std::next(it);
        release(m_Materials);
        release(m_Textures);
        release(m_Sounds);
        release(m_Animations);
        release(m_Brains);
        release(m_Motions);
    }

    void AssetRegistry::ReleaseGraphics()
    {
        m_Background->Clear();
        m_Meshes.clear();
        m_Materials.clear();
        m_Textures.clear();
    }

}
