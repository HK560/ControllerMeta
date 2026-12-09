# 控制器配置系统

ControllerMeta 通过内置映射策略、设备数据库、GameInput 辅助信息和协议处理器识别 Xbox、DualShock、DualSense、Switch Pro 等手柄。

## 🛠️ 如何添加新控制器

如果你的手柄映射不正确，可以通过以下两种方式添加或修正配置：

### 方法 A：扩展映射策略或设备数据库

对于需要特殊逻辑（如特殊的合轴处理或非标准 HID Usage）的手柄，但其报告结构依然符合常规模式，可以在代码中定义 Profile。

1. **在映射策略中定义**：参考 `src/mapping/MappingStrategy.cpp` 中现有策略构造 `ControllerProfile`。
   - 你可以选择 `matchByAxisIndex = true` (此时 `axes.usage` 填索引 0, 1, 2...)。
   - 或者使用标准的 HID Usage (如 0x30 表示 X 轴)。
2. **注册 VID/PID**：通用名称和布局元数据优先添加到 `DeviceDatabase`；特殊轴/按钮布局放入映射策略。

### 方法 B：实现 IHidProtocolHandler（复杂设备）

对于具有复杂报告逻辑（如双点触摸板、专有 CRC32 校验、高级 IMU 指令、电量解析）的手柄，本项目采用了插件化的 **`IHidProtocolHandler`** 接口。

1. **创建处理器类**: 继承自 `IHidProtocolHandler`。
2. **实现解析逻辑**: 在 `ParseReport()` 中处理 byte-level 的原始字节解析。
3. **实现输出逻辑**: `SendOutputReport()` 处理震动和灯光。
4. **工厂注册**: 在 `GamepadHID::Initialize()` 中通过 VID/PID 将设备绑定到对应的处理器。

**已知采用此方式的设备清单**:

| 控制器系列 | 处理器实现 | VID | PID | 核心协议特性 |
| :--- | :--- | :--- | :--- | :--- |
| **Nintendo Switch Pro** | `HidProtocolSwitchPro` | `0x057E` | `0x2009` | USB 握手初始化、0x30 全量报告、SPI 工厂/用户摇杆与 IMU 校准、HD Rumble |
| **Nintendo Joy-Con (L)** | `HidProtocolSwitchPro` | `0x057E` | `0x2006` | 单左手柄 12-bit 摇杆、侧边 SL/SR 映射 |
| **Nintendo Joy-Con (R)** | `HidProtocolSwitchPro` | `0x057E` | `0x2007` | 单右手柄 12-bit 摇杆、侧边 SL/SR 映射 |
| **Joy-Con Charging Grip** | `HidProtocolSwitchPro` | `0x057E` | `0x200E` | 充电手柄底座双 Joy-Con 聚合 |
| **Sony DualSense (PS5)** | `HidProtocolDS5` | `0x054C` | `0x0CE6` | USB 0x01 / 蓝牙 0x31 扩展报告、双触点触摸板、10档电量与充电状态、自适应扳机阻尼编码、CRC32 |
| **Sony DualSense Edge** | `HidProtocolDS5` | `0x054C` | `0x0DF2` | 在 DS5 基础上增加双 Fn 键、双背键拨片、三段物理扳机锁档位上报 (byte 49)、64 字节输出报告 |
| **Sony DualShock 4 (v1)** | `HidProtocolDS4` | `0x054C` | `0x05C4` | USB 0x01 / 蓝牙 0x11 报告、经典触摸板、灯条控制、IMU 姿态解析 |
| **Sony DualShock 4 (v2)** | `HidProtocolDS4` | `0x054C` | `0x09CC` | 二代 DS4 报告规范 |

#### 1. Switch Pro Controller 核心实现细节
- `GamepadHID::Initialize()` 检测到 Nintendo VID/PID 后创建 `HidProtocolSwitchPro` 协议处理器，由处理器执行专属初始化。
- `HidProtocolSwitchPro::OnInitialize()` 通过 `CreateFileW` 打开可写 HID 句柄，并为 USB 初始化临时打开 overlapped 只读句柄。通过 `0x01` 状态请求、`0x02` 握手、`0x03` 波特率、`0x02` 确认逐步推进；`0x04` no-timeout 后用会返回 `0x21` 的 `0x33` 子命令确认通道，再设置 `0x30` 全量输入模式并启用 IMU。
- 处理器读取 `0x603D` 工厂摇杆校准作为回退，并检查 `0x8010/0x801B` 的 `B2 A1` 用户校准 magic；magic 存在时优先应用 `0x8012/0x801D` 用户校准。
- **报告格式解析**：
  - **Report 0x3F**（默认低频报告）: 16-bit 摇杆（字节 4-11）；按键字节 1-2；Hat 字节 3。此时 Y 轴同通用 HID 一样执行取反（`result.ly = -norm16(ly)`）。
  - **Report 0x30**（全量报告，初始化后启用）: 12-bit 打包摇杆（左摇杆字节 6-8，右摇杆字节 9-11）；按键字节 3-5。硬件传感器向上推时原始读数增大（中心约 2048，向上增大至 ~3500），经由校准函数 `normCalibrated(rawLY)` 计算后本身即为“向上为正”，直接对齐统一坐标系，无需二次取反。
  - **Report 0x31 / 0x32 / 0x33**: 与标准状态报告共享摇杆/按键/IMU 偏移，但不作为 SPI 校准回复处理。
