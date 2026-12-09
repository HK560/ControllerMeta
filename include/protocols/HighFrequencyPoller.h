#pragma once
#include <Windows.h>
#include <thread>
#include <atomic>
#include <functional>
#include <mutex>
#include <intrin.h>  // For _mm_pause()

// ═══════════════════════════════════════════════════════════════
// 通用高频轮询线程基类
//
// 设计目标：
// - 支持 0.1ms (10000Hz) 级别的轮询间隔
// - 解耦的架构，便于 GameInput、SteamInput 等不同数据源复用
// - 线程安全的启动/停止机制
// ═══════════════════════════════════════════════════════════════

class HighFrequencyPoller {
public:
    HighFrequencyPoller() = default;
    virtual ~HighFrequencyPoller() {
        Stop();
    }

    // 禁止拷贝和移动
    HighFrequencyPoller(const HighFrequencyPoller&) = delete;
    HighFrequencyPoller& operator=(const HighFrequencyPoller&) = delete;

    // 启动轮询线程
    // intervalUs: 轮询间隔（微秒），默认 100us = 0.1ms = 10000Hz
    void Start(uint32_t intervalUs = 100) {
        if (m_running.load()) return;

        m_intervalUs = intervalUs;
        m_running.store(true);
        m_thread = std::thread(&HighFrequencyPoller::ThreadProc, this);
    }

    // 停止轮询线程
    void Stop() {
        if (!m_running.load()) return;

        m_running.store(false);
        if (m_thread.joinable()) {
            m_thread.join();
        }
    }

    // 检查线程是否正在运行
    bool IsRunning() const {
        return m_running.load();
    }

    // 设置轮询间隔（微秒）
    void SetInterval(uint32_t intervalUs) {
        m_intervalUs = intervalUs;
    }

    // 获取当前轮询间隔（微秒）
    uint32_t GetInterval() const {
        return m_intervalUs;
    }

protected:
    // 子类实现：每次轮询时调用
    // 返回 true 表示成功获取到数据，false 表示无数据或失败
    virtual bool Poll() = 0;

    // 子类实现：线程启动时的初始化（可选）
    virtual void OnThreadStart() {}

    // 子类实现：线程停止前的清理（可选）
    virtual void OnThreadStop() {}

private:
    void ThreadProc() {
        // 设置线程优先级为最高（类似 Direct HID）
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

        // 启用高精度定时器
        timeBeginPeriod(1);

        OnThreadStart();

        LARGE_INTEGER freq, lastPoll;
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&lastPoll);

        while (m_running.load()) {
            // 执行轮询
            Poll();

            // 精确延时控制
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);

            uint64_t elapsedUs = (now.QuadPart - lastPoll.QuadPart) * 1000000 / freq.QuadPart;
            if (elapsedUs < m_intervalUs) {
                uint64_t sleepUs = m_intervalUs - elapsedUs;

                // 对于小于 1ms 的延时，使用自旋等待以获得更高精度
                if (sleepUs < 1000) {
                    while (true) {
                        QueryPerformanceCounter(&now);
                        uint64_t elapsed = (now.QuadPart - lastPoll.QuadPart) * 1000000 / freq.QuadPart;
                        if (elapsed >= m_intervalUs) break;
                        _mm_pause(); // CPU hint for spin-wait
                    }
                } else {
                    // 大于 1ms 的延时使用 Sleep
                    Sleep((DWORD)(sleepUs / 1000));
                }
            }

            QueryPerformanceCounter(&lastPoll);
        }

        OnThreadStop();

        timeEndPeriod(1);
    }

    std::thread m_thread;
    std::atomic<bool> m_running{ false };
    std::atomic<uint32_t> m_intervalUs{ 100 }; // 默认 0.1ms
};
