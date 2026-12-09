# 安全边界与信任模型

> 本文记录 ControllerMeta 主程序的信任边界、已实施的控制措施与仍然接受的残余风险。
> 修改 WebView 宿主、Overlay 服务、更新安装器或数据清理逻辑时，必须同步检查本文。

---

## 1. 信任边界总览

| 边界 | 输入来源 | 默认信任级别 | 主要控制 |
| :--- | :--- | :--- | :--- |
| 主界面 WebView2 | 打包前端 / Vite 开发服务器 | 受信任（仅限定 origin） | 消息来源校验、导航白名单、禁止新窗口、关闭 DevTools（Release） |
| 桌面 Overlay WebView2 | 本机 `OverlayServer` 的 Overlay 页面 | 只读 | 导航限制到 Overlay origin；IPC 以 `Surface::DesktopOverlay` 路由并全部拒绝 |
| Overlay HTTP/SSE | 本机浏览器 / OBS Browser Source | 不可信 | 仅监听 `127.0.0.1`、CORS 仅回显本机 origin、连接数与超时上限 |
| 更新安装器 | 命令行参数 | 不可信 | 摘要/大小/路径形态校验、安装前后复核、备份回滚 |
| AppData 清理助手 | 命令行参数 | 不可信 | 允许根目录、实例路径形态与 `.cm-instance` 所有权标记 |
| 远程内容 | GitHub Releases / 曲线仓库 / Supabase | 不可信 | 主机白名单、SHA-256 校验、JSON 结构校验 |

---

## 2. WebView2 宿主

### 2.1 主界面

- Release 只允许 `https://app.assets/`；Debug 只允许 `CONTROLLER_META_DEV_URL`（缺省 `http://localhost:5173`）的 origin，`localhost` 与 `127.0.0.1` 视为同一主机。
- `WebMessageReceived` 读取 `Source`，来源不在白名单内时直接丢弃并写日志。
- `NavigationStarting` 取消任何离开白名单的导航；`http/https` 外链交给系统默认浏览器。
- `NewWindowRequested` 一律标记为已处理，不在应用内创建第二 WebView。
- Release 关闭 DevTools 与默认右键菜单，并禁用 Host Objects。

`open_url` IPC 只接受 `http/https`、长度不超过 2048 且不含控制字符的 URL；不再把渲染进程提供的任意字符串直接交给 `ShellExecuteA`。

### 2.2 桌面 Overlay

- 导航只允许与创建时 URL 同源的地址（允许 `localhost` / `127.0.0.1` 互换）。
- Overlay 页面不发送 IPC；即使发送，`IpcRouter::RouteMessage(..., Surface::DesktopOverlay)` 也会拒绝全部命令。
- Overlay 数据一律经由 SSE 获取，保持只读。

---

## 3. Overlay HTTP/SSE 服务

线程模型：

```text
accept 线程 ──> 客户端工作线程（解析请求、SSE 连接保活）
                    │
采集热路径 ──> 有界发送队列 ──> sender 线程 ──> 各 SSE 客户端
```

- **监听地址**：固定 `INADDR_LOOPBACK`。手柄实时状态默认不暴露到局域网。
- **CORS**：仅当请求 `Origin` 属于本机回环地址（或 `file://` / `null`）时回显；不再无条件 `*`。
- **热路径隔离**：`BroadcastGamepadData` 只构造帧并入队，不做网络 I/O；发送由 sender 线程串行完成。
- **背压策略**：队列上限 `OverlayServer::kMaxQueuedFrames`（240 帧），溢出时丢弃最旧帧。慢速客户端由 `SO_SNDTIMEO` 触发断开，由客户端自动重连。
- **资源上限**：并发连接 24；请求头阶段 `SO_RCVTIMEO` 为 250 毫秒（同时用于 SSE 保活循环的停止检查），请求头上限 16 KB。
- **生命周期**：`Stop()` 先关闭监听套接字，再 `shutdown` 所有客户端套接字，最后 join accept / sender / 全部客户端工作线程；工作线程捕获的 `this` 不会在 `Stop()` 返回后继续访问对象。

---

## 4. 自动更新

1. 元数据来自 `api.github.com` 的固定仓库路径；下载 URL 与重定向目标必须属于 GitHub 资产主机。
2. 采用 `WinHTTP` + `WINHTTP_FLAG_SECURE`，禁用自动重定向并在每一跳重新校验主机。
3. 下载长度必须与 Release 元数据一致，SHA-256 必须与 `digest` 一致，并校验 PE 头与目标架构。
4. 用户点击安装时重新计算摘要；复制到目标目录旁的暂存文件后再次校验。
5. helper 只接受以下输入：绝对路径、`.exe` 目标、与目标同目录且符合 `ControllerMeta.exe.update-*` 命名的源文件、与自身模块路径一致的 helper 路径；拒绝重解析点。
6. 替换前再次校验源文件，替换后校验目标文件；失败时用备份恢复旧版本并重新启动。
7. helper 以 `MOVEFILE_DELAY_UNTIL_REBOOT` 清理自身，不经过命令解释器。

---

## 5. AppData 清理

- 启动时在每个实例根目录写入 `.cm-instance`，内容为实例 ID。
- 清理助手要求：
  - 最终路径（解析符号链接后）位于 `%LOCALAPPDATA%\ControllerMeta` 或 `%LOCALAPPDATA%\ControllerMetaSteam` 之下；
  - 默认实例的路径不得位于 `instances` 子树；非默认实例必须精确匹配 `<base>\instances\<id>`；
  - `.cm-instance` 必须存在且与命令行实例 ID 一致。
- 默认实例清理只删除除 `instances` 之外的子项，避免误删其他实例数据。
- Steam 与普通构建使用同一套规则；缺失所有权标记时拒绝执行。

---

## 6. 残余风险

- 同一 Windows 用户下的恶意进程仍可读取 AppData、替换用户可写目录中的文件或注入其他进程；本项目的控制目标是阻止**跨信任边界**（页面 → 原生、网络 → 本地、下载 → 执行）的越权，而不是防御同权限的本地攻击者。
- Release 构建目前使用自签名证书；更新包完整性依赖 GitHub 元数据与 TLS，尚未引入独立的签名公钥校验。
- 依赖审计依赖包管理器与上游公告；`frontend`、`tools/curve-review-app` 与 `website` 均需在发版前执行原生审计。
- 曲线审核工具拥有独立的信任模型，见 [曲线社区审核工具](../product-specs/curve_review_admin.md)。
