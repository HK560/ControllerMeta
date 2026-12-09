# ControllerMeta 编译与开发指南

本文档面向开源开发者，完整说明如何从源码配置环境、调试开发、运行自动化测试以及编译独立的 Release 单文件可执行程序。

---

## 1. 开发环境要求

| 组件 | 版本 / 要求 | 说明 |
| :--- | :--- | :--- |
| **操作系统** | Windows 10 (1809+) 或 Windows 11 | 原生 Win32 / Raw Input / WebView2 / GameInput 仅支持 Windows |
| **Visual Studio** | Visual Studio 2022 或 Visual Studio 2026 | 需安装 **“使用 C++ 的桌面开发”** 工作负载及 Windows 10/11 SDK |
| **Platform Toolset** | 默认 `v145`（VS 2026） | 若使用 VS 2022，请在编译或验证脚本中传入 `-PlatformToolset v143` |
| **WebView2 Runtime** | Evergreen Runtime（Windows 11 自带） | 运行与调试主界面必需；缺少时主程序会弹出原生修复引导 |
| **Node.js & pnpm** | Node.js `>= 22.12.0`，`pnpm` 10 | 前端依赖管理、类型检查（`vue-tsc`）、`node:test` 单测与 Vite 构建 |
| **PowerShell** | PowerShell 7 (`pwsh`) | 运行 `scripts/verify.ps1` 等统一构建验证脚本 |
| **Python** | Python `3.10+` | 运行 `scripts/test_*.py` 后端单元测试集 |
| **NuGet CLI** | `nuget.exe`（或 VS 内置包还原） | 还原 `packages.config` 中的 `Microsoft.Web.WebView2`、`Microsoft.GameInput`、`WebView2.Runtime.X64` |

> **提示**：Visual Studio 自带图形化 NuGet 还原，但使用命令行脚本 `scripts\verify.ps1` 时需在系统 `PATH` 或仓库根目录提供 `nuget.exe`（可通过 `winget install Microsoft.NuGet` 安装，或从微软官方 NuGet Downloads 获取后放入 `PATH` / 仓库根目录；如果已在 VS 中完成还原，也可传 `-SkipRestore`）。

---

## 2. 源码目录与核心模块

```text
ControllerMeta.slnx            # Visual Studio 解决方案
ControllerMeta.vcxproj         # MSBuild 工程文件（x64 / Win32，Debug / Release）
packages.config                # 原生 C++ NuGet 依赖清单
src/                           # C++20 / Win32 原生后端源码
  ControllerMeta.cpp           # wWinMain 入口、窗口过程、WebView2 宿主初始化
  AppHost.cpp                  # 文件日志轮转、主线程 Dispatcher 与 Toast 桥接
  GamepadManager.cpp           # 多协议设备发现、热插拔、屏蔽规则与 HID/XInput 配对
  GamepadHID.cpp               # Raw Input / Direct HID / Stats-Only 采集与解析
  GamepadXInput.cpp            # XInput 槽位轮询与状态标准化
  GamepadDInput.cpp            # DirectInput 回退支持
  GamepadGameInput.cpp         # Microsoft GameInput 设备封装
  DataPipeline.cpp             # 状态汇聚、数据源路由与向前端/Overlay 定时/实时推送
  IpcRouter.cpp                # WebView2 IPC 消息解析与路由
  OverlayServer.cpp            # 本地回环 HTTP/SSE 服务器（OBS / 桌面浮窗数据源）
  SettingsManager.cpp          # 应用设置、窗口位置、陀螺仪零偏与屏蔽规则持久化
  UpdateChecker.cpp / UpdateInstaller.cpp  # GitHub Releases 更新检查与自更新安装器
  protocols/                   # 专用硬件协议处理器（DS5 / DS4 / Switch Pro / GameInput）
  mapping/                     # 按键与轴映射策略
  tools/                       # 独立小工具窗口宿主管理
include/                       # 后端头文件与 vendored RapidJSON
frontend/                      # Vue 3 + TypeScript + Vite + Tailwind CSS v4 前端 SPA
  src/views/                   # 主业务视图（Dashboard, Latency, ResolutionTest, CurveTool, Motion, Settings 等）
  src/components/              # 可视化与通用组件（StickPlot, TriggerInspectionPanel, GamepadVisualizer 等）
  src/composables/             # 状态管理、IPC 消息桥接、延迟统计引擎
  src/tools/                   # 独立工具箱框架与小工具实现
  src/utils/__tests__/         # 基于 node:test 的前端单元测试与契约测试
scripts/                       # 一键验证、资源内嵌、版本生成与后端测试脚本
docs/                          # 架构设计、协议说明与产品规格文档
```

---

## 3. 一键全栈验证与构建（推荐）

仓库根目录的 [scripts/verify.ps1](../scripts/verify.ps1) 是本地开发、验收与 GitHub Actions CI 共用的唯一标准入口，默认依次执行：

