#pragma once

#include "Pillar/Assets/AssetID.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Texture.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <variant>
#include <vector>

namespace Pillar {

    struct DecodedTexture
    {
        TextureImage Image;
        TextureSettings Settings;
    };

    // What a file holds, ready for the GPU. Empty if it can't be used.
    using DecodedAsset = std::variant<std::monostate, DecodedTexture, MeshData>;

    // Reads and decodes files on other threads. One thread gives the work and takes the results.
    class BackgroundLoader
    {
    public:
        using Job = std::function<DecodedAsset()>;

        ~BackgroundLoader();

        // Does nothing if the asset is already on its way.
        void Add(AssetID id, Job job);
        // The result, if the asset was added. Waits for a thread that works on it. If none has
        // begun, does the work right here.
        std::optional<DecodedAsset> Take(AssetID id);
        void Remove(AssetID id);
        // Returns once no job is running.
        void Clear();

        struct Finished
        {
            AssetID ID;
            size_t Bytes = 0;
        };
        // One that Take will return at once.
        std::optional<Finished> FindFinished();
        size_t GetCount();

    private:
        enum class State { Waiting, Running, Done };
        struct Entry
        {
            Job Work;
            DecodedAsset Result;
            size_t Bytes = 0;
            State Progress = State::Waiting;
        };

        void Work();
        void Forget(AssetID id);

        std::mutex m_Mutex; // For everything below except m_Threads
        std::condition_variable m_Changed;
        std::unordered_map<AssetID, std::shared_ptr<Entry>> m_Entries;
        std::deque<AssetID> m_Waiting;
        size_t m_FinishedBytes = 0;
        bool m_Stop = false;
        std::vector<std::thread> m_Threads;
    };

}
