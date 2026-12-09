# Steam 服务层设计方案

## 背景与目标

项目将同时维护两个发行版本：
- **GitHub 版**：不含任何 Steamworks 代码，无需 `steam_api64.dll`
- **Steam 版**：含完整 Steamworks 功能（Steam Input、成就、云存档、DLC、覆盖层等）

两个版本从**同一代码分支**编译，通过编译宏区分。目标是：
1. 业务代码调用 Steam 功能时**不写任何 `#ifdef`**
2. 非 Steam 版本**零运行时开销**（no-op 被编译器内联消除）
3. 新增 Steam 功能只需在一个地方扩展接口

---

## 核心设计：编译期策略模式

### 宏命名

| 宏 | 含义 |
|----|------|
| `CM_STEAM_BUILD` | 定义时 = Steam 发行版，未定义 = GitHub 版 |

### 类结构

```
ISteamService          (纯虚接口，定义所有 Steam 功能签名)
├── SteamServiceImpl   (CM_STEAM_BUILD 时编译，真实调用 Steamworks，静态链接)
└── SteamServiceNull   (默认，所有方法空实现，编译器内联消除)

SteamService()         (全局访问函数，返回 ISteamService&)
```

业务代码只调 `SteamService().xxx()`，永远不感知版本差异。

### 静态链接

Steam 版使用静态链接 `steam_api64.lib`，不再使用 `LoadLibrary` 动态加载。
运行时仍需 `steam_api64.dll` 在 EXE 同目录（Steamworks SDK 要求），但链接方式更简单。

---

## 文件结构

```
include/
  ISteamService.h       纯虚接口 + SteamControllerInfo 结构体
  SteamServiceNull.h    no-op 实现（header-only，内联消除）
  SteamServiceImpl.h    Steam 实现声明（仅 CM_STEAM_BUILD）
src/
  SteamServiceImpl.cpp  Steam 实现（仅 CM_STEAM_BUILD 编译）
  SteamService.cpp      全局访问点 SteamService()
```

---

## 接口定义

```cpp
// include/ISteamService.h

struct SteamControllerInfo {
    uint64_t    handle   = 0;
    std::string typeName;   // "PlayStation 5", "Xbox Series" 等
    int         typeId   = 0;
    int         gamepadIndex = -1;
};

class ISteamService {
public:
    virtual ~ISteamService() = default;

    // 生命周期
    virtual bool Init()     = 0;
    virtual void Shutdown() = 0;
    virtual void Update()   = 0;   // 全局刷新定时器驱动，非采集热路径
    virtual bool IsAvailable() const = 0;
    virtual bool IsSteamBuild() const = 0;
    virtual uint64_t GetSteamId64() const = 0;
    virtual bool EnsureSteamInputVdfInstalled() = 0;

    // 状态
    // `IsSteamBuild()` 用于业务代码判断当前发行通道，不直接读取 `CM_STEAM_BUILD`。
    // `GetSteamId64()` 用于 Steam 版构造用户隔离的本地存储路径；非 Steam 或 Steam 不可用时返回 0。
    // `EnsureSteamInputVdfInstalled()` 用于 Steam 版启动期安装随包 Steam Input VDF；非 Steam 构建为 no-op。

    // Steam Input
    virtual std::vector<SteamControllerInfo> GetControllers() const = 0;
    virtual SteamControllerInfo FindByHandle(uint64_t handle) const = 0;
    virtual SteamControllerInfo FindByVidPid(uint16_t vid, uint16_t pid) const = 0;

    // 成就
    virtual void UnlockAchievement(const char* apiName) = 0;
    virtual bool IsAchievementUnlocked(const char* apiName) const = 0;

    // 云存档（高层语义：保存/加载应用设置 JSON 字符串）
    virtual bool SaveSettingsToCloud(const std::string& json) = 0;
    virtual bool LoadSettingsFromCloud(std::string& outJson) = 0;

    // DLC
    virtual bool IsDlcOwned(uint32_t appId) const = 0;

    // 覆盖层
    virtual void ActivateOverlay(const char* dialog) = 0;
    virtual void ActivateOverlayUrl(const char* url) = 0;

    // 输出 / 反馈
    virtual void SetVibration(uint64_t handle,
                              float left,
                              float right,
                              float leftTrigger = 0.0f,
                              float rightTrigger = 0.0f) = 0;
};

ISteamService& SteamService();
```

---

## Steam Cloud 说明

`SaveSettingsToCloud` / `LoadSettingsFromCloud` 操作的是与本地 `save_settings` / `load_settings` IPC 相同的 JSON 字符串。
Steam 版本中，这两个方法将 JSON 写入 / 读取 `ISteamRemoteStorage`，文件名固定为 `"settings.json"`。
非 Steam 版本中，两个方法均为 no-op（`SaveSettingsToCloud` 返回 `false`，`LoadSettingsFromCloud` 不修改 `outJson`）。

当前推荐的正式 Cloud 方案不是直接调用这些方法，而是使用 Steam Auto-Cloud 同步本地文件。启动时 `ControllerMeta.cpp` 通过 `SteamService().IsSteamBuild()` 与 `SteamService().GetSteamId64()` 构造 Steam 专用路径：

```text
%LOCALAPPDATA%\ControllerMetaSteam\users\<64BitSteamID>
```

命名实例继续位于该用户目录下的 `instances\<id>`。Steamworks 后台推荐配置 Auto-Cloud 同步 `settings.json`、`user_devices.json`、`bg_image.img`，并排除 `WebView2Data`、日志和运行时释放资源。

