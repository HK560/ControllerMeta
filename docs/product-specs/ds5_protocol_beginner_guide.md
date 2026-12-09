# DS5 手柄协议解析入门

本文面向 C++ 初学者，结合项目里的实际代码，解释 ControllerMeta 是怎样解析 DualSense（DS5 / PS5）手柄 HID 报告并把它变成“摇杆、按键、扳机、触摸板、IMU、电量”等可直接使用的数据。

本文对应的核心代码：

- `include/protocols/IHidProtocolHandler.h`
- `include/protocols/HidProtocolDS5.h`
- `src/protocols/HidProtocolDS5.cpp`

## 1. 先建立整体认识

可以先把整个流程理解成一条流水线：

1. Windows 把 DS5 的原始 HID 报告交给程序。
2. `GamepadHID` 发现这是 Sony DS5 / DualSense Edge。
3. 工厂函数 `IHidProtocolHandler::Create(...)` 创建 `HidProtocolDS5` 处理器。
4. `HidProtocolDS5::ParseReport(...)` 负责把“字节数组”拆成具体字段。
5. 解析结果被放进 `HidParseResult`，再交给项目后续的数据缓存、统计和前端显示逻辑。

也就是说，`HidProtocolDS5` 的职责并不是“管理整个手柄”，而是专门负责：

- 看懂 DS5 的原始报告格式
- 把字节翻译成统一的数据结构
- 发送 DS5 专用输出报告（震动、灯条、玩家灯）

## 2. 这个类对外提供了什么能力

`include/protocols/HidProtocolDS5.h` 里可以看到这个类实现了 `IHidProtocolHandler` 接口。初学者可以把这个接口理解为“协议处理器的统一模板”。

DS5 处理器重点实现了这些函数：

- `BuildProfile(...)`
  作用是告诉系统“这个手柄的轴和按钮应该怎么映射”
- `OnInitialize(...)`
  初始化写句柄，尝试判断 USB / 蓝牙连接方式
- `ParseReport(...)`
  解析输入报告，得到摇杆、按键、扳机、触摸板、电池信息
- `ParseIMU(...)`
  从报告里提取陀螺仪和加速度计
- `SetVibration(...)`
  发送震动命令
- `SetLightBar(...)`
  设置灯条颜色
- `SetPlayerLED(...)`
  设置玩家指示灯

## 3. 为什么要先构建 Profile

`BuildProfile(...)` 的作用可以理解为“先告诉系统 DS5 的坐标系和按钮编号规则”。

### 3.1 轴映射

DS5 的 HID 轴顺序不是很多人直觉里的那种标准顺序，所以这里手动定义了轴角色：

- `0x30 -> LeftStickX`
- `0x31 -> LeftStickY`
- `0x32 -> RightStickX`
- `0x33 -> TriggerLeft`
- `0x34 -> TriggerRight`
- `0x35 -> RightStickY`

这一步非常重要，因为后面即使我们拿到了“某个字节”，也必须知道它代表的是左摇杆还是右扳机。

### 3.2 按钮映射

`kSonyBtns[]` 把 DS5 的按钮编号翻译成项目内部统一的按钮位：

- Square -> `CM_BTN_X`
- Cross -> `CM_BTN_A`
- Circle -> `CM_BTN_B`
- Triangle -> `CM_BTN_Y`
- PS -> `CM_BTN_GUIDE`
- Touchpad Click -> `CM_BTN_TOUCHPAD`
- Mute -> `CM_BTN_MUTE`

这里有一个很典型的“工程化”思路：

项目内部不直接传播“Sony 第几个按钮”，而是统一转换成自己的 `CM_BTN_*` 掩码。这样前端和其他模块就不必关心某个品牌手柄的原始编号。

## 4. 初始化时做了什么

`OnInitialize(...)` 主要做两件事：

### 4.1 预判连接类型

代码会先看设备路径里是否包含像 `bthenum`、蓝牙 HID 服务 UUID、`usb` 这样的关键字，从而先粗略判断这是：

- USB
- 蓝牙简单模式

