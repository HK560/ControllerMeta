#pragma once
#include <cmath>

// Madgwick AHRS 滤波器 (IMU 模式，无磁力计)
// 从陀螺仪角速度和加速度计数据融合计算姿态四元数
// 参考: S. Madgwick, "An efficient orientation filter for inertial and
//        inertial/magnetic sensor arrays", 2010
class MadgwickAHRS {
public:
    // beta: 滤波器增益，越大收敛越快但噪声越大，典型值 0.033~0.15
    // 降低默认值以减少陀螺仪噪声导致的漂移
    explicit MadgwickAHRS(float beta = 0.041f)
        : m_beta(beta) { Reset(); }

    // 完整重置：姿态、时间戳、零偏和手动校准状态全部回到默认值
    void Reset() {
        ResetOrientation();
        m_gyroBiasX = 0.0f;
        m_gyroBiasY = 0.0f;
        m_gyroBiasZ = 0.0f;
        m_biasCalibrationSamples = 0;
        m_manualCalibrationActive = false;
        m_manualCalibrationSumX = 0.0f;
        m_manualCalibrationSumY = 0.0f;
        m_manualCalibrationSumZ = 0.0f;
        m_manualCalibrationCount = 0;
    }

    // 仅重置姿态积分，不清除已应用的陀螺仪零偏
    void ResetOrientation() {
        q0 = 1.0f; q1 = 0.0f; q2 = 0.0f; q3 = 0.0f;
        m_lastTimestamp = 0;
    }

