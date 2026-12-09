# 手柄回报率 (Polling Rate) 技术深度解析

本文档旨在为硬核玩家和开发者详细阐述 ControllerMeta 如何采集、过滤并计算手柄的回报率、延迟以及抖动指标。

---

## 🔬 核心指标定义

在本项目中，我们定义了以下三个关键性能指标：

1.  **回报率 (Polling Rate, Hz)**: 设备每秒向计算机发送报告的频率。使用**中位数**计算（`1000 / 中位数延迟`），与延迟指标保持一致，避免异常值导致的波动。
2.  **平均延迟 (Average Latency, ms)**: 连续两次报告之间的典型时间间隔。使用**中位数**计算，更能反映用户实际感知的延迟，不受异常值影响。
3.  **抖动 (Jitter, ms)**: 报告间隔时间的**标准差 (Standard Deviation)**，反映了连接的稳定性。抖动越小，手感越丝滑。基于平均值计算，能准确反映波动程度。

---

## 🛰️ 高精度数据打点

为了测量微秒级（µs）的细微差别，系统摒弃了普通的系统时钟，采用了 Windows 提供的高精度性能计数器 **QPC (QueryPerformanceCounter)**。

### 1. 时间戳打点 (Profiling)

每当一条 HID 报告到达驱动层或应用层时，系统会立即调用 `GetTimestampUs()`。

- **精度控制**: 采用 64 位整数运算，避免浮点数在长时间运行下的精度丢失。
- **计算逻辑**: `Timestamp = (QPC_Ticks * 1,000,000) / QPC_Frequency`。
- **溢出保护**: 经过计算，在 10MHz 的 QPC 频率下，该计数器可连续运行约 29 年而不会溢出。

---

## 🏗️ 采集算法逻辑

系统采用了**滑动窗口平均值 (Sliding Window Average)** 算法，并针对高性能手柄进行了特殊优化。

### 1. 采样窗口 (Windowing)

- **默认窗口**: 300 个样本。
- **可动态调节**: 用户可在前端调整采样窗口大小（50 - 2000 个样本）。较大的窗口数值更稳定，较小的窗口反映更灵敏。

### 2. 更新频率策略 (Update Strategy)

对于 1000Hz 甚至 8000Hz 的设备，如果逐包更新 UI 会造成巨大的计算浪费。

- **分批处理**: 系统每接收到 **16 个** 报告，才会重新计算一次窗口统计值。
- **性能平衡**: 在 8000Hz 下，每 2ms 更新一次；在 1000Hz 下，每 16ms 更新一次。这保证了 UI 的极高响应性，同时 CPU 占用率极低。

### 3. 噪声过滤 (Filtering)

在计算时，系统会自动剔除异常包，避免统计数据被干扰：

- **下限**: 忽略间隔 < 50µs 的包（通常是 OS 批量交付产生的伪信号）。
- **上限**: 忽略间隔 > 100ms 的包（通常是设备进入深度休眠或连接中断）。

### 4. 统计方法选择 (Statistical Methods)

为了获得更准确和稳定的测量结果，系统对不同指标采用不同的统计方法：

- **延迟（Latency）**: 使用**中位数（Median）**计算。中位数不受异常值影响，更能反映用户实际感知的典型延迟。
  - 对于批量投递的高频设备（4kHz/8kHz），Windows 可能在短时间内连续投递多个报告，导致部分间隔接近 0，部分间隔较大。
  - 使用平均值会被这些极端值拉偏，而中位数能准确反映"大多数报告"的间隔时间。
  - **这也是为什么不同采样窗口会导致延迟差别很大的根本原因**：窗口越小，异常值的影响越大；使用中位数后，窗口大小的影响会显著减小。
- **回报率（Polling Rate）**: 使用**中位数**计算（`1000 / 中位数延迟`）。与延迟指标保持一致，避免异常值导致的波动。这样可以确保延迟和回报率的数值始终对应（例如 0.25ms ↔ 4000Hz）。
- **抖动（Jitter）**: 使用**标准差（Standard Deviation）**计算，基于平均值。这能准确反映报告间隔的波动程度。

---

### 4. 统一统计中心 (Centralized Stats)