这是“提前猜测”，因为真正的连接类型后面还会从输入报告里继续确认。

### 4.2 打开可写 HID 句柄

```cpp
writeHandle = CreateFileW(..., GENERIC_READ | GENERIC_WRITE, ..., FILE_FLAG_OVERLAPPED, ...);
```

这一步是为了后续给手柄发输出报告，例如：

- 震动
- 灯条颜色
- 玩家灯

如果这个句柄打开失败，输入解析通常仍然可以继续，但输出功能会受影响。

### 4.3 读取 Feature Report 0x05

代码还会尝试读一次 `Feature Report 0x05`。对 DS5 来说，这一步有两个意义：

- 帮助识别连接行为
- 对蓝牙模式来说，可能会触发从“简单报告”升级到“扩展报告 0x31”

也就是说，蓝牙 DS5 刚连上时，可能先给你一个简化版报告；做完这步后，它就可能开始给你完整报告。

## 5. 输入报告是怎么解析的

真正的核心在 `ParseReport(...)`。

这个函数拿到的输入是：

- `report`：原始字节数组
- `size`：数组长度
- `result`：解析后的统一输出结构

你可以把它理解成：

“我拿到一段二进制数据，现在要按 DS5 协议把每一段字节拆开。”

## 6. 先分清三种输入报告

代码一开始就先区分三种情况：

### 6.1 蓝牙简单报告 `0x01`

条件：

- `reportId == 0x01`
- `size <= 11`

这是蓝牙初始阶段的简化报告，只包含：

- 左右摇杆
- 按钮
- L2 / R2 模拟值

不包含完整 IMU、触摸板等高级数据。

### 6.2 USB 完整报告 `0x01`

条件：

- `reportId == 0x01`
- `size >= 64`

虽然报告 ID 也是 `0x01`，但长度明显更大，所以可以区分它不是蓝牙简单包，而是 USB 的完整输入包。

### 6.3 蓝牙扩展报告 `0x31`

条件：

- `reportId == 0x31`
- `size >= 12`

这是更完整的蓝牙输入包，布局和 USB 完整报告基本类似，只是前面多了一个字节，所以字段起始偏移不同。

## 7. `dataOff` 是理解这段代码的关键

这段代码里最值得初学者理解的变量之一就是 `dataOff`。

```cpp
int dataOff = 0;
```

它表示：

“真正的数据区从第几个字节开始。”

为什么需要它？因为 USB 和蓝牙扩展包前面的头不一样：

- USB `0x01`：数据从 `report[1]` 开始
- 蓝牙 `0x31`：数据从 `report[2]` 开始

所以代码后面统一用：

- `report[dataOff + 0]`
- `report[dataOff + 1]`
- `report[dataOff + 7]`

来取字段。这样就不用写两套几乎一样的解析逻辑。

这是很典型的“用偏移统一不同格式”的写法，值得学习。

## 8. 摇杆是怎么从字节变成浮点数的

DS5 摇杆原始值是 `0~255` 的 8 位整数，中心点大约在 `128`。

代码里用了一个小函数：

```cpp
auto norm8 = [](uint8_t raw) -> float {
    return std::clamp((raw - 128.0f) / 128.0f, -1.0f, 1.0f);
};
```

它做的事是：

1. 先把中心点 128 移到 0
2. 再除以 128，缩放到 `[-1, 1]`
3. 用 `std::clamp` 保证结果不会超范围

于是：

- 左边极限接近 `-1`
- 中心接近 `0`
- 右边极限接近 `1`

对应代码：

- `result.lx = norm8(...)`
- `result.ly = -norm8(...)`
- `result.rx = norm8(...)`
- `result.ry = -norm8(...)`

注意 `ly` 和 `ry` 前面有负号，这是因为项目统一使用“向上为正”的坐标方向，而原始 HID 常常是“向下增大”。

## 9. 扳机为什么更简单

L2 / R2 原始值也是 8 位整数，但它本身就是从小到大，不存在中心点问题，所以处理更简单：

```cpp
result.triggerL = report[...] / 255.0f;
result.triggerR = report[...] / 255.0f;
```

