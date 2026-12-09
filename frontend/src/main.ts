import { createApp } from 'vue'
import './style.css'

// Set favicon
import faviconUrl from './assets/images/ControllerMeta.ico'
const link = document.createElement('link')
link.rel = 'icon'
link.href = faviconUrl
document.head.appendChild(link)

import {
  installPersistedFrontendSettingsAutoSave,
  preloadPersistedFrontendSettingsFromBackend,
} from './utils/frontendSettingsPersistence'

await preloadPersistedFrontendSettingsFromBackend()
installPersistedFrontendSettingsAutoSave()

const [{ default: App }, { default: i18n }] = await Promise.all([
  import('./App.vue'),
  import('./i18n'),
])

createApp(App).use(i18n).mount('#app')
