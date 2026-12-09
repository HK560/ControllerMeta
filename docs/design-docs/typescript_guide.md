# 前端 TypeScript 开发指南

本指南定义 ControllerMeta 前端的 TypeScript 开发标准与 IPC 类型约定。

## 核心原则

1.  **全面类型安全**：所有新的前端代码必须使用 TypeScript (`.ts`) 编写。
2.  **Vue 组件**：使用 Composition API 配合 `<script setup lang="ts">`。
3.  **IPC 对齐**：IPC 消息中的属性名称必须与 C++ 后端严格匹配。
4.  **逻辑解耦**：避免在 `App.vue` 中编写沉重的业务逻辑，应优先使用 Composables。

## 架构模式：Composables

为了保持 `App.vue` 的整洁和逻辑的可复用性，建议将业务逻辑按功能模块提取到 `src/composables/` 下：

-   **状态管理 (`useAppState.ts`)**：定义全局响应式 `state` 和高频数据缓冲区。
-   **通信处理 (`useIPC.ts`)**：封装 `handleBackendMessage` 逻辑，处理服务端推送。
-   **功能封装 (`useSettings.ts` 等)**：处理特定领域的逻辑，如持久化加载、更新检查等。

## IPC 与类型安全

### 真理来源：`ipc.ts`
所有的 IPC 消息结构和全局应用状态都定义在：
[frontend/src/types/ipc.ts](../../frontend/src/types/ipc.ts)

-   **后端消息**：由 `BackendMessage` 联合类型及其组成负载接口（如 `GamepadDataPayload`）定义。
-   **全局状态**：由 `AppState` 接口定义。

### 处理后端消息
当在 `useIPC.ts` 或组件中接收来自后端的数据时，务必将原始负载映射到响应式状态：

```typescript
// 示例来自 useIPC.ts
const handleBackendMessage = (msg: BackendMessage) => {
  if (msg.type === 'gamepad_data') {
    state.hasMotion = msg.hasIMU || false; // 后端键名是 hasIMU，前端状态名是 hasMotion
    state.batteryPercent = msg.batteryPercent ?? -1;
  }
}
```

## 组件标准

### Script Setup
所有 Vue 组件均使用 `<script setup lang="ts">`。

### Props 与 Emits
使用基于类型的声明方式：

```vue
<script setup lang="ts">
interface Props {
  deviceId: string;
  active?: boolean;
}
const props = defineProps<Props>();

const emit = defineEmits<{
  (e: 'select', id: string): void;
}>();
</script>
```

### Template Refs
明确指定模板引用的类型，避免使用 `any`：

```typescript
const motionViewRef = ref<InstanceType<typeof MotionView> | null>(null);
```

## 性能优化

### 高频数据处理
对于高频数据（如摇杆轨迹或延迟采样），请使用 `TypedArray` 配合 `markRaw`。这可以防止 Vue 建立响应式代理，从而显著降低 CPU 开销。

```typescript
// src/composables/useAppState.ts
latencyBuf: markRaw({
  t: new Float64Array(131072),
  v: new Float64Array(131072),
  // ...
})
```

## 构建与验证

`pnpm run typecheck` 显式检查 `tsconfig.app.json` 与 `tsconfig.node.json`，覆盖应用代码、Vue 组件和 Vite 配置。构建脚本先运行该命令，类型检查通过后才会打包：

```bash
cd frontend
pnpm run typecheck
pnpm run build
```

根 `tsconfig.json` 仅负责引用子项目，不能用裸 `vue-tsc --noEmit` 代替上述检查。修复类型错误时应明确数据边界与空值分支，保留运行时校验，避免通过 `any`、非空断言或关闭严格检查绕过门禁。
