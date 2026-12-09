# 协议与功能可用性

功能面板以当前选中设备的 `device_list.devices[].features` 为准。能力由后端按原生处理器和实际输出路由生成，不根据设备名称、外观布局或统一识别开关单独推断。能力只在设备列表刷新时计算，不在采集热路径进行枚举或探测输出。

## IPC 能力字段

| 字段 | 类型 | 含义 |
| --- | --- | --- |
| `gripRumble` | boolean / null | 当前握把输出路径是否可用 |
| `leftTriggerRumble` / `rightTriggerRumble` | boolean / null | 当前端点对应的独立扳机马达能力 |
| `adaptiveTriggers` | boolean | 所选设备的原生自适应扳机控制能力 |
| `motion` | boolean | 当前体感路径的传感器能力 |
| `gyroCalibration` | boolean | 当前体感数据能否使用项目的原生 HID 零偏校准 |
| `statsOnly` | boolean | 当前输入源能否使用 stats-only 采集优化 |
| `rawLatency` | boolean | 当前输入源能否使用原始延迟采样 |
| `rumbleReason` | string | 整块震动输出不可用或能力未确认的原因 |

震动字段为 `false` 时屏蔽对应通道，为 `null` 时保留测试入口并说明未确认实体能力。当前 Steam Input 输出使用 `null`，因为可调用 Steam 接口不等于确认实体马达存在或驱动条件满足。GameInput 按唯一端点的能力位分别上报左右扳机，发送端继续独立屏蔽不支持的马达。

`rumbleReason` 当前包含：空字符串、`protocol`、`not_implemented`、`no_endpoint`、`not_reported`、`unconfirmed`。前端另外为未连接与尚未收到能力信息的设备生成 `no_device`、`waiting`。这些状态不能统一描述为硬件没有马达。

## 关闭统一识别时

| 设备条目 | 震动 | 自适应扳机 | 体感 / 校准 |
| --- | --- | --- | --- |
| 通用 HID，没有原生输出处理器 | 原位说明占位，屏蔽基础测试、联动、预设和高级播放 | 不支持 | 按实际原生能力判断 |
| DS4 / DualSense / Switch 原生 HID | 保留原生握把输出；没有独立扳机马达能力 | 由原生处理器明确报告，当前为 DualSense 系列 | 有原生传感器时保留体感及校准 |
| XInput | 保留握把双通道，屏蔽独立扳机通道 | 不支持 | 不通过 XInput 补充传感器 |
| DirectInput | 当前震动函数未实现，显示说明占位 | 不支持 | 当前未实现 |
| GameInput | 按唯一输出端点的能力开放通道 | 不从名称推断为支持 | 驱动报告 Sensors 能力时允许体感；不提供项目的 HID 零偏校准 |
| Steam Input | 保留测试入口并提示实体能力和驱动条件未确认 | 原生 Steam 条目不支持项目的 HID 控制命令 | 按 Steam 已识别的支持传感器类型提供体感；不提供 HID 零偏校准 |

开启统一识别时，震动能力还考虑精确容器匹配的 GameInput 端点和已配对 XInput。统一识别降级不能简单等同于所有 GameInput 输出都不可用，具体资格与 `DataPipeline::InternalSetVibration` 保持一致。

## 界面行为与生命周期

- 整块震动输出不可用时保留标题和原因，不挂载可操作的震动控件。部分通道不可用时只禁用对应通道，显示限制说明。
- 高级回放检查片段的初始状态与事件。没有可输出的已启用通道时禁止播放；混合片段仅输出支持且启用的通道，并提示其余通道被忽略。
- 设备、路由、输出会话或能力变化时取消本地动画和高级播放。旧会话的卸载清理不得向新目标补发停止指令。自适应扳机扫描同样在会话变化时取消。
- 设备列表同时提供静态 `layoutType`。选中条目确认后立即同步连接状态、名称、布局和能力，不等待新的输入报告；切换设备、数据源或连接状态时清除旧采样与指标。检查器立即刷新详情，`device_detail` / `debug_report` 回复携带 `deviceId` 并回显请求的字符串 `requestId`，只有当前设备及当前请求的回复可以更新面板。
- GameInput 端点由异步枚举补全（含运行库重建恢复）后，监控线程检测端点集合代次并自动重推设备列表；扳机马达等能力无需用户切换协议即可生效。
- 震动和自适应扳机控件以设备 ID、数据源和输出会话共同作为组件 key；切换后重新初始化为基本震动页和零参数，即使两只设备能力完全相同也不复用旧面板状态。重复收到相同设备列表时不重建控件。面板初始化只更新本地状态，不向新目标发送停止效果。
- 无体感时禁用体感页顶部操作。校准与重置零偏还需满足原生 HID 路径条件；后端 IPC 再次检查校准资格。
- 延迟页从所选设备条目的真实 `dataSource` 读取路由，不从 localStorage 推断。HID 与 GameInput 可启用对应 stats-only 优化；XInput、Steam Input 和 DirectInput 不发送该优化命令，也不显示已启用提示。Steam Input / DirectInput 仍保留常规回报率与延迟展示。
- 全局采集配置、主题、语言、曲线工具、设备自定义和 Overlay 服务不因所选协议不可用而整体禁用。数据源选择继续复用已有 `dataSourceLocked` 行为。
- 新提示使用 vue-i18n，提供中、英、日资源。模拟模式显式声明模拟设备能力，不影响真实设备的能力判定。

## 证据与验证

能力策略：`include/DeviceFeatures.h`；上报：`DataPipeline::PushDeviceListToFrontend`；前端共用逻辑：`frontend/src/utils/deviceFeatures.ts` 与 `useDeviceFeatures.ts`。

`python scripts/test_rumble_output.py` 编译真实能力策略，覆盖原生 HID、XInput、DirectInput、GameInput 不同马达掩码、无端点、传感器与 Steam 未确认能力。`pnpm -C frontend run test` 覆盖所选条目隔离、逐通道过滤、不可播放片段与 stats-only 命令选择。界面还需在浏览器中检查占位、禁用状态、切换取消及深浅主题；代码测试不能代替实体硬件验收。

参考：[SDL 独立能力属性](https://wiki.libsdl.org/SDL3/SDL_GetGamepadProperties)、[Steam 扩展震动条件](https://partner.steamgames.com/doc/api/ISteamInput#TriggerVibrationExtended)。
