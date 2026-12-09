# Toast Notification System

后端通过 WebView2 IPC 向前端发送轻量通知。Toast 只用于短暂、非阻塞反馈；需要用户确认或持久展示的信息应使用对话框或页面状态。

## 数据流

```text
AppHost::ShowToast()
  -> {"type":"toast_notification",...}
  -> WebView2 PostJson()
  -> useIPC.ts
  -> ToastNotification.vue
```

## 后端契约

```cpp
void AppHost::ShowToast(
    const std::string& message,
    const std::string& level = "info",
    int durationMs = 2500);
```

| 参数 | 说明 |
| :--- | :--- |
| `message` | 推荐使用 `toast.*` i18n key |
| `level` | `success` / `error` / `warn` / `info` |
| `durationMs` | 显示时长，默认 2500ms |

`ShowToast()` 在前端尚未就绪时直接返回，不排队补发。

## 前端行为

- `useIPC.ts` 对以 `toast.` 开头的消息调用 `vue-i18n` 翻译。
- 用户可见消息必须在 `zh`、`en`、`ja` locale 中同时提供翻译；不要在业务代码中直接传英文或中文 UI 文案。
- `ToastNotification.vue` 在窗口底部居中显示，多个 Toast 可同时存在，各自到时后移除。
- 当前没有去重、数量上限或调用频率限制。调用方必须自行节流，避免热路径或高频事件刷屏。

## 当前消息键

- `toast.bluetooth_fallback`
- `toast.steaminput_action_unavailable`
- `toast.background_image_too_large`

新增消息时同时更新三份 locale、调用点与本清单。

## 相关文件

- `include/AppHost.h`
- `src/AppHost.cpp`
- `frontend/src/composables/useIPC.ts`
- `frontend/src/components/ToastNotification.vue`
- `frontend/src/types/ipc.ts`
- `frontend/src/i18n/locales/{zh,en,ja}.json`
