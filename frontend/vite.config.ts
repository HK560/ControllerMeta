import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import tailwindcss from "@tailwindcss/vite";
import VueInspector from 'vite-plugin-vue-inspector';
import { codeInspectorPlugin } from 'code-inspector-plugin';
import pkg from './package.json' with { type: 'json' };

// Build timestamp: prefer CI-injected env var, fall back to local time
const buildTime = process.env.BUILD_TIMESTAMP
  ?? new Date().toISOString().replace('T', ' ').slice(0, 19);
const appVersion = process.env.APP_VERSION_OVERRIDE || pkg.version;

process.env.CODE_EDITOR = process.env.CODE_EDITOR || 'code';


// https://vite.dev/config/
export default defineConfig(({ command }) => ({
  define: {
    __APP_VERSION__: JSON.stringify(appVersion),
    __BUILD_TIME__: JSON.stringify(buildTime),
  },
  plugins: [
    vue(),
    tailwindcss(),
    ...(command === 'serve'
      ? [
          VueInspector({
            toggleComboKey: 'control-shift',
          }),
          codeInspectorPlugin({
            bundler: 'vite',
          }),
        ]
      : []),
  ],
  build: {
    outDir: "dist",
    emptyOutDir: true,
    chunkSizeWarningLimit: 1000,
    rollupOptions: {
      output: {
        assetFileNames: "assets/[hash][extname]",
        manualChunks(id) {
          if (id.includes('node_modules')) {
            return 'vendor';
          }
        },
      },
    },
  },
}));
