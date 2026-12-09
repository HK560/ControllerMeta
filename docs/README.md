# ControllerMeta 文档导航

本目录收录面向开源开发者与贡献者的构建说明、系统架构、设计规范与协议参考文档。

## 文档索引

| 入口 | 内容 |
| :--- | :--- |
| [../README.md](../README.md) | 产品概览、功能矩阵与快速开始（[English](../README.en.md)） |
| [../ARCHITECTURE.md](../ARCHITECTURE.md) | 宏观架构拓扑与前后端源码目录说明 |
| [../DESIGN.md](../DESIGN.md) | UI 设计系统与视觉交互规范 |
| [build.md](build.md) | 完整编译、调试、离线配置与单文件构建指南 |
| [design-docs/core-beliefs.md](design-docs/core-beliefs.md) | 核心工程信念与采集热路径约束 |
| [design-docs/architecture.md](design-docs/architecture.md) | 系统详细设计：多实例隔离、线程模型与崩溃转储 |
| [design-docs/data_acquisition.md](design-docs/data_acquisition.md) | 数据采集与推送管线（WM_INPUT / Direct HID / GameInput） |
| [design-docs/polling_rate_calculation.md](design-docs/polling_rate_calculation.md) | 回报率、延迟与抖动统计算法 |
| [design-docs/overlay.md](design-docs/overlay.md) | OBS / 桌面透明 Overlay 系统与 SSE 协议 |
| [design-docs/overlay_component_development.md](design-docs/overlay_component_development.md) | 新增 Overlay 模板开发指南 |
| [design-docs/toolbox_architecture.md](design-docs/toolbox_architecture.md) | 独立工具箱框架与小工具窗口架构 |
| [design-docs/security_boundaries.md](design-docs/security_boundaries.md) | 安全边界、WebView2 来源校验与更新校验模型 |
| [product-specs/ds5_protocol_beginner_guide.md](product-specs/ds5_protocol_beginner_guide.md) | DualSense (PS5) 原始 HID 报文与 CRC32 解析指南 |
| [product-specs/curve_tool_json_format.md](product-specs/curve_tool_json_format.md) | 摇杆曲线导入/导出 JSON Schema |
| [product-specs/multi_instance.md](product-specs/multi_instance.md) | 命令行多开（`--instance`）与数据隔离说明 |
| [product-specs/stick_deadzone_tool.md](product-specs/stick_deadzone_tool.md) | 摇杆内死区测量小工具规格 |
| [decisions/README.md](decisions/README.md) | 架构决策记录 (ADR) 索引 |
