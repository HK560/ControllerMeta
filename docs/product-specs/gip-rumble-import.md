# GIP 震动抓包导入说明

本文说明 `frontend/src/utils/gipRumble.ts` 的解析契约：把**用户自行抓取**的 Xbox GIP 震动报文转换成 ControllerMeta 现有的 EZVG 震动片段（`EzvgClip`）。

> **当前状态**：仓库只有解析器、单元测试与离线 API，没有生产 UI 入口。完成 `DEBT-003` 前，该格式不应描述为主应用已可用的导入功能。

适用场景：

- 用 USBPcap / Wireshark 抓到有线手柄的四马达震动报文后，离线导入为可回放片段；
- 用 usbmon 抓到同形态报文后复用同一解析器；
- 需要把「真实链路输出」与「UDP 遥测反推」严格分开存档时。

---

## 1. 非目标（先读这一段）

- **不产生震动数据**。本模块只做字节解析，输入必须是已经存在的抓包字节。
- **不是 FH5 原生数据集**。仓库与本文都不提供任何 FH5 录制文件；抓包必须由使用者自己在自己的机器与游戏版本上完成。
- **不从 UDP 遥测反推**。`Data Out`（311/324 字节遥测）不含任何马达通道，任何“遥测还原扳机震动”的说法都属于另写的启发式规则，与本模块无关。
- **不解释固件语义**。duration / delay / repeat 原样保留，不做“时长=多少毫秒”的推断。

---

## 2. 报文格式（已核实）

### 2.1 有线：USB GIP `0x09`，13 字节

| offset | size | 字段 | 说明 |
|---:|---:|---|---|
| 0 | 1 | command | 必须为 `0x09` |
| 1 | 1 | options | xpad 写 `0x00`；xone 写 client id（低 4 bit）；解析时忽略 |
| 2 | 1 | sequence | 协议序号，**不是**强度/时间，解析时忽略（仅保留在 `frame.sequence`） |
| 3 | 1 | payload length | 必须为 `0x09`（LEB128，N<128 时等于 N） |
| 4 | 1 | mode | 常见 `0x00`，解析时忽略 |
| 5 | 1 | mask | 见 §2.3 |
| 6 | 1 | left trigger | 0~255 原始字节 |
| 7 | 1 | right trigger | 0~255 原始字节 |
| 8 | 1 | left grip motor | 0~255 原始字节（重/低频马达） |
| 9 | 1 | right grip motor | 0~255 原始字节（轻/高频马达） |
| 10 | 1 | duration | 常见 `0xFF` |
| 11 | 1 | delay | 常见 `0x00` |
| 12 | 1 | repeat | xpad `0xFF`；xone 与 SDL `0xEB` |

### 2.2 蓝牙：HID 输出报告 `0x03`，9 字节

| offset | size | 字段 |
|---:|---:|---|
| 0 | 1 | report id，必须为 `0x03` |
| 1 | 1 | mask |
| 2 | 1 | left trigger |
| 3 | 1 | right trigger |
| 4 | 1 | left grip motor |
| 5 | 1 | right grip motor |
| 6 | 1 | duration（SDL 用 `0xFF`） |
| 7 | 1 | delay（SDL 用 `0x00`） |
| 8 | 1 | repeat（SDL 用 `0xEB`） |

蓝牙报告没有 GIP 头，**不能**与 USB 13 字节帧混用；解析器按首字节分流（`0x09` → USB，`0x03` → 蓝牙），一次导入内出现两种 transport 会被拒绝。

### 2.3 mask 位定义

| bit | 值 | 通道 |
|---:|---:|---|
| 0 | `0x01` | right grip motor |
| 1 | `0x02` | left grip motor |
| 2 | `0x04` | right trigger |
| 3 | `0x08` | left trigger |
| — | `0x0F` | 四通道全开 |

mask 是「哪些马达被激活」的声明。**某位为 0 时对应强度字节语义未知**（固件是否忽略该字节没有实验证据），因此解析结果把该通道置为 `null`，导入器遇到 `null` 直接失败，绝不补 0。

---

## 3. 强度标度：不存在统一换算

同一 0~255 字节域，各实现给出的映射互不相同：

| 实现 | 主马达映射 | 备注 |
|---|---|---|
| Linux `xpad` | `strong / 512` → 0~127 | 扳机字节硬编码 `0x00` |
| Linux `xone` | `mag * 100 / 65535` → 0~100 | 只写 left/right，扳机字段从不赋值 |
| SDL3（直连 GIP） | `value / 655` → 0~100 | 注释为 “Magnitude is 1..100”；扳机仅 Microsoft 设备开放 |

因此本模块**只保留原始 0~255 字节**，不做归一化、不做 `/512`、不做 `*257`。回放链路若需要换算，由调用方按自己的后端契约决定，并在片段元数据里注明来源。