最终得到 `0~1` 的浮点值。

## 10. 按钮为什么要用位运算

按键数据不是“一字节一个按钮”，而是多个按钮压缩在几个字节的不同 bit 里。

例如：

- `b0` 存方向键和面键
- `b1` 存肩键、菜单键、摇杆按压
- `b2` 存 PS、触摸板点击、静音键

### 10.1 方向键是 Hat 值，不是独立 bit

```cpp
uint8_t hat = b0 & 0x0F;
```

`b0` 的低 4 位不是“上、下、左、右四个开关”，而是一个方向枚举值：

- `0 = 上`
- `1 = 右上`
- `2 = 右`
- ...
- `8 = 中立`

所以代码用 `switch` 把它翻译成项目内部的方向按钮位。

### 10.2 面键和系统键是逐 bit 判断

例如：

```cpp
if (b0 & 0x10) result.buttons |= CM_BTN_X;
if (b0 & 0x20) result.buttons |= CM_BTN_A;
```

这句话的意思是：

- `b0 & 0x10` 用来检查某个 bit 是否为 1
- 如果是 1，说明这个按钮被按下
- `|=` 把对应按钮位并入 `result.buttons`

最终 `result.buttons` 不是单个按钮，而是一个“按钮集合”。

这就是位掩码的核心思想。

## 11. 触摸板为什么需要专门解析

DS5 支持两点触控，每个触点占 4 个字节。

辅助函数 `ParseTouchPoint(...)` 的格式是：

- 第 1 字节：最高位表示是否激活，低 7 位是触点 ID
- 第 2、3 字节组合成 12-bit 的 X
- 第 3、4 字节组合成 12-bit 的 Y

这里最值得初学者注意的是“跨字节拼接”：

```cpp
tp.x = ((p[2] & 0x0F) << 8) | p[1];
tp.y = (p[3] << 4) | ((p[2] & 0xF0) >> 4);
```

因为 X 和 Y 都不是整齐落在字节边界上，而是 12 位字段，所以必须先取高半字节/低半字节，再手动拼起来。

这类写法在 HID、网络协议、嵌入式协议里非常常见。

## 12. 电池信息怎么读

代码从 `dataOff + 52`（即 `report[dataOff + 52]`）读取电池与供电状态字节 `status0`：

- `status0` 的低 4 位（`status0 & 0x0F`）表示电量等级（范围 0~10，对应 0%~100%）：
  - 0 = 0%
  - 1 = 10%
  - ...
  - 10 = 100%
- `status0` 的高 4 位（`(status0 >> 4) & 0x0F`）表示充电状态：
  - `0x01` = 正在充电中
  - `0x02` = 已充满电

```cpp
uint8_t status0 = report[dataOff + 52];
// 电池百分比：低 4 位 (0-10 -> 0%-100%)
uint8_t rawLevel = status0 & 0x0F;
result.batteryPercent = (rawLevel >= 10) ? 100 : (rawLevel * 10);

// 充电状态：高 4 位 (0x01=充电中, 0x02=充满)
uint8_t chargingStatus = (status0 >> 4) & 0x0F;
result.batteryCharging = (chargingStatus == 0x01 || chargingStatus == 0x02);
```

> **注意对比**：旧版 PS4 (DualShock 4) 采用 0~8 级表示电量（通常换算为 `level * 100 / 8`）；而 PS5 DualSense 固件统一以 0~10 档位上报，每档精确代表 10% 电量。

## 12.1 DualSense Edge 专属硬件扩展（精英手柄）

当识别到 PID 为 `0x0DF2` 时，控制器属于 **DualSense Edge (DSE)** 精英手柄，协议处理器激活专属解析：

1. **功能键与背键拨片 (Paddles & Fn Buttons)**：
   在按键字节 `b2` 的高半字节中提取专属按键：
   ```cpp
   if (m_isDualSenseEdge) {
       if (b2 & 0x10) result.buttons |= CM_BTN_EXTRA_1;   // 左 Fn 键
       if (b2 & 0x20) result.buttons |= CM_BTN_EXTRA_2;   // 右 Fn 键
       if (b2 & 0x40) result.buttons |= CM_BTN_PADDLE_1;  // 背键左拨片 (LB Paddle)
       if (b2 & 0x80) result.buttons |= CM_BTN_PADDLE_2;  // 背键右拨片 (RB Paddle)
   }
   ```