    // 更新滤波器
    // gx/gy/gz: 角速度 (deg/s)，内部转 rad/s
    // ax/ay/az: 加速度 (G)，仅用方向，内部归一化
    // dt: 时间步长 (秒)
    void Update(float gx, float gy, float gz,
                float ax, float ay, float az, float dt) {
        if (dt <= 0.0f || dt > 1.0f) return; // 跳过无效时间步

        // 陀螺仪零偏校准（初始阶段）
        if (m_biasCalibrationSamples < k_biasCalibrationCount) {
            m_gyroBiasX += gx;
            m_gyroBiasY += gy;
            m_gyroBiasZ += gz;
            m_biasCalibrationSamples++;
            if (m_biasCalibrationSamples == k_biasCalibrationCount) {
                m_gyroBiasX /= k_biasCalibrationCount;
                m_gyroBiasY /= k_biasCalibrationCount;
                m_gyroBiasZ /= k_biasCalibrationCount;
            }
            return; // 校准期间不更新姿态
        }

        // 应用零偏补偿
        gx -= m_gyroBiasX;
        gy -= m_gyroBiasY;
        gz -= m_gyroBiasZ;

        // deg/s → rad/s
        constexpr float DEG2RAD = 3.14159265358979f / 180.0f;
        gx *= DEG2RAD;
        gy *= DEG2RAD;
        gz *= DEG2RAD;

        // 加速度计归一化（零向量则跳过校正，仅用陀螺仪积分）
        float norm = std::sqrt(ax * ax + ay * ay + az * az);
        if (norm > 0.001f) {
            float invNorm = 1.0f / norm;
            ax *= invNorm;
            ay *= invNorm;
            az *= invNorm;

            // 梯度下降校正步
            float _2q0 = 2.0f * q0, _2q1 = 2.0f * q1;
            float _2q2 = 2.0f * q2, _2q3 = 2.0f * q3;
            float _4q0 = 4.0f * q0, _4q1 = 4.0f * q1;
            float _4q2 = 4.0f * q2;
            float _8q1 = 8.0f * q1, _8q2 = 8.0f * q2;
            float q0q0 = q0 * q0, q1q1 = q1 * q1;
            float q2q2 = q2 * q2, q3q3 = q3 * q3;

            float s0 = _4q0 * q2q2 + _2q2 * ax + _4q0 * q1q1 - _2q1 * ay;
            float s1 = _4q1 * q3q3 - _2q3 * ax + 4.0f * q0q0 * q1 - _2q0 * ay - _4q1 + _8q1 * q1q1 + _8q1 * q2q2 + _4q1 * az;
            float s2 = 4.0f * q0q0 * q2 + _2q0 * ax + _4q2 * q3q3 - _2q3 * ay - _4q2 + _8q2 * q1q1 + _8q2 * q2q2 + _4q2 * az;
            float s3 = 4.0f * q1q1 * q3 - _2q1 * ax + 4.0f * q2q2 * q3 - _2q2 * ay;

            float sNorm = 1.0f / std::sqrt(s0 * s0 + s1 * s1 + s2 * s2 + s3 * s3);
            s0 *= sNorm; s1 *= sNorm; s2 *= sNorm; s3 *= sNorm;

            // 陀螺仪积分 + 梯度校正
            float qDot0 = 0.5f * (-q1 * gx - q2 * gy - q3 * gz) - m_beta * s0;
            float qDot1 = 0.5f * ( q0 * gx + q2 * gz - q3 * gy) - m_beta * s1;
            float qDot2 = 0.5f * ( q0 * gy - q1 * gz + q3 * gx) - m_beta * s2;
            float qDot3 = 0.5f * ( q0 * gz + q1 * gy - q2 * gx) - m_beta * s3;

            q0 += qDot0 * dt;
            q1 += qDot1 * dt;
            q2 += qDot2 * dt;
            q3 += qDot3 * dt;
        } else {
            // 无有效加速度计数据，纯陀螺仪积分
            float qDot0 = 0.5f * (-q1 * gx - q2 * gy - q3 * gz);
            float qDot1 = 0.5f * ( q0 * gx + q2 * gz - q3 * gy);
            float qDot2 = 0.5f * ( q0 * gy - q1 * gz + q3 * gx);
            float qDot3 = 0.5f * ( q0 * gz + q1 * gy - q2 * gx);

            q0 += qDot0 * dt;
            q1 += qDot1 * dt;
            q2 += qDot2 * dt;
            q3 += qDot3 * dt;
        }

        // 归一化四元数
        float qNorm = 1.0f / std::sqrt(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
        q0 *= qNorm; q1 *= qNorm; q2 *= qNorm; q3 *= qNorm;
    }

    // 使用时间戳自动计算 dt 的便捷接口
    // timestamp: 微秒时间戳
    void UpdateWithTimestamp(float gx, float gy, float gz,
                             float ax, float ay, float az,
                             uint64_t timestamp) {
        if (m_lastTimestamp > 0 && timestamp > m_lastTimestamp) {
            float dt = (timestamp - m_lastTimestamp) * 1e-6f;
            Update(gx, gy, gz, ax, ay, az, dt);
        }
        m_lastTimestamp = timestamp;
    }

    // 获取姿态四元数 (w, x, y, z)
    void GetQuaternion(float& w, float& x, float& y, float& z) const {
        w = q0; x = q1; y = q2; z = q3;
    }

    // ─── 手动校准接口 ───

    // 手动设置陀螺仪零偏（从配置文件加载或用户校准后设置）
    void SetGyroBias(float biasX, float biasY, float biasZ) {
        m_gyroBiasX = biasX;
        m_gyroBiasY = biasY;
        m_gyroBiasZ = biasZ;
        // 标记为已校准，跳过自动校准阶段
        m_biasCalibrationSamples = k_biasCalibrationCount;
    }

    // 获取当前陀螺仪零偏
    void GetGyroBias(float& biasX, float& biasY, float& biasZ) const {
        biasX = m_gyroBiasX;
        biasY = m_gyroBiasY;
        biasZ = m_gyroBiasZ;
    }

    // 开始手动校准。
    // 保留当前已应用的零偏，让预览在采样期间继续使用现有补偿；
    // 同时强制跳过自动首帧校准，避免手动校准与自动校准互相干扰。
    void StartManualCalibration() {
        m_manualCalibrationActive = true;
        m_manualCalibrationSumX = 0.0f;
        m_manualCalibrationSumY = 0.0f;
        m_manualCalibrationSumZ = 0.0f;
        m_manualCalibrationCount = 0;
        m_biasCalibrationSamples = k_biasCalibrationCount;
    }

    // 检查是否正在校准
    bool IsCalibrating() const {
        return m_manualCalibrationActive;
    }

    // 采集校准样本（在手动校准期间调用）
    void CollectCalibrationSample(float gx, float gy, float gz) {
        if (!m_manualCalibrationActive) return;
        m_manualCalibrationSumX += gx;
        m_manualCalibrationSumY += gy;
        m_manualCalibrationSumZ += gz;
        m_manualCalibrationCount++;
    }

    // 完成手动校准，计算并返回零偏值
    // 返回值：是否成功（至少采集了10个样本）
    bool FinishCalibration(float& outBiasX, float& outBiasY, float& outBiasZ) {
        if (!m_manualCalibrationActive || m_manualCalibrationCount < 10) {
            m_manualCalibrationActive = false;
            return false;
        }

        outBiasX = m_manualCalibrationSumX / m_manualCalibrationCount;
        outBiasY = m_manualCalibrationSumY / m_manualCalibrationCount;
        outBiasZ = m_manualCalibrationSumZ / m_manualCalibrationCount;

        // 应用新的零偏
        SetGyroBias(outBiasX, outBiasY, outBiasZ);
        m_manualCalibrationActive = false;
        return true;
    }

    // 取消手动校准
    void CancelManualCalibration() {
        m_manualCalibrationActive = false;
    }

private:
    float m_beta;
    float q0, q1, q2, q3;     // 姿态四元数
    uint64_t m_lastTimestamp;  // 上一次更新的时间戳 (微秒)

    // 陀螺仪零偏补偿
    float m_gyroBiasX = 0.0f;
    float m_gyroBiasY = 0.0f;
    float m_gyroBiasZ = 0.0f;
    int m_biasCalibrationSamples = 0;
    static constexpr int k_biasCalibrationCount = 100; // 初始100个样本用于零偏校准

    // 手动校准状态
    bool m_manualCalibrationActive = false;
    float m_manualCalibrationSumX = 0.0f;
    float m_manualCalibrationSumY = 0.0f;
    float m_manualCalibrationSumZ = 0.0f;
    int m_manualCalibrationCount = 0;
};
