简体中文 | [English](README.en.md)

# ControllerMeta

> 面向 Windows 平台的高精度、低延迟游戏手柄诊断、测试与配置工具。

ControllerMeta 采用 **C++20 / Win32 原生后端 + 嵌入式 WebView2 + Vue 3 (Vite + Tailwind CSS v4) SPA 前端** 的混合架构。后端直接通过 Windows Raw Input、Direct HID、Microsoft GameInput 与 XInput 采集高频输入数据，前端提供微秒级时间戳分析、摇杆轨迹与死区可视化、回报率/抖动测试、按键检测、摇杆响应曲线工具以及 OBS / 桌面透明浮窗（Overlay）。

---

## 核心功能

- **多协议硬件识别与低延迟采集**
  - **Raw Input / Direct HID**：支持 DualSense (PS5)、DualSense Edge、DualShock 4 (PS4)、Switch Pro / Joy-Con 及通用 HID 手柄；Direct HID 独立高优先级轮询线程支持 **Stats-Only** 极致轻量采样模式，适用于 1000Hz–8000Hz 高回报率设备。
  - **Microsoft GameInput & XInput**：支持现代 GameInput API（轮询/回调双模式与四通道震动输出）与 XInput 兼容识别及跨协议触发器补强。
  - **设备屏蔽与识别模式**：支持按实例/容器/硬件规则屏蔽干扰设备，支持统一识别与按协议拆分识别切换。
- **专业级遥测与分析**
  - **回报率 (Hz)、延迟 (ms) 与抖动 (Jitter)**：基于 QPC（`QueryPerformanceCounter`）高精度时钟，提供均值（Legacy）与抗异常值中位数/MAD（Decent）双统计算法。
  - **摇杆轨迹与分辨率测试**：高性能 Canvas 轨迹绘制、缩放平移、圆度误差与步进分辨率分析，内置内死区测量小工具。
  - **扳机与按键检测**：支持 256 级扳机逐报文采样检测、D-pad 串扰诊断与响应记录。
  - **3D 姿态感知**：集成 Madgwick AHRS 姿态解算与 Three.js WebGL 实时 3D 展示。
- **摇杆曲线工具 (Curve Tool)**
  - 支持贝塞尔曲线与折线双向拟合、自适应重采样与内外死区压缩。
  - 支持本地曲线库与静态远程 JSON / Supabase 社区库（可通过环境变量关闭云端服务实现纯离线构建）。
- **透明覆盖层系统 (OBS / 桌面置顶浮窗)**
  - 内嵌本地 HTTP/SSE 服务器（`OverlayServer`，仅监听回环地址），供 OBS Browser Source 零额外开销采集透明浮窗。
  - 支持多类独立桌面透明置顶浮窗与独立工具窗口。

---

## 架构概览

```text
src/                      # C++20 / Win32 原生后端实现
include/                  # C++ 头文件、协议接口与数据管线定义
frontend/                 # Vue 3 + Vite + TypeScript + Tailwind CSS v4 前端 SPA
scripts/                  # 前后端构建、资源嵌入与自动化测试脚本
docs/                     # 编译开发指南、系统架构、协议规格与设计文档
```

更完整的模块交互拓扑与目录说明请参阅 [系统架构 (ARCHITECTURE.md)](ARCHITECTURE.md)。

---

## 快速开始（从源码构建）

### 环境要求

- **操作系统**：Windows 10 (1809+) 或 Windows 11
- **编译器**：Visual Studio 2022 或 Visual Studio 2026（勾选“使用 C++ 的桌面开发”工作负载与 Windows 10/11 SDK）
  - 项目默认工具集为 `v145`（VS 2026）；如使用 VS 2022，构建时传入 `-PlatformToolset v143`
- **前端工具**：Node.js `>= 22.12.0`、`pnpm` 10
- **脚本与测试**：PowerShell 7 (`pwsh`)、Python `3.10+`
- **依赖还原**：Visual Studio NuGet 还原或 `nuget.exe` CLI（`Microsoft.Web.WebView2`、`Microsoft.GameInput`、`WebView2.Runtime.X64`）

### 一键全栈验证与 Release 构建

```powershell
# 完整执行：前端依赖安装 → 前端测试 → TypeScript 检查与打包 → NuGet 还原 → 后端测试 → Release 单文件编译
pwsh -NoProfile -File scripts\verify.ps1

# 若本机仅安装了 Visual Studio 2022 (v143 工具集)
pwsh -NoProfile -File scripts\verify.ps1 -PlatformToolset v143
```

### 前后端联合调试（热重载）

```powershell
# 1. 启动前端 Vite 开发服务器（默认 http://localhost:5173）
pnpm -C frontend install
pnpm -C frontend run dev

# 2. 使用 Visual Studio 打开根目录 ControllerMeta.slnx
#    执行 NuGet Package Restore 后切换至 Debug | x64，按 F5 启动调试
```

> 完整的编译参数、离线环境变量配置、命令行 MSBuild 构建与常见问题排错，请参阅 **[编译与开发指导文档 (docs/build.md)](docs/build.md)**。

---

## 文档导航

- [编译与开发指南](docs/build.md)
- [多开运行指南](docs/product-specs/multi_instance.md)
- [文档知识库总览](docs/README.md)
- [系统架构说明](ARCHITECTURE.md)
- [UI 设计规范](DESIGN.md)

---

## 开源范围与许可协议

- 本项目源码以 **[GNU General Public License v3.0 (GPL-3.0)](LICENSE)** 协议开源。
- 公开仓库专注于独立的桌面客户端核心（原生后端、前端界面与构建/测试流水线）；Steam 发行版所需的专有 Steamworks SDK 头文件与二进制库未包含在公开仓库中，默认构建会自动通过空门面 `SteamServiceNull` 编译为无 Steam 依赖的独立版本。
- 内置的第三方开源组件、Microsoft 可再发行组件及 3D 模型署名信息详见仓库前端 `open_source.notice` 声明与各上游项目许可。