2. **物理扳机锁档位 (Hardware Trigger Stops)**：
   DualSense Edge 背面配备三段式物理扳机限位滑锁。手柄在输入报告 `dataOff + 49`（字节 50）中主动上报物理锁档位状态：
   ```cpp
   const uint8_t triggerLevel = report[dataOff + 49];
   result.triggerStopL = static_cast<int8_t>((triggerLevel >> 4) & 0x03);
   result.triggerStopR = static_cast<int8_t>((triggerLevel >> 6) & 0x03);
   ```
   档位取值定义：
   - `0`: 全行程 (Full / 长行程)
   - `1`: 中行程 (Medium)
   - `2`: 短行程 (Short / 极速触发)

## 13. IMU 是如何解析的

DS5 的 IMU 包括：

- 陀螺仪 `gyroX/Y/Z`
- 加速度计 `accelX/Y/Z`

解析在 `ParseIMU(...)` 里完成。

### 13.1 为什么先判断报告类型

蓝牙简单报告没有 IMU，所以函数先判断：

- USB 完整包：可解析
- 蓝牙扩展包：可解析
- 蓝牙简单包：直接返回

### 13.2 `ReadInt16LE(...)` 在做什么

```cpp
static inline int16_t ReadInt16LE(const BYTE* p) {
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
```

因为陀螺仪和加速度计每个轴都是 16 位有符号整数，而且是小端序，所以要把两个字节拼成一个 `int16_t`。

初学者可以把小端序理解成：

- 低字节放前面
- 高字节放后面

### 13.3 为什么还要除以常数

```cpp
s.gyroX = ReadInt16LE(...) / 16.4f;
s.accelX = ReadInt16LE(...) / 8192.0f;
```

这是把“原始整数”换算成更有物理意义的量：

- 陀螺仪约为 `deg/s`
- 加速度计约为 `G`

也就是说，协议给你的原始值通常不是最终单位，往往还要做一次缩放。

### 13.4 为什么放进 `std::deque`

```cpp
imuBuffer.push_back(s);
if (imuBuffer.size() > maxSamples) imuBuffer.pop_front();
```

这里维护的是一个有上限的 IMU 样本缓冲区。

选择 `std::deque` 的原因是它适合：

- 尾部追加新样本
- 头部删除旧样本

这正好符合“保留最近 N 个采样”的需求。

## 14. 输出报告为什么比输入更难

解析输入报告通常只是“按格式读”；发送输出报告往往更复杂，因为必须严格按设备协议构造字节布局。

DS5 的输出由 `SendOutputReport(...)` 统一完成。

它先构造一个 47 字节的公共区域 `common`，里面放：

- 电机强度（左粗震动 / 右细震动）
- 自适应扳机模式与阻尼参数（左右扳机各 11 字节）
- 灯条 RGB
- 玩家灯 bitmask
- 若干功能开关标志位

然后再根据连接方式决定包成哪种格式。

### 14.1 USB 输出

USB 走 `0x02` 报告：

- `m_outputBuffer[0] = 0x02`
- 后面拷贝 47 字节 `common`
- 标准 DualSense 输出报告总长度为 48 字节 (`kDs5UsbOutputReportBytes = 48`)
- DualSense Edge 在许多固件/驱动下要求扩充为 64 字节 (`kDseUsbOutputReportBytes = 64`)，代码在 `ConfigureHidCaps` 中会根据驱动 `OutputReportByteLength` 自动适配该长度

### 14.2 自适应扳机参数编码 (Adaptive Triggers)

每个扳机各分配 11 个字节：

- `common[10..20]`：右扳机（R2）
- `common[21..31]`：左扳机（L2）

