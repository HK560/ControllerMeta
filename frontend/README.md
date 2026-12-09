# ControllerMeta Frontend

Vue 3 + Vite + TypeScript single-page application.

## Tech Stack
- **Framework**: Vue 3 (Composition API)
- **Language**: TypeScript (Mandatory)
- **Styling**: Tailwind CSS v4
- **State**: Reactive `AppState` with `provide/inject`
- **Build**: Standard Vite multi-file output (`index.html + assets/`)

## Development

```bash
pnpm install
pnpm run dev     # Hot-reload at http://localhost:5173
```

## Build & Verify

```bash
pnpm run build   # Output: dist/index.html + dist/assets/*
```

当前构建脚本中的裸 `vue-tsc --noEmit` 不会检查 solution-style tsconfig 下的项目文件，因此不要把构建成功当作完整类型检查证明。相关修复记录见 [docs/tech-debt.md](../docs/tech-debt.md) 的 `DEBT-006`。

For detailed coding standards, see [docs/design-docs/typescript_guide.md](../docs/design-docs/typescript_guide.md).