- **按键映射**: Nintendo ABXY 物理布局按位置重映射为 XInput 标准：Nintendo B→Xbox A，Nintendo A→Xbox B，Nintendo Y→Xbox X，Nintendo X→Xbox Y。
- **震动**: `SetVibration()` 通过 Report ID `0x10` 发送 HD Rumble 数据包，编码高频带（~320Hz）和低频带（~160Hz）的频率与幅度。
- **回报率**: 受 Nintendo 官方固件协议限制，全量模式下约为 60Hz。

#### 2. DualSense / DualSense Edge 核心实现细节
- 详细报文与字段深度解析请参阅专门文档：[DualSense 协议入门指南](ds5_protocol_beginner_guide.md)。
- **连接自适应**：
  - USB 模式直接解析 64 字节 `0x01` 完整报告。
  - 蓝牙模式先读取 Feature Report `0x05`，促使手柄固件激活 `0x31` 扩展报告流（含完整 IMU、触摸板和电量），每 2 秒轮询重试激活保证蓝牙稳定性。
- **自适应扳机与输出报告**：通过 47 字节统一负载 `common` 组装左/右扳机各 11 字节阻尼参数、灯条 RGB 与马达强度；蓝牙模式自动追加 `0xA2` 种子 CRC-32 校验。

#### 3. DualShock 4 核心实现细节
- 支持 USB `0x01` 与蓝牙 `0x11` 输入报告；蓝牙模式偏移 +3 字节。
- 支持触摸板双点触控与陀螺仪/加速度计微秒级时间戳同步。
- 震动输出通过异步 `OVERLAPPED` 写入，蓝牙下自动附加 CRC-32。

### 方法 C：GameInput 辅助映射 (GDK 标准)

对于现代 Windows 系统，程序优先尝试使用 **Microsoft GameInput API**。这种方式不依赖静态数据库，而是实时查询驱动层提供的语义标签（Labels）。

1. **自动 Label 匹配**:
   程序会遍历 GameInput 返回的所有按钮标签（如 `GameInputLabelXboxA`, `GameInputLabelMenu` 等），自动将其关联到项目内部的 `CM_BTN_*` 掩码。

2. **方向轮 (Hat Switch) 自动基准**:
   GameInput 能够报告设备是否处于“游戏手柄”模式。对于 Xbox 兼容手柄，程序会自动将 Hat Switch 基准设为 `OneBased` (北=1)，解决 D-Pad 偏移 45 度的问题。

3. **Xbox 物理布局保护 (关键修复)**:
   由于 GameInput 在其高级 API 中会重排按钮索引（语义顺序），而我们直接从底层 HID 单元读取数据（物理顺序），这会导致 A/B/X/Y 键位严重错乱（例如按 X 识别为 A）。
   - **方案**: 只要识别到设备具备 XInput IG 特征，程序会绕过 GameInput 的 Label 映射，强制应用固件级的**物理硬件映射表**（`A=0, B=1, X=2, Y=3` 等），确保万无一失。

---

## 🎨 轴角色说明 (AxisRole)

| 角色                | 处理逻辑                                                   |
| ------------------- | ---------------------------------------------------------- |
| `LeftStickX/Y`      | 形成归一化的 [-1, 1] 坐标点。Y 轴会自动取反以适配显示。    |
| `RightStickX/Y`     | 右摇杆坐标点，映射为 [-1, 1]。                             |
| `TriggerLeft/Right` | 独立轴，映射为 [0, 1] 范围。                               |
| `TriggerCombined`   | 合并轴（常见于 Xbox 360 驱动）。正向映射为 LT，负向为 RT。 |
| `Ignored`           | 该轴数据将被丢弃，不进行处理。                             |

---

## 🕹️ 调试工具：设备检查器 (Device Inspector RAW)

主界面右侧或浮窗中的 **设备检查器 (Device Inspector)** 内建了 **RAW** 诊断标签页。
它会实时列出当前手柄报告的所有原始 HID 轴信息：

- **Index (#i)**: 轴在 HID 报告中的物理索引。
- **Page / Usage**: 轴的 Usage Page 与 Usage ID（如 Page: 0x01, Usage: 0x30 表示 X 轴）。
- **Raw**: 硬件原始读数。
- **Min / Max**: HID 描述符定义的逻辑范围。
- **Bits**: 采样有效位宽。
- **Norm**: 归一化后的浮点结果（推移摇杆/扳机观察该值变化以确认对应映射关系）。

## 🎩 Hat Switch (D-Pad) 逻辑

项目支持两种苦力帽（Hat Switch）解析模式，以适配不同硬件：

1. **ZeroBased (0为上)**: 默认模式。值 0 表示上，1 表示右上，... 7 表示左上。通常用于 DirectInput 老设备。
2. **OneBased (1为上)**: 现代标准 HID 模式。值 0 表示空（无按键），1 表示上，... 8 表示左上。

**配置方法**:

- 在 `ControllerProfile` 中配置：`hatBase = HatBase::OneBased` 或 `hatBase = HatBase::ZeroBased`。
- 如果设备支持 GameInput 且为 Xbox 兼容设备，系统会自动通过 GameInput 探测结果配置正确的基准。
