# 引导系统扩展指南

本文档说明当前 `driver.js` 引导系统在本项目中的接入方式，以及后续如何继续新增步骤、切换页面和绑定高亮目标。

## 1. 相关文件

- 引导逻辑主文件：`frontend/src/composables/useGuide.ts`
- 引导入口接入：`frontend/src/App.vue`
- 引导样式覆盖：`frontend/src/style.css`
- 引导文案：
  - `frontend/src/i18n/locales/zh.json`
  - `frontend/src/i18n/locales/en.json`

## 2. 当前工作方式

当前引导不是直接把配置写死在 `App.vue`，而是统一放在 `useGuide.ts` 里：

- `buildSteps()`：定义所有步骤内容
- `STEP_SELECTORS`：定义“步骤索引 -> 页面元素选择器”的映射
- `moveToStep(index, targetView?)`：负责在跳到某一步前，必要时先切换页面
- `startGuide(force)`：启动引导
- `shouldAutoStartGuide()`：判断是否需要首启自动弹出

首启记忆依赖两个本地存储键：

- `cm_guide_enabled`
- `cm_guide_completed`

## 3. 新增一个普通高亮步骤

如果只是给当前页面加一个新引导步骤，通常按下面 4 步做。

### 第一步：给目标元素加 `data-guide`

在需要高亮的元素上加稳定锚点，建议使用语义明确的名字。

示例：

```vue
<div data-guide="latency-chart" class="cs-card">
  ...
</div>
```

建议：

- 优先加在稳定容器上，不要绑在频繁重绘的小元素上
- 不要依赖临时 class 名当选择器
- 尽量保证该元素在对应页面激活时一定存在

### 第二步：把选择器登记到 `STEP_SELECTORS`

在 `frontend/src/composables/useGuide.ts` 里补充：

```ts
const STEP_SELECTORS: Record<number, string | undefined> = {
  1: '[data-guide="sidebar"]',
  2: '[data-guide="header-status"]',
  3: '[data-guide="dashboard-overview"]',
  4: '[data-guide="settings-language"]',
  5: '[data-guide="settings-theme"]',
  6: '[data-guide="latency-chart"]'
}
```

这里的 key 必须和 `buildSteps()` 里该步骤的实际索引保持一致。

### 第三步：在 `buildSteps()` 中新增步骤

示例：

```ts
{
  element: buildStepElement('[data-guide="latency-chart"]'),
  popover: {
    title: options.t('guide.latency.title'),
    description: options.t('guide.latency.description'),
    side: 'bottom',
    align: 'center',
    popoverClass: GUIDE_POPOVER_CLASS,
    onPopoverRender
  }
}
```

常用字段说明：

- `element`：高亮目标
- `title` / `description`：弹层文案
- `side`：弹层方向，可选 `top/right/bottom/left/over`
- `align`：对齐方式，可选 `start/center/end`
- `popoverClass`：统一复用项目引导样式

### 第四步：补齐中英文 i18n

在 `zh.json` 和 `en.json` 中新增对应字段。

示例：

```json
"guide": {
  "latency": {
    "title": "延迟图表",
    "description": "这里用于观察输入延迟统计。"
  }
}
```

## 4. 新增一个“自动切换页面”的步骤

如果目标元素不在当前页面，只加步骤还不够，还要在跳转时先切页。

当前项目已经使用 `moveToStep(index, targetView?)` 处理这个场景。

示例：从 Dashboard 下一步跳到 Settings。

```ts
onNextClick: () => {
  void moveToStep(4, 'settings')
}
```

这段逻辑会做两件事：

1. 调用 `setCurrentView('settings')`
2. 等待目标元素出现后再执行 `guideDriver.moveTo(4)`

### 推荐写法

- 跨页面的“下一步”用 `onNextClick`
- 需要返回上一页时，用 `onPrevClick`
- 同页面连续步骤，不必手写跳转，交给 driver 默认行为即可

示例：