其中首字节为触发模式（`0x00`: 常规无阻尼 / `0x01`: 连续阻尼 / `0x02`: 分段扳机 / `0x05`: 关闭 / `0x06`: 震动），随后的 10 个字节按模式填入起始阻力位置、终点阻力位置、阻力强度与震动频率。

### 14.3 蓝牙输出

蓝牙走 `0x31` 报告，总长度 78 字节：

- `m_outputBuffer[0] = 0x31`
- `m_outputBuffer[1]` 放序列号
- `m_outputBuffer[2] = 0x10`
- `m_outputBuffer + 3` 开始拷贝 `common`
- 最后 4 字节写 CRC32

比 USB 多出来的难点主要有两个：

- 序列号
- CRC32 校验

## 15. 蓝牙为什么要算 CRC32

蓝牙输出报告需要校验，代码里提供了：

- `EnsureCRC32Table()`
- `CalcCRC32(...)`

其流程是：

1. 首次使用时生成 CRC32 查表
2. 组装待校验数据
3. 以前缀 `0xA2` 作为 HID 蓝牙输出种子
4. 计算 CRC32
5. 把结果写入输出报告最后 4 字节

这部分对初学者的启发是：

有些协议除了“字段对不对”，还要求“整包校验对不对”。如果校验错了，设备就可能直接忽略这条命令。

## 16. 为什么灯光和震动最后都走统一发送函数

`SetVibration(...)`、`SetLightBar(...)`、`SetPlayerLED(...)` 最后都调用 `SendOutputReport(...)`。

这是一个很实用的设计：

- 避免分别维护三套 USB/蓝牙输出格式
- 保证一次输出里能同时携带震动、灯条、玩家灯状态
- 降低状态互相覆盖的风险

例如你改灯条颜色时，函数会先更新：

- `m_lightR`
- `m_lightG`
- `m_lightB`

然后立刻发送一包。下次如果又调用震动，它也会把当前灯条状态一并带上。

## 17. 这份代码里值得初学者重点学习的点

如果你是 C++ 初学者，我建议重点看下面这些实现思路：

### 17.1 用统一结构承接解析结果

`HidParseResult` 把复杂协议转换成统一输出，这是“解耦”的典型做法。

### 17.2 用偏移统一多种报告格式

`dataOff` 让 USB 和蓝牙扩展共用一套解析代码，避免重复逻辑。

### 17.3 熟悉位运算和字节拼接

协议解析最常见的基本功就是：

- `&` 提取位
- `|` 拼接字段
- `<<` / `>>` 做位移

### 17.4 先解析原始值，再转换成项目内部统一表达

比如：

- 8 位摇杆值 -> `[-1, 1]`
- 16 位 IMU 原始值 -> 物理单位
- Sony 按钮位 -> `CM_BTN_*`

### 17.5 把输入和输出当成两个独立协议

很多初学者会觉得“能读就也能写”，但实际设备协议里，输入格式和输出格式经常完全不同。DS5 就是这样。

## 18. 可以怎样继续深入阅读

如果你已经读懂本文，可以继续按这个顺序看源码：

1. 先看 `include/protocols/IHidProtocolHandler.h`
   目的：理解整个协议处理器体系的公共接口
2. 再看 `include/protocols/HidProtocolDS5.h`
   目的：知道 DS5 处理器负责哪些能力
3. 最后逐段看 `src/protocols/HidProtocolDS5.cpp`
   建议顺序：
   `BuildProfile -> OnInitialize -> ParseReport -> ParseIMU -> SendOutputReport`

如果还想做对比学习，也可以再看：

- `src/protocols/HidProtocolDS4.cpp`
- `src/protocols/HidProtocolSwitchPro.cpp`

这样你会更容易理解“协议处理器接口一致，但每种手柄的报告格式完全不同”这件事。

## 19. 一句话总结

本项目解析 DS5 协议的核心思路可以概括为：

先用专用处理器识别 DS5，再把原始 HID 字节报告按 USB/蓝牙格式拆解成统一的 `HidParseResult`，最后把这些统一数据交给后续模块使用；而震动和灯光则通过构造 DS5 专用输出报告再写回设备。
