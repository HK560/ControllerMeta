#pragma once

#include "rapidjson/document.h"

struct GameInputServiceHealth {
    unsigned state = 0;
    unsigned queryError = 0;
    bool recoveryAllowed = true;
};

// 查询当前实际加载运行库的服务；挂起期间暂停重建，不操作服务。
GameInputServiceHealth QueryGameInputServiceHealth();

// 由服务状态与查询错误码推导恢复结论（纯函数，便于脱离本机服务状态验证判定规则）：
// 过渡态暂停重建；查询失败说明状态未知，此时不阻断恢复，错误码留给报告。
GameInputServiceHealth EvaluateServiceHealth(unsigned currentState, unsigned queryError);

// 仅供手动报告或低频故障诊断调用；不修改服务、驱动或设备状态。
rapidjson::Value CollectInputEnvironment(rapidjson::Document::AllocatorType& allocator);
