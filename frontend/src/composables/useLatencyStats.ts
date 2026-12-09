import { ref, watch, computed, type Ref } from 'vue'

export interface PercentileData {
  p50: number
  p90: number
  p95: number
  p99: number
  p999: number
  max: number
  min: number
}

export interface OsStutterData {
  stutterRatio: number
  stutterCount: number
  totalWindows: number
}

// 提取的纯粹计算引擎，完全利用浏览器 JS 性能优势 (V8) 规避 C++ 强锁问题。
export function useLatencyStats(
  ringBufferRef: Ref<any>, 
  tickRef: Ref<number>, 
  algorithmRef: Ref<'legacy' | 'decent'>,
  timeWindowMs: Ref<number>
) {

  // 当前分析出的百分位数据
  const percentiles = ref<PercentileData>({
    p50: 0, p90: 0, p95: 0, p99: 0, p999: 0, max: 0, min: 0
  })

  // 系统噪声干扰 (OS Stutter) 数据
  const osStutter = ref<OsStutterData>({
    stutterRatio: 0, stutterCount: 0, totalWindows: 0
  })
  
  // Decent - MAD 估值
  const currentMad = ref<number>(0)
  const isComputing = ref(false)

  // 内部辅助函数：计算数组的 Median
  function calculateMedian(sortedArr: Float32Array | number[]): number {
    const n = sortedArr.length
    if (n === 0) return 0
    const half = Math.floor(n / 2)
    if (n % 2 !== 0) return sortedArr[half]
    return (sortedArr[half - 1] + sortedArr[half]) / 2.0
  }

  // 计算所有的统计学特型
  function computeStats() {
    const buf = ringBufferRef.value
    if (!buf || buf.count === 0) return

    isComputing.value = true

    // 1. 获取可视时间窗口内的有效数据
    const now = performance.now()
    const limitOffset = timeWindowMs.value
    let validCount = 0
    let startIndex = 0

    // C++ 传来的环形缓冲区由于 JS 层的渲染压力，可能非常庞大（最高达 130000 样本）。
    // 在这里由于我们需要排序（O(nlogn)），仅截取用户当前视图（例如最近 5000ms）的数据片段即可满足交互需要。
    // 但是对于极为轻度的 1000Hz 而言，5000ms 就是 5000 个采样空间。
    
    // 我们从最新的样本往回找，凑够指定时间内的样本，或者最多选取 10000 个以防止界面卡死。
    const MAX_SAMPLES_FOR_UI = 10000
    const extractCount = Math.min(buf.count, MAX_SAMPLES_FOR_UI)
    const samples = new Float32Array(extractCount)

    let actualCount = 0
    const tailTs = buf.t[(buf.head + buf.count - 1) % buf.capacity]

    for (let i = 0; i < extractCount; i++) {
        const historicalIndex = buf.count - 1 - i
        const idx = (buf.head + historicalIndex) % buf.capacity
        const timestamp = buf.t[idx]
        
        // 我们用相对时间比较，只要在这 5 秒 (5000_000 microseconds) 框框内的都被接纳
        if (tailTs - timestamp > limitOffset * 1000 && actualCount > 100) {
            break // 截断：太老的数据不放入百分位池
        }
        
        samples[actualCount++] = buf.v[idx]
    }

    if (actualCount < 5) {
        isComputing.value = false
        return
    }

    // 将裁剪后的 Float32Array 的底层 ArrayBuffer 分离用于原地排序，加速性能
    const activeSamples = samples.subarray(0, actualCount)
    activeSamples.sort() // TypedArray 的 sort 是高性能就地排序

    // 2. 赋予百分位数
    percentiles.value.min = activeSamples[0]
    percentiles.value.max = activeSamples[actualCount - 1]
    
    percentiles.value.p50 = activeSamples[Math.floor(actualCount * 0.50)]
    percentiles.value.p90 = activeSamples[Math.floor(actualCount * 0.90)]
    percentiles.value.p95 = activeSamples[Math.floor(actualCount * 0.95)]
    percentiles.value.p99 = activeSamples[Math.floor(actualCount * 0.99)]
    percentiles.value.p999 = activeSamples[Math.floor(actualCount * 0.999)]

    // 3. 只有在 Decent 模式下，去计算 OS Stutter 与复杂的 MAD 抖动。Legacy 模式下可以跳过算力节省电量。
    if (algorithmRef.value === 'decent') {
        const median = percentiles.value.p50
        
        // 计算全局 MAD
        const deviations = new Float32Array(actualCount)
        for (let i = 0; i < actualCount; i++) {
            deviations[i] = Math.abs(activeSamples[i] - median)
        }
        deviations.sort()
        const mad = calculateMedian(deviations) * 1.4826 
        currentMad.value = mad

        // 滑动窗口：检测局部异常 (OS Stutter)
        // 按当前中位间隔自适应下限，避免不同回报率共用固定阈值
        const adaptiveAbsoluteFloor = Math.min(0.2, Math.max(0.02, median * 0.08))
        const stutterThreshold = Math.max(mad * 2.0, adaptiveAbsoluteFloor)

        // 使用一个基于当前回报率估算的窗口大小：对于 1000Hz (1ms)，我们尝试每 16 个周期算作一个窗
        const windowSize = Math.max(16, Math.floor(actualCount / 50)) 
        let stutterWindows = 0
        let totalWindows = 0

        // 回到**原始无序的时间序数组上滑动**（这里不能用排好序的 activeSamples！）
        const timeSeqSamples = new Float32Array(actualCount)
        for(let i=0; i<actualCount; i++) {
            const historicalIndex = buf.count - actualCount + i
            const idx = (buf.head + historicalIndex) % buf.capacity
            timeSeqSamples[i] = buf.v[idx]
        }

        for (let i = 0; i <= actualCount - windowSize; i += windowSize) {
            totalWindows++
            const windowData = timeSeqSamples.subarray(i, i + windowSize)
            // 就地复制出独立窗口排序（因为有 subarray 共享存储的问题，不能破坏原序列）
            const wCopy = new Float32Array(windowData)
            wCopy.sort()
            const wMedian = calculateMedian(wCopy)
            
            const wDevs = new Float32Array(windowSize)
            for(let j=0; j<windowSize; j++){
                wDevs[j] = Math.abs(wCopy[j] - wMedian)
            }
            wDevs.sort()
            const wMad = calculateMedian(wDevs) * 1.4826

            // 局部 MAD 显著高于全局 MAD 且超过自适应下限
            if (wMad > stutterThreshold) {
                stutterWindows++
            }
        }

        osStutter.value.totalWindows = totalWindows
        osStutter.value.stutterCount = stutterWindows
        osStutter.value.stutterRatio = totalWindows > 0 ? (stutterWindows / totalWindows) : 0
    }

    isComputing.value = false
  }

  // 节流器，不要每 1 帧都去高强度排序，尤其是不必要时
  // 最佳情况：每 250ms 计算一次百分位即可满足人眼。
  let throttleTimer: any = null
  
  watch([tickRef, algorithmRef, timeWindowMs], () => {
    if (throttleTimer) return
    throttleTimer = setTimeout(() => {
        if (!isComputing.value) {
            computeStats()
        }
        throttleTimer = null
    }, 250) // 视觉级节流，250ms 更新一次深度的分析仪表板
  })

  return {
    percentiles,  // P50, P90 等高阶分布数据
    osStutter,    // 操作系统占用引发的脏掉线/卡顿窗口总数和比例
    currentMad,   // 当前前端计算出的一致性 MAD 抖动值
  }
}