> 注意：`ezvgToGamepadRumble4()` 的 `*257` 是回放阶段的 0~255 → 0~65535 换算，属于输出侧行为，不代表抓包字节的物理含义。

---

## 4. API 与错误码

```ts
import { parseGipRumbleFrame, importGipRumbleCapture } from '@/utils/gipRumble'

// 单帧解析（诊断/过滤用）
const frame = parseGipRumbleFrame(bytes)

// 整段导入：帧数组 + 外部时间戳（微秒，单调不减）
const clip = importGipRumbleCapture(frames, timestampsUs, { name: 'USBPcap run', id: 'cap_1' })
```

导入结果直接复用 `parseEzvgRumbleClip` 契约：

| 字段 | 值 |
|---|---|
| `format` | `ezvg-rumble` |
| `version` | `1` |
| `source` | `gip-rumble-capture` |
| `amplitude_max` | `255` |
| `hasTrigger` | `true`（四通道必须齐全） |
| `events[].large_motor` | left grip 原始字节 |
| `events[].small_motor` | right grip 原始字节 |
| `events[].left_trigger` / `right_trigger` | LT / RT 原始字节 |
| `t_us` | 调用方提供的时间戳数组 |

错误以 `GipRumbleImportError` 抛出，`code` 取值：

| code | 触发条件 |
|---|---|
| `invalid-bytes` | 字节不是 0~255 整数（不做截断/取整） |
| `unsupported-command` | 首字节既不是 `0x09` 也不是 `0x03` |
| `unsupported-length` | USB 不是 13 字节 / 蓝牙不是 9 字节 |
| `unsupported-payload-length` | USB 的 byte3 不是 `0x09` |
| `unsupported-mixed-mask` | 任一帧 mask 未覆盖四通道（拒绝补零） |
| `mixed-transport` | 同一次导入混入 USB 与蓝牙帧 |
| `capture-empty` | 帧数组为空 |
| `capture-length-mismatch` | 时间戳数量与帧数量不一致 |
| `invalid-timestamp` | 时间戳非有限数或为负 |
| `non-monotonic-timestamps` | 时间戳回退（不做静默排序） |

---

## 5. 已知限制

1. **抓包必须自采**。公开可下载的 GIP 震动抓包未找到：Wireshark `SampleCaptures` 的 USB 样例不含 Xbox GIP，`desowin/usbpcap` 仓库也没有样例文件。本文只保证解析规则，不提供录制文件。
2. **时间戳来自抓包侧**（USBPcap 为主机侧到达时间）。游戏帧提交与 USB 提交之间存在合并/排队，`t_us` 不等于游戏内部帧时间。
3. **不能拿 Linux FF 栈当扳机真值**。`xpad` 与 `xone` 的 force-feedback 路径会把扳机字节写成 0，从这两条路径录到的扳机通道必然是 0；只有 SDL 直连 GIP（或 USBPcap/usbmon 抓链路）才有真实扳机字节。
4. **mask 清位的字节语义未验证**，因此一律拒绝而不是猜测。
5. **本模块不判断数据是否来自 FH5**。报文形态由手柄固件协议决定，与具体游戏无关；是否属于某款游戏的原生输出，只能由抓包现场记录说明。
6. **`source` 枚举不表达真实性**。`vigem-x360-notification` 与 `hidmaestro-four-motor-feedback` 只区分通道形态（两马达 / 四马达），枚举里没有「重构」这一取值；仓库内置的两个演示片段因此仍沿用四通道形态的枚举值，真实性由 `capture.provenance` 自述，解析后透出为 `EzvgClip.provenance` 并在界面上以 tooltip 展示。**禁止**用 `source` 反推「是否硬件录制」。

---

## 6. 溯源

- Linux `xpad.c`（`GIP_CMD_RUMBLE = 0x09`、`GIP_MOTOR_*` 位定义、13 字节组包）：commit `41363c27b8509bd4efcba244803edac9ba25d1b5`，`drivers/input/joystick/xpad.c` L613、L636–640、L1599–1614。
- `xone` `driver/gamepad.c`（`struct gip_gamepad_pkt_rumble` 字段顺序、`GIP_GP_RUMBLE_MAX 100`、只写 left/right）：commit `a70a3c8b9591bde813e673f4cd1b16059d696774`，L17、L69–79、L120–143。
- SDL3 `src/joystick/hidapi/SDL_hidapi_xboxone.c`（USB 13 字节与蓝牙 9 字节组包、`/655` → 0~100）：commit `2296712f9f7ab4cb00678b55352c5bc9f43321ee`，L565、L576、L597。
- 社区 GIP 写述（`GipForceFeedback` 字段名与 `GipForceFeedbackFlags` 位值）：TheNathannator 的 gist `bcebc77e653f71e77634144940871596`。