为了确保不同数据源（HID、GameInput、SteamInput）的测量标准完全一致，系统将所有统计算法抽象到了 **`PollingStatsTracker`** 类中。

- **多态复用**: 无论底层是 8000Hz 的原生 HID 还是 60Hz 的 Steam Action 轮询，都经过同一个 `RecordTimestamp(uint64_t us)` 入口。
- **一致性基准**: 保证了用户在切换数据源模式时，数值的跳变仅源于 API 本身的表现差异，而非算法实现的不同。

---

## 💻 算法伪代码 (PollingStatsTracker)

以下代码展示了统计算法的核心逻辑，该逻辑被所有 `DataProvider` 共享：

```cpp
// PollingStatsTracker.cpp - 核心计算逻辑
void PollingStatsTracker::RecordTimestamp(uint64_t ts) {
    m_timestamps.push_back(ts);
    
    // 自动维护滑动窗口大小
    while (m_timestamps.size() > m_windowSize) {
        m_timestamps.pop_front();
    }

    // 每积累 16 个新样本，重新计算缓存值
    if (++m_sampleCounter >= 16) {
        CalculateStats();
        m_sampleCounter = 0;
    }
}

void PollingStatsTracker::CalculateStats() {
    if (m_timestamps.size() < 2) return;

    std::vector<double> intervals;
    for (size_t i = 1; i < m_timestamps.size(); ++i) {
        double diff = (m_timestamps[i] - m_timestamps[i-1]) / 1000.0; // 转换为 ms
        // 50us ~ 100ms 噪声过滤
        if (diff > 0.05 && diff < 100.0) {
            intervals.push_back(diff);
        }
    }

    if (intervals.empty()) return;

    // 1. 延迟 (Latency) - 中位数取值
    std::sort(intervals.begin(), intervals.end());
    m_cachedLatency = intervals[intervals.size() / 2];

    // 2. 回报率 (Polling Rate) - 基于中位数
    m_cachedRate = 1000.0 / m_cachedLatency;

    // 3. 抖动 (Jitter) - 标准差
    double sum = 0, sq_sum = 0;
    for (double v : intervals) {
        sum += v;
        sq_sum += v * v;
    }
    double mean = sum / intervals.size();
    m_cachedJitter = std::sqrt(std::max(0.0, sq_sum / intervals.size() - mean * mean));
}
```

---

## 🛠️ 特殊适配与优化

### 1. 8000Hz 设备挑战

在 8000Hz 下，包间隔仅为 125µs。Windows 消息队列（WM_INPUT）往往无法按时处理如此密集的信号。

- **方案**: ControllerMeta 提供了 **Direct HID** 模式，直接在独立的高优先级线程中使用 `ReadFile` 阻塞式读取，跳过消息循环，确保打点时间戳的抖动降至最低。

### 2. 混合协议匹配 (Container ID)

由于 Xbox 手柄在 Windows 下会同时暴露 XInput（兼容性好）和 HID（频率高）两个接口。

- **逻辑**: 系统利用 **Container ID (容器 GUID)** 将这两个接口锁定。
- **效果**: 用户看到的“Xbox Controller”实际上是从 HID 接口获取频率，从 XInput 接口获取震动和高精度扳机数据的“合体”设备。

### 3. Switch Pro 控制器

Switch Pro 在 USB 连接下默认仅以极低的频率运行（约 100Hz 且数据简化）。

- **优化**: 系统在识别到 Switch Pro 后，会主动发送 **USB Handshake (握手)** 序列和特定的子命令，强制其进入 0x30 完整报告模式，从而解锁 12-bit 精度摇杆和 6 轴数据。
- **高回报率第三方适配**: 单包报告包含 3 个 IMU 采样。系统采用自适应包间隔时间戳算法（基于实际包间隔 `dt` 动态均匀分配 3 个采样的微秒时间戳），避免高回报率（500Hz/1000Hz）第三方手柄包内时间戳倒退，并在前端精准呈现高频陀螺仪回报率。

---

> [!TIP]
> 想要获得最精确的测试结果，建议在设置中开启 **Direct HID 采集模式**，并将采样窗口设置为 **500** 以上，并在测试时保持操作窗口的前台状态（部分驱动对后台进程有限速）。
