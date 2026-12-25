#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace Pillar {

	// Does one piece of work at a time on a thread of its own, while its owner does something else.
	class BackgroundThread
	{
	public:
		BackgroundThread() = default;
		BackgroundThread(const BackgroundThread&) = delete;
		BackgroundThread& operator=(const BackgroundThread&) = delete;

		// Finishes the work first.
		~BackgroundThread()
		{
			if (!m_Thread.joinable())
				return;
			{
				const std::lock_guard lock(m_Mutex);
				m_IsLeaving = true;
			}
			m_Changed.notify_all();
			m_Thread.join();
		}

		// The work before this has to be waited for. The thread is made the first time.
		void Start(std::function<void()> work)
		{
			{
				const std::lock_guard lock(m_Mutex);
				m_Work = std::move(work);
			}
			if (m_Thread.joinable())
				m_Changed.notify_all();
			else
				m_Thread = std::thread([this] { Run(); });
		}

		void Wait()
		{
			std::unique_lock lock(m_Mutex);
			m_Changed.wait(lock, [this] { return !m_Work; });
		}

	private:
		void Run()
		{
			std::unique_lock lock(m_Mutex);
			while (true)
			{
				m_Changed.wait(lock, [this] { return m_Work || m_IsLeaving; });
				if (!m_Work)
					return;
				lock.unlock();
				m_Work();
				lock.lock();
				m_Work = nullptr;
				m_Changed.notify_all();
			}
		}

		std::mutex m_Mutex;
		std::condition_variable m_Changed;
		std::function<void()> m_Work; // Empty: nothing to do.
		bool m_IsLeaving = false;
		std::thread m_Thread;
	};

} // namespace Pillar
