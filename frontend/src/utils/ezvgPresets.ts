import { parseEzvgRumbleClip, type EzvgClip } from './ezvgRumble.ts'
import fh5PresetRaw from '../assets/rumble/forza-horizon-5-20s.json'
import daytonaPresetRaw from '../assets/rumble/daytona-usa-20s.json'

const STORAGE_KEY = 'cm_custom_ezvg_clips'

// 内置预设片段（只读）
export const PRESET_CLIPS: EzvgClip[] = [
  {
    ...parseEzvgRumbleClip(fh5PresetRaw, 'preset_forza_horizon_5'),
    isPreset: true
  },
  {
    ...parseEzvgRumbleClip(daytonaPresetRaw, 'preset_daytona_usa'),
    isPreset: true
  }
]

/**
 * 从 LocalStorage 读取用户导入的自定义震动片段
 */
export function loadCustomClips(): EzvgClip[] {
  try {
    const raw = localStorage.getItem(STORAGE_KEY)
    if (!raw) return []
    const parsed = JSON.parse(raw)
    if (!Array.isArray(parsed)) return []
    return parsed.map((item, idx) => {
      try {
        return parseEzvgRumbleClip(item, item.id || `custom_${idx}_${Date.now()}`)
      } catch {
        return null
      }
    }).filter((c): c is EzvgClip => c !== null)
  } catch (err) {
    console.error('Failed to load custom rumble clips from localStorage', err)
    return []
  }
}

/**
 * 保存单个自定义震动片段到 LocalStorage（新片段追加在最前）
 */
export function saveCustomClip(clip: EzvgClip): EzvgClip[] {
  const current = loadCustomClips()
  // 避免 id 冲突或同名替换
  const filtered = current.filter(c => c.id !== clip.id)
  const updated = [clip, ...filtered]
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(updated))
  } catch (err) {
    console.error('Failed to save custom rumble clip to localStorage', err)
    throw err
  }
  return updated
}

/**
 * 从 LocalStorage 中删除自定义震动片段
 */
export function deleteCustomClip(id: string): EzvgClip[] {
  const current = loadCustomClips()
  const updated = current.filter(c => c.id !== id)
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(updated))
  } catch (err) {
    console.error('Failed to delete custom rumble clip from localStorage', err)
  }
  return updated
}

/**
 * 获取所有可用震动片段列表（预设在先，自定义在后）
 */
export function getAllClips(): EzvgClip[] {
  const custom = loadCustomClips()
  return [...PRESET_CLIPS, ...custom]
}
