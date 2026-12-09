import { createI18n } from 'vue-i18n'
import en from './locales/en.json'
import zh from './locales/zh.json'
import ja from './locales/ja.json'

export type SupportedLocale = 'zh' | 'ja' | 'en'

function detectDefaultLocale(): SupportedLocale {
  const lang = (navigator.language || navigator.languages?.[0] || '').toLowerCase()
  if (lang.startsWith('zh')) return 'zh'
  if (lang.startsWith('ja')) return 'ja'
  return 'en'
}

let savedLocale: SupportedLocale = detectDefaultLocale()
try {
  const stored = localStorage.getItem('user-locale')
  if (stored === 'zh' || stored === 'ja' || stored === 'en') {
    savedLocale = stored
  }
} catch (e) {
  console.warn('localStorage is not accessible:', e)
}

const i18n = createI18n({
  legacy: false, // use Composition API
  locale: savedLocale, // set locale
  fallbackLocale: 'en', // set fallback locale
  messages: {
    en,
    zh,
    ja
  }
})

export default i18n
