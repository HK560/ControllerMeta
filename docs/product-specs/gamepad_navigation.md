# 手柄导航开发规范

前端支持十字键、左摇杆、A/B 按钮导航。新增或修改交互组件时，必须保证手柄可达性。

## 1. 焦点区域

| 区域 | 用途 | 约束 |
| :--- | :--- | :--- |
| `sidebar` | 左侧主导航 | 垂直移动 |
| `content` | 当前页面内容 | 二维空间寻路 |
| `modal` | 对话框、下拉浮层 | 存在时优先接管焦点，禁止切回其他区域 |

区域通过 `data-gp-zone="sidebar|content|modal"` 标记。模态内容的完整容器必须带 `data-gp-zone="modal"`。

## 2. 可聚焦元素

使用 `data-gp-focusable` 标记所有可交互元素：

- `<button>`、`<a>`
- `<input type="range">`
- 自定义开关、下拉触发器、可点击卡片

不要标记纯展示文本、禁用控件或当前不可见的元素。`disabled` 与零尺寸元素会被扫描逻辑跳过。

## 3. 导航行为

- 方向键或左摇杆使用基于元素几何位置的二维空间寻路，不再只依赖 DOM 顺序。
- 焦点在 range input 上时，左右方向按 `step` 调节值。
- 连续按住方向键时，首次等待 380ms，之后每 140ms 重复。
- A 按钮点击当前焦点元素；B 按钮依次关闭下拉、取消模态框、从 content 返回 sidebar，再返回默认视图。
- 左摇杆未达到方向阈值时用于滚动当前内容区。

## 4. 样式

导航系统自动注入 `.gp-focused`。样式定义在 `frontend/src/style.css`，不要在组件内添加第二套焦点环。

## 5. 新建视图 Checklist

- [ ] 所有交互元素都有 `data-gp-focusable`
- [ ] 对话框或浮层容器有 `data-gp-zone="modal"`
- [ ] 二维空间顺序符合视觉布局
- [ ] 深色、亮色主题下焦点清晰
- [ ] B 按钮可以退出模态或返回上一级
- [ ] 使用实际手柄验证导航

## 6. 实现位置

- 核心逻辑：`frontend/src/utils/useGamepadNav.ts`
- CSS：`frontend/src/style.css` 中的 `.gp-focused`
- 输入数据：统一后的 `state.buttons` 与左摇杆状态
- DOM 更新：`MutationObserver` 自动重扫内容区
