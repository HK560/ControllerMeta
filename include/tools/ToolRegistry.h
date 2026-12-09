#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "tools/IToolBackend.h"
#include "tools/ToolDescriptor.h"

// 后端小工具白名单与处理器注册表
class ToolRegistry {
public:
    static ToolRegistry& Get();

    // 初始化并注册全部内置工具（幂等，多次调用仅执行一次）
    void RegisterBuiltInTools();

    void RegisterDescriptor(ToolDescriptor descriptor);
    void RegisterBackend(std::unique_ptr<IToolBackend> backend);

    const ToolDescriptor* FindDescriptor(const std::string& toolId) const;
    IToolBackend* FindBackend(const std::string& toolId) const;
    std::vector<std::string> GetRegisteredToolIds() const;

private:
    ToolRegistry() = default;

    bool m_initialized = false;
    std::unordered_map<std::string, ToolDescriptor> m_descriptors;
    std::unordered_map<std::string, std::unique_ptr<IToolBackend>> m_backends;
};
