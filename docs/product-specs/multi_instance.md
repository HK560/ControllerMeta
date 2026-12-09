# 多开运行指南（Multi-Instance Guide）

> 适用版本：**GitHub 独立发行版**（`ControllerMeta.exe`）。  
> **Steam 版不保证也不推荐多开**：Steam 客户端限制同一 AppID 同时启动多个进程，且 Steam Cloud / Steam Input 均按账号与 AppID 维度管理。

默认直接双击运行 `ControllerMeta.exe` 为**单实例模式**：若默认实例已在运行，再次双击会自动激活已有窗口而不会开启新进程。  
如需同时运行多个相互隔离的实例（例如同时跑多个 OBS Overlay 源、对比不同配置或测试隔离），请使用命令行参数 `--instance`。

---

## 1. 快速开始

在命令提示符（CMD）或 PowerShell 中传入不同的实例标识 `<id>`：

```powershell
# 启动默认实例（等同于直接双击）
.\ControllerMeta.exe

# 启动命名为 obs-p1 的实例（以下两种写法等价）
.\ControllerMeta.exe --instance obs-p1
.\ControllerMeta.exe --instance=obs-p1

# 再启动一个命名为 obs-p2 的实例
.\ControllerMeta.exe --instance obs-p2
```

### 实例 ID（`<id>`）命名规则

- 建议使用简短的英文字母、数字、`-`、`_`、`.`（例如 `p1`、`obs-main`、`lab-a`）。
- 程序会自动将 `<id>` 转为小写，并把非安全字符替换为 `_`，同时去掉首尾的 `.` / `_` / `-`。
- 如果规整后为空，或者传入 `default`，则会回落到**默认实例**（不会新建多开实例）。
- 对同一个 `<id>` 重复执行启动命令，只会激活该实例的已有窗口，不会重复拉起第二个同 ID 进程。

---

## 2. 创建多开桌面快捷方式（推荐日常用法）

如果不希望每次都打开命令行，可以为常用实例创建 Windows 快捷方式：

1. 右键 `ControllerMeta.exe` → **发送到** → **桌面快捷方式**（或“创建快捷方式”）。
2. 右键新创建的快捷方式 → **属性** → 切换到 **快捷方式** 标签页。
3. 在 **目标 (T)** 末尾追加空格和 `--instance <id>`，例如：
   ```text
   "D:\Tools\ControllerMeta\ControllerMeta.exe" --instance obs-p2
   ```
4. 将快捷方式重命名为 `ControllerMeta (obs-p2)` 并保存。
5. 之后直接双击该快捷方式，即可与默认实例并行运行；窗口标题与托盘菜单会显示 `ControllerMeta [obs-p2]` 便于区分。

---

## 3. 各实例隔离了哪些内容？

每个命名实例在运行时拥有完全独立的状态与目录，互不覆盖：

| 隔离项 | 默认实例 | 命名实例（`--instance <id>`） |
| :--- | :--- | :--- |
| **窗口标题与托盘** | `ControllerMeta` | `ControllerMeta [<id>]` |
| **数据根目录** | `%LOCALAPPDATA%\ControllerMeta` | `%LOCALAPPDATA%\ControllerMeta\instances\<id>` |
| **配置文件与日志** | `settings.json`、`user_devices.json`、背景图、日志、崩溃转储均在默认目录 | 全部独立保存在对应 `instances\<id>` 目录内 |
| **WebView2 缓存** | `%LOCALAPPDATA%\ControllerMeta\WebView2Data` | `%LOCALAPPDATA%\ControllerMeta\instances\<id>\WebView2Data` |
| **默认 Overlay 端口** | `24560` | 按 `<id>` 哈希自动分配 `24561..25560`；若端口仍被占用，会自动回退到系统分配的可用回环端口 |

> **提示**：查看某个实例当前实际监听的 Overlay 端口，可在该实例的 **Overlay** 页面直接复制生成的 OBS Browser Source 地址。

---

## 4. 典型使用场景

### 场景 A：同时配置多个独立 OBS Overlay 源

- 主窗口运行默认实例（端口 `24560`），用于常规监测或第一路叠加层。
- 额外启动 `ControllerMeta.exe --instance obs-2`，在其界面中配置另一套布局/主题/手柄选择，并复制该实例自己的 Overlay URL 添加到 OBS Browser Source。
- `OverlayServer` 在 Windows 上使用独占端口绑定（`SO_EXCLUSIVEADDRUSE`），即使两个实例手动配置了相同端口或发生哈希碰撞，后启动的实例也会自动回退到其他可用端口，不会劫持前一个实例的 SSE 连接。

### 场景 B：临时测试配置，不污染主配置

- 使用 `ControllerMeta.exe --instance test` 启动临时实例进行按键映射、滤镜或主题实验。
- 结束后可在该实例内执行“清除当前实例数据并退出”，或直接关闭该实例后删除 `%LOCALAPPDATA%\ControllerMeta\instances\test` 目录，完全不影响默认实例的数据。

---

## 5. 注意事项与限制

### 1. 同一只手柄的“只读监测”与“写控制”区别

- **只读监测（安全）**：多个实例同时打开并读取同一只手柄的按键、摇杆、回报率、姿态等数据，底层均以共享模式（`FILE_SHARE_READ | FILE_SHARE_WRITE`）访问，通常可以正常运行。
- **硬件写操作（请避免并发）**：不要在多个实例中**同时**对**同一只物理手柄**执行以下写操作，否则指令会互相覆盖或导致协议状态错乱：
  - 震动测试（Rumble / HD Rumble）
  - DualSense / DualShock 4 灯效、自适应扳机调节
  - Switch Pro / DualSense 初始化握手或 DS Info 工具诊断写入
  - 陀螺仪校准

### 2. 应用内自动更新需先关闭其他实例

多个实例共用同一个 `ControllerMeta.exe` 文件。如果其他实例仍在运行，Windows 会锁定 `.exe` 映像导致无法覆盖替换：

- 当您在某个实例中点击 **立即重启并更新** 时，若检测到同一路径下仍有其他实例在运行，程序会**主动拦截并提示**，同时保留已下载校验完成的更新包。
- 此时只需关闭其他运行中的实例，再点击一次 **立即重启并更新** 即可直接完成安装，无需重新下载。

### 3. 数据清理边界

- 在**命名实例**中执行“清除所有应用数据并退出”，只会删除该实例对应的 `instances\<id>` 目录。
- 在**默认实例**中执行“清除所有应用数据并退出”，会保留 `instances\` 子目录，不会误删其他命名实例的数据。

### 4. Steam 版说明

- Steam 版受 Steam 客户端同 AppID 限制，且依赖 Steamworks 运行时与 Steam Cloud 自动同步，**不支持也不建议多开**。如需多开，请使用 GitHub Releases 提供的独立版 `ControllerMeta.exe`。
