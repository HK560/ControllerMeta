#include "WorkerThread.h"
#include "Logger.h"
#include <string>

WorkerThread::WorkerThread(std::function<void()> callback, DWORD intervalMs,
                           const char* name)
    : m_callback(std::move(callback))
    , m_intervalMs(intervalMs)
    , m_name(name)
{
    // 自动重置事件：每次 WaitForSingleObject 唤醒后自动复位
    m_wakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

WorkerThread::~WorkerThread() {
    Stop();
    if (m_wakeEvent) {
        CloseHandle(m_wakeEvent);
        m_wakeEvent = nullptr;
    }
}

void WorkerThread::Start() {
    if (m_running.exchange(true)) return;

    m_thread = std::thread(&WorkerThread::ThreadFunc, this);

    LogToFrontend(std::string("[WorkerThread] Started: ") + m_name, "debug");
}

void WorkerThread::Stop() {
    if (!m_running.exchange(false)) return;

    // 立即触发事件以唤醒正在 WaitForSingleObject 等待的线程
    if (m_wakeEvent) {
        SetEvent(m_wakeEvent);
    }

    if (m_thread.joinable()) {
        m_thread.join();
    }

    LogToFrontend(std::string("[WorkerThread] Stopped: ") + m_name, "debug");
}

void WorkerThread::ThreadFunc() {
    while (m_running.load(std::memory_order_relaxed)) {
        if (!m_running.load(std::memory_order_relaxed)) {
            break;
        }

        if (m_callback) {
            m_callback();
        }

        if (!m_running.load(std::memory_order_relaxed)) {
            break;
        }

        // 等待指定间隔，或在 Stop() 触发事件时立即退出
        DWORD interval = m_intervalMs.load(std::memory_order_relaxed);
        DWORD result = WaitForSingleObject(m_wakeEvent, interval);

        if (result == WAIT_OBJECT_0 && !m_running.load(std::memory_order_relaxed)) {
            break;
        }
    }
}
