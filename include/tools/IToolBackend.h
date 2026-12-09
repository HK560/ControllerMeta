#pragma once
#include <functional>
#include <string>
#include "rapidjson/document.h"

// 单个 tool_request 的执行上下文
struct ToolRequestContext {
    std::string windowId;
    std::string toolId;
    std::string requestId;
    std::string action;

    // 线程安全回包函数：内部自动切换回 UI 线程再向对应 ToolWindow 投递 tool_response
    // dataJson 必须是合法的 JSON 值文本（空串时默认 "{}"）
    std::function<void(bool ok, const std::string& dataJson, const std::string& error)> reply;
};

// 需要原生硬件/系统能力的工具后端处理器抽象接口
class IToolBackend {
public:
    virtual ~IToolBackend() = default;

    // 返回该处理器绑定的 toolId（必须与 ToolDescriptor::id 一致）
    virtual const char* GetToolId() const = 0;

    // 处理来自对应工具窗口的 tool_request；耗时 IO 必须派发至工作线程并调用 ctx.reply
    virtual void HandleRequest(const ToolRequestContext& ctx, const rapidjson::Value& payload) = 0;

    // 生命周期钩子（按需重写）
    virtual void OnWindowOpened(const std::string& windowId) { (void)windowId; }
    virtual void OnWindowClosed(const std::string& windowId) { (void)windowId; }
    virtual void OnDeviceListChanged() {}
};
