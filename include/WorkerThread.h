#pragma once
#define NOMINMAX
#include <Windows.h>
#include <thread>
#include <atomic>
#include <functional>

// 可复用的后台工作线程，以固定间隔执行回调；通过事件对象实现快速唤醒与退出。
class WorkerThread {
public:
    WorkerThread(std::function<void()> callback, DWORD intervalMs,
                 const char* name = "WorkerThread");
    ~WorkerThread();

    void Start();
    void Stop();
    bool IsRunning() const { return m_running.load(std::memory_order_relaxed); }

    // 运行时动态修改执行间隔，下一个等待周期生效
    void SetInterval(DWORD ms) { m_intervalMs.store(ms, std::memory_order_relaxed); }
    DWORD GetInterval() const { return m_intervalMs.load(std::memory_order_relaxed); }

    WorkerThread(const WorkerThread&) = delete;
    WorkerThread& operator=(const WorkerThread&) = delete;
    WorkerThread(WorkerThread&&) = delete;
    WorkerThread& operator=(WorkerThread&&) = delete;

private:
    void ThreadFunc();

    std::function<void()> m_callback;
    std::atomic<DWORD>    m_intervalMs;
    std::atomic<bool>     m_running { false };
    HANDLE                m_wakeEvent = nullptr;
    std::thread           m_thread;
    const char*           m_name;
};