1. 检查 Node.js（`>=22.12.0`）与 `pnpm`，按 `frontend/pnpm-lock.yaml` 冻结安装依赖；
2. 运行 `frontend` 全部 `node:test` 单元测试；
3. 运行 `vue-tsc` 双项目类型检查并执行 `vite build` 生成 `frontend/dist/`；
4. 调用 `nuget.exe` 还原 `ControllerMeta.slnx` 的原生 C++ NuGet 包；
5. 自动发现并运行全部 `scripts/test_*.py` 与 `scripts/test_*.ps1` 后端测试；
6. 调用 MSBuild 编译 `Release | x64`（自动触发前置脚本生成 `BuildInfo.h` 与内嵌前端资源清单）；
7. 校验最终 `ControllerMeta.exe`、`ControllerMeta.pdb` 与资源清单产物完整有效。

### 常用命令

```powershell
# 1. 完整全栈验证（前端测试/构建 + 后端测试/Release 单文件构建）
pwsh -NoProfile -File scripts\verify.ps1

# 2. Visual Studio 2022 环境（指定 v143 工具集）
pwsh -NoProfile -File scripts\verify.ps1 -PlatformToolset v143

# 3. 仅验证后端（Debug 模式不依赖 frontend/dist）
pwsh -NoProfile -File scripts\verify.ps1 -Scope Backend -Configuration Debug

# 4. 仅运行全部后端测试，不执行编译
pwsh -NoProfile -File scripts\verify.ps1 -Scope Backend -SkipBuild

# 5. 已在 VS 还原过 NuGet 且只想快速重编后端 Debug
pwsh -NoProfile -File scripts\verify.ps1 -Scope Backend -Configuration Debug -SkipTests -SkipRestore

# 6. 仅运行前端测试与打包
pwsh -NoProfile -File scripts\verify.ps1 -Scope Frontend
```

参数说明：
- `-Scope All|Frontend|Backend`：验证范围，默认 `All`。
- `-Configuration Debug|Release`：后端编译配置，默认 `Release`。
- `-SkipTests` / `-SkipBuild`：仅编译或仅跑测试（二者不可同时传入）。
- `-SkipInstall` / `-SkipRestore`：跳过 `pnpm install` 或 `nuget restore`，复用本地已有依赖。
- `-PlatformToolset <v143|v145>`：覆盖工程文件默认工具集。
- `-OutDir <path>`：自定义 MSBuild 输出目录（如 `bin/Release/`）。

---

## 4. 前端开发与离线配置

### 日常开发与测试

```bash
cd frontend

# 安装依赖
pnpm install

# 启动 Vite 热重载开发服务器（默认 http://localhost:5173）
pnpm run dev

# 分别检查 tsconfig.app.json 与 tsconfig.node.json
pnpm run typecheck

# 运行全部前端单元测试与契约测试（无需物理手柄）
pnpm run test

# 构建生产单文件资源（输出至 frontend/dist/）
pnpm run build
```

### 环境变量与纯离线构建

前端所有外部服务地址统一集中在 [frontend/src/config/index.ts](../frontend/src/config/index.ts)，支持在 `frontend/.env` 中覆盖（参考模板 [frontend/.env.example](../frontend/.env.example)）：

| 环境变量 | 用途 | 缺省行为 |
| :--- | :--- | :--- |
| `VITE_SUPABASE_URL` | 曲线社区库后端地址 | 默认官方端点 |
| `VITE_SUPABASE_ANON_KEY` | 上述端点的公开匿名 Key | 默认官方匿名 Key |
| `VITE_DEFAULT_CURVE_LIBRARY_URL` | 远程预设曲线库 JSON 地址 | 默认官方站点 JSON |
| `VITE_GITHUB_REPO` | 更新检查与发布日志读取的 `owner/repo` | `HK560/ControllerMeta` |
| `VITE_DOWNLOAD_MIRROR_URL` | 中文环境下浏览器下载加速前缀 | `https://ghfast.top/` |
| `VITE_OFFICIAL_SITE_URL` | 关于页文档与 FAQ 基址 | `https://www.controllermeta.com` |

若你需要**完全禁用外网社区服务**（纯离线衍生版），在 `frontend/.env` 中将对应变量设置为 `disabled` 或 `none` 即可，不影响任何本地诊断与曲线工具功能：

```dotenv
VITE_SUPABASE_URL=disabled
VITE_SUPABASE_ANON_KEY=disabled
VITE_DEFAULT_CURVE_LIBRARY_URL=disabled
```

---

## 5. 后端开发、调试与命令行编译

### Visual Studio 联调流程

