/**
 * Application Global Configuration
 * Centralized environment variables, external service endpoints, and production defaults.
 */

// Production built-in defaults: preserves application runtime functionality
const DEFAULT_SUPABASE_URL = 'https://atgyxgidguufjdbjxpdk.supabase.co'
const DEFAULT_SUPABASE_ANON_KEY = 'sb_publishable_aI6s7T4YtgMosVtGCvMrRA_BptyqS2c'
const DEFAULT_GITHUB_REPO = 'HK560/ControllerMeta'
const DEFAULT_DOWNLOAD_MIRROR_URL = 'https://ghfast.top/'
const DEFAULT_OFFICIAL_SITE_URL = 'https://www.controllermeta.com'
const DEFAULT_CURVE_LIBRARY_URL =
  'https://www.controllermeta.com/curve-libraries/default.cmcurves.json'

function getEnv(key: string, defaultValue = ''): string {
  if (
    typeof import.meta !== 'undefined' &&
    import.meta.env &&
    typeof import.meta.env[key] === 'string'
  ) {
    const val = import.meta.env[key].trim()
    // Explicitly disabling external service
    if (val === 'disabled' || val === 'none') {
      return ''
    }
    if (val !== '') {
      return val
    }
  }
  return defaultValue
}

const supabaseUrl = getEnv('VITE_SUPABASE_URL', DEFAULT_SUPABASE_URL)
const supabaseAnonKey = getEnv('VITE_SUPABASE_ANON_KEY', DEFAULT_SUPABASE_ANON_KEY)
const githubRepo = getEnv('VITE_GITHUB_REPO', DEFAULT_GITHUB_REPO)
const downloadMirrorUrl = getEnv('VITE_DOWNLOAD_MIRROR_URL', DEFAULT_DOWNLOAD_MIRROR_URL)
const officialSiteUrl = getEnv('VITE_OFFICIAL_SITE_URL', DEFAULT_OFFICIAL_SITE_URL)
const defaultCurveLibraryUrl = getEnv(
  'VITE_DEFAULT_CURVE_LIBRARY_URL',
  DEFAULT_CURVE_LIBRARY_URL
)

export const APP_CONFIG = {
  supabase: {
    url: supabaseUrl,
    anonKey: supabaseAnonKey,
    get isConfigured(): boolean {
      return Boolean(supabaseUrl && supabaseAnonKey)
    },
  },
  curves: {
    defaultLibraryUrl: defaultCurveLibraryUrl,
  },
  github: {
    repo: githubRepo,
    get releasesApiUrl(): string {
      return `https://api.github.com/repos/${githubRepo}/releases?per_page=30`
    },
    get releasesPageUrl(): string {
      return `https://github.com/${githubRepo}/releases`
    },
    get latestDownloadUrl(): string {
      return `https://github.com/${githubRepo}/releases/latest/download/ControllerMeta.exe`
    },
    get issuesUrl(): string {
      return `https://github.com/${githubRepo}/issues`
    },
    mirrorUrl: downloadMirrorUrl,
  },
  official: {
    siteUrl: officialSiteUrl,
    docsUrl: `${officialSiteUrl}/docs`,
    faqUrl: `${officialSiteUrl}/docs/faq`,
    gameInputDocsUrl: `${officialSiteUrl}/docs/gameinput`,
    steamInputDocsUrl: `${officialSiteUrl}/docs/steam-input-setup`,
    protocolsDocsUrl: `${officialSiteUrl}/docs/protocols-and-datasources`,
    overlayDocsUrl: `${officialSiteUrl}/docs/overlay-guide`,
  },
} as const
