#include "tools/ToolRegistry.h"

// 前向声明内置工具后端工厂函数（解耦头文件依赖）
std::unique_ptr<IToolBackend> CreateDsInfoToolBackend();
std::unique_ptr<IToolBackend> CreateDeviceInfoDumpToolBackend();

ToolRegistry& ToolRegistry::Get() {
    static ToolRegistry instance;
    return instance;
}

void ToolRegistry::RegisterBuiltInTools() {
    if (m_initialized) {
        return;
    }
    m_initialized = true;

    // 注册「DS 手柄信息数据」工具
    ToolDescriptor dsInfo;
    dsInfo.id = "ds-info";
    dsInfo.defaultTitle = L"DS Controller Info";
    dsInfo.defaultWidth = 680;
    dsInfo.defaultHeight = 760;
    dsInfo.minWidth = 520;
    dsInfo.minHeight = 520;
    dsInfo.singleton = true;
    dsInfo.allowedSubscriptions = kToolSubDeviceList;
    RegisterDescriptor(std::move(dsInfo));
    RegisterBackend(CreateDsInfoToolBackend());

    // 注册「摇杆内死区测量」纯前端诊断工具（按需订阅设备列表与实时摇杆输入流）
    ToolDescriptor stickDeadzone;
    stickDeadzone.id = "stick-deadzone";
    stickDeadzone.defaultTitle = L"Stick Deadzone Tester";
    stickDeadzone.defaultWidth = 960;
    stickDeadzone.defaultHeight = 640;
    stickDeadzone.minWidth = 760;
    stickDeadzone.minHeight = 560;
    stickDeadzone.singleton = true;
    stickDeadzone.allowedSubscriptions = kToolSubDeviceList | kToolSubGamepadStream;
    RegisterDescriptor(std::move(stickDeadzone));

    // 注册「通用手柄设备信息打印」工具（全栈协议/设备树/HID/USB 描述符诊断导出）
    ToolDescriptor deviceInfoDump;
    deviceInfoDump.id = "device-info-dump";
    deviceInfoDump.defaultTitle = L"Gamepad Device Info Dump";
    deviceInfoDump.defaultWidth = 1140;
    deviceInfoDump.defaultHeight = 780;
    deviceInfoDump.minWidth = 840;
    deviceInfoDump.minHeight = 580;
    deviceInfoDump.singleton = true;
    deviceInfoDump.allowedSubscriptions = kToolSubDeviceList;
    RegisterDescriptor(std::move(deviceInfoDump));
    RegisterBackend(CreateDeviceInfoDumpToolBackend());
}

void ToolRegistry::RegisterDescriptor(ToolDescriptor descriptor) {
    if (descriptor.id.empty()) {
        return;
    }
    m_descriptors[descriptor.id] = std::move(descriptor);
}

void ToolRegistry::RegisterBackend(std::unique_ptr<IToolBackend> backend) {
    if (!backend || !backend->GetToolId()) {
        return;
    }
    m_backends[backend->GetToolId()] = std::move(backend);
}

const ToolDescriptor* ToolRegistry::FindDescriptor(const std::string& toolId) const {
    auto it = m_descriptors.find(toolId);
    return it != m_descriptors.end() ? &it->second : nullptr;
}

IToolBackend* ToolRegistry::FindBackend(const std::string& toolId) const {
    auto it = m_backends.find(toolId);
    return it != m_backends.end() ? it->second.get() : nullptr;
}

std::vector<std::string> ToolRegistry::GetRegisteredToolIds() const {
    std::vector<std::string> ids;
    ids.reserve(m_descriptors.size());
    for (const auto& kv : m_descriptors) {
        ids.push_back(kv.first);
    }
    return ids;
}