```ts
{
  element: buildStepElement('[data-guide="dashboard-overview"]'),
  popover: {
    title: options.t('guide.dashboard.title'),
    description: options.t('guide.dashboard.description'),
    onNextClick: () => {
      void moveToStep(4, 'settings')
    }
  }
}
```

## 5. 如何调整步骤顺序

步骤顺序完全由 `buildSteps()` 返回数组的顺序决定。

修改顺序时要同步检查两处：

1. `buildSteps()` 数组顺序
2. `STEP_SELECTORS` 的索引映射

如果只改了其中一处，很容易出现：

- 跳到错误页面
- 高亮错位
- `onNextClick` / `onPrevClick` 跳错步骤

## 6. 如何新增欢迎页或结束页这种“无目标元素步骤”

这种步骤不需要 `element`，只保留 `popover` 即可。

示例：

```ts
{
  popover: {
    title: options.t('guide.finish.title'),
    description: options.t('guide.finish.description'),
    side: 'over',
    align: 'center',
    showButtons: ['previous', 'next', 'close'],
    popoverClass: GUIDE_POPOVER_CLASS,
    onPopoverRender
  }
}
```

适合用于：

- 欢迎页
- 结束页
- 总结页
- 暂时还没绑定具体组件的占位步骤

## 7. 手动打开与首次自动打开

### 首次自动打开

`App.vue` 中会在普通模式启动后执行：

```ts
if (guideController.shouldAutoStartGuide()) {
  void guideController.startGuide()
}
```

### 设置页手动打开

`SettingsView.vue` 中通过：

```ts
guideController?.startGuide?.(true)
```

这里的 `true` 表示强制启动，不受 `cm_guide_completed` 限制。

## 8. 常见坑

### 1. 元素选择器写对了，但还是没高亮

先检查：

- 页面是否真的切到了目标 view
- 目标元素是否是 `v-if` 条件渲染
- 元素是否可见，是否被 `display: none` 隐藏

当前 `getGuideElement()` 会过滤不可见元素，因此“存在但隐藏”的元素也会被视为不可用。

### 2. 步骤切换太快，目标元素还没渲染出来

优先使用现有的 `moveToStep()`，不要直接在跨页面场景里手写 `guideDriver.moveTo()`。

`moveToStep()` 内部已经做了：

- `nextTick()`
- 等待元素出现
- 最多多次轮询

### 3. 文案切语言后，引导内容没更新

当前 `useGuide.ts` 已监听 `locale`，引导打开时切换语言会自动重建当前步骤。

如果后面新增文案字段，记得同步补齐：

- `zh.json`
- `en.json`

### 4. 步骤高亮到了错误元素

通常是因为：

- `data-guide` 名字重复
- 选择器不够唯一
- `STEP_SELECTORS` 索引和 `buildSteps()` 顺序不一致

建议一个步骤只对应一个明确的 `data-guide` 值。

## 9. 推荐扩展流程

后续如果你要继续补步骤，建议按这个顺序做：

1. 先确定步骤顺序
2. 给目标组件加 `data-guide`
3. 在 `buildSteps()` 增加步骤
4. 如果跨页面，补 `onNextClick` / `onPrevClick`
5. 更新 `STEP_SELECTORS`
6. 补中英文文案
7. 手动从设置页点“重新打开引导”验证一遍

## 10. 最小示例

下面是一个完整的“新增一个 Settings 子项步骤”的最小示例。

### 模板

```vue
<div data-guide="settings-overlay" class="cs-card">
  ...
</div>
```

### `STEP_SELECTORS`

```ts
6: '[data-guide="settings-overlay"]'
```

### `buildSteps()`

```ts
{
  element: buildStepElement('[data-guide="settings-overlay"]'),
  popover: {
    title: options.t('guide.overlay.title'),
    description: options.t('guide.overlay.description'),
    side: 'left',
    align: 'center',
    popoverClass: GUIDE_POPOVER_CLASS,
    onPopoverRender
  }
}
```

### i18n

```json
"overlay": {
  "title": "外部覆盖层",
  "description": "这里用于配置 OBS 相关的输出和显示。"
}
```


