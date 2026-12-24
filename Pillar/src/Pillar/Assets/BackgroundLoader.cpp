#include "Pillar/Assets/BackgroundLoader.h"
#include "Pillar/Logger.h"
#include <algorithm>
#include <exception>

namespace Pillar {

    // Decoded files are large. Threads pause while this much waits to be taken.
    static constexpr size_t MaxFinishedBytes = 256u << 20;

    static size_t CountBytes(const DecodedAsset& asset)
    {
        size_t bytes = 0;
        if (const auto* texture = std::get_if<DecodedTexture>(&asset))
        {
            for (const auto& level : texture->Image.Levels)
                bytes += level.size();
        }
        else if (const auto* mesh = std::get_if<MeshData>(&asset))
        {
            bytes = mesh->PositionStream.size() * sizeof(mesh->PositionStream[0]) +
                    mesh->AttributeStream.size() * sizeof(mesh->AttributeStream[0]) + mesh->Indices.size() * sizeof(mesh->Indices[0]);
        }
        return bytes;
    }

    static DecodedAsset Run(const BackgroundLoader::Job& job)
    {
        try
        {
            return job();
        }
        catch (const std::exception& e)
        {
            PIL_CORE_ERROR("{}", e.what());
            return {};
        }
    }

    BackgroundLoader::~BackgroundLoader()
    {
        Clear();
        {
            const std::lock_guard lock(m_Mutex);
            m_Stop = true;
        }
        m_Changed.notify_all();
        for (std::thread& thread : m_Threads)
            thread.join();
    }

    void BackgroundLoader::Add(AssetID id, Job job)
    {
        {
            const std::lock_guard lock(m_Mutex);
            const auto [entry, added] = m_Entries.try_emplace(id);
            if (!added)
                return;
            entry->second = std::make_shared<Entry>();
            entry->second->Work = std::move(job);
            m_Waiting.push_back(id);
        }
        m_Changed.notify_all();

        // At most half of the logical processors, so that the game keeps the rest.
        const size_t most = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 8u);
        if (m_Threads.size() < most)
        {
            try
            {
                m_Threads.emplace_back([this] { Work(); });
            }
            catch (const std::system_error&)
            {
                // The system has no more threads to give. Take does what nobody else has done.
            }
        }
    }

    void BackgroundLoader::Work()
    {
        std::unique_lock lock(m_Mutex);
        while (true)
        {
            m_Changed.wait(lock, [this] { return m_Stop || (!m_Waiting.empty() && m_FinishedBytes < MaxFinishedBytes); });
            if (m_Stop)
                return;

            const std::shared_ptr<Entry> entry = m_Entries.at(m_Waiting.front());
            m_Waiting.pop_front();
            entry->Progress = State::Running;
            lock.unlock();
            DecodedAsset result = Run(entry->Work);
            lock.lock();
            entry->Result = std::move(result);
            entry->Bytes = CountBytes(entry->Result);
            entry->Progress = State::Done;
            m_FinishedBytes += entry->Bytes;
            m_Changed.notify_all();
        }
    }

    // Needs the lock, and an entry that no thread is working on.
    void BackgroundLoader::Forget(AssetID id)
    {
        const auto it = m_Entries.find(id);
        if (it->second->Progress == State::Waiting)
            m_Waiting.erase(std::find(m_Waiting.begin(), m_Waiting.end(), id));
        m_FinishedBytes -= it->second->Bytes;
        m_Entries.erase(it);
        m_Changed.notify_all();
    }

    std::optional<DecodedAsset> BackgroundLoader::Take(AssetID id)
    {
        std::unique_lock lock(m_Mutex);
        const auto it = m_Entries.find(id);
        if (it == m_Entries.end())
            return std::nullopt;

        const std::shared_ptr<Entry> entry = it->second;
        if (entry->Progress == State::Waiting)
        {
            Forget(id);
            lock.unlock();
            return Run(entry->Work);
        }
        m_Changed.wait(lock, [&] { return entry->Progress == State::Done; });
        Forget(id);
        return std::move(entry->Result);
    }

    void BackgroundLoader::Remove(AssetID id)
    {
        std::unique_lock lock(m_Mutex);
        const auto it = m_Entries.find(id);
        if (it == m_Entries.end())
            return;
        const std::shared_ptr<Entry> entry = it->second;
        m_Changed.wait(lock, [&] { return entry->Progress != State::Running; });
        Forget(id);
    }

    void BackgroundLoader::Clear()
    {
        std::unique_lock lock(m_Mutex);
        m_Waiting.clear();
        m_Changed.wait(lock, [this] {
            return std::none_of(m_Entries.begin(), m_Entries.end(), [](const auto& entry) { return entry.second->Progress == State::Running; });
        });
        m_Entries.clear();
        m_FinishedBytes = 0;
    }

    std::optional<BackgroundLoader::Finished> BackgroundLoader::FindFinished()
    {
        const std::lock_guard lock(m_Mutex);
        for (const auto& [id, entry] : m_Entries)
            if (entry->Progress == State::Done)
                return Finished{ id, entry->Bytes };
        return std::nullopt;
    }

    size_t BackgroundLoader::GetCount()
    {
        const std::lock_guard lock(m_Mutex);
        return m_Entries.size();
    }

}
