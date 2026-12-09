# 架构决策记录 (ADR)

本目录记录已经做过取舍的技术决策：选型原因、评估过的替代方案，以及为此付出的代价。

## 索引

| 编号 | 决策 | 状态 |
| :--- | :--- | :--- |
| [0001](0001-startup-error-reporting.md) | 启动期存储目录失败以返回码 + 本地化提示处理 | Accepted |

## 记录边界

- 只记录**难以从代码反推**的取舍：为什么选 A 不选 B、受什么约束、放弃了什么。
- 长期成立的架构边界、线程模型与数据流属于 [../design-docs/](../design-docs/)。
- 仍待偿还的代价与验证缺口属于 [../tech-debt.md](../tech-debt.md)。

## 状态约定

| 状态 | 含义 |
| :--- | :--- |
| Proposed | 已提出，尚未确认 |
| Accepted | 决策获确认；**不表示功能已实现**，当前产品行为仍以 [../product-specs/](../product-specs/) 和代码为准 |
| Superseded | 已被更新的记录取代，记录中需注明替代者 |

## 文件命名

`NNNN-<kebab-case-title>.md`，四位序号递增，例如 `0001-startup-error-reporting.md`。
决策本身是历史记录，不随后续实现改写；结论变化时新增一条记录并在旧记录上标记 Superseded。