1. 先按上节在 `frontend/` 启动 `pnpm run dev`（监听 `http://localhost:5173`）。
2. 使用 Visual Studio 2022 或 2026 打开 `ControllerMeta.slnx`。
3. 右键解决方案执行 **Restore NuGet Packages**（确保 `packages/` 下存在 WebView2 与 GameInput 包）。
4. 选择 `Debug | x64` 配置，按 `F5` 启动调试。
   - `Debug` 配置下，WebView2 会直接加载 Vite 开发服务器，**无需先构建 `frontend/dist/`**；
   - 如需更改调试前端地址，可设置环境变量 `CONTROLLER_META_DEV_URL`（如 `http://localhost:5174`）；
   - `Debug` 配置同时会在本地自动启用 WebView2 DevTools（`Release` 下默认关闭）。

### 多实例运行与数据隔离

程序默认采用单实例互斥锁；支持通过 `--instance <id>` 启动多个独立隔离实例（详见 [多开运行指南](product-specs/multi_instance.md)）：

```bat
ControllerMeta.exe
ControllerMeta.exe --instance lab-a
ControllerMeta.exe --instance=obs-test
```

命名实例的数据、WebView2 缓存与日志会隔离存储在 `%LOCALAPPDATA%\ControllerMeta\instances\<id>\`。

### 手动命令行 MSBuild 编译

以 **Developer PowerShell for VS** 或 `x64 Native Tools Command Prompt` 为例：

```powershell
# 1. 还原 NuGet 原生依赖
nuget restore .\ControllerMeta.slnx

# 2. 构建生产前端（Release 模式必需；Debug 模式可跳过）
pnpm -C frontend run build

# 3. 编译 Release|x64（VS 2022 请追加 /p:PlatformToolset=v143）
msbuild .\ControllerMeta.vcxproj /m /t:Build /p:Configuration=Release /p:Platform=x64 /nologo
```

也可以直接使用仓库内的后端独立验证脚本：

```powershell
pwsh -NoProfile -File scripts\verify_backend.ps1 -Configuration Debug
```

---

## 6. Release 单文件构建原理

`Release` 构建会将 `frontend/dist/` 中的所有静态资源打包进 `ControllerMeta.exe` 资源段，实现单文件绿色分发：

1. MSBuild `PreBuildEvent` 自动依次执行：
   - `scripts/gen_build_info.ps1` → 生成 `include/BuildInfo.h`（记录版本号、构建时间戳、Git commit、构建变体 `github`）。
   - `scripts/gen_frontend_resources.ps1` → 扫描 `frontend/dist/`，生成 `include/generated/frontend_resources.h` 与 `include/generated/frontend_resources.rcinc`（二者为构建产物，已加入 `.gitignore`）。
2. 编译输出默认位于 `x64\Release\ControllerMeta.exe`（同目录生成匹配的 `ControllerMeta.pdb`，供崩溃 dump 符号还原使用）。
3. 程序首次运行时自动按 `APP_VERSION + BUILD_TIMESTAMP` 将内嵌资源释放至 `%LOCALAPPDATA%\ControllerMeta\frontend\`，并通过 WebView2 虚拟主机 `https://app.assets/` 加载，同时自动清理同目录下历史版本前端资源缓存。

### 独立构建变体说明

代码通过 `ISteamService` 门面隔离了可选的 Steam 构建分支：
- **开源默认构建（`EnableSteamBuild=false`）**：自动使用 `SteamServiceNull` 空实现，**零 Steamworks SDK 依赖**，`SteamServiceImpl.cpp`、`SteamInputPoller.cpp` 等 Steam 专用源码会通过 `#ifdef CM_STEAM_BUILD` 条件编译自动跳过。

---

## 7. 常见问题排查

1. **报错 `The build tools for v145 cannot be found`**
   - 本机安装了 Visual Studio 2022 而非 VS 2026，执行命令时追加 `-PlatformToolset v143`（或在 VS 项目属性页将平台工具集切换为 `v143`）。
2. **报错 `nuget.exe was not found in the repository root or PATH`**
   - 确保系统 `PATH` 中有 `nuget.exe`（`winget install Microsoft.NuGet`），或将 `nuget.exe` 放在仓库根目录；若已在 Visual Studio 中完成包还原，运行验证脚本时加上 `-SkipRestore`。
3. **报错 `frontend\dist\index.html is missing`**
   - 编译 `Release` 前必须先执行 `pnpm -C frontend run build`（或直接运行全栈 `scripts\verify.ps1`）；日常联调请使用 `Debug | x64`。
4. **运行 `pnpm` 报错 Node 版本过低**
   - 前端测试使用 `node --experimental-strip-types` 直接运行 TypeScript 测试，要求 Node.js `>= 22.12.0`。
5. **启动后主窗口提示缺少 WebView2 Runtime**
   - Windows 10 精简版或部分系统未预装 Edge WebView2 Runtime，按弹窗提示安装 Microsoft Edge WebView2 Evergreen Runtime 即可。
