/// <reference types="vite/client" />

interface ImportMetaEnv {
  readonly VITE_SUPABASE_URL?: string
  readonly VITE_SUPABASE_ANON_KEY?: string
  readonly VITE_DEFAULT_CURVE_LIBRARY_URL?: string
  readonly VITE_GITHUB_REPO?: string
  readonly VITE_DOWNLOAD_MIRROR_URL?: string
  readonly VITE_OFFICIAL_SITE_URL?: string
}

interface ImportMeta {
  readonly env: ImportMetaEnv
}

declare module "*.vue" {
  import type { DefineComponent } from "vue";
  const component: DefineComponent<{}, {}, any>;
  export default component;
}

interface Window {
  chrome?: {
    webview?: {
      postMessage: (message: string) => void;
      addEventListener: (type: string, listener: (event: any) => void) => void;
      removeEventListener: (type: string, listener: (event: any) => void) => void;
    };
  };
}
