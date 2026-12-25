#pragma once

#include "Pillar/Assets/AssetID.h"
#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Pillar {

    class AudioBuffer;
    class BackgroundLoader;
    class Brain;
    class Material;
    class Mesh;
    class Motion;
    class Texture2D;
    struct AnimationClip;
    struct MeshData;

    // Knows every asset under one folder by its permanent ID, and loads each one once.
    // The ID lives in a .meta file beside the asset. Use it from the main thread only.
    class PIL_API AssetRegistry
    {
    public:
        static AssetRegistry& Get();
        AssetRegistry(const AssetRegistry&) = delete;
        AssetRegistry& operator=(const AssetRegistry&) = delete;

        // Reads the assets under root. Writes nothing to disk.
        bool Open(const std::filesystem::path& root);
        // Forgets the folder and drops every loaded asset.
        void Close();
        // Reads the folder again, after files changed outside the registry. Assets that changed
        // on disk or failed to load are read again when they are next used.
        bool Scan();
        // Writes a .meta file for each asset without one, and gives copies of a
        // .meta file an ID of their own. Returns how many assets got an ID.
        size_t AssignMissingIDs();

        bool IsOpen() const { return !m_Root.empty(); }
        const std::filesystem::path& GetRoot() const { return m_Root; }
        // Where converted files belong (see CookedCache.h): beside the asset folder,
        // so they are never taken for assets.
        std::filesystem::path GetCookedFolder() const { return m_Root.parent_path() / ".pillar-cache"; }

        // Paths are absolute or relative to the root, and upper or lower case doesn't matter.
        AssetID FindByPath(const std::filesystem::path& path) const;
        // For paths in files saved before assets had IDs. Accepts what AssetManager
        // accepts and searches in the same order. No asset if nothing matches.
        AssetID FindByStoredPath(const std::string& storedPath) const;
        // Turns what a file says about an asset into an ID. Files hold the ID and also the path
        // the asset had, which keeps them readable and lets them survive a lost .meta file.
        // An unknown ID gives the asset at that path. If there is none, the path is remembered:
        // loading tries it again, and saving writes it back, so nothing is lost.
        AssetID Resolve(AssetID id, const std::string& storedPath);
        // For code that names a file: Resolve("hero.png").
        AssetID Resolve(const std::string& path) { return Resolve(AssetID(), path); }

        // Relative to the root, with forward slashes. For a missing asset, the last known path.
        // Empty for an unknown ID.
        // Assets that come with the engine give their name.
        std::string GetPath(AssetID id) const;
        AssetType GetType(AssetID id) const;
        // Every asset of one kind that has an ID, sorted by path after those of the engine.
        std::vector<AssetID> List(AssetType type) const;

        // Moves or renames a file or folder together with its .meta files. Never
        // replaces anything. If it returns false, everything is where it was.
        bool Move(const std::filesystem::path& from, const std::filesystem::path& to);
        // Scenes, prefabs, templates and animations written before assets had IDs only hold paths,
        // which stop working when an asset is renamed. Adds the ID beside every path in a file
        // that leads to an asset, and keeps the rest of the text. Returns how many were added.
        int AddIDsToFile(const std::filesystem::path& file) const;
        // Puts a file or folder in the recycle bin together with its .meta files, so that
        // restoring it brings the same IDs back.
        bool Recycle(const std::filesystem::path& path);

        // Each asset is loaded on first use and kept until it is released. The ID that
        // means no asset gives null. A texture that can't be loaded gives the pink
        // checkerboard; the other kinds give null. Each failure is logged once.
        const std::shared_ptr<Texture2D>& GetTexture(AssetID id);
        std::shared_ptr<AudioBuffer> GetAudio(AssetID id);
        std::shared_ptr<const AnimationClip> GetAnimation(AssetID id);
        std::shared_ptr<const Brain> GetBrain(AssetID id);
        std::shared_ptr<const Motion> GetMotion(AssetID id);
        const std::shared_ptr<Mesh>& GetMesh(AssetID id);
        // A material that can't be loaded gives the default one.
        const std::shared_ptr<Material>& GetMaterial(AssetID id);
        // The triangles of a mesh, for the physics or your own sums. They are read from the file for
        // whoever asks, and only stay as long as somebody holds them. Works without a window. Null, with
        // an error, for a mesh that was made in code and added as a Mesh.
        std::shared_ptr<const MeshData> GetMeshData(AssetID id);
        // What GetMesh and GetMaterial would give, but without loading anything, so that several
        // threads can ask at once. Null if it takes loading, and a pointer to null if that failed.
        const std::shared_ptr<Mesh>* FindLoadedMesh(AssetID id) const;
        const std::shared_ptr<Material>* FindLoadedMaterial(AssetID id) const;

        // Starts reading textures and meshes on other threads, so that their first use doesn't hold
        // up the game. Materials and animations are loaded at once, and their textures on the other
        // threads. Using something that isn't ready yet waits for it.
        void Preload(const std::vector<AssetID>& ids);
        // Hands what is ready to the GPU, a few megabytes at a time. Application does this every frame.
        void FinishPreloads();
        // How many files are still on their way, for loading screens.
        size_t GetPreloadCount() const;

        // Gives something made in code an ID, so that components can use it like an asset. The
        // registry holds it until Close(). A scene that is saved can't keep it.
        AssetID Add(std::shared_ptr<Texture2D> texture);
        AssetID Add(std::shared_ptr<Mesh> mesh);
        // Keeps the triangles too, so that the physics can make a solid shape from them.
        AssetID Add(MeshData mesh);
        AssetID Add(std::shared_ptr<Material> material);
        AssetID Add(std::shared_ptr<const Motion> motion);

        // Forgets the loaded copy, so that the next use reads the file and its settings again.
        void Reload(AssetID id);
        // Drops loaded assets that nothing outside the registry holds, such as after a scene change.
        void ReleaseUnused();
        // Renderer::Shutdown() needs this before the graphics device goes away.
        void ReleaseGraphics();

    private:
        template <typename T>
        AssetID AddTo(std::unordered_map<AssetID, std::shared_ptr<T>>& loaded, std::shared_ptr<T> asset);

        struct File
        {
            std::string Path;               // Relative to the root, as spelled on disk
            AssetType Type = AssetType::Unknown;
            AssetID ID;                     // None without a usable .meta file
            bool Exists = false;            // False for a .meta file whose asset is gone
            // Of the asset and its .meta file.
            std::array<std::filesystem::file_time_type, 2> Modified{};
        };

        AssetRegistry();
        ~AssetRegistry();

        std::filesystem::path GetFullPath(const File& file) const;
        std::wstring GetRelativePath(const std::filesystem::path& path) const;
        const File* Find(AssetID id) const;
        std::string LocateForLoading(AssetID id, AssetType type) const;

        std::filesystem::path m_Root;
        std::map<std::wstring, File> m_Files;           // By relative path in upper case
        std::unordered_map<AssetID, std::wstring> m_IDs; // To the key in m_Files
        // Assets that something refers to but that have no entry above, with their last known path.
        std::unordered_map<AssetID, std::string> m_Missing;

        // Null or the checkerboard means loading failed.
        std::unordered_map<AssetID, std::shared_ptr<Texture2D>> m_Textures;
        std::unordered_map<AssetID, std::shared_ptr<AudioBuffer>> m_Sounds;
        std::unordered_map<AssetID, std::shared_ptr<const AnimationClip>> m_Animations;
        std::unordered_map<AssetID, std::shared_ptr<const Brain>> m_Brains;
        std::unordered_map<AssetID, std::shared_ptr<const Motion>> m_Motions;
        std::unordered_map<AssetID, std::shared_ptr<Mesh>> m_Meshes;
        std::unordered_map<AssetID, std::weak_ptr<const MeshData>> m_MeshData;
        std::unordered_map<AssetID, std::shared_ptr<const MeshData>> m_MeshDataMadeInCode;
        std::unordered_map<AssetID, std::shared_ptr<Material>> m_Materials;
        std::unique_ptr<BackgroundLoader> m_Background;
        // Given to Add. They have no file to come back from, so nothing releases them early.
        std::unordered_set<AssetID> m_MadeInCode;
    };

}