`SaveSettingsToCloud` / `LoadSettingsFromCloud` 保留为未来需要显式 Cloud API 控制时的扩展点，例如动态同步回调、云状态展示或用户可控的云文件操作。

---

## Steam Input VDF 首次安装

Steam 版启动时，`ControllerMeta.cpp` 会在 `SettingsManager::LoadFromFile()` 之后调用 `SteamService().EnsureSteamInputVdfInstalled()`。

该方法只在 `SteamServiceImpl.cpp` 中真实执行：

- 使用 `SteamUtils()->GetAppID()` 获取当前 AppID。
- 使用 `SteamUser()->GetSteamID().GetAccountID()` 获取 Steam Input Configs 目录使用的 32-bit AccountID。
- 通过注册表 `HKCU\Software\Valve\Steam\SteamPath` / `InstallPath` 解析 Steam 客户端根目录，用于写入 Steam Input IGA 文件 `controller_config\game_actions_<AppID>.vdf`。
- 优先通过 `SteamApps()->GetAppInstallDir(241100, ...)` 解析 Steam Input Configs app 目录，用于写入 `<AccountID32>\config\<AppID>\controller_*.vdf`；失败时回退到 `<SteamRoot>\steamapps\common\Steam Controller Configs`。
- 支持随包源目录 `steaminputVDF` 与 Steamworks depot 常见的 `steam_input` 布局。
- 安装完成后把 `steam_input_vdf_installed*` 与源文件签名保存进 `settings.json`。后续启动只有在目标文件缺失、AppID/AccountID 变化或源文件签名变化时才重新复制。

该流程只运行在启动阶段，不进入 `GamepadManager::Update()`、`WM_INPUT` 或 SteamInput 高频轮询路径。

`game_actions_<AppID>.vdf` 与显式 Action Manifest 是两类文件：前者根键为 `"In Game Actions"`，用于 Steam 客户端的 IGA/配置流程；后者根键为 `"Action Manifest"`，可通过 `SteamInput()->SetInputActionManifestFilePath(...)` 作为本地覆盖。`SteamServiceImpl::InitInputActions()` 只会把真正的 `steam_input_manifest.vdf` 传给该 API，避免 Steam 版正常启动时因为 IGA 文件被误用而输出缺失 manifest 的警告。

---

## 构建配置

### vcxproj 配置

| 配置项 | 当前值 |
|------|------|
| MSBuild 属性 | `EnableSteamBuild` |
| 预处理宏 | `CM_STEAM_BUILD` |
| 头文件包含路径 | `src\public\steam` |
| 链接库 | `steam_api64.lib` |

### 编译条件

| 文件 | 条件 |
|------|------|
| `src/SteamService.cpp` | 始终编译 |
| `src/SteamServiceImpl.cpp` | 仅 `CM_STEAM_BUILD`（vcxproj 中用 Condition 排除） |

---

## 扩展新 Steam 功能的流程

1. 在 `ISteamService` 中添加纯虚方法
2. 在 `SteamServiceNull` 中添加对应空实现（返回安全默认值）
3. 在 `SteamServiceImpl` 中添加真实实现
4. 业务代码直接调用，无需任何 `#ifdef`

---

## 典型集成场景：数据采集流水线
 
 在最新的架构中，Steam Input 数据通过 `DataPipeline` 和 `SteamInputDataProvider` 进行集成：
 
 1.  **心跳驱动**：`ControllerMeta.cpp` 在 UI 线程的全局刷新定时器中调用 `SteamService().Update()`（默认 8ms，可配置 1/2/4/8ms），驱动 SDK 状态更新。该调用不进入 `WM_INPUT` 或采集线程。
2.  **设备建模**：`GamepadManager` 优先把 Steam handle 绑定到现有 HID/XInput 逻辑设备；若无法匹配，才创建 `GamepadSteamInput` 作为 SteamInput-only 逻辑设备。
3.  **数据路由**：`DataPipeline` 判断当前若处于 Steam 源模式，则优先使用逻辑设备上的 Steam handle 调用 `SteamInputDataProvider`。
4.  **状态拉取**：`SteamInputDataProvider` 调用 `SteamService().GetInputState()` 获取 Action 状态，或调用 `GetMotionData()` 获取传感器四元数。
5.  **性能统计**：提取的数据交由 `PollingStatsTracker` 进行标准化的回报率分析。
6.  **震动输出**：`DataPipeline::InternalSetVibration()` 会把左右握把与左右 trigger 四路强度统一传给 `SteamService().SetVibration(...)`；Steam 实现层在 trigger 通道非零时会调用 `ISteamInput::TriggerVibrationExtended(...)`。
 
 ---
 
 ## 设计决策记录

**编译期策略 vs 运行时检查**：热路径（`WM_INPUT` → `ParseHidReport`）不能有额外分支。`SteamServiceNull` 的所有方法为内联空实现，`IsAvailable()` 恒返回 `false`，编译器将所有 `if (SteamService().IsAvailable())` 分支静态消除，零运行时开销。

**虚函数 vs 模板**：调用点均在 UI 线程全局刷新定时器或用户操作路径，虚函数开销可忽略。模板方案侵入性过强。

**静态链接**：相比旧的 `LoadLibrary` 动态加载，静态链接更简单，链接错误在编译期暴露。运行时仍需 `steam_api64.dll`，但这是 Steamworks SDK 本身的要求，无法绕过。
