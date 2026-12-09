#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <array>
#include <cstddef>
#include <cstdint>

#include "rapidjson/document.h"

// ═══════════════════════════════════════════════════════════════
// TriggerSampleRing — 逐报文扳机采样环形缓冲
// ═══════════════════════════════════════════════════════════════
// 目的：前端"扳机 256 分度检测"必须按物理报文累加，而 `gamepad_data` 每个推送
// 周期只携带最新值。各数据源在采集时把每次观测到的扳机值压入本环形缓冲，推送时
// 一次性取走并按数组下发，前端逐元素记录。
//
// 约束（采集热路径）：
// - 固定容量 std::array + 读写游标，Push 不分配内存、不加锁；
// - 由调用方已有的互斥量保护（各数据源本来就在自己的锁内采集）；
// - 环形满时覆盖最旧的样本，保证采集线程永不阻塞；被覆盖的数量通过 dropped 上报。

class TriggerSampleRing {
public:
    /** 单通道可缓存的最大报文数：8000Hz 下约 256ms，远大于最长推送间隔 (8ms / 64 个样本) */
    static constexpr size_t kCapacity = 2048;

    void Push(uint8_t value) noexcept {
        if (m_count == kCapacity) {
            // 环形已满：丢弃最旧样本，为最新样本让位
            m_head = (m_head + 1) % kCapacity;
            m_dropped += 1;
            --m_count;
        }
        m_samples[m_tail] = value;
        m_tail = (m_tail + 1) % kCapacity;
        ++m_count;
    }

    size_t Size() const noexcept { return m_count; }
    uint32_t Dropped() const noexcept { return m_dropped; }

    void Clear() noexcept {
        m_head = 0;
        m_tail = 0;
        m_count = 0;
        m_dropped = 0;
    }

    /** 取走全部样本（按时间顺序，最旧的在前）并清空；超出 outCapacity 时只保留最新的 outCapacity 个 */
    size_t DrainTo(uint8_t* out, size_t outCapacity) noexcept {
        const size_t take = (m_count < outCapacity) ? m_count : outCapacity;
        const size_t skip = m_count - take;
        for (size_t i = 0; i < take; ++i) {
            out[i] = m_samples[(m_head + skip + i) % kCapacity];
        }
        Clear();
        return take;
    }

private:
    std::array<uint8_t, kCapacity> m_samples{};
    size_t m_head = 0;
    size_t m_tail = 0;
    size_t m_count = 0;
    uint32_t m_dropped = 0;
};

/** 一次取走的样本集合，供各数据源在锁内填充、锁外序列化 */
struct TriggerSampleBatch {
    std::array<uint8_t, TriggerSampleRing::kCapacity> values{};
    size_t count = 0;
    uint32_t dropped = 0;

    bool Empty() const noexcept { return count == 0; }
};

/** 取走环形缓冲内的全部样本（不阻塞、不分配） */
inline TriggerSampleBatch ExtractTriggerBatch(TriggerSampleRing& ring) noexcept {
    TriggerSampleBatch batch;
    batch.dropped = ring.Dropped();
    batch.count = ring.DrainTo(batch.values.data(), batch.values.size());
    return batch;
}

/** 把批次写成 JSON 数组；无样本时写入空数组（前端据此区分"无新样本"与"数据源不支持"） */
inline void AddTriggerBatchMember(rapidjson::Value& object,
                                  const char* name,
                                  const TriggerSampleBatch& batch,
                                  rapidjson::Document::AllocatorType& allocator) {
    rapidjson::Value array(rapidjson::kArrayType);
    array.Reserve(static_cast<rapidjson::SizeType>(batch.count), allocator);
    for (size_t i = 0; i < batch.count; ++i) {
        array.PushBack(static_cast<int>(batch.values[i]), allocator);
    }
    object.AddMember(rapidjson::StringRef(name), array, allocator);
}

/**
 * 上报因积压被覆盖的样本数。只在真的发生丢弃时写入，避免给每个推送包增加噪声字段。
 */
inline void AddTriggerBatchDroppedMember(rapidjson::Value& object,
                                         uint32_t dropped,
                                         rapidjson::Document::AllocatorType& allocator) {
    if (dropped == 0) return;
    object.AddMember(rapidjson::StringRef("triggerBatchDropped"), dropped, allocator);
}
